#include "ble_remote.h"

#include "action_control.h"
#include "api.h"
#include "ble_service.h"
#include "robot_geometry.h"
#include "robot_limits.h"
#include <math.h>

#define REMOTE_CLAIM 1U
#define REMOTE_STEP 2U
#define REMOTE_PRONE 3U
#define REMOTE_ONLINE 1U
#define REMOTE_EXECUTE 2U
#define REMOTE_WINDOW 8U
#define REMOTE_MODEL 64U
#define REMOTE_STEP_SMALL_CDEG 50
#define REMOTE_STEP_MEDIUM_CDEG 100
#define REMOTE_STEP_LARGE_CDEG 200
#define REMOTE_SPEED_PCT 10U
#define REMOTE_START_TOLERANCE_CDEG 100

static void BleRemote_Release(BleRemote *remote)
{
    if (remote->claimed) {
        remote->claimed = false;
        Api_ReleaseControl();
    }
}

static BleRemoteResult BleRemote_Stop(BleRemote *remote)
{
    remote->stopping = true;
    if (!remote->owner) return BLE_REMOTE_OK;
    uint8_t tag[4];
    MotionWire_WriteU32(tag, remote->owner);
    BoardLinkStatus reply = {0};
    if (BoardLink_Exchange(MOTION_WIRE_STOP, remote->boot, tag, sizeof(tag), NULL, 0, &reply) != BOARD_LINK_OK ||
        reply.owner != remote->owner || reply.state == MOTION_PROGRAM_PLAYING ||
        reply.state == MOTION_PROGRAM_TEACHING || reply.state == MOTION_PROGRAM_FAULT)
        return BLE_REMOTE_STOP_UNCONFIRMED;
    remote->owner = 0;
    return BLE_REMOTE_OK;
}

static BleRemoteResult BleRemote_Plan(const BleRemoteInput *input, const uint8_t *joints, uint8_t *payload)
{
    const uint8_t *command = input->command;
    unsigned axis = command[4];
    int16_t delta = MotionWire_ReadS16(command + 6);
    if (command[1] == REMOTE_STEP) {
        int magnitude = delta < 0 ? -(int)delta : delta;
        if (axis >= AXIS_COUNT || (magnitude != REMOTE_STEP_SMALL_CDEG &&
            magnitude != REMOTE_STEP_MEDIUM_CDEG && magnitude != REMOTE_STEP_LARGE_CDEG))
            return BLE_REMOTE_BAD_FRAME;
        memcpy(payload + 4, joints, AXIS_COUNT * 2U);
        int32_t next = (int32_t)MotionWire_ReadS16(joints + axis * 2U) + delta;
        if (next < INT16_MIN || next > INT16_MAX) return BLE_REMOTE_LIMIT;
        MotionWire_WriteS16(payload + 4U + axis * 2U, (int16_t)next);
    } else if (command[1] == BLE_REMOTE_POINT && !axis && !delta) {
        /* Compare the signed start to a new board sample, not the GATT cache. */
        if (input->from[1] != BLE_REMOTE_FROM || input->to[1] != BLE_REMOTE_TO ||
            input->from[0] != BLE_REMOTE_VERSION || input->to[0] != BLE_REMOTE_VERSION ||
            MotionWire_ReadU16(input->from + 2) != MotionWire_ReadU16(command + 2) ||
            MotionWire_ReadU16(input->to + 2) != MotionWire_ReadU16(command + 2) ||
            MotionWire_ReadU32(input->from + 16) || MotionWire_ReadU32(input->to + 16))
            return BLE_REMOTE_BAD_FRAME;
        for (unsigned i = 0; i < AXIS_COUNT; ++i) {
            int32_t difference = (int32_t)MotionWire_ReadS16(joints + i * 2U) -
                                 MotionWire_ReadS16(input->from + 4 + i * 2U);
            if (difference < -REMOTE_START_TOLERANCE_CDEG || difference > REMOTE_START_TOLERANCE_CDEG)
                return BLE_REMOTE_START_POSE;
        }
        memcpy(payload + 4, input->to + 4, AXIS_COUNT * 2U);
    } else if (command[1] == REMOTE_PRONE && !axis && !delta) {
        JointVec6f prone;
        if (RobotGeometry_GetFrozenPose(ROBOT_INIT_PRONE, &prone) != ARM_OK) return BLE_REMOTE_LOCKED;
        for (unsigned i = 0; i < AXIS_COUNT; ++i)
            MotionWire_WriteS16(payload + 4U + i * 2U, (int16_t)lroundf(RobotMath_RadToDeg(prone.q[i]) * 100.0f));
    } else {
        return BLE_REMOTE_BAD_FRAME;
    }
    RobotLimits hard, soft;
    JointVec6f target;
    for (unsigned i = 0; i < AXIS_COUNT; ++i)
        target.q[i] = RobotMath_DegToRad((float)MotionWire_ReadS16(payload + 4U + i * 2U) * 0.01f);
    if (RobotLimits_MakeCad(&hard, &soft, RobotMath_DegToRad(ROBOT_DEFAULT_SOFT_MARGIN_DEG)) != ARM_OK ||
        RobotLimits_CheckWorkspace(&soft, &target) != ARM_OK)
        return BLE_REMOTE_LIMIT;
    MotionWire_WriteU16(payload + 16, REMOTE_SPEED_PCT);
    return BLE_REMOTE_OK;
}

