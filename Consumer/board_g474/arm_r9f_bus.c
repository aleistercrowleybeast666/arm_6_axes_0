#include "moteus_bus.h"

#include "cybergear_protocol.h"
#include "robot_dynamics.h"
#include "robot_geometry.h"
#include "robot_limits.h"
#include "rs485_bus.h"
#include "stm32g4xx_hal.h"
#include "unitree_protocol.h"

#include <limits.h>
#include <math.h>
#include <string.h>

/* Arm-R9F mixed 6-axis dual-bus actuator controller:
 *   - J1 (ID 1), J4 (ID 4), J5 (ID 5), J6 (ID 6): Xiaomi CyberGear on FDCAN1 (Classic CAN 2.0B, 1 Mbit/s)
 *   - J2 (ID 2), J3 (ID 3): Unitree GO-M8010-6 on USART3 RS-485 half-duplex (4 Mbit/s)
 *
 * Control law (Hybrid Native MIT PD + STM32 Analytical Gravity FF + Clamped Outer Integral Trim):
 *   Motor-internal 6 kHz / 20 kHz FOC executes MIT PD (Kp, Kd) with zero bus phase lag.
 *   STM32 computes 6-axis analytical G(q) (< 15 us) + anti-windup integral trim tau_I and injects
 *   the feedforward torque into each motor's native torque-feedforward register.
 *
 * Startup reference assumption:
 *   A fixture must locate the arm at ROBOT_INIT_PRONE before power-on. Offsets are relative
 *   to the first healthy idle sample. This does not detect a mispositioned arm or homing. */

#define ARM_CAN_INSTANCE FDCAN1
#define ARM_PERMIT_PIN GPIO_PIN_0
#define ARM_TEACH_SUPPORT_PIN GPIO_PIN_1

#define ARM_CAN_HOST_ID 0x00U
#define ARM_CAN_AXIS_COUNT 4U
#define ARM_RS485_AXIS_COUNT 2U

#define ARM_FEEDBACK_TIMEOUT_MS 30U
#define ARM_MODE_ENTRY_TIMEOUT_MS 150U
#define ARM_HOLD_CONFIRM_TIMEOUT_MS 250U
#define ARM_HOLD_TOLERANCE_CDEG 120
#define ARM_HOLD_MAX_VELOCITY_1E5_TPS 500 /* 1.8 deg/s */

#define ARM_CYBERGEAR_MODE_RESET 0U
#define ARM_CYBERGEAR_MODE_RUN 2U
#define ARM_CYBERGEAR_RAW_LIMIT_CDEG 72000 /* CG_PROFILE_MANUAL_4PI */
#define ARM_CYBERGEAR_MAX_TEMP_C 75.0f
#define ARM_CYBERGEAR_TEACH_KD 0.20f

#define ARM_TEACH_GRAVITY_SCALE 0.85f
#define ARM_CTRL_DT_S 0.001f

#ifndef ARM_BUS_PERMIT_MODE
#define ARM_BUS_PERMIT_MODE ARM_BUS_PERMIT_EXTERNAL_HW
#endif

_Static_assert(ARM_BUS_PERMIT_MODE == ARM_BUS_PERMIT_READ_ONLY ||
                   ARM_BUS_PERMIT_MODE == ARM_BUS_PERMIT_EXTERNAL_HW ||
                   ARM_BUS_PERMIT_MODE == ARM_BUS_PERMIT_GPIO_J3,
               "Select a valid G474 permit mode");

typedef enum
{
    BUS_IDLE = 0,
    BUS_PLAY,
    BUS_TEACH,
    BUS_HOLD
} ArmBusMode;

typedef struct
{
    uint8_t mode;
    int32_t raw_position_cdeg;
    int16_t joint_position_cdeg;
    int32_t velocity_1e5_tps;
    uint32_t last_reply_ms;
    bool valid;
    bool confirmed_command;
    bool was_enabled;
} ArmAxisNode;

static const uint8_t can_axes[ARM_CAN_AXIS_COUNT] = {AXIS_J1, AXIS_J4, AXIS_J5, AXIS_J6};
static const uint8_t rs485_axes[ARM_RS485_AXIS_COUNT] = {AXIS_J2, AXIS_J3};

