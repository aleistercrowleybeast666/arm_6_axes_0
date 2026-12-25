#include "moteus_bus.h"
#include "moteus_protocol.h"
#include "rs485_bus.h"
#include "stm32g4xx_hal.h"
#include "unitree_protocol.h"

#include <string.h>

#define MOTOR_BUS FDCAN1
#define MOTOR_PERMIT_PIN GPIO_PIN_0
#define TEACH_SUPPORT_PIN GPIO_PIN_1
#define FEEDBACK_TIMEOUT_MS 24U
#define MODE_ENTRY_TIMEOUT_MS 100U
#define HOLD_CONFIRM_TIMEOUT_MS 200U
#define HOLD_TOLERANCE_CDEG 100
#define HOLD_MAX_VELOCITY_1E5_TPS 500 /* 1.8 degrees/s */
#define POSITION_MODE 10U
#define FIRST_CLIENT_ID 32U
#define LAST_CLIENT_ID 95U
#define CAN_AXIS_COUNT 4U
#define RS485_AXIS_COUNT 2U

#ifndef ARM_BUS_PERMIT_MODE
#define ARM_BUS_PERMIT_MODE ARM_BUS_PERMIT_EXTERNAL_HW
#endif

_Static_assert(ARM_BUS_PERMIT_MODE == ARM_BUS_PERMIT_READ_ONLY ||
                   ARM_BUS_PERMIT_MODE == ARM_BUS_PERMIT_EXTERNAL_HW ||
                   ARM_BUS_PERMIT_MODE == ARM_BUS_PERMIT_GPIO_J3,
               "Select a valid G474 permit mode");

typedef struct
{
    MoteusFeedback feedback;
    uint32_t last_reply_ms;
    uint8_t client_id;
    bool valid;
    bool confirmed_command;
    bool was_enabled;
    MoteusCommand pending_command;
} AxisNode;

typedef enum
{
    BUS_IDLE = 0,
    BUS_PLAY,
    BUS_TEACH,
    BUS_HOLD
} MotorBusMode;

static const uint8_t can_axes[CAN_AXIS_COUNT] = {0U, 3U, 4U, 5U};
static const uint8_t rs485_axes[RS485_AXIS_COUNT] = {1U, 2U};

static FDCAN_HandleTypeDef bus;
static AxisNode nodes[AXIS_COUNT];
static int16_t targets[AXIS_COUNT];
static MotorBusMode mode;
static uint32_t mode_since_ms;
static uint32_t last_send_ms;
static uint8_t next_can_slot;
static uint8_t next_rs485_slot;
static uint8_t rs485_pending_axis = AXIS_COUNT;
static bool initialized;
static bool lost_control;

static bool MotorBus_IsUnitreeAxis(unsigned axis)
{
    return axis == 1U || axis == 2U;
}

static uint8_t MotorBus_UnitreeId(unsigned axis)
{
    return axis == 1U ? UNITREE_MOTOR_ID_J2 : UNITREE_MOTOR_ID_J3;
}

static uint8_t MotorBus_ActiveMode(unsigned axis)
{
    return MotorBus_IsUnitreeAxis(axis) ? UNITREE_MODE_FOC : POSITION_MODE;
}

static bool MoteusBus_HasPermit(void)
{
    if (ARM_BUS_PERMIT_MODE == ARM_BUS_PERMIT_READ_ONLY)
        return false;
    if (ARM_BUS_PERMIT_MODE == ARM_BUS_PERMIT_EXTERNAL_HW)
        return true;
    return HAL_GPIO_ReadPin(GPIOB, MOTOR_PERMIT_PIN) == GPIO_PIN_SET;
}

static bool MoteusBus_HasSupport(void)
{
    if (ARM_BUS_PERMIT_MODE == ARM_BUS_PERMIT_READ_ONLY)
        return false;
    if (ARM_BUS_PERMIT_MODE == ARM_BUS_PERMIT_EXTERNAL_HW)
        return true;
    return HAL_GPIO_ReadPin(GPIOB, TEACH_SUPPORT_PIN) == GPIO_PIN_SET;
}

