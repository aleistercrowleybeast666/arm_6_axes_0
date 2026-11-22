#ifndef __NETWORK_H
#define __NETWORK_H

#include <stdbool.h>

#include "device_config.h"

typedef enum {
    NETWORK_OK = 0,
    NETWORK_SETUP_ERROR
} NetworkResult;

NetworkResult Network_Init(const DeviceConfig *config);
bool Network_IsPairingOpen(void);
bool Network_HasOtaInterlock(void);
bool Network_IsOtaInterlocked(void);

#endif
