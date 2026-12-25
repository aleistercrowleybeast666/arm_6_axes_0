#ifndef __PIN_DIAG_H
#define __PIN_DIAG_H

#include "cJSON.h"

/* Safe weak pull-up / float / pull-down walking solder-bridge scan on ESP32-S3-MINI-1-N8.
 * Current is limited by internal ~45 kOhm pulls (~73 uA max), zero risk of pin damage. */
cJSON *PinDiag_RunEsp32(void);

/* Read STM32G474 pin-diagnostic report (256-byte binary payload via MOTION_WIRE_READ)
 * and decode into structured JSON. */
cJSON *PinDiag_ReadStm32(void);

#endif