static bool MoteusBus_HasFeedback(void)
{
    if (!initialized || (bus.Instance->PSR & (FDCAN_PSR_BO | FDCAN_PSR_EP)) != 0U)
    {
        return false;
    }
    uint32_t now = HAL_GetTick();
    for (unsigned axis = 0; axis < AXIS_COUNT; axis++)
    {
        uint8_t drive_mode = nodes[axis].feedback.mode;
        uint8_t active_mode = MotorBus_ActiveMode(axis);
        if (!nodes[axis].valid || now - nodes[axis].last_reply_ms > FEEDBACK_TIMEOUT_MS)
        {
            return false;
        }
        if (mode == BUS_IDLE)
        {
            if (drive_mode != 0U)
                return false;
        }
        else if (drive_mode != active_mode)
        {
            /* Allow brief startup transition from stopped (and moteus 2..4) on mode entry. */
            bool transient = drive_mode == 0U ||
                             (!MotorBus_IsUnitreeAxis(axis) && drive_mode >= 2U && drive_mode <= 4U);
            if (nodes[axis].was_enabled || !transient || now - mode_since_ms > MODE_ENTRY_TIMEOUT_MS)
                return false;
        }
    }
    return true;
}

bool MoteusBus_CanExecute(void)
{
    return !lost_control && MoteusBus_HasPermit() && MoteusBus_HasFeedback() &&
           (mode != BUS_TEACH || MoteusBus_HasSupport());
}

bool MoteusBus_CanTeach(void)
{
    return MoteusBus_CanExecute() && MoteusBus_HasSupport();
}

static void MoteusBus_ResetMode(MotorBusMode new_mode)
{
    (void)HAL_FDCAN_AbortTxRequest(&bus, FDCAN_TX_BUFFER0 | FDCAN_TX_BUFFER1 | FDCAN_TX_BUFFER2);
    Rs485Bus_Abort();
    rs485_pending_axis = AXIS_COUNT;
    for (unsigned axis = 0; axis < AXIS_COUNT; axis++)
    {
        uint8_t active_mode = MotorBus_ActiveMode(axis);
        nodes[axis].confirmed_command = false;
        nodes[axis].was_enabled = new_mode != BUS_IDLE && nodes[axis].feedback.mode == active_mode;
        /* Discard any in-flight reply from the previous mode. */
        nodes[axis].client_id = 0U;
    }
    mode = new_mode;
    mode_since_ms = HAL_GetTick();
}

void MoteusBus_EnterIdle(void)
{
    if (!initialized)
        return;
    MoteusBus_ResetMode(BUS_IDLE);
}

void MoteusBus_ShutdownForOta(void)
{
    if (!initialized)
        return;
    MoteusBus_ResetMode(BUS_IDLE);
    Rs485Bus_Deinit();
    (void)HAL_FDCAN_Stop(&bus);
    initialized = false;
}

static void MoteusBus_ReceiveCan(void)
{
    /* The hardware FIFO holds three elements. Bound work even on a busy bus. */
    for (unsigned index = 0; index < 3U && HAL_FDCAN_GetRxFifoFillLevel(&bus, FDCAN_RX_FIFO0); index++)
    {
        FDCAN_RxHeaderTypeDef header;
        uint8_t data[64];
        if (HAL_FDCAN_GetRxMessage(&bus, FDCAN_RX_FIFO0, &header, data) != HAL_OK)
            break;
        unsigned node_id = header.Identifier >> 8;
        if (node_id == 0U || node_id > AXIS_COUNT || MotorBus_IsUnitreeAxis(node_id - 1U) ||
            header.RxFrameType != FDCAN_DATA_FRAME || header.FDFormat != FDCAN_FD_CAN ||
            header.BitRateSwitch != FDCAN_BRS_ON)
            continue;
        AxisNode *node = &nodes[node_id - 1U];
        if (node->client_id == 0U || (header.Identifier & 0xffU) != node->client_id)
            continue;
        node->client_id = 0U;
        node->valid = header.DataLength == FDCAN_DLC_BYTES_48 &&
                      Moteus_DecodeReply(data, MOTEUS_REPLY_BYTES, node->pending_command, &node->feedback) ==
                          MOTEUS_REPLY_OK;
        node->confirmed_command = node->valid && node->feedback.mode == POSITION_MODE;
        if (mode != BUS_IDLE && node->confirmed_command)
            node->was_enabled = true;
        node->last_reply_ms = HAL_GetTick();
    }
}

