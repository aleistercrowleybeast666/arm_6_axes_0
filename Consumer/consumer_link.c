#include "consumer_link.h"

#include "consumer_board.h"
#include "motion_wire.h"
#include "robot_dynamics.h"
#include <math.h>

#define LINK_PARTIAL_TIMEOUT_MS 100U
#define LINK_OWNER_TIMEOUT_MS 1200U

static uint8_t receive_frame[MOTION_WIRE_MAX_FRAME];
static size_t received;
static uint32_t last_byte_ms, last_owner_ms, owner_tag;
static bool lease_expired;
static MotionProgramResult owner_start_result;

static MotionProgramResult ConsumerLink_Dispatch(uint8_t command, const uint8_t *data, size_t length,
                                                 uint32_t now, uint8_t *extra, size_t *extra_len,
                                                 bool *apply_ota)
{
    MotionProgramStatus status = MotionProgram_GetStatus();
    uint32_t arg = length >= 4 ? MotionWire_ReadU32(data) : 0;
    switch (command) {
    case MOTION_WIRE_STATUS:
        if (length != 4) break;
        if (arg && arg == owner_tag && !lease_expired &&
            (status.state == MOTION_PROGRAM_PLAYING || status.state == MOTION_PROGRAM_TEACHING))
            last_owner_ms = now;
        return MOTION_PROGRAM_OK;
    case MOTION_WIRE_BEGIN:
        if (length != 4) break;
        return MotionProgram_BeginUpload(arg);
    case MOTION_WIRE_WRITE:
        if (length <= 4 || length > 4 + MOTION_WIRE_CHUNK) break;
        return MotionProgram_WriteChunk(arg, data + 4, (uint32_t)(length - 4));
    case MOTION_WIRE_COMMIT:
        if (!length) return MotionProgram_CommitUpload();
        break;
    case MOTION_WIRE_START:
    case MOTION_WIRE_TEACH_START:
    case MOTION_WIRE_RETURN_INIT: {
        if (length != 4 || !arg) break;
        /* Strictly increasing tokens within one hardware boot also reject an
         * old start after several intervening actions, stops, or recordings. */
        if (arg <= owner_tag) return MOTION_PROGRAM_NOT_READY;
        bool teach = command == MOTION_WIRE_TEACH_START;
        bool is_return = command == MOTION_WIRE_RETURN_INIT;
        if (status.state == MOTION_PROGRAM_PLAYING || status.state == MOTION_PROGRAM_TEACHING ||
            status.state == MOTION_PROGRAM_FAULT ||
            (!teach && !is_return && status.state == MOTION_PROGRAM_RECEIVING))
            return MOTION_PROGRAM_BUSY;
        owner_tag = arg;
        lease_expired = false;
        if (teach ? !ConsumerBoard_CanTeach() : !ConsumerBoard_CanExecute())
            owner_start_result = MOTION_PROGRAM_NOT_READY;
        else if (is_return)
            owner_start_result = MotionProgram_ReturnToInit(now);
        else
            owner_start_result = teach ? MotionProgram_StartTeach(now) : MotionProgram_Start(now);
        last_owner_ms = ConsumerBoard_GetTickMs();
        return owner_start_result;
    }
    case MOTION_WIRE_MOVE_JOINTS: {
        if (length != MOTION_WIRE_MOVE_JOINTS_BYTES || !arg) break;
        if (arg <= owner_tag) return MOTION_PROGRAM_NOT_READY;
        if (status.state == MOTION_PROGRAM_PLAYING || status.state == MOTION_PROGRAM_TEACHING ||
            status.state == MOTION_PROGRAM_FAULT)
            return MOTION_PROGRAM_BUSY;
        int16_t target_cdeg[AXIS_COUNT];
        for (unsigned i = 0; i < AXIS_COUNT; ++i)
            target_cdeg[i] = MotionWire_ReadS16(data + 4U + i * 2U);
        uint16_t speed_pct = MotionWire_ReadU16(data + 16U);
        owner_tag = arg;
        lease_expired = false;
        if (!ConsumerBoard_CanExecute())
            owner_start_result = MOTION_PROGRAM_NOT_READY;
        else
            owner_start_result = MotionProgram_MoveToJoints(target_cdeg, speed_pct, now);
        last_owner_ms = ConsumerBoard_GetTickMs();
        return owner_start_result;
    }
    case MOTION_WIRE_GET_JOINTS: {
        if (length != 0U) break;
        int16_t q_cdeg[AXIS_COUNT] = {0};
        MotionProgramResult result = MotionProgram_ReadCurrentJoints(q_cdeg);
        if (result != MOTION_PROGRAM_OK)
            return result;
        TrackSample sample;
        memcpy(sample.q_cdeg, q_cdeg, sizeof(q_cdeg));
        JointVec6f q_rad;
        TrackFormat_ToJoint(&sample, &q_rad);
        float tau_nm[AXIS_COUNT] = {0.0f};
        (void)RobotDynamics_ComputeGravityNm(&q_rad, 0.0f, tau_nm);
        for (unsigned i = 0; i < AXIS_COUNT; ++i)
        {
            MotionWire_WriteS16(extra + i * 2U, q_cdeg[i]);
            int32_t cnm = (int32_t)lroundf(tau_nm[i] * 100.0f);
            if (cnm < -32767) cnm = -32767;
            if (cnm > 32767) cnm = 32767;
            MotionWire_WriteS16(extra + 12U + i * 2U, (int16_t)cnm);
        }
        *extra_len = MOTION_WIRE_TELEMETRY_BYTES;
        return MOTION_PROGRAM_OK;
    }
    case MOTION_WIRE_STOP: {
        if (length != 4 || !arg || arg != owner_tag) return MOTION_PROGRAM_NOT_READY;
        MotionProgramResult result = MotionProgram_Stop();
        if (result == MOTION_PROGRAM_OK && status.state == MOTION_PROGRAM_FAULT)
            owner_start_result = MOTION_PROGRAM_OK;
        return result;
    }
    case MOTION_WIRE_TEACH_FINISH:
        if (length != 4 || !arg || arg != owner_tag || owner_start_result != MOTION_PROGRAM_OK)
            return MOTION_PROGRAM_NOT_READY;
        if (status.state == MOTION_PROGRAM_RECORDED) return MOTION_PROGRAM_OK;
        return MotionProgram_FinishTeach(now);
    case MOTION_WIRE_READ:
        if (length == 8) {
            uint32_t count = MotionWire_ReadU32(data + 4);
            if (!count || count > MOTION_WIRE_CHUNK || status.state != MOTION_PROGRAM_RECORDED ||
                owner_start_result != MOTION_PROGRAM_OK) break;
            MotionProgramResult result = MotionProgram_ReadChunk(arg, extra, count);
            if (result == MOTION_PROGRAM_OK) *extra_len = count;
            return result;
        }
        break;
    case MOTION_WIRE_OTA_BEGIN:
        if (length != 8) break;
        if (!ConsumerBoard_CanOta()) return MOTION_PROGRAM_NOT_READY;
        if (status.state == MOTION_PROGRAM_PLAYING || status.state == MOTION_PROGRAM_TEACHING)
            return MOTION_PROGRAM_BUSY;
        return ConsumerBoard_OtaBegin(arg, MotionWire_ReadU32(data + 4));
    case MOTION_WIRE_OTA_WRITE:
        if (length <= 4 || length > 4 + MOTION_WIRE_CHUNK) break;
        if (!ConsumerBoard_CanOta()) return MOTION_PROGRAM_NOT_READY;
        if (status.state == MOTION_PROGRAM_PLAYING || status.state == MOTION_PROGRAM_TEACHING)
            return MOTION_PROGRAM_BUSY;
        return ConsumerBoard_OtaWrite(arg, data + 4, (uint32_t)(length - 4));
    case MOTION_WIRE_OTA_APPLY:
        if (length != 8) break;
        if (!ConsumerBoard_CanOta()) return MOTION_PROGRAM_NOT_READY;
        if (status.state == MOTION_PROGRAM_PLAYING || status.state == MOTION_PROGRAM_TEACHING)
            return MOTION_PROGRAM_BUSY;
        {
            MotionProgramResult result = ConsumerBoard_OtaValidate(arg, MotionWire_ReadU32(data + 4));
            if (result == MOTION_PROGRAM_OK) *apply_ota = true;
            return result;
        }
    }
    return MOTION_PROGRAM_BAD_FORMAT;
}