/* SRA_ver1.4 coupled 6-DOF tuned native MIT gains (see docs/SRA_V14_ARM_MODEL_AND_CONTROL_REPORT.md). */
static const float cg_kp_tuned[AXIS_COUNT] = {68.3f, 0.0f, 0.0f, 16.0f, 10.0f, 6.0f};
static const float cg_kd_tuned[AXIS_COUNT] = {4.50f, 0.0f, 0.0f, 0.78f, 0.35f, 0.23f};
static const float outer_ki_nm_per_rad_s[AXIS_COUNT] = {204.9f, 481.1f, 170.3f, 48.0f, 30.0f, 18.0f};
static const float outer_i_limit_nm[AXIS_COUNT] = {1.40f, 4.20f, 4.20f, 1.40f, 1.40f, 1.40f};

static FDCAN_HandleTypeDef can_bus;
static ArmAxisNode nodes[AXIS_COUNT];
static int32_t zero_offset_cdeg[AXIS_COUNT];
static int16_t target_joint_cdeg[AXIS_COUNT];
#if ARM_BUS_VELOCITY_FF
/* One complete CAN rotation takes 4 ms. Do not retransmit stale velocities. */
#define ARM_VELOCITY_VALID_MS 6U
static float target_velocity_rad_s[AXIS_COUNT];
static uint32_t velocity_updated_ms;
#endif
static float gravity_ff_nm[AXIS_COUNT];
static float integral_trim_nm[AXIS_COUNT];
static ArmBusMode mode;
static uint32_t mode_since_ms;
static uint32_t last_send_ms;
static uint8_t next_can_slot;
static uint8_t next_rs485_slot;
static uint8_t rs485_pending_axis = AXIS_COUNT;
static bool initialized;
static bool zero_captured;
static bool lost_control;

static bool ArmBus_IsUnitreeAxis(unsigned axis)
{
    return axis == AXIS_J2 || axis == AXIS_J3;
}

static uint8_t ArmBus_MotorId(unsigned axis)
{
    return (uint8_t)(axis + 1U);
}

static uint8_t ArmBus_ActiveMode(unsigned axis)
{
    return ArmBus_IsUnitreeAxis(axis) ? UNITREE_MODE_FOC : ARM_CYBERGEAR_MODE_RUN;
}

static float ArmBus_CdegToRad(int32_t cdeg)
{
    return RobotMath_DegToRad((float)cdeg * 0.01f);
}

static int32_t ArmBus_RadToCdeg(float rad)
{
    return (int32_t)lroundf(RobotMath_RadToDeg(rad) * 100.0f);
}

static void ArmBus_UpdatePosition(unsigned axis, int32_t raw_cdeg)
{
    ArmAxisNode *node = &nodes[axis];
    node->raw_position_cdeg = raw_cdeg;
    /* Only the relative joint coordinate is a signed 16-bit wire field.
     * Saturating a raw angle before subtracting the offset hides real motion. */
    int32_t relative = raw_cdeg - zero_offset_cdeg[axis];
    node->valid = !zero_captured || (relative >= INT16_MIN && relative <= INT16_MAX);
    if (zero_captured && node->valid)
        node->joint_position_cdeg = (int16_t)relative;
}

static bool ArmBus_IsTargetRepresentable(const int16_t q_cdeg[AXIS_COUNT])
{
    for (unsigned axis = 0; axis < AXIS_COUNT; ++axis)
    {
        int32_t raw = zero_offset_cdeg[axis] + q_cdeg[axis];
        if (ArmBus_IsUnitreeAxis(axis) ? (raw < INT16_MIN || raw > INT16_MAX)
                                      : (raw < -ARM_CYBERGEAR_RAW_LIMIT_CDEG || raw > ARM_CYBERGEAR_RAW_LIMIT_CDEG))
            return false;
    }
    return true;
}

static bool ArmBus_HasPermit(void)
{
    if (ARM_BUS_PERMIT_MODE == ARM_BUS_PERMIT_READ_ONLY)
        return false;
    if (ARM_BUS_PERMIT_MODE == ARM_BUS_PERMIT_EXTERNAL_HW)
        return true;
    return HAL_GPIO_ReadPin(GPIOB, ARM_PERMIT_PIN) == GPIO_PIN_SET;
}

static bool ArmBus_HasSupport(void)
{
    if (ARM_BUS_PERMIT_MODE == ARM_BUS_PERMIT_READ_ONLY)
        return false;
    if (ARM_BUS_PERMIT_MODE == ARM_BUS_PERMIT_EXTERNAL_HW)
        return true;
    return HAL_GPIO_ReadPin(GPIOB, ARM_TEACH_SUPPORT_PIN) == GPIO_PIN_SET;
}

