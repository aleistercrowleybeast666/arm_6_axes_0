#ifndef __TASK_H
#define __TASK_H
#include "FreeRTOS.h"
int xTaskCreate(TaskHandle_t task, const char *name, unsigned stack, void *arg, int priority, TaskHandle_t *out);
void xTaskNotifyGive(TaskHandle_t task);
uint32_t ulTaskNotifyTake(int clear, unsigned timeout_ms);
#endif
