#include "cybergear_protocol.h"
#include "moteus_bus.h"
#include "robot_geometry.h"
#include "rs485_bus.h"
#include "stm32g4xx_hal.h"
#include "unitree_protocol.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

FDCAN_TypeDef fake_fdcan;
static uint32_t calls;
static uint8_t cg_mode[AXIS_COUNT];
static float cg_pos_rad[AXIS_COUNT];
static float cg_last_tau[AXIS_COUNT];
static float cg_last_kp[AXIS_COUNT];
static float last_velocity_rad_s[AXIS_COUNT];
static uint8_t u_mode[AXIS_COUNT];
static int32_t u_pos_counts[AXIS_COUNT];
static int16_t u_last_tor_raw[AXIS_COUNT];
static uint16_t u_last_kp_raw[AXIS_COUNT];
static bool can_rx_ready;
static FDCAN_RxHeaderTypeDef can_rx_header;
static uint8_t can_rx_data[8];
static bool rs485_rx_ready;
static uint8_t rs485_rx_data[UNITREE_FBK_BYTES];
static bool inject_fault_j3;
#if ARM_BUS_POINT_HOLD
static float feedback_bias_j6_rad;
#endif

uint32_t HAL_GetTick(void)
{
    return ++calls / 50U;
}

int HAL_GPIO_ReadPin(unsigned port, unsigned pin)
{
    (void)port;
    (void)pin;
    return GPIO_PIN_SET;
}

unsigned HAL_FDCAN_GetRxFifoFillLevel(FDCAN_HandleTypeDef *bus, unsigned fifo)
{
    assert(bus->Instance == FDCAN1 && fifo == FDCAN_RX_FIFO0);
    return can_rx_ready ? 1U : 0U;
}

int HAL_FDCAN_GetRxMessage(FDCAN_HandleTypeDef *bus, unsigned fifo, FDCAN_RxHeaderTypeDef *header,
                           uint8_t *data)
{
    assert(bus->Instance == FDCAN1 && fifo == FDCAN_RX_FIFO0 && can_rx_ready);
    *header = can_rx_header;
    memcpy(data, can_rx_data, 8U);
    can_rx_ready = false;
    return HAL_OK;
}