static void ArmBus_UpdateZeroCapture(void)
{
    if (zero_captured || mode != BUS_IDLE)
        return;
    uint32_t now = HAL_GetTick();
    for (unsigned axis = 0; axis < AXIS_COUNT; ++axis)
    {
        if (!nodes[axis].valid || nodes[axis].mode != 0U ||
            now - nodes[axis].last_reply_ms > ARM_FEEDBACK_TIMEOUT_MS)
            return;
    }
    JointVec6f init_prone;
    if (RobotGeometry_GetFrozenPose(ROBOT_INIT_PRONE, &init_prone) != ARM_OK)
        return;
    for (unsigned axis = 0; axis < AXIS_COUNT; ++axis)
    {
        int16_t init_cdeg = (int16_t)ArmBus_RadToCdeg(init_prone.q[axis]);
        zero_offset_cdeg[axis] = nodes[axis].raw_position_cdeg - init_cdeg;
        nodes[axis].joint_position_cdeg = init_cdeg;
        target_joint_cdeg[axis] = init_cdeg;
    }
    zero_captured = true;
}

static bool ArmBus_HasFeedback(void)
{
    if (!initialized || (can_bus.Instance->PSR & (FDCAN_PSR_BO | FDCAN_PSR_EP)) != 0U)
        return false;
    uint32_t now = HAL_GetTick();
    for (unsigned axis = 0; axis < AXIS_COUNT; ++axis)
    {
        uint8_t drive_mode = nodes[axis].mode;
        uint8_t active_mode = ArmBus_ActiveMode(axis);
        if (!nodes[axis].valid || now - nodes[axis].last_reply_ms > ARM_FEEDBACK_TIMEOUT_MS)
            return false;
        if (mode == BUS_IDLE)
        {
            if (drive_mode != 0U)
                return false;
        }
        else if (drive_mode != active_mode)
        {
            bool transient = drive_mode == 0U;
            if (nodes[axis].was_enabled || !transient || now - mode_since_ms > ARM_MODE_ENTRY_TIMEOUT_MS)
                return false;
        }
    }
    return zero_captured;
}

bool MoteusBus_CanExecute(void)
{
    return !lost_control && ArmBus_HasPermit() && ArmBus_HasFeedback() &&
           (mode != BUS_TEACH || ArmBus_HasSupport());
}

bool MoteusBus_CanTeach(void)
{
    return MoteusBus_CanExecute() && ArmBus_HasSupport();
}

static void ArmBus_ResetMode(ArmBusMode new_mode)
{
#if ARM_BUS_VELOCITY_FF
    memset(target_velocity_rad_s, 0, sizeof(target_velocity_rad_s));
#endif
    (void)HAL_FDCAN_AbortTxRequest(&can_bus, FDCAN_TX_BUFFER0 | FDCAN_TX_BUFFER1 | FDCAN_TX_BUFFER2);
    Rs485Bus_Abort();
    rs485_pending_axis = AXIS_COUNT;
    for (unsigned axis = 0; axis < AXIS_COUNT; ++axis)
    {
        uint8_t active_mode = ArmBus_ActiveMode(axis);
        nodes[axis].confirmed_command = false;
        nodes[axis].was_enabled = new_mode != BUS_IDLE && nodes[axis].mode == active_mode;
        if (new_mode == BUS_IDLE || new_mode == BUS_TEACH)
            integral_trim_nm[axis] = 0.0f;
    }
    mode = new_mode;
    mode_since_ms = HAL_GetTick();
}

void MoteusBus_EnterIdle(void)
{
    if (!initialized)
        return;
    ArmBus_ResetMode(BUS_IDLE);
}

void MoteusBus_ShutdownForOta(void)
{
    if (!initialized)
        return;
    ArmBus_ResetMode(BUS_IDLE);
    Rs485Bus_Deinit();
    (void)HAL_FDCAN_Stop(&can_bus);
    initialized = false;
}

static void ArmBus_UpdateDynamics(void)
{
    if (!zero_captured)
        return;
    JointVec6f q_eval;
    for (unsigned axis = 0; axis < AXIS_COUNT; ++axis)
    {
        int16_t ref_cdeg = (mode == BUS_PLAY || mode == BUS_HOLD) ? target_joint_cdeg[axis]
                                                                  : nodes[axis].joint_position_cdeg;
        q_eval.q[axis] = ArmBus_CdegToRad(ref_cdeg);
    }
    if (RobotDynamics_ComputeGravityNm(&q_eval, 0.0f, gravity_ff_nm) != ARM_OK)
    {
        memset(gravity_ff_nm, 0, sizeof(gravity_ff_nm));
    }
    if (mode == BUS_PLAY || mode == BUS_HOLD)
    {
        for (unsigned axis = 0; axis < AXIS_COUNT; ++axis)
        {
            float err_rad = ArmBus_CdegToRad((int32_t)target_joint_cdeg[axis] - nodes[axis].joint_position_cdeg);
            float next_i = integral_trim_nm[axis] + outer_ki_nm_per_rad_s[axis] * err_rad * ARM_CTRL_DT_S;
            integral_trim_nm[axis] = RobotMath_Clamp(next_i, -outer_i_limit_nm[axis], outer_i_limit_nm[axis]);
        }
    }
    else
    {
        memset(integral_trim_nm, 0, sizeof(integral_trim_nm));
    }
}