static void ConsumerLink_Reply(uint32_t now)
{
    uint8_t reply[MOTION_WIRE_MAX_FRAME];
    uint8_t *data = reply + MOTION_WIRE_HEADER;
    size_t extra = 0;
    bool apply_ota = false;
    uint32_t boot = ConsumerBoard_GetBootId();
    uint8_t command = receive_frame[3];
    uint32_t requested_boot = MotionWire_ReadU32(receive_frame + 6);
    bool discover = command == MOTION_WIRE_STATUS && requested_boot == 0;
    MotionProgramResult result = MOTION_PROGRAM_NOT_READY;
    if (boot && requested_boot == boot) {
        result = ConsumerLink_Dispatch(command, receive_frame + MOTION_WIRE_HEADER, MotionWire_GetLength(receive_frame),
                                       now, data + MOTION_WIRE_STATUS_BYTES, &extra, &apply_ota);
    } else if (boot && discover && MotionWire_GetLength(receive_frame) == 4) {
        /* Discovery exposes the new session without renewing an earlier boot's lease. */
        result = MOTION_PROGRAM_OK;
    }
    MotionProgramStatus status = MotionProgram_GetStatus();
    data[0] = (uint8_t)result;
    /* A rejected operation may leave its predecessor's program in RAM. Never
     * attribute that predecessor's completion or captured data to the new owner. */
    bool previous_file = status.state == MOTION_PROGRAM_DONE || status.state == MOTION_PROGRAM_RECORDED;
    data[1] = (uint8_t)(previous_file && owner_start_result != MOTION_PROGRAM_OK ? MOTION_PROGRAM_IDLE : status.state);
    data[2] = (ConsumerBoard_CanExecute() ? MOTION_WIRE_EXECUTE : 0) |
              (ConsumerBoard_CanTeach() ? MOTION_WIRE_TEACH : 0) |
              (ConsumerBoard_CanOta() ? MOTION_WIRE_OTA_STM : 0);
    data[3] = (uint8_t)(owner_start_result == MOTION_PROGRAM_OK ? status.result : owner_start_result);
    MotionWire_WriteU32(data + 4, status.count);
    MotionWire_WriteU32(data + 8, status.file_bytes);
    MotionWire_WriteU32(data + 12, TrackFormat_GetModelId());
    MotionWire_WriteU32(data + 16, owner_tag);
    size_t size = MotionWire_Seal(reply, command | MOTION_WIRE_RESPONSE, boot,
                                  MotionWire_ReadU32(receive_frame + 10), MOTION_WIRE_STATUS_BYTES + extra);
    (void)ConsumerBoard_Write(reply, size);
    if (apply_ota) {
        ConsumerBoard_OtaApplyAndReboot();
    }
}

