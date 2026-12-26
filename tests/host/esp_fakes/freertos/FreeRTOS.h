#ifndef __FREERTOS_H
#define __FREERTOS_H
#include <stdint.h>

typedef int portMUX_TYPE;
typedef void (*TaskHandle_t)(void *);
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(lock) ((void)(lock))
#define portEXIT_CRITICAL(lock) ((void)(lock))
#define pdTRUE 1
#define pdPASS 1
#define pdMS_TO_TICKS(ms) (ms)
#define tskIDLE_PRIORITY 0

#endif