static float ArmBus_GetFeedforwardNm(unsigned axis)
{
    if (mode == BUS_TEACH)
        return ARM_TEACH_GRAVITY_SCALE * gravity_ff_nm[axis];
    if (mode == BUS_PLAY || mode == BUS_HOLD)
        return gravity_ff_nm[axis] + integral_trim_nm[axis];
    return 0.0f;
}

static void ArmBus_ReceiveCan(void)
{
    for (unsigned index = 0; index < 3U && HAL_FDCAN_GetRxFifoFillLevel(&can_bus, FDCAN_RX_FIFO0); ++index)
    {
        FDCAN_RxHeaderTypeDef rx_hdr;
        uint8_t data[8];
        if (HAL_FDCAN_GetRxMessage(&can_bus, FDCAN_RX_FIFO0, &rx_hdr, data) != HAL_OK)
            break;
        if (rx_hdr.IdType != FDCAN_EXTENDED_ID || rx_hdr.RxFrameType != FDCAN_DATA_FRAME ||
            rx_hdr.DataLength != FDCAN_DLC_BYTES_8)
            continue;

        CyberGearFrameType type;
        uint16_t meta = 0U;
        uint8_t dest = 0U;
        if (CyberGear_DecodeId(rx_hdr.Identifier, &type, &meta, &dest) != ARM_OK ||
            type != CG_FEEDBACK || dest != ARM_CAN_HOST_ID)
            continue;

        uint8_t motor_id = (uint8_t)(meta & 0xFFU);
        if (motor_id == 0U || motor_id > AXIS_COUNT)
            continue;
        unsigned axis = (unsigned)(motor_id - 1U);
        if (ArmBus_IsUnitreeAxis(axis))
            continue;

        CanFrame frame = {.ext_id = rx_hdr.Identifier, .dlc = 8U, .extended = true, .tick = HAL_GetTick()};
        memcpy(frame.data, data, sizeof(data));
        CyberGearState state;
        ArmAxisNode *node = &nodes[axis];
        if (CyberGear_DecodeFeedback(&frame, motor_id, ARM_CAN_HOST_ID, CG_PROFILE_MANUAL_4PI, &state) == ARM_OK &&
            state.fault == 0U && state.temperature_c < ARM_CYBERGEAR_MAX_TEMP_C)
        {
            node->mode = state.mode;
            ArmBus_UpdatePosition(axis, ArmBus_RadToCdeg(state.position_rad));
            /* Convert rad/s to 1e-5 turns/s: rad/s / (2*pi) * 100000. */
            node->velocity_1e5_tps = (int32_t)lroundf(state.velocity_rad_s * (100000.0f / (2.0f * ROBOT_PI)));
            node->confirmed_command = node->valid && state.enabled;
            if (mode != BUS_IDLE && node->confirmed_command)
                node->was_enabled = true;
        }
        else
        {
            node->valid = false;
            node->confirmed_command = false;
        }
        node->last_reply_ms = frame.tick;
    }
}

static void ArmBus_ReceiveRs485(void)
{
    if (rs485_pending_axis >= AXIS_COUNT)
        return;
    uint8_t rx[UNITREE_FBK_BYTES];
    size_t rx_len = 0U;
    Rs485BusStatus poll = Rs485Bus_PollRx(rx, sizeof(rx), &rx_len);
    if (poll == RS485_BUS_PENDING)
        return;

    unsigned axis = rs485_pending_axis;
    rs485_pending_axis = AXIS_COUNT;
    ArmAxisNode *node = &nodes[axis];
    if (poll != RS485_BUS_OK)
    {
        node->valid = false;
        node->confirmed_command = false;
        return;
    }

    UnitreeFeedback fb;
    if (Unitree_DecodeFeedback(rx, rx_len, ArmBus_MotorId(axis), &fb) == UNITREE_REPLY_OK)
    {
        node->mode = fb.mode;
        ArmBus_UpdatePosition(axis, fb.position_cdeg);
        node->velocity_1e5_tps = fb.velocity_1e5_tps;
        node->confirmed_command = node->valid && fb.mode == UNITREE_MODE_FOC;
        if (mode != BUS_IDLE && node->confirmed_command)
            node->was_enabled = true;
    }
    else
    {
        node->valid = false;
        node->confirmed_command = false;
    }
    node->last_reply_ms = HAL_GetTick();
}

