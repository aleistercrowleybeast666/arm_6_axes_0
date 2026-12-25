#ifndef __API_H
#define __API_H

#include "device_config.h"

typedef enum {
    API_OK = 0,
    API_START_ERROR
} ApiResult;

ApiResult Api_Init(const DeviceConfig *config);

#endif