static BleRemoteResult BleRemote_Move(BleRemote *remote, const BleRemoteInput *input)
{
    if (ActionControl_IsReserved(NULL) || Transfer_HasPendingUpload()) return BLE_REMOTE_BUSY;
    BoardLinkStatus stm = {0};
    uint8_t joints[MOTION_WIRE_TELEMETRY_BYTES], payload[MOTION_WIRE_MOVE_JOINTS_BYTES];
    BoardLinkResult link = BoardLink_Exchange(MOTION_WIRE_GET_JOINTS, remote->boot, NULL, 0,
                                              joints, sizeof(joints), &stm);
    if (link == BOARD_LINK_REJECTED) return BLE_REMOTE_LOCKED;
    if (link != BOARD_LINK_OK) return BLE_REMOTE_LINK;
    if (stm.owner == UINT32_MAX || (stm.state != MOTION_PROGRAM_IDLE &&
        stm.state != MOTION_PROGRAM_DONE && stm.state != MOTION_PROGRAM_READY)) return BLE_REMOTE_BUSY;
    if (stm.model_id != TrackFormat_GetModelId() || !(stm.flags & MOTION_WIRE_EXECUTE)) return BLE_REMOTE_LOCKED;
    BleRemoteResult planned = BleRemote_Plan(input, joints, payload);
    if (planned != BLE_REMOTE_OK) return planned;
    /* The client may have disconnected or pressed Stop during the UART read. */
    if (!BleService_IsCurrent(input->generation)) return BLE_REMOTE_EXPIRED;
    remote->owner = stm.owner + 1U;
    remote->stopping = false;
    MotionWire_WriteU32(payload, remote->owner);
    link = BoardLink_MoveManual(remote->boot, payload, &stm);
    if (link == BOARD_LINK_REJECTED) {
        remote->owner = 0;
        return stm.result == MOTION_PROGRAM_LIMIT ? BLE_REMOTE_LIMIT : BLE_REMOTE_REJECTED;
    }
    if (link != BOARD_LINK_OK || stm.owner != remote->owner || stm.state != MOTION_PROGRAM_PLAYING) {
        /* Lost acceptance is ambiguous. Never repeat a move or renew it. */
        BleRemoteResult stopped = BleRemote_Stop(remote);
        BleRemote_Release(remote);
        return stopped == BLE_REMOTE_OK ? BLE_REMOTE_LINK : BLE_REMOTE_STOP_UNCONFIRMED;
    }
    return BLE_REMOTE_OK;
}

static BleRemoteResult BleRemote_Apply(BleRemote *remote, const BleRemoteInput *input)
{
    const uint8_t *cmd = input->command;
    uint16_t seq = MotionWire_ReadU16(cmd + 2);
    remote->ack = seq;
    if (!input->verified) return BLE_REMOTE_AUTH;
    if (!seq || seq <= remote->last_seq) return BLE_REMOTE_REPLAY;
    remote->last_seq = seq;
    if (cmd[0] != BLE_REMOTE_VERSION || cmd[5] != 0) return BLE_REMOTE_BAD_FRAME;
    if (cmd[1] == BLE_REMOTE_STOP) return BleRemote_Stop(remote);
    if (!input->live || !input->seconds) return BLE_REMOTE_PAIR;
    BoardLinkStatus stm = BoardLink_GetStatus();
    if (!stm.fresh || !stm.boot || stm.boot != input->signed_boot) return BLE_REMOTE_LINK;
    if (!(stm.flags & MOTION_WIRE_EXECUTE) || stm.model_id != TrackFormat_GetModelId())
        return BLE_REMOTE_LOCKED;
    if (remote->owner || stm.state == MOTION_PROGRAM_PLAYING || stm.state == MOTION_PROGRAM_TEACHING ||
        stm.state == MOTION_PROGRAM_FAULT) return BLE_REMOTE_BUSY;
    if (cmd[1] == REMOTE_CLAIM && MotionWire_ReadU32(cmd + 4) == 0) {
        if (remote->claimed) return BLE_REMOTE_OK;
        if (!Api_TryAcquireControl()) return BLE_REMOTE_BUSY;
        if (ActionControl_IsReserved(NULL) || Transfer_HasPendingUpload() ||
            !BleService_IsCurrent(input->generation)) {
            Api_ReleaseControl();
            return BLE_REMOTE_BUSY;
        }
        remote->boot = stm.boot;
        remote->claimed = true;
        return BLE_REMOTE_OK;
    }
    if (!remote->claimed || remote->boot != stm.boot) return BLE_REMOTE_LOCKED;
    return BleRemote_Move(remote, input);
}