#if ARM_BUS_VELOCITY_FF
static float ArmBus_GetTargetVelocity(unsigned axis)
{
    if (mode != BUS_PLAY || last_send_ms - velocity_updated_ms > ARM_VELOCITY_VALID_MS)
        return 0.0f;
    return target_velocity_rad_s[axis];
}
#endif

static void ArmBus_SendCan(unsigned axis)
{
    uint8_t motor_id = ArmBus_MotorId(axis);
    CanFrame frame;
    ArmResult encoded;

    if (ARM_BUS_PERMIT_MODE == ARM_BUS_PERMIT_READ_ONLY || mode == BUS_IDLE)
    {
        encoded = CyberGear_EncodeSimple(motor_id, ARM_CAN_HOST_ID, CG_DISABLE, &frame);
    }
    else if (nodes[axis].mode != ARM_CYBERGEAR_MODE_RUN)
    {
        encoded = CyberGear_EncodeSimple(motor_id, ARM_CAN_HOST_ID, CG_ENABLE, &frame);
    }
    else
    {
        int32_t motor_cdeg = target_joint_cdeg[axis] + zero_offset_cdeg[axis];
        CyberGearCommand cmd = {
            .position_rad = ArmBus_CdegToRad(motor_cdeg),
#if ARM_BUS_VELOCITY_FF
            .velocity_rad_s = ArmBus_GetTargetVelocity(axis),
#else
            .velocity_rad_s = 0.0f,
#endif
            .torque_nm = ArmBus_GetFeedforwardNm(axis),
            .kp = (mode == BUS_TEACH) ? 0.0f : cg_kp_tuned[axis],
            .kd = (mode == BUS_TEACH) ? ARM_CYBERGEAR_TEACH_KD : cg_kd_tuned[axis],
            .current_a = 0.0f
        };
        encoded = CyberGear_EncodeMotion(motor_id, CG_PROFILE_MANUAL_4PI, &cmd, &frame);
    }

    if (encoded != ARM_OK)
        return;

    FDCAN_TxHeaderTypeDef tx_hdr = {
        .Identifier = frame.ext_id,
        .IdType = FDCAN_EXTENDED_ID,
        .TxFrameType = FDCAN_DATA_FRAME,
        .DataLength = FDCAN_DLC_BYTES_8,
        .ErrorStateIndicator = FDCAN_ESI_ACTIVE,
        .BitRateSwitch = FDCAN_BRS_OFF,
        .FDFormat = FDCAN_CLASSIC_CAN,
        .TxEventFifoControl = FDCAN_NO_TX_EVENTS
    };
    (void)HAL_FDCAN_AddMessageToTxFifoQ(&can_bus, &tx_hdr, frame.data);
}

static void ArmBus_SendRs485(unsigned axis)
{
    if (rs485_pending_axis < AXIS_COUNT)
    {
        Rs485Bus_Abort();
        rs485_pending_axis = AXIS_COUNT;
    }

    UnitreeCommand cmd = UNITREE_CMD_IDLE;
    uint16_t kp_raw = 0U;
    uint16_t kd_raw = 0U;
    float ff_nm = 0.0f;
    int16_t motor_cdeg = 0;

    if (ARM_BUS_PERMIT_MODE != ARM_BUS_PERMIT_READ_ONLY && mode != BUS_IDLE)
    {
        ff_nm = ArmBus_GetFeedforwardNm(axis);
        if (mode == BUS_TEACH)
        {
            cmd = UNITREE_CMD_HAND_GUIDANCE;
            kd_raw = UNITREE_TEACH_KD_RAW;
        }
        else
        {
            cmd = UNITREE_CMD_POSITION;
            kp_raw = (axis == AXIS_J2) ? UNITREE_J2_KP_RAW : UNITREE_J3_KP_RAW;
            kd_raw = (axis == AXIS_J2) ? UNITREE_J2_KD_RAW : UNITREE_J3_KD_RAW;
            motor_cdeg = (int16_t)(target_joint_cdeg[axis] + zero_offset_cdeg[axis]);
        }
    }

    uint8_t frame[UNITREE_CMD_BYTES];
    size_t tx_len;
#if ARM_BUS_VELOCITY_FF
    if (cmd == UNITREE_CMD_POSITION && mode == BUS_PLAY)
    {
        UnitreeEncodeResult encoded = Unitree_EncodeMotion(frame, ArmBus_MotorId(axis), motor_cdeg,
                                                          ArmBus_GetTargetVelocity(axis), ff_nm, kp_raw, kd_raw);
        if (encoded != UNITREE_ENCODE_OK)
            return;
        tx_len = UNITREE_CMD_BYTES;
    }
    else
#endif
        tx_len = Unitree_EncodeCommandEx(frame, ArmBus_MotorId(axis), cmd, motor_cdeg, ff_nm, kp_raw, kd_raw);
    if (tx_len == UNITREE_CMD_BYTES && Rs485Bus_StartExchange(frame, tx_len, UNITREE_FBK_BYTES) == RS485_BUS_OK)
        rs485_pending_axis = (uint8_t)axis;
}

