#ifndef __NETWORK_H
#define __NETWORK_H

#include <stdbool.h>

#include "device_config.h"

typedef enum {
    NETWORK_OK = 0,
    NETWORK_SETUP_ERROR,
    NETWORK_INVALID_ARGUMENT
} NetworkResult;

typedef struct {
    char ap_ssid[DEVICE_ID_MAX + 4];
    char ap_ip[16];
    char sta_ssid[33];
    char sta_ip[16];
    bool sta_connected;
    bool ble_connected;
} NetworkInfo;

NetworkResult Network_Init(DeviceConfig *config);
NetworkResult Network_SetSta(const char *ssid, const char *pass);
void Network_GetInfo(NetworkInfo *info);
bool Network_IsPairingOpen(void);
bool Network_HasOtaInterlock(void);
bool Network_IsOtaInterlocked(void);

#endif
