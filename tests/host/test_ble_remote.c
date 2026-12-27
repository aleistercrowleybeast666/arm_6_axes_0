#include "api.h"
#include "ble_service.h"
#include "consumer_board.h"
#include "consumer_wire_fixture.h"
#include <assert.h>

static bool busy, reserved, cancelled, wrong_model, lose_ack;
static unsigned starts;
static BleRemote remote;
static BleRemoteInput input;
static uint8_t snapshot[BLE_REMOTE_BYTES];

bool Api_TryAcquireControl(void)
{
    if (reserved || busy) return false;
    reserved = true;
    return true;
}
void Api_ReleaseControl(void) { assert(reserved); reserved = false; }
bool BleService_IsCurrent(uint32_t generation) { return !cancelled && generation == input.generation; }

BoardLinkStatus BoardLink_GetStatus(void)
{
    BoardLinkStatus stm;
    const uint8_t zero[4] = {0};
    assert(BoardLink_Exchange(MOTION_WIRE_STATUS, 0, zero, 4, NULL, 0, &stm) == BOARD_LINK_OK);
    if (wrong_model) ++stm.model_id;
    return stm;
}

BoardLinkResult BoardLink_MoveManual(uint32_t boot, const uint8_t payload[MOTION_WIRE_MOVE_JOINTS_BYTES],
                                    BoardLinkStatus *out)
{
    assert(MotionWire_ReadU16(payload + 16) == 10);
    ++starts;
    BoardLinkResult result = BoardLink_Exchange(MOTION_WIRE_MOVE_JOINTS, boot, payload,
                                               MOTION_WIRE_MOVE_JOINTS_BYTES, NULL, 0, out);
    return lose_ack ? BOARD_LINK_ERROR : result;
}

static void Test_Send(uint16_t seq, uint8_t op, uint8_t axis, int16_t delta, BleRemoteResult expected)
{
    input.received = true;
    input.command[0] = BLE_REMOTE_VERSION;
    input.command[1] = op;
    MotionWire_WriteU16(input.command + 2, seq);
    input.command[4] = axis;
    MotionWire_WriteS16(input.command + 6, delta);
    BleRemote_Poll(&remote, &input, snapshot);
    assert(MotionWire_ReadU16(snapshot + 4) == seq && snapshot[6] == expected);
    input.received = false;
}

void Test_ExerciseBleChain(void)
{
    /* Entire prone -> sweep -> prone demo through the ESP worker's remote
     * state machine, fragmented board link, G474 planner and ideal actuators. */
    static const int16_t poses[][AXIS_COUNT] = {
        {0, 10050, 1200, 0, -2250, 0}, {0, 3500, 7500, 0, -2000, 0},
        {0, 5500, 5000, 0, -1500, 0}, {1200, 5500, 5000, -800, -1500, 1200},
        {-1200, 5500, 5000, 800, -1500, -1200}, {0, 5500, 5000, 0, -1500, 0},
        {0, 3500, 7500, 0, -2000, 0}, {0, 10050, 1200, 0, -2250, 0}
    };
    input = (BleRemoteInput){.generation = 1, .live = true, .verified = true,
                             .signed_boot = ConsumerBoard_GetBootId(), .seconds = 110};
    Test_Send(1, 1, 0, 0, BLE_REMOTE_OK);
    input.from[0] = input.to[0] = BLE_REMOTE_VERSION;
    input.from[1] = BLE_REMOTE_FROM;
    input.to[1] = BLE_REMOTE_TO;
    TestWire_Advance(300);
    for (uint16_t i = 1; i < sizeof(poses) / sizeof(poses[0]); ++i)
    {
        MotionWire_WriteU16(input.from + 2, i + 1U);
        MotionWire_WriteU16(input.to + 2, i + 1U);
        for (unsigned j = 0; j < AXIS_COUNT; ++j)
        {
            MotionWire_WriteS16(input.from + 4 + 2 * j, poses[i - 1][j]);
            MotionWire_WriteS16(input.to + 4 + 2 * j, poses[i][j]);
        }
        Test_Send(i + 1U, BLE_REMOTE_POINT, 0, 0, BLE_REMOTE_OK);
        assert(snapshot[1] & BLE_REMOTE_OWNED);
        for (unsigned tick = 0; tick < 120 && (snapshot[1] & BLE_REMOTE_OWNED); ++tick)
        {
            TestWire_Advance(120);
            BleRemote_Poll(&remote, &input, snapshot);
        }
        assert(!(snapshot[1] & BLE_REMOTE_OWNED) && (snapshot[1] & BLE_REMOTE_VALID));
        assert(snapshot[2] == MOTION_PROGRAM_DONE && !snapshot[3] && !snapshot[6]);
        for (unsigned j = 0; j < AXIS_COUNT; ++j)
            assert(MotionWire_ReadS16(snapshot + 8 + 2 * j) == poses[i][j]);
        TestWire_Advance(400);
        assert(starts == i);
    }
    input.live = false;
    BleRemote_Poll(&remote, &input, snapshot);
    assert(!reserved && !remote.owner && !remote.claimed);
}