void MoteusBus_Poll(void)
{
    if (!initialized)
        return;
    ArmBus_ReceiveCan();
    ArmBus_ReceiveRs485();
    ArmBus_UpdateZeroCapture();

    if (mode != BUS_IDLE && !MoteusBus_CanExecute())
    {
        ArmBus_ResetMode(BUS_IDLE);
        lost_control = true;
    }

    uint32_t now = HAL_GetTick();
    if (now != last_send_ms)
    {
        last_send_ms = now;
        ArmBus_UpdateDynamics();
        if (HAL_FDCAN_GetTxFifoFreeLevel(&can_bus) != 0U)
        {
            ArmBus_SendCan(can_axes[next_can_slot]);
            next_can_slot = (uint8_t)((next_can_slot + 1U) % ARM_CAN_AXIS_COUNT);
        }
        ArmBus_SendRs485(rs485_axes[next_rs485_slot]);
        next_rs485_slot = (uint8_t)((next_rs485_slot + 1U) % ARM_RS485_AXIS_COUNT);
    }
}

static MotionProgramResult ArmBus_ReadJoints(int16_t q_cdeg[AXIS_COUNT])
{
    /* Read-only bringup still reports feedback. It never exposes drive callbacks. */
    if (!q_cdeg || (ARM_BUS_PERMIT_MODE == ARM_BUS_PERMIT_READ_ONLY
                        ? !ArmBus_HasFeedback() : !MoteusBus_CanExecute()))
        return MOTION_PROGRAM_NOT_READY;
    for (unsigned axis = 0; axis < AXIS_COUNT; ++axis)
        q_cdeg[axis] = nodes[axis].joint_position_cdeg;
    return MOTION_PROGRAM_OK;
}

static MotionProgramResult ArmBus_ConfirmMode(ArmBusMode expected)
{
    uint32_t start = HAL_GetTick();
    while (HAL_GetTick() - start < ARM_HOLD_CONFIRM_TIMEOUT_MS)
    {
        MoteusBus_Poll();
        if (mode != expected)
            return MOTION_PROGRAM_BUS_ERROR;
        unsigned axis;
        for (axis = 0; axis < AXIS_COUNT; ++axis)
        {
            if (!nodes[axis].confirmed_command)
                break;
            if (expected == BUS_HOLD)
            {
                int32_t error = (int32_t)target_joint_cdeg[axis] - (int32_t)nodes[axis].joint_position_cdeg;
                int32_t velocity = nodes[axis].velocity_1e5_tps;
                if (error < -ARM_HOLD_TOLERANCE_CDEG || error > ARM_HOLD_TOLERANCE_CDEG ||
                    velocity < -ARM_HOLD_MAX_VELOCITY_1E5_TPS || velocity > ARM_HOLD_MAX_VELOCITY_1E5_TPS)
                    break;
            }
        }
        if (axis == AXIS_COUNT)
            return MOTION_PROGRAM_OK;
    }
    return MOTION_PROGRAM_TIMEOUT;
}

static MotionProgramResult ArmBus_WriteJoints(const int16_t q_cdeg[AXIS_COUNT])
{
#if ARM_BUS_VELOCITY_FF
    memset(target_velocity_rad_s, 0, sizeof(target_velocity_rad_s));
#endif
    if (!q_cdeg || !MoteusBus_CanExecute() || mode == BUS_TEACH)
        return MOTION_PROGRAM_NOT_READY;
    if (!ArmBus_IsTargetRepresentable(q_cdeg))
        return MOTION_PROGRAM_LIMIT;
    memcpy(target_joint_cdeg, q_cdeg, sizeof(target_joint_cdeg));
    if (mode == BUS_PLAY)
        return MOTION_PROGRAM_OK;
    ArmBus_ResetMode(BUS_PLAY);
    return ArmBus_ConfirmMode(BUS_PLAY);
}

