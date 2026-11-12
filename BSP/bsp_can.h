#ifndef __BSP_CAN_H
#define __BSP_CAN_H
#include "can_frame.h"
#include "robot_math_types.h"
typedef struct
{
    uint32_t rx_overflow, rx_invalid, rx_received, hal_errors, last_hal_error;
    uint32_t tx_submitted, tx_completed, tx_aborted, tx_submit_failed;
    uint32_t esr, tsr, rf0r, btr, pclk1_hz, hal_state, now_ms;
    CanFrame last_rx, last_tx;
} BspCanDiagnostics;
ArmResult BspCan_Init(void);
ArmResult BspCan_Receive(CanFrame *frame, uint32_t wait_ms);
ArmResult BspCan_TrySend(const CanFrame *frame);
void BspCan_AbortTx(void);
void BspCan_GetDiagnostics(BspCanDiagnostics *diagnostics);
#endif
