#ifndef ARM_HMI_UART_H
#define ARM_HMI_UART_H
#include "robot_math_types.h"
#include "hmi_config.h"
#include "stm32f4xx_hal.h"
ArmResult HmiUart_Init(void);
bool HmiUart_Poll(void); /* true means a receive gap/error: reset the protocol session. */
bool HmiUart_Read(uint8_t *byte);
/* Task only: drain after a true Poll result; quarantine prefix, never normal menu input. */
bool HmiUart_ReadRecovery(uint8_t *byte);
/* ISR receive timestamps preserve real inter-byte timeout semantics during task delays. */
bool HmiUart_ReadTimed(uint8_t *byte, uint32_t *received_ms);
bool HmiUart_ReadRecoveryTimed(uint8_t *byte, uint32_t *received_ms);
/* Atomic empty-queue/time snapshot; no unconsumed normal or quarantined RX may precede cutoff. */
bool HmiUart_IdleTime(uint32_t *idle_cutoff_ms);
bool HmiUart_Write(void *context, const uint8_t *bytes, size_t count);
void HmiUart_RxComplete(UART_HandleTypeDef *uart);
void HmiUart_TxComplete(UART_HandleTypeDef *uart);
void HmiUart_Error(UART_HandleTypeDef *uart);
#endif
