#include "bsp_can.h"
#include "robot_hw_config.h"
#include "board_config.h"
#include "can.h"
#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"
#if !ARM_NO_MOTOR_BRINGUP
static StaticQueue_t rx_control;
static uint8_t rx_storage[CAN_RX_QUEUE_DEPTH * sizeof(CanFrame)];
#endif
static QueueHandle_t rx_queue;
static volatile BspCanDiagnostics diagnostics;
ArmResult BspCan_Init(void)
{
#if ARM_NO_MOTOR_BRINGUP
    return ARM_OUTPUT_DISABLED;
#else
    CAN_FilterTypeDef filter = {0};
    filter.FilterBank = 0;
    filter.FilterMode = CAN_FILTERMODE_IDMASK;
    filter.FilterScale = CAN_FILTERSCALE_32BIT;
    /* Accept extended data frames; protocol/motor/host validation occurs in task. */
    filter.FilterIdLow = 4;
    filter.FilterMaskIdLow = 6;
    filter.FilterFIFOAssignment = CAN_RX_FIFO0;
    filter.FilterActivation = ENABLE;
    filter.SlaveStartFilterBank = 14;
    CAN_HandleTypeDef *can = Can_GetHandle();
    /* HAL timeout needs the HAL tick interrupt: do this before any FreeRTOS critical
     * section, whose pre-scheduler BASEPRI remains masked until the first task. */
    bool hardware_ready = HAL_CAN_ConfigFilter(can, &filter) == HAL_OK && HAL_CAN_Start(can) == HAL_OK;
    rx_queue = xQueueCreateStatic(CAN_RX_QUEUE_DEPTH, sizeof(CanFrame), rx_storage, &rx_control);
    if (rx_queue == NULL)
        return ARM_NOT_READY;
    if (!hardware_ready)
    {
        ++diagnostics.hal_errors;
        diagnostics.last_hal_error = HAL_CAN_GetError(can);
        return ARM_BUS_ERROR; /* Static RX queue remains usable; tasks must not busy-spin. */
    }
    if (HAL_CAN_ActivateNotification(can, CAN_IT_RX_FIFO0_MSG_PENDING | CAN_IT_RX_FIFO0_OVERRUN |
                                              CAN_IT_ERROR | CAN_IT_BUSOFF | CAN_IT_ERROR_PASSIVE |
                                              CAN_IT_LAST_ERROR_CODE | CAN_IT_TX_MAILBOX_EMPTY) != HAL_OK)
    {
        ++diagnostics.hal_errors;
        diagnostics.last_hal_error = HAL_CAN_GetError(can);
        return ARM_BUS_ERROR;
    }
    return ARM_OK;
#endif
}
ArmResult BspCan_Receive(CanFrame *f, uint32_t wait_ms)
{
    if (f == NULL || rx_queue == NULL)
        return ARM_INVALID_ARGUMENT;
    return xQueueReceive(rx_queue, f, pdMS_TO_TICKS(wait_ms)) == pdPASS ? ARM_OK : ARM_TIMEOUT;
}
ArmResult BspCan_TrySend(const CanFrame *f)
{
#if ARM_NO_MOTOR_BRINGUP
    (void)f;
    return ARM_OUTPUT_DISABLED;
#else
    if (f == NULL || !f->extended || f->remote || f->dlc != 8 || f->ext_id > 0x1FFFFFFFU)
        return ARM_INVALID_ARGUMENT;
    CAN_HandleTypeDef *can = Can_GetHandle();
    if (HAL_CAN_GetTxMailboxesFreeLevel(can) == 0)
        return ARM_QUEUE_FULL;
    CAN_TxHeaderTypeDef header = {.ExtId = f->ext_id, .IDE = CAN_ID_EXT, .RTR = CAN_RTR_DATA, .DLC = 8};
    uint32_t mailbox;
    if (HAL_CAN_AddTxMessage(can, &header, (uint8_t *)f->data, &mailbox) != HAL_OK)
    {
        ++diagnostics.tx_submit_failed;
        diagnostics.last_hal_error = HAL_CAN_GetError(can);
        return ARM_BUS_ERROR;
    }
    ++diagnostics.tx_submitted;
    diagnostics.last_tx = *f; /* Queue acceptance is not bus ACK/completion. */
    return ARM_OK;
#endif
}
void BspCan_AbortTx(void)
{
#if !ARM_NO_MOTOR_BRINGUP
    CAN_HandleTypeDef *can = Can_GetHandle();
    if (can->State == HAL_CAN_STATE_LISTENING)
        (void)HAL_CAN_AbortTxRequest(can, CAN_TX_MAILBOX0 | CAN_TX_MAILBOX1 | CAN_TX_MAILBOX2);
#endif
}
void BspCan_GetDiagnostics(BspCanDiagnostics *d)
{
    if (d != NULL)
    {
        taskENTER_CRITICAL();
        *d = diagnostics;
        d->now_ms = HAL_GetTick();
#if !ARM_NO_MOTOR_BRINGUP
        CAN_HandleTypeDef *can = Can_GetHandle();
        d->hal_state = (uint32_t)can->State;
        if (can->Instance != NULL && (RCC->APB1ENR & RCC_APB1ENR_CAN1EN) != 0)
        {
            d->esr = can->Instance->ESR;
            d->tsr = can->Instance->TSR;
            d->rf0r = can->Instance->RF0R;
            d->btr = can->Instance->BTR;
            d->pclk1_hz = HAL_RCC_GetPCLK1Freq();
        }
#endif
        taskEXIT_CRITICAL();
    }
}
void HAL_CAN_RxFifo0MsgPendingCallback(CAN_HandleTypeDef *can)
{
    if (can == NULL || can->Instance != BOARD_CAN_INSTANCE || rx_queue == NULL)
        return;
    BaseType_t wake = pdFALSE;
    /* bxCAN FIFO has three entries. Bound each ISR invocation even under overload. */
    for (unsigned n = 0; n < 3 && HAL_CAN_GetRxFifoFillLevel(can, CAN_RX_FIFO0) > 0; ++n)
    {
        CAN_RxHeaderTypeDef header;
        CanFrame f = {0};
        if (HAL_CAN_GetRxMessage(can, CAN_RX_FIFO0, &header, f.data) != HAL_OK)
        {
            ++diagnostics.hal_errors;
            break;
        }
        f.ext_id = header.ExtId;
        f.dlc = (uint8_t)header.DLC;
        f.extended = header.IDE == CAN_ID_EXT;
        f.remote = header.RTR == CAN_RTR_REMOTE;
        f.tick = HAL_GetTick();
        diagnostics.last_rx = f;
        if (!f.extended || f.remote || f.dlc != 8)
        {
            ++diagnostics.rx_invalid;
            continue;
        }
        if (xQueueSendFromISR(rx_queue, &f, &wake) != pdPASS)
            ++diagnostics.rx_overflow;
        else
            ++diagnostics.rx_received;
    }
    portYIELD_FROM_ISR(wake);
}
void HAL_CAN_ErrorCallback(CAN_HandleTypeDef *can)
{
    if (can != NULL && can->Instance == BOARD_CAN_INSTANCE)
    {
        ++diagnostics.hal_errors;
        diagnostics.last_hal_error = HAL_CAN_GetError(can);
    }
}

/* TX interrupt is enabled alongside RX/SCE; these counters only observe outcomes. */
static void tx_complete(CAN_HandleTypeDef *can)
{
    if (can != NULL && can->Instance == BOARD_CAN_INSTANCE) ++diagnostics.tx_completed;
}
static void tx_abort(CAN_HandleTypeDef *can)
{
    if (can != NULL && can->Instance == BOARD_CAN_INSTANCE) ++diagnostics.tx_aborted;
}
void HAL_CAN_TxMailbox0CompleteCallback(CAN_HandleTypeDef *can) { tx_complete(can); }
void HAL_CAN_TxMailbox1CompleteCallback(CAN_HandleTypeDef *can) { tx_complete(can); }
void HAL_CAN_TxMailbox2CompleteCallback(CAN_HandleTypeDef *can) { tx_complete(can); }
void HAL_CAN_TxMailbox0AbortCallback(CAN_HandleTypeDef *can) { tx_abort(can); }
void HAL_CAN_TxMailbox1AbortCallback(CAN_HandleTypeDef *can) { tx_abort(can); }
void HAL_CAN_TxMailbox2AbortCallback(CAN_HandleTypeDef *can) { tx_abort(can); }
