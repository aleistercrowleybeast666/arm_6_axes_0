#ifndef __APP_MAIN_H
#define __APP_MAIN_H
#include "robot_state_machine.h"
#include "consumer_link.h"
typedef enum
{
    APP_FATAL_HAL = 1,
    APP_FATAL_RTOS_OBJECT,
    APP_FATAL_STACK,
    APP_FATAL_ASSERT,
    APP_FATAL_CPU
} AppFatalReason;
void App_Init(void);
void App_CreateTasks(void);
/* RobotControlTask only. No board RX/TX adapter is enabled in this build. */
ConsumerLinkResult App_ExchangeConsumerFrame(const uint8_t *request, size_t request_size,
                                             uint8_t *reply, size_t reply_capacity,
                                             size_t *reply_size, uint32_t now_ms);
void App_Fatal(AppFatalReason reason);
AppFatalReason App_GetFatalReason(void);
RobotState App_GetRobotState(void);
void App_RequestSoftStop(void); /* Task context; same latch as the dedicated ISR stop. */
#endif
