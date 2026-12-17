#ifndef __DEVICE_CONFIG_H
#define __DEVICE_CONFIG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DEVICE_ID_MAX 22
#define DEVICE_TOKEN_LENGTH 64
#define DEVICE_NVS_NAMESPACE "wireless"

typedef enum {
    DEVICE_CONFIG_OK = 0,
    DEVICE_CONFIG_UNAVAILABLE,
    DEVICE_CONFIG_MALFORMED,
    DEVICE_CONFIG_STORAGE_ERROR
} DeviceConfigResult;

typedef struct {
    char device_id[DEVICE_ID_MAX + 1];
    char token[DEVICE_TOKEN_LENGTH + 1];
    char ap_pass[64];
    char sta_ssid[33];
    char sta_pass[64];
    char editor_sha[65];
    uint32_t editor_model_id;
    char *tls_cert;
    char *tls_key;
    size_t tls_cert_len;
    size_t tls_key_len;
} DeviceConfig;

DeviceConfigResult DeviceConfig_Load(DeviceConfig *config);
bool DeviceConfig_IsClaimed(void);
DeviceConfigResult DeviceConfig_Claim(void);

#endif