#if ARM_BUS_VELOCITY_FF
static MotionProgramResult ArmBus_WriteMotion(const int16_t q_cdeg[AXIS_COUNT], const float dq_rad_s[AXIS_COUNT])
{
    /* Enter BUS_PLAY at zero velocity via ArmBus_WriteJoints first. Only the
     * trajectory generator can supply the in-flight derivative. */
    RobotDynamicLimits limits;
    memset(target_velocity_rad_s, 0, sizeof(target_velocity_rad_s));
    if (mode != BUS_PLAY || !dq_rad_s || RobotLimits_GetDynamicDefaults(&limits) != ARM_OK)
        return MOTION_PROGRAM_NOT_READY;
    for (unsigned axis = 0; axis < AXIS_COUNT; ++axis)
    {
        if (!isfinite(dq_rad_s[axis]) ||
            fabsf(dq_rad_s[axis]) > limits.velocity_rad_s.q[axis] * 0.1f + 1.0e-6f)
            return MOTION_PROGRAM_LIMIT;
    }
    MotionProgramResult result = ArmBus_WriteJoints(q_cdeg);
    if (result != MOTION_PROGRAM_OK)
        return result;
    memcpy(target_velocity_rad_s, dq_rad_s, sizeof(target_velocity_rad_s));
    velocity_updated_ms = HAL_GetTick();
    return MOTION_PROGRAM_OK;
}
#endif

static MotionProgramResult ArmBus_StartTeach(void)
{
    if (!MoteusBus_CanTeach() || (mode != BUS_IDLE && mode != BUS_HOLD))
        return MOTION_PROGRAM_NOT_READY;
    if (ArmBus_ReadJoints(target_joint_cdeg) != MOTION_PROGRAM_OK)
        return MOTION_PROGRAM_BUS_ERROR;
    ArmBus_ResetMode(BUS_TEACH);
    return ArmBus_ConfirmMode(BUS_TEACH);
}

#if ARM_BUS_POINT_HOLD
/* Re-latching measured position here used to turn a transient tracking
 * error into a new target while the PI trim was still settling. A successful
 * completion may only preserve the command that was already on the bus. */
static MotionProgramResult ArmBus_FinishPoint(const int16_t goal_cdeg[AXIS_COUNT])
{
    if (mode != BUS_PLAY || !MoteusBus_CanExecute() || !goal_cdeg ||
        memcmp(target_joint_cdeg, goal_cdeg, sizeof(target_joint_cdeg)) != 0)
        return MOTION_PROGRAM_NOT_READY;
    ArmBus_ResetMode(BUS_HOLD);
    MotionProgramResult result = ArmBus_ConfirmMode(BUS_HOLD);
    if (result != MOTION_PROGRAM_OK)
        return result;
    for (unsigned i = 0; i < AXIS_COUNT; ++i)
    {
        int32_t error = (int32_t)goal_cdeg[i] - nodes[i].joint_position_cdeg;
        if (error < -MOTION_PROGRAM_POSE_TOLERANCE_CDEG || error > MOTION_PROGRAM_POSE_TOLERANCE_CDEG)
            return MOTION_PROGRAM_FOLLOW_ERROR;
    }
    return MOTION_PROGRAM_OK;
}
#endif

static MotionProgramResult ArmBus_Stop(void)
{
    if (lost_control)
        return MOTION_PROGRAM_BUS_ERROR;
    if (mode == BUS_IDLE)
        return ArmBus_HasFeedback() ? MOTION_PROGRAM_OK : MOTION_PROGRAM_BUS_ERROR;
    if (ArmBus_ReadJoints(target_joint_cdeg) != MOTION_PROGRAM_OK)
    {
        ArmBus_ResetMode(BUS_IDLE);
        lost_control = true;
        return MOTION_PROGRAM_BUS_ERROR;
    }
    ArmBus_ResetMode(BUS_HOLD);
    return ArmBus_ConfirmMode(BUS_HOLD);
}

MotionProgramIo MoteusBus_GetIo(void)
{
    if (ARM_BUS_PERMIT_MODE == ARM_BUS_PERMIT_READ_ONLY)
        return (MotionProgramIo){.read_joints = ArmBus_ReadJoints, .service = MoteusBus_Poll,
                                 .get_tick_ms = HAL_GetTick};
    return (MotionProgramIo){.read_joints = ArmBus_ReadJoints,
                             .can_encode_target = ArmBus_IsTargetRepresentable,
                             .start_teach = ArmBus_StartTeach,
                             .write_joints = ArmBus_WriteJoints,
#if ARM_BUS_POINT_HOLD
                             .finish_point = ArmBus_FinishPoint,
#endif
#if ARM_BUS_VELOCITY_FF
                             .write_motion = ArmBus_WriteMotion,
#endif
                             .stop = ArmBus_Stop,
                             .service = MoteusBus_Poll,
                             .get_tick_ms = HAL_GetTick};
}

