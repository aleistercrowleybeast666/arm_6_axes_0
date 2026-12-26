#ifndef __API_H
#define __API_H

#include "device_config.h"

typedef enum {
    API_OK = 0,
    API_START_ERROR
} ApiResult;

ApiResult Api_Init(DeviceConfig *config);
bool Api_TryAcquireControl(void);
void Api_ReleaseControl(void);

#endif