static void MoteusBus_ReceiveRs485(void)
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
    AxisNode *node = &nodes[axis];
    if (poll != RS485_BUS_OK)
    {
        node->valid = false;
        node->confirmed_command = false;
        return;
    }
    UnitreeFeedback fb;
    if (Unitree_DecodeFeedback(rx, rx_len, MotorBus_UnitreeId(axis), &fb) == UNITREE_REPLY_OK)
    {
        node->feedback.mode = fb.mode;
        node->feedback.position_cdeg = fb.position_cdeg;
        node->feedback.velocity_1e5_tps = fb.velocity_1e5_tps;
        node->valid = true;
        node->confirmed_command = fb.mode == UNITREE_MODE_FOC;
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

static void MoteusBus_SendCan(unsigned axis)
{
    /* A changing reply address distinguishes late responses to prior samples.
     * IDs 32..95 belong to this controller and must be free on this bus. */
    static uint8_t client_id = FIRST_CLIENT_ID;
    MoteusCommand command = MOTEUS_QUERY;
    if (ARM_BUS_PERMIT_MODE != ARM_BUS_PERMIT_READ_ONLY && mode != BUS_IDLE)
        command = mode == BUS_TEACH ? MOTEUS_HAND_GUIDANCE : MOTEUS_POSITION;
    uint8_t data[MOTEUS_REQUEST_BYTES];
    int16_t position = mode == BUS_TEACH ? nodes[axis].feedback.position_cdeg : targets[axis];
    size_t bytes = Moteus_EncodeRequest(data, command, position);
    FDCAN_TxHeaderTypeDef header = {.Identifier = 0x8000U | ((uint32_t)client_id << 8) | (axis + 1U),
                                    .IdType = FDCAN_EXTENDED_ID,
                                    .TxFrameType = FDCAN_DATA_FRAME,
                                    .DataLength =
                                        bytes == MOTEUS_QUERY_BYTES ? FDCAN_DLC_BYTES_16 : FDCAN_DLC_BYTES_48,
                                    .ErrorStateIndicator = FDCAN_ESI_ACTIVE,
                                    .BitRateSwitch = FDCAN_BRS_ON,
                                    .FDFormat = FDCAN_FD_CAN,
                                    .TxEventFifoControl = FDCAN_NO_TX_EVENTS};
    if (HAL_FDCAN_AddMessageToTxFifoQ(&bus, &header, data) == HAL_OK)
    {
        nodes[axis].client_id = client_id;
        nodes[axis].pending_command = command;
        client_id = client_id == LAST_CLIENT_ID ? FIRST_CLIENT_ID : (uint8_t)(client_id + 1U);
    }
}

static void MoteusBus_SendRs485(unsigned axis)
{
    if (rs485_pending_axis < AXIS_COUNT)
    {
        /* Previous 1 ms slot timed out without a reply. */
        Rs485Bus_Abort();
        rs485_pending_axis = AXIS_COUNT;
    }
    UnitreeCommand command = UNITREE_CMD_IDLE;
    if (ARM_BUS_PERMIT_MODE != ARM_BUS_PERMIT_READ_ONLY && mode != BUS_IDLE)
        command = mode == BUS_TEACH ? UNITREE_CMD_HAND_GUIDANCE : UNITREE_CMD_POSITION;
    int16_t position = mode == BUS_TEACH ? nodes[axis].feedback.position_cdeg : targets[axis];
    uint8_t frame[UNITREE_CMD_BYTES];
    size_t tx_len = Unitree_EncodeCommand(frame, MotorBus_UnitreeId(axis), command, position);
    if (tx_len == UNITREE_CMD_BYTES &&
        Rs485Bus_StartExchange(frame, tx_len, UNITREE_FBK_BYTES) == RS485_BUS_OK)
    {
        rs485_pending_axis = (uint8_t)axis;
    }
}

void MoteusBus_Poll(void)
{
    if (!initialized)
        return;
    MoteusBus_ReceiveCan();
    MoteusBus_ReceiveRs485();
    if (mode != BUS_IDLE && !MoteusBus_CanExecute())
    {
        /* Stop refreshing setpoints after permit/feedback loss. Independent hardware
         * handles E-stop and gravity load support. */
        MoteusBus_ResetMode(BUS_IDLE);
        lost_control = true;
    }
    uint32_t now = HAL_GetTick();
    if (now != last_send_ms)
    {
        last_send_ms = now;
        if (HAL_FDCAN_GetTxFifoFreeLevel(&bus) != 0U)
        {
            MoteusBus_SendCan(can_axes[next_can_slot]);
            next_can_slot = (uint8_t)((next_can_slot + 1U) % CAN_AXIS_COUNT);
        }
        MoteusBus_SendRs485(rs485_axes[next_rs485_slot]);
        next_rs485_slot = (uint8_t)((next_rs485_slot + 1U) % RS485_AXIS_COUNT);
    }
}

static MotionProgramResult MoteusBus_ReadJoints(int16_t q_cdeg[AXIS_COUNT])
{
    if (!q_cdeg || !MoteusBus_CanExecute())
        return MOTION_PROGRAM_NOT_READY;
    for (unsigned axis = 0; axis < AXIS_COUNT; axis++)
        q_cdeg[axis] = nodes[axis].feedback.position_cdeg;
    return MOTION_PROGRAM_OK;
}

static MotionProgramResult MoteusBus_ConfirmMode(MotorBusMode expected)
{
    uint32_t start = HAL_GetTick();
    while (HAL_GetTick() - start < HOLD_CONFIRM_TIMEOUT_MS)
    {
        MoteusBus_Poll();
        if (mode != expected)
            return MOTION_PROGRAM_BUS_ERROR;
        unsigned axis;
        for (axis = 0; axis < AXIS_COUNT; axis++)
        {
            if (!nodes[axis].confirmed_command)
                break;
            if (expected == BUS_HOLD)
            {
                int32_t error = (int32_t)targets[axis] - nodes[axis].feedback.position_cdeg;
                int32_t velocity = nodes[axis].feedback.velocity_1e5_tps;
                if (error < -HOLD_TOLERANCE_CDEG || error > HOLD_TOLERANCE_CDEG ||
                    velocity < -HOLD_MAX_VELOCITY_1E5_TPS || velocity > HOLD_MAX_VELOCITY_1E5_TPS)
                    break;
            }
        }
        if (axis == AXIS_COUNT)
            return MOTION_PROGRAM_OK;
    }
    return MOTION_PROGRAM_TIMEOUT;
}

static MotionProgramResult MoteusBus_WriteJoints(const int16_t q_cdeg[AXIS_COUNT])
{
    if (!q_cdeg || !MoteusBus_CanExecute() || mode == BUS_TEACH)
        return MOTION_PROGRAM_NOT_READY;
    memcpy(targets, q_cdeg, sizeof(targets));
    if (mode == BUS_PLAY)
        return MOTION_PROGRAM_OK;
    MoteusBus_ResetMode(BUS_PLAY);
    return MoteusBus_ConfirmMode(BUS_PLAY);
}

static MotionProgramResult MoteusBus_StartTeach(void)
{
    if (!MoteusBus_CanTeach() || (mode != BUS_IDLE && mode != BUS_HOLD))
        return MOTION_PROGRAM_NOT_READY;
    if (MoteusBus_ReadJoints(targets) != MOTION_PROGRAM_OK)
        return MOTION_PROGRAM_BUS_ERROR;
    MoteusBus_ResetMode(BUS_TEACH);
    return MoteusBus_ConfirmMode(BUS_TEACH);
}

static MotionProgramResult MoteusBus_Stop(void)
{
    /* A dropped control mode cannot be cleared by fresh telemetry or a renewed
     * permit. Put drives in stopped mode and reset the controller to recover. */
    if (lost_control)
        return MOTION_PROGRAM_BUS_ERROR;
    if (mode == BUS_IDLE)
        return MoteusBus_HasFeedback() ? MOTION_PROGRAM_OK : MOTION_PROGRAM_BUS_ERROR;
    if (MoteusBus_ReadJoints(targets) != MOTION_PROGRAM_OK)
    {
        MoteusBus_ResetMode(BUS_IDLE);
        lost_control = true;
        return MOTION_PROGRAM_BUS_ERROR;
    }
    MoteusBus_ResetMode(BUS_HOLD);
    return MoteusBus_ConfirmMode(BUS_HOLD);
}

MotionProgramIo MoteusBus_GetIo(void)
{
    if (ARM_BUS_PERMIT_MODE == ARM_BUS_PERMIT_READ_ONLY)
        return (MotionProgramIo){.service = MoteusBus_Poll, .get_tick_ms = HAL_GetTick};
    return (MotionProgramIo){.read_joints = MoteusBus_ReadJoints,
                             .start_teach = MoteusBus_StartTeach,
                             .write_joints = MoteusBus_WriteJoints,
                             .stop = MoteusBus_Stop,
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
        pins = (GPIO_InitTypeDef){
            .Pin = MOTOR_PERMIT_PIN | TEACH_SUPPORT_PIN, .Mode = GPIO_MODE_INPUT, .Pull = GPIO_PULLDOWN};
        HAL_GPIO_Init(GPIOB, &pins);
    }
    bus.Instance = MOTOR_BUS;
    bus.Init = (FDCAN_InitTypeDef){.ClockDivider = FDCAN_CLOCK_DIV1,
                                   .FrameFormat = FDCAN_FRAME_FD_BRS,
                                   .Mode = FDCAN_MODE_NORMAL,
                                   .AutoRetransmission = DISABLE,
                                   .ProtocolException = ENABLE,
                                   /* 60 MHz PCLK1: nominal 1 Mbit/s, data 5 Mbit/s, both sample at 2/3. */
                                   .NominalPrescaler = 2,
                                   .NominalTimeSeg1 = 19,
                                   .NominalTimeSeg2 = 10,
                                   .NominalSyncJumpWidth = 10,
                                   .DataPrescaler = 1,
                                   .DataTimeSeg1 = 7,
                                   .DataTimeSeg2 = 4,
                                   .DataSyncJumpWidth = 4,
                                   .StdFiltersNbr = 1,
                                   .ExtFiltersNbr = 1,
                                   .TxFifoQueueMode = FDCAN_TX_FIFO_OPERATION};
    /* moteus replies may use either base or extended IDs. */
    FDCAN_FilterTypeDef filter = {.IdType = FDCAN_STANDARD_ID,
                                  .FilterType = FDCAN_FILTER_RANGE,
                                  .FilterConfig = FDCAN_FILTER_TO_RXFIFO0,
                                  .FilterID1 = 0x100,
                                  .FilterID2 = (AXIS_COUNT << 8) | LAST_CLIENT_ID};
    if (HAL_FDCAN_Init(&bus) != HAL_OK || HAL_FDCAN_ConfigFilter(&bus, &filter) != HAL_OK)
        return MOTION_PROGRAM_BUS_ERROR;
    filter.IdType = FDCAN_EXTENDED_ID;
    if (HAL_FDCAN_ConfigFilter(&bus, &filter) != HAL_OK ||
        HAL_FDCAN_ConfigGlobalFilter(&bus, FDCAN_REJECT, FDCAN_REJECT, FDCAN_REJECT_REMOTE,
                                     FDCAN_REJECT_REMOTE) != HAL_OK ||
        HAL_FDCAN_ConfigTxDelayCompensation(&bus, 8U, 0U) != HAL_OK ||
        HAL_FDCAN_EnableTxDelayCompensation(&bus) != HAL_OK || HAL_FDCAN_Start(&bus) != HAL_OK)
        return MOTION_PROGRAM_BUS_ERROR;
    if (Rs485Bus_Init() != RS485_BUS_OK)
    {
        (void)HAL_FDCAN_Stop(&bus);
        return MOTION_PROGRAM_BUS_ERROR;
    }
    rs485_pending_axis = AXIS_COUNT;
    initialized = true;
    return MOTION_PROGRAM_OK;
}