static uint16_t ReadBe16(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static void WriteBe16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

static float Unmap(uint16_t raw, float lo, float hi)
{
    return lo + (float)raw * (hi - lo) / 65535.0f;
}

static uint16_t Map(float val, float lo, float hi)
{
    if (val < lo) val = lo;
    if (val > hi) val = hi;
    return (uint16_t)((val - lo) * 65535.0f / (hi - lo));
}

int HAL_FDCAN_AddMessageToTxFifoQ(FDCAN_HandleTypeDef *bus, const FDCAN_TxHeaderTypeDef *header,
                                  const uint8_t *data)
{
    assert(bus->Instance == FDCAN1 && header->FDFormat == FDCAN_CLASSIC_CAN &&
           header->BitRateSwitch == FDCAN_BRS_OFF && header->DataLength == FDCAN_DLC_BYTES_8);
    CyberGearFrameType type;
    uint16_t meta;
    uint8_t dest;
    assert(CyberGear_DecodeId(header->Identifier, &type, &meta, &dest) == ARM_OK);
    assert(dest >= 1U && dest <= AXIS_COUNT && dest != 2U && dest != 3U);
    unsigned axis = (unsigned)(dest - 1U);

    if (type == CG_DISABLE)
    {
        cg_mode[axis] = 0U;
    }
    else if (type == CG_ENABLE)
    {
        cg_mode[axis] = 2U;
    }
    else if (type == CG_MOTION)
    {
        cg_mode[axis] = 2U;
        cg_last_tau[axis] = Unmap(meta, -12.0f, 12.0f);
        last_velocity_rad_s[axis] = Unmap(ReadBe16(data + 2), -30.0f, 30.0f);
        float pos_des = Unmap(ReadBe16(data), -4.0f * ROBOT_PI, 4.0f * ROBOT_PI);
        float kp = Unmap(ReadBe16(data + 4), 0.0f, 500.0f);
        cg_last_kp[axis] = kp;
        if (kp > 0.0f)
            cg_pos_rad[axis] = pos_des;
    }

    uint16_t fb_meta = (uint16_t)(((uint16_t)cg_mode[axis] << 14) | dest);
    uint32_t fb_id = 0U;
    assert(CyberGear_EncodeId(CG_FEEDBACK, fb_meta, 0U, &fb_id) == ARM_OK);
    can_rx_header = (FDCAN_RxHeaderTypeDef){
        .Identifier = fb_id,
        .IdType = FDCAN_EXTENDED_ID,
        .RxFrameType = FDCAN_DATA_FRAME,
        .DataLength = FDCAN_DLC_BYTES_8,
        .BitRateSwitch = FDCAN_BRS_OFF,
        .FDFormat = FDCAN_CLASSIC_CAN
    };
    float feedback = cg_pos_rad[axis];
#if ARM_BUS_POINT_HOLD
    if (axis == AXIS_J6)
        feedback += feedback_bias_j6_rad;
#endif
    WriteBe16(can_rx_data + 0, Map(feedback, -4.0f * ROBOT_PI, 4.0f * ROBOT_PI));
    WriteBe16(can_rx_data + 2, Map(0.0f, -30.0f, 30.0f));
    WriteBe16(can_rx_data + 4, Map(cg_last_tau[axis], -12.0f, 12.0f));
    WriteBe16(can_rx_data + 6, 300U); /* 30.0 C */
    can_rx_ready = true;
    return HAL_OK;
}

Rs485BusStatus Rs485Bus_Init(void) { rs485_rx_ready = false; return RS485_BUS_OK; }
void Rs485Bus_Deinit(void) { rs485_rx_ready = false; }
void Rs485Bus_Abort(void) { rs485_rx_ready = false; }

Rs485BusStatus Rs485Bus_StartExchange(const uint8_t *tx_data, size_t tx_len, size_t expected_rx_len)
{
    assert(tx_len == UNITREE_CMD_BYTES && expected_rx_len == UNITREE_FBK_BYTES);
    uint8_t id = (uint8_t)(tx_data[2] & 0x0FU);
    uint8_t cmd_mode = (uint8_t)((tx_data[2] >> 4) & 0x07U);
    assert(id == UNITREE_MOTOR_ID_J2 || id == UNITREE_MOTOR_ID_J3);
    unsigned axis = (unsigned)(id - 1U);

    memcpy(&u_last_tor_raw[axis], tx_data + 3, sizeof(int16_t));
    int16_t raw_velocity;
    memcpy(&raw_velocity, tx_data + 5, sizeof(raw_velocity));
    last_velocity_rad_s[axis] = (float)raw_velocity * (2.0f * ROBOT_PI) / (256.0f * 6.33f);
    memcpy(&u_last_kp_raw[axis], tx_data + 11, sizeof(uint16_t));
    if (cmd_mode == UNITREE_MODE_FOC)
    {
        u_mode[axis] = UNITREE_MODE_FOC;
        int32_t pos_des;
        memcpy(&pos_des, tx_data + 7, sizeof(pos_des));
        if (u_last_kp_raw[axis] > 0U)
            u_pos_counts[axis] = pos_des;
    }
    else
    {
        u_mode[axis] = UNITREE_MODE_STOP;
    }

    memset(rs485_rx_data, 0, sizeof(rs485_rx_data));
    rs485_rx_data[0] = UNITREE_FBK_HEAD0;
    rs485_rx_data[1] = UNITREE_FBK_HEAD1;
    rs485_rx_data[2] = (uint8_t)((id & 0x0FU) | ((u_mode[axis] & 0x07U) << 4));
    memcpy(rs485_rx_data + 7, &u_pos_counts[axis], 4U);
    rs485_rx_data[11] = 30U;
    uint16_t stw = (inject_fault_j3 && id == UNITREE_MOTOR_ID_J3) ? 2U : 0U;
    rs485_rx_data[12] = (uint8_t)(stw & 0xFFU);
    rs485_rx_data[13] = (uint8_t)((stw >> 8) & 0xFFU);
    uint16_t crc = Unitree_CrcCcitt(0x0000U, rs485_rx_data, 14U);
    rs485_rx_data[14] = (uint8_t)(crc & 0xFFU);
    rs485_rx_data[15] = (uint8_t)((crc >> 8) & 0xFFU);
    rs485_rx_ready = true;
    return RS485_BUS_OK;
}

Rs485BusStatus Rs485Bus_PollRx(uint8_t *rx_data, size_t max_len, size_t *out_len)
{
    if (!rs485_rx_ready)
        return RS485_BUS_PENDING;
    assert(max_len >= UNITREE_FBK_BYTES);
    memcpy(rx_data, rs485_rx_data, UNITREE_FBK_BYTES);
    *out_len = UNITREE_FBK_BYTES;
    rs485_rx_ready = false;
    return RS485_BUS_OK;
}

static void PollFor(unsigned ms)
{
    uint32_t start = HAL_GetTick();
    while (HAL_GetTick() - start < ms)
        MoteusBus_Poll();
}

static void Test_CheckZeroVelocity(void)
{
    for (unsigned i = 0; i < AXIS_COUNT; ++i)
        assert(fabsf(last_velocity_rad_s[i]) < 0.001f);
}

#if ARM_BUS_VELOCITY_FF
static void Test_CheckVelocityReference(MotionProgramIo io, const int16_t home[AXIS_COUNT])
{
    float speed[AXIS_COUNT] = {0.11f, -0.14f, 0.17f, -0.20f, 0.21f, -0.23f};
    assert(io.write_motion && io.write_motion(home, speed) == MOTION_PROGRAM_OK);
    PollFor(5);
    for (unsigned i = 0; i < AXIS_COUNT; ++i)
        assert(fabsf(last_velocity_rad_s[i] - speed[i]) < 0.002f);
    PollFor(12);
    Test_CheckZeroVelocity();
    speed[AXIS_J2] = 0.181f;
    assert(io.write_motion(home, speed) == MOTION_PROGRAM_LIMIT);
    speed[AXIS_J2] = NAN;
    assert(io.write_motion(home, speed) == MOTION_PROGRAM_LIMIT);
    speed[AXIS_J2] = -0.14f;
    assert(io.write_motion(home, speed) == MOTION_PROGRAM_OK);
    assert(io.write_joints(home) == MOTION_PROGRAM_OK);
    PollFor(5);
    Test_CheckZeroVelocity();
    assert(io.write_motion(home, speed) == MOTION_PROGRAM_OK);
    assert(io.stop() == MOTION_PROGRAM_OK);
    assert(io.write_motion(home, speed) == MOTION_PROGRAM_NOT_READY);
    PollFor(6);
    Test_CheckZeroVelocity();

    MotionProgram_Init(io);
    const int16_t shift[AXIS_COUNT] = {200, 3300, 7700, -200, -1800, -200};
    for (unsigned pct = 10; pct <= 20; pct += 10)
    {
        const int16_t *goal = pct == 10 ? shift : home;
        assert(MotionProgram_MoveToJoints(goal, pct, HAL_GetTick()) == MOTION_PROGRAM_OK);
        bool moving[AXIS_COUNT] = {false};
        uint32_t start = HAL_GetTick();
        while (MotionProgram_GetStatus().state == MOTION_PROGRAM_PLAYING)
        {
            MoteusBus_Poll();
            MotionProgram_Tick(HAL_GetTick());
            assert(HAL_GetTick() - start < 2500);
            for (unsigned i = 0; i < AXIS_COUNT; ++i)
                moving[i] |= fabsf(last_velocity_rad_s[i]) > 0.01f;
        }
        assert(MotionProgram_GetStatus().state == MOTION_PROGRAM_DONE);
        for (unsigned i = 0; i < AXIS_COUNT; ++i)
            assert(moving[i] == (pct == 10));
        Test_CheckZeroVelocity();
    }
}
#endif

#if ARM_BUS_POINT_HOLD
static void Test_CheckHoldTarget(MotionProgramIo io, const int16_t home[AXIS_COUNT])
{
    assert(io.finish_point && io.write_joints(home) == MOTION_PROGRAM_OK);
    PollFor(8);
    float target = cg_pos_rad[AXIS_J6];
    feedback_bias_j6_rad = RobotMath_DegToRad(0.6f);
    PollFor(8);
    int16_t measured[AXIS_COUNT];
    assert(io.read_joints(measured) == MOTION_PROGRAM_OK);
    assert(abs(measured[AXIS_J6] - home[AXIS_J6] - 60) <= 5);
    assert(io.finish_point(measured) == MOTION_PROGRAM_NOT_READY);
    assert(io.finish_point(home) == MOTION_PROGRAM_OK);
    PollFor(8);
    assert(cg_pos_rad[AXIS_J6] == target);
    Test_CheckZeroVelocity();
    assert(io.finish_point(home) == MOTION_PROGRAM_NOT_READY);
    assert(io.write_joints(home) == MOTION_PROGRAM_OK);
    assert(io.stop() == MOTION_PROGRAM_OK);
    assert(fabsf(RobotMath_RadToDeg(cg_pos_rad[AXIS_J6] - target) - 0.6f) < 0.06f);
    feedback_bias_j6_rad = 0.0f;
    assert(io.write_joints(home) == MOTION_PROGRAM_OK);
    PollFor(8);
}
#endif

static void Test_CheckEncoderOffsets(void)
{
    /* The profile carries +/-720 degrees. Neither CAN readings nor a
     * captured offset (e.g. -240 - 100.5 deg) fit in signed centidegrees. */
    cg_pos_rad[AXIS_J1] = RobotMath_DegToRad(400.0f);
    cg_pos_rad[AXIS_J4] = RobotMath_DegToRad(-400.0f);
    cg_pos_rad[AXIS_J6] = RobotMath_DegToRad(710.0f);
    u_pos_counts[AXIS_J2] = Unitree_JointCdegToRotorCounts(-24000);
    assert(MoteusBus_Init() == MOTION_PROGRAM_OK);
    MotionProgramIo io = MoteusBus_GetIo();
    PollFor(20);
    int16_t q[AXIS_COUNT];
    assert(io.read_joints(q) == MOTION_PROGRAM_OK);
    assert(q[AXIS_J1] == 0 && q[AXIS_J2] == 10050 && q[AXIS_J4] == 0 && q[AXIS_J6] == 0);
    cg_pos_rad[AXIS_J1] = RobotMath_DegToRad(401.0f);
    PollFor(15);
    assert(io.read_joints(q) == MOTION_PROGRAM_OK && abs(q[AXIS_J1] - 100) <= 3);
    if (io.write_joints)
    {
        MotionProgram_Init(io);
        int16_t bad[AXIS_COUNT];
        memcpy(bad, q, sizeof(bad));
        bad[AXIS_J2] = -9200;
        assert(MotionProgram_MoveToJoints(bad, 10, HAL_GetTick()) == MOTION_PROGRAM_LIMIT);
        assert(io.write_joints(bad) == MOTION_PROGRAM_LIMIT);
        memcpy(bad, q, sizeof(bad));
        bad[AXIS_J6] = 2000;
        assert(MotionProgram_MoveToJoints(bad, 10, HAL_GetTick()) == MOTION_PROGRAM_LIMIT);
        assert(io.write_joints(bad) == MOTION_PROGRAM_LIMIT);
        assert(MotionProgram_GetStatus().state == MOTION_PROGRAM_IDLE);
        assert(cg_mode[AXIS_J1] == 0U && u_mode[AXIS_J2] == UNITREE_MODE_STOP);
        assert(io.write_joints(q) == MOTION_PROGRAM_OK);
        PollFor(20);
        assert(fabsf(RobotMath_RadToDeg(cg_pos_rad[AXIS_J1]) - 401.0f) < 0.1f);
        assert(fabsf(RobotMath_RadToDeg(cg_pos_rad[AXIS_J4]) + 400.0f) < 0.1f);
        assert(fabsf(RobotMath_RadToDeg(cg_pos_rad[AXIS_J6]) - 710.0f) < 0.1f);
        assert(u_pos_counts[AXIS_J2] == Unitree_JointCdegToRotorCounts(-24000));
        assert(io.stop() == MOTION_PROGRAM_OK);
    }
    else
    {
        cg_pos_rad[AXIS_J1] = 0.0f;
        PollFor(15);
        assert(io.read_joints(q) == MOTION_PROGRAM_NOT_READY);
    }
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "offsets") == 0)
    {
        Test_CheckEncoderOffsets();
        return 0;
    }
    assert(argc == 1);
    /* Simulate arbitrary single-encoder power-on raw positions while arm physically rests in INIT_PRONE. */
    cg_pos_rad[AXIS_J1] = 0.25f;
    u_pos_counts[AXIS_J2] = Unitree_JointCdegToRotorCounts(1234);
    u_pos_counts[AXIS_J3] = Unitree_JointCdegToRotorCounts(-567);
    cg_pos_rad[AXIS_J4] = -0.15f;
    cg_pos_rad[AXIS_J5] = 0.40f;
    cg_pos_rad[AXIS_J6] = -0.30f;

    assert(MoteusBus_Init() == MOTION_PROGRAM_OK);
    MotionProgramIo io = MoteusBus_GetIo();
    PollFor(20);

    /* Verify single-encoder prone-init homing immediately reads ROBOT_INIT_PRONE [0, 100.5, 12, 0, -22.5, 0]. */
    int16_t actual[AXIS_COUNT] = {0};
    assert(io.read_joints(actual) == MOTION_PROGRAM_OK);
    assert(actual[AXIS_J1] == 0 && actual[AXIS_J2] == 10050 && actual[AXIS_J3] == 1200 &&
           actual[AXIS_J4] == 0 && actual[AXIS_J5] == -2250 && actual[AXIS_J6] == 0);

    if (ARM_BUS_PERMIT_MODE == ARM_BUS_PERMIT_READ_ONLY)
    {
        assert(!MoteusBus_CanExecute() && !MoteusBus_CanTeach());
        assert(!io.write_joints && !io.start_teach && !io.stop);
#if ARM_BUS_VELOCITY_FF
        assert(!io.write_motion);
#endif
        assert(cg_mode[AXIS_J1] == 0U && u_mode[AXIS_J2] == UNITREE_MODE_STOP);
        inject_fault_j3 = true;
        PollFor(40);
        assert(io.read_joints(actual) == MOTION_PROGRAM_NOT_READY);
        return 0;
    }
    assert(MoteusBus_CanExecute() && MoteusBus_CanTeach());

    /* Command motion to HOME_READY and verify tuned MIT gains + analytical gravity FF are transmitted! */
    const int16_t home[AXIS_COUNT] = {0, 3500, 7500, 0, -2000, 0};
    assert(io.write_joints(home) == MOTION_PROGRAM_OK);
    PollFor(25);
    assert(io.read_joints(actual) == MOTION_PROGRAM_OK);
    assert(abs(actual[AXIS_J2] - 3500) <= 5 && abs(actual[AXIS_J3] - 7500) <= 5 &&
           abs(actual[AXIS_J5] - (-2000)) <= 5);
    /* Verify Unitree J2/J3 received tuned Kp and negative gravity FF (~ -5.99 Nm -> ~ -242 raw). */
    assert(u_last_kp_raw[AXIS_J2] == UNITREE_J2_KP_RAW && u_last_kp_raw[AXIS_J3] == UNITREE_J3_KP_RAW);
    assert(u_last_tor_raw[AXIS_J2] < -200 && u_last_tor_raw[AXIS_J2] > -290);
    assert(u_last_tor_raw[AXIS_J3] < -70 && u_last_tor_raw[AXIS_J3] > -130);
    /* Verify CyberGear J4 received tuned Kp and gravity FF (~ -0.69 Nm). */
    assert(fabsf(cg_last_kp[AXIS_J4] - 16.0f) < 0.2f);
    assert(cg_last_tau[AXIS_J4] < -0.50f && cg_last_tau[AXIS_J4] > -0.90f);
    Test_CheckZeroVelocity();
#if ARM_BUS_POINT_HOLD
    Test_CheckHoldTarget(io, home);
#endif
#if ARM_BUS_VELOCITY_FF
    Test_CheckVelocityReference(io, home);
#endif

    /* Verify gravity-compensated compliant teach mode (Kp=0, ~85% gravity FF). */
    assert(io.stop() == MOTION_PROGRAM_OK);
    assert(io.start_teach() == MOTION_PROGRAM_OK);
    PollFor(20);
    assert(u_last_kp_raw[AXIS_J2] == 0U && u_last_tor_raw[AXIS_J2] < -170);
    assert(cg_last_kp[AXIS_J4] == 0.0f && cg_last_tau[AXIS_J4] < -0.45f);
    Test_CheckZeroVelocity();

    /* Verify J3 drive fault latches lost_control and disables execution. */
    inject_fault_j3 = true;
    PollFor(40);
    assert(!MoteusBus_CanExecute() && io.stop() != MOTION_PROGRAM_OK);
    puts("Arm-R9F CyberGear CAN + Unitree RS-485 + prone-init homing + gravity FF + teach passed");
    return 0;
}