void Test_ExerciseBleRemote(void)
{
    input = (BleRemoteInput){.generation = 1, .live = true, .signed_boot = ConsumerBoard_GetBootId()};
    Test_Send(1, 1, 0, 0, BLE_REMOTE_AUTH);
    input.verified = true;
    Test_Send(2, 1, 0, 0, BLE_REMOTE_PAIR);
    input.seconds = 110;
    Test_Send(3, 2, 0, 50, BLE_REMOTE_LOCKED);
    wrong_model = true;
    Test_Send(4, 1, 0, 0, BLE_REMOTE_LOCKED);
    wrong_model = false;
    ++input.signed_boot;
    Test_Send(5, 1, 0, 0, BLE_REMOTE_LINK);
    --input.signed_boot;
    busy = true;
    Test_Send(6, 1, 0, 0, BLE_REMOTE_BUSY);
    busy = false;
    Test_Send(7, 1, 0, 0, BLE_REMOTE_OK);
    assert(!Api_TryAcquireControl());
    assert(snapshot[1] & BLE_REMOTE_CLAIMED);
    Test_Send(8, 2, 6, 100, BLE_REMOTE_BAD_FRAME);
    Test_Send(9, 2, 0, -32768, BLE_REMOTE_BAD_FRAME);
    Test_Send(10, 2, 0, 201, BLE_REMOTE_BAD_FRAME);
    TestWire_SetJoint1(16690);
    Test_Send(11, 2, 0, 50, BLE_REMOTE_LIMIT);
    TestWire_SetJoint1(0);
    cancelled = true;
    Test_Send(12, 2, 0, 50, BLE_REMOTE_EXPIRED);
    cancelled = false;
    assert(!starts);
    Test_Send(13, 2, 0, 100, BLE_REMOTE_OK);
    assert(snapshot[1] & BLE_REMOTE_OWNED);
    Test_Send(13, 2, 0, 100, BLE_REMOTE_REPLAY);
    Test_Send(14, 2, 0, 100, BLE_REMOTE_BUSY);
    assert(starts == 1);
    for (unsigned i = 0; i < 14; ++i) {
        TestWire_Advance(100);
        BleRemote_Poll(&remote, &input, snapshot);
    }
    assert(snapshot[2] == MOTION_PROGRAM_DONE && MotionWire_ReadS16(snapshot + 8) == 100);
    Test_Send(15, 3, 0, 0, BLE_REMOTE_OK);
    TestWire_Advance(120);
    Test_Send(16, BLE_REMOTE_STOP, 0, 0, BLE_REMOTE_OK);
    assert(!remote.owner && MotionProgram_GetStatus().state != MOTION_PROGRAM_PLAYING);
    input.from[0] = input.to[0] = BLE_REMOTE_VERSION;
    input.from[1] = BLE_REMOTE_FROM;
    input.to[1] = BLE_REMOTE_TO;
    memcpy(input.from + 4, snapshot + 8, AXIS_COUNT * 2U);
    memcpy(input.to + 4, snapshot + 8, AXIS_COUNT * 2U);
    MotionWire_WriteS16(input.to + 4, 200);
    MotionWire_WriteS16(input.to + 14, -100);
    for (uint16_t seq = 17; seq <= 19; ++seq) {
        MotionWire_WriteU16(input.from + 2, seq);
        MotionWire_WriteU16(input.to + 2, seq);
        MotionWire_WriteS16(input.from + 4, seq == 17 ? 400 : MotionWire_ReadS16(snapshot + 8));
        input.to[19] = seq == 18 ? 1 : 0;
        Test_Send(seq, BLE_REMOTE_POINT, 0, 0, seq == 17 ? BLE_REMOTE_START_POSE :
                  seq == 18 ? BLE_REMOTE_BAD_FRAME : BLE_REMOTE_OK);
    }
    assert(snapshot[1] & BLE_REMOTE_OWNED);
    input.live = false;
    BleRemote_Poll(&remote, &input, snapshot);
    assert(!reserved);
    assert(!remote.owner && !remote.claimed && MotionProgram_GetStatus().state != MOTION_PROGRAM_PLAYING);
    input.live = true;
    Test_Send(20, 1, 0, 0, BLE_REMOTE_OK);
    lose_ack = true;
    Test_Send(21, 2, 0, -50, BLE_REMOTE_LINK);
    lose_ack = false;
    assert(!remote.owner && !remote.claimed && MotionProgram_GetStatus().state != MOTION_PROGRAM_PLAYING);
    Test_Send(22, 1, 0, 0, BLE_REMOTE_OK);
    Test_Send(23, 3, 0, 0, BLE_REMOTE_OK);
    ++input.generation;
    BleRemote_Poll(&remote, &input, snapshot);
    assert(!remote.owner && !remote.claimed && !remote.ack);
    assert(MotionProgram_GetStatus().state != MOTION_PROGRAM_PLAYING);
    Test_Send(1, 1, 0, 0, BLE_REMOTE_OK);
    Test_Send(2, 3, 0, 0, BLE_REMOTE_OK);
    /* A stalled worker cannot sustain a BLE motion via unrelated status reads. */
    for (unsigned i = 0; i < 12; ++i) {
        TestWire_Advance(100);
        (void)BoardLink_GetStatus();
    }
    assert(MotionProgram_GetStatus().state != MOTION_PROGRAM_PLAYING);
    assert(starts == 6);
}