static void BleRemote_ServiceOwner(BleRemote *remote, const BleRemoteInput *input)
{
    BoardLinkStatus stm = BoardLink_GetStatus();
    bool expired = !input->live || !input->seconds || !stm.fresh || stm.boot != remote->boot ||
                   !(stm.flags & MOTION_WIRE_EXECUTE) || stm.model_id != TrackFormat_GetModelId() ||
                   stm.state == MOTION_PROGRAM_FAULT;
    if (expired && !remote->owner) BleRemote_Release(remote);
    if (!remote->owner) return;
    if (stm.fresh && (stm.boot != remote->boot || stm.owner != remote->owner ||
        stm.state != MOTION_PROGRAM_PLAYING)) {
        if (stm.state == MOTION_PROGRAM_FAULT || stm.boot != remote->boot || stm.owner != remote->owner)
            remote->result = BLE_REMOTE_REJECTED;
        remote->owner = 0;
        if (expired) BleRemote_Release(remote);
        return;
    }
    if (remote->stopping) {
        /* A failed stop may have latched a fault. Do not clear it by retrying. */
        BleRemote_Release(remote);
        return;
    }
    if (expired || !remote->claimed || !BleService_IsCurrent(input->generation)) {
        remote->result = BleRemote_Stop(remote) == BLE_REMOTE_OK ? BLE_REMOTE_EXPIRED : BLE_REMOTE_STOP_UNCONFIRMED;
        BleRemote_Release(remote);
        return;
    }
    /* Only fresh foreground reads sustain BLE moves. Lost link leaves the
     * independent G474 owner timeout effective even if the ESP task stalls. */
    uint8_t tag[4];
    MotionWire_WriteU32(tag, remote->owner);
    if (BoardLink_Exchange(MOTION_WIRE_STATUS, remote->boot, tag, sizeof(tag), NULL, 0, &stm) != BOARD_LINK_OK) {
        remote->result = BleRemote_Stop(remote) == BLE_REMOTE_OK ? BLE_REMOTE_LINK : BLE_REMOTE_STOP_UNCONFIRMED;
        BleRemote_Release(remote);
    }
}

void BleRemote_Poll(BleRemote *remote, const BleRemoteInput *input, uint8_t snapshot[BLE_REMOTE_BYTES])
{
    if (input->generation != remote->generation) {
        if (remote->owner && !remote->stopping) (void)BleRemote_Stop(remote);
        BleRemote_Release(remote);
        *remote = (BleRemote){.generation = input->generation};
    }
    if (input->received && input->command[1] == BLE_REMOTE_STOP)
        remote->result = BleRemote_Apply(remote, input);
    BleRemote_ServiceOwner(remote, input);
    if (input->received && input->command[1] != BLE_REMOTE_STOP)
        remote->result = BleRemote_Apply(remote, input);

    memset(snapshot, 0, BLE_REMOTE_BYTES);
    snapshot[0] = BLE_REMOTE_VERSION;
    snapshot[1] = (input->seconds ? REMOTE_WINDOW : 0) | (remote->claimed ? BLE_REMOTE_CLAIMED : 0) |
                  (remote->owner ? BLE_REMOTE_OWNED : 0);
    MotionWire_WriteU16(snapshot + 4, remote->ack);
    snapshot[6] = (uint8_t)remote->result;
    snapshot[7] = input->seconds;
    BoardLinkStatus stm = BoardLink_GetStatus();
    if (!stm.fresh || !stm.boot) return;
    if (input->live && stm.model_id == TrackFormat_GetModelId()) {
        uint8_t telemetry[MOTION_WIRE_TELEMETRY_BYTES];
        BoardLinkResult link = BoardLink_Exchange(MOTION_WIRE_GET_JOINTS, stm.boot, NULL, 0,
                                                  telemetry, sizeof(telemetry), &stm);
        if (link == BOARD_LINK_ERROR || link == BOARD_LINK_UNCONFIGURED) return;
        if (link == BOARD_LINK_OK) {
            memcpy(snapshot + 8, telemetry, AXIS_COUNT * 2U);
            snapshot[1] |= BLE_REMOTE_VALID;
        }
    }
    snapshot[1] |= REMOTE_ONLINE | ((stm.flags & MOTION_WIRE_EXECUTE) ? REMOTE_EXECUTE : 0) |
                   (stm.model_id == TrackFormat_GetModelId() ? REMOTE_MODEL : 0);
    snapshot[2] = stm.state;
    snapshot[3] = stm.motion_result;
}