void ConsumerLink_Poll(void)
{
    uint32_t now = ConsumerBoard_GetTickMs();
    MotionProgramState state = MotionProgram_GetStatus().state;
    if ((state == MOTION_PROGRAM_PLAYING || state == MOTION_PROGRAM_TEACHING) &&
        now - last_owner_ms >= LINK_OWNER_TIMEOUT_MS) {
        lease_expired = true;
        (void)MotionProgram_Stop();
    }
    if (now - last_byte_ms >= LINK_PARTIAL_TIMEOUT_MS) received = 0;
    uint8_t byte;
    for (size_t budget = 0; budget < MOTION_WIRE_MAX_FRAME && ConsumerBoard_ReadByte(&byte); ++budget) {
        last_byte_ms = now;
        receive_frame[received++] = byte;
        if (receive_frame[0] != 0xa6 || (received >= 2 && receive_frame[1] != 0x43) ||
            (received >= 3 && receive_frame[2] != 2) ||
            (received >= 6 && MotionWire_GetLength(receive_frame) > MOTION_WIRE_MAX_PAYLOAD)) {
            received = byte == 0xa6 ? 1 : 0;
            receive_frame[0] = 0xa6;
        } else if (received >= MOTION_WIRE_HEADER &&
                   received == MOTION_WIRE_HEADER + MotionWire_GetLength(receive_frame) + MOTION_WIRE_CRC) {
            if (MotionWire_IsValid(receive_frame, received)) ConsumerLink_Reply(now);
            received = 0;
        }
    }
}
