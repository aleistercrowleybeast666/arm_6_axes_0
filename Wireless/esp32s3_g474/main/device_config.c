#include "device_config.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "esp_random.h"
#include "mbedtls/pk.h"
#include "mbedtls/x509_crt.h"
#include "nvs.h"
#include "nvs_flash.h"

#define DEVICE_TLS_PEM_MAX 4096
#define DEVICE_AP_PASS_MIN 20

static atomic_bool device_claimed;

static bool DeviceConfig_ReadString(nvs_handle_t nvs, const char *key, char *out,
                                    size_t capacity, bool optional)
{
    esp_err_t result = nvs_get_str(nvs, key, out, &capacity);
    return result == ESP_OK || (optional && result == ESP_ERR_NVS_NOT_FOUND);
}

static char *DeviceConfig_ReadPem(nvs_handle_t nvs, const char *key, size_t *size)
{
    if (nvs_get_str(nvs, key, NULL, size) != ESP_OK || *size < 2 ||
        *size > DEVICE_TLS_PEM_MAX) {
        return NULL;
    }
    char *pem = malloc(*size);
    if (pem && nvs_get_str(nvs, key, pem, size) != ESP_OK) {
        free(pem);
        return NULL;
    }
    return pem;
}

static int DeviceConfig_TlsRandom(void *context, unsigned char *data, size_t length)
{
    (void)context;
    esp_fill_random(data, length);
    return 0;
}

static bool DeviceConfig_ValidateTls(const DeviceConfig *config)
{
    mbedtls_x509_crt cert;
    mbedtls_pk_context key;
    mbedtls_x509_crt_init(&cert);
    mbedtls_pk_init(&key);
    bool valid = mbedtls_x509_crt_parse(&cert, (const unsigned char *)config->tls_cert,
                                        config->tls_cert_len) == 0 &&
                 mbedtls_pk_parse_key(&key, (const unsigned char *)config->tls_key,
                                      config->tls_key_len, NULL, 0,
                                      DeviceConfig_TlsRandom, NULL) == 0 &&
                 mbedtls_pk_check_pair(&cert.pk, &key, DeviceConfig_TlsRandom, NULL) == 0;
    mbedtls_pk_free(&key);
    mbedtls_x509_crt_free(&cert);
    return valid;
}

DeviceConfigResult DeviceConfig_Load(DeviceConfig *config)
{
    if (!config) {
        return DEVICE_CONFIG_MALFORMED;
    }
    memset(config, 0, sizeof(*config));
    if (nvs_flash_init() != ESP_OK || nvs_flash_init_partition("identity") != ESP_OK) {
        return DEVICE_CONFIG_STORAGE_ERROR;
    }
    nvs_handle_t nvs;
    if (nvs_open_from_partition("identity", "factory", NVS_READONLY, &nvs) != ESP_OK) {
        return DEVICE_CONFIG_UNAVAILABLE;
    }
    bool complete = DeviceConfig_ReadString(nvs, "device_id", config->device_id, sizeof(config->device_id), false) &&
                    DeviceConfig_ReadString(nvs, "token", config->token, sizeof(config->token), false) &&
                    DeviceConfig_ReadString(nvs, "ap_pass", config->ap_pass, sizeof(config->ap_pass), false) &&
                    DeviceConfig_ReadString(nvs, "sta_ssid", config->sta_ssid, sizeof(config->sta_ssid), true) &&
                    DeviceConfig_ReadString(nvs, "sta_pass", config->sta_pass, sizeof(config->sta_pass), true);
    uint32_t model_id;
    if (DeviceConfig_ReadString(nvs, "editor_sha", config->editor_sha, sizeof(config->editor_sha), true) &&
        strlen(config->editor_sha) == 64 && strspn(config->editor_sha, "0123456789abcdef") == 64 &&
        nvs_get_u32(nvs, "editor_model", &model_id) == ESP_OK) config->editor_model_id = model_id;
    if (complete) {
        config->tls_cert = DeviceConfig_ReadPem(nvs, "tls_cert", &config->tls_cert_len);
        config->tls_key = DeviceConfig_ReadPem(nvs, "tls_key", &config->tls_key_len);
    }
    nvs_close(nvs);
    const char *id_alphabet = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_";
    const char *token = config->token;
    if (!complete || !config->tls_cert || !config->tls_key || !config->device_id[0] ||
        strspn(config->device_id, id_alphabet) != strlen(config->device_id) ||
        strlen(token) != DEVICE_TOKEN_LENGTH || strspn(token, "0123456789abcdef") != DEVICE_TOKEN_LENGTH ||
        strspn(token, "0") == DEVICE_TOKEN_LENGTH || strlen(config->ap_pass) < DEVICE_AP_PASS_MIN ||
        (config->sta_ssid[0] && strlen(config->sta_pass) < 8) ||
        !DeviceConfig_ValidateTls(config)) {
        free(config->tls_cert);
        free(config->tls_key);
        config->tls_cert = NULL;
        config->tls_key = NULL;
        return DEVICE_CONFIG_MALFORMED;
    }
    if (nvs_open(DEVICE_NVS_NAMESPACE, NVS_READWRITE, &nvs) != ESP_OK) {
        return DEVICE_CONFIG_STORAGE_ERROR;
    }
    uint8_t value = 0;
    const esp_err_t result = nvs_get_u8(nvs, "claimed", &value);
    nvs_close(nvs);
    if (result != ESP_OK && result != ESP_ERR_NVS_NOT_FOUND) {
        return DEVICE_CONFIG_STORAGE_ERROR;
    }
    atomic_store(&device_claimed, value == 1);
    return DEVICE_CONFIG_OK;
}

bool DeviceConfig_IsClaimed(void)
{
    return atomic_load(&device_claimed);
}

DeviceConfigResult DeviceConfig_Claim(void)
{
    if (DeviceConfig_IsClaimed()) {
        return DEVICE_CONFIG_OK;
    }
    nvs_handle_t nvs;
    if (nvs_open(DEVICE_NVS_NAMESPACE, NVS_READWRITE, &nvs) != ESP_OK) {
        return DEVICE_CONFIG_STORAGE_ERROR;
    }
    esp_err_t result = nvs_set_u8(nvs, "claimed", 1);
    if (result == ESP_OK) {
        result = nvs_commit(nvs);
    }
    nvs_close(nvs);
    if (result != ESP_OK) {
        return DEVICE_CONFIG_STORAGE_ERROR;
    }
    atomic_store(&device_claimed, true);
    return DEVICE_CONFIG_OK;
}