MotionProgramResult MoteusBus_Init(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    if (ARM_BUS_PERMIT_MODE == ARM_BUS_PERMIT_GPIO_J3)
        __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_FDCAN_CONFIG(RCC_FDCANCLKSOURCE_PCLK1);
    __HAL_RCC_FDCAN_CLK_ENABLE();

    GPIO_InitTypeDef pins = {.Pin = GPIO_PIN_11 | GPIO_PIN_12,
                             .Mode = GPIO_MODE_AF_PP,
                             .Speed = GPIO_SPEED_FREQ_VERY_HIGH,
                             .Alternate = GPIO_AF9_FDCAN1};
    HAL_GPIO_Init(GPIOA, &pins);
    if (ARM_BUS_PERMIT_MODE == ARM_BUS_PERMIT_GPIO_J3)
    {
        pins = (GPIO_InitTypeDef){.Pin = ARM_PERMIT_PIN | ARM_TEACH_SUPPORT_PIN,
                                  .Mode = GPIO_MODE_INPUT,
                                  .Pull = GPIO_PULLDOWN};
        HAL_GPIO_Init(GPIOB, &pins);
    }

    /* 60 MHz PCLK1: Classic CAN 2.0B at 1.000 Mbit/s, 70% sample point (CyberGear bus). */
    can_bus.Instance = ARM_CAN_INSTANCE;
    can_bus.Init = (FDCAN_InitTypeDef){.ClockDivider = FDCAN_CLOCK_DIV1,
                                       .FrameFormat = FDCAN_FRAME_CLASSIC,
                                       .Mode = FDCAN_MODE_NORMAL,
                                       .AutoRetransmission = ENABLE,
                                       .ProtocolException = DISABLE,
                                       .NominalPrescaler = 3,
                                       .NominalTimeSeg1 = 13,
                                       .NominalTimeSeg2 = 6,
                                       .NominalSyncJumpWidth = 4,
                                       .DataPrescaler = 3,
                                       .DataTimeSeg1 = 13,
                                       .DataTimeSeg2 = 6,
                                       .DataSyncJumpWidth = 4,
                                       .StdFiltersNbr = 0,
                                       .ExtFiltersNbr = 1,
                                       .TxFifoQueueMode = FDCAN_TX_FIFO_OPERATION};

    /* Accept extended 29-bit CyberGear feedback frames addressed to ARM_CAN_HOST_ID. */
    FDCAN_FilterTypeDef filter = {.IdType = FDCAN_EXTENDED_ID,
                                  .FilterIndex = 0U,
                                  .FilterType = FDCAN_FILTER_MASK,
                                  .FilterConfig = FDCAN_FILTER_TO_RXFIFO0,
                                  .FilterID1 = ((uint32_t)CG_FEEDBACK << 24) | ARM_CAN_HOST_ID,
                                  .FilterID2 = 0x1F0000FFU};
    if (HAL_FDCAN_Init(&can_bus) != HAL_OK || HAL_FDCAN_ConfigFilter(&can_bus, &filter) != HAL_OK ||
        HAL_FDCAN_ConfigGlobalFilter(&can_bus, FDCAN_REJECT, FDCAN_REJECT, FDCAN_REJECT_REMOTE,
                                     FDCAN_REJECT_REMOTE) != HAL_OK ||
        HAL_FDCAN_Start(&can_bus) != HAL_OK)
        return MOTION_PROGRAM_BUS_ERROR;

    if (Rs485Bus_Init() != RS485_BUS_OK)
    {
        (void)HAL_FDCAN_Stop(&can_bus);
        return MOTION_PROGRAM_BUS_ERROR;
    }

    memset(nodes, 0, sizeof(nodes));
    memset(zero_offset_cdeg, 0, sizeof(zero_offset_cdeg));
    memset(target_joint_cdeg, 0, sizeof(target_joint_cdeg));
    memset(gravity_ff_nm, 0, sizeof(gravity_ff_nm));
    memset(integral_trim_nm, 0, sizeof(integral_trim_nm));
    rs485_pending_axis = AXIS_COUNT;
    zero_captured = false;
    lost_control = false;
    mode = BUS_IDLE;
    initialized = true;
    return MOTION_PROGRAM_OK;
}
