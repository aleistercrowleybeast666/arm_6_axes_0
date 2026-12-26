#include "device_config.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_mac.h"
#include "esp_random.h"
#include "mbedtls/constant_time.h"
#include "mbedtls/pk.h"
#include "mbedtls/x509_crt.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "sdkconfig.h"
#include "track_format.h"

#define DEVICE_TLS_PEM_MAX 4096
#define DEVICE_AP_PASS_MIN 8
#define DEVICE_LEGACY_EDITOR_SHA "5f723931953dc36984edb0d82c98e62addca1fc69b6522615641361b0a77a174"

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

static bool DeviceConfig_ConstEqual(const char *expected, const char *candidate)
{
    if (!expected || !expected[0] || !candidate) {
        return false;
    }
    size_t expected_len = strlen(expected);
    size_t candidate_len = strlen(candidate);
    if (expected_len != candidate_len) {
        return false;
    }
    return mbedtls_ct_memcmp(expected, candidate, expected_len) == 0;
}

static void DeviceConfig_FillDefaults(DeviceConfig *config)
{
    uint8_t mac[6] = {0};
    if (esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK) {
        snprintf(config->device_id, sizeof(config->device_id), "R9F-%02X%02X%02X",
                 mac[3], mac[4], mac[5]);
    } else {
        snprintf(config->device_id, sizeof(config->device_id), "R9F-0001");
    }
    snprintf(config->ap_pass, sizeof(config->ap_pass), "%s", CONFIG_LINQIAO_DEFAULT_AP_PASSWORD);
    snprintf(config->ota_pass, sizeof(config->ota_pass), "%s", CONFIG_LINQIAO_OTA_PASSWORD);
    /* The archived Studio model (6683cdeb) has different geometry. Only
     * advertise a matching editor fingerprint provisioned for this unit. */
    config->editor_model_id = 0;
    config->editor_sha[0] = '\0';
}

static void DeviceConfig_TryLoadFactory(DeviceConfig *config)
{
    if (nvs_flash_init_partition("identity") != ESP_OK) {
        return;
    }
    nvs_handle_t nvs;
    if (nvs_open_from_partition("identity", "factory", NVS_READONLY, &nvs) != ESP_OK) {
        return;
    }
    char id[sizeof(config->device_id)] = {0};
    char token[sizeof(config->token)] = {0};
    char ap_pass[sizeof(config->ap_pass)] = {0};
    char sta_ssid[sizeof(config->sta_ssid)] = {0};
    char sta_pass[sizeof(config->sta_pass)] = {0};
    char editor_sha[sizeof(config->editor_sha)] = {0};
    uint32_t model_id = 0;

    bool has_id = DeviceConfig_ReadString(nvs, "device_id", id, sizeof(id), false);
    bool has_ap = DeviceConfig_ReadString(nvs, "ap_pass", ap_pass, sizeof(ap_pass), false);
    bool has_token = DeviceConfig_ReadString(nvs, "token", token, sizeof(token), true);
    (void)DeviceConfig_ReadString(nvs, "sta_ssid", sta_ssid, sizeof(sta_ssid), true);
    (void)DeviceConfig_ReadString(nvs, "sta_pass", sta_pass, sizeof(sta_pass), true);
    if (DeviceConfig_ReadString(nvs, "editor_sha", editor_sha, sizeof(editor_sha), true) &&
        strlen(editor_sha) == 64 && strspn(editor_sha, "0123456789abcdef") == 64 &&
        strcmp(editor_sha, DEVICE_LEGACY_EDITOR_SHA) != 0 &&
        nvs_get_u32(nvs, "editor_model", &model_id) == ESP_OK && model_id == TrackFormat_GetModelId()) {
        config->editor_model_id = model_id;
        strcpy(config->editor_sha, editor_sha);
    }

    const char *id_alphabet = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_";
    if (has_id && id[0] && strspn(id, id_alphabet) == strlen(id)) {
        strcpy(config->device_id, id);
        config->has_factory_identity = true;
    }
    if (has_ap && strlen(ap_pass) >= DEVICE_AP_PASS_MIN) {
        strcpy(config->ap_pass, ap_pass);
    }
    if (has_token && strlen(token) == DEVICE_TOKEN_LENGTH &&
        strspn(token, "0123456789abcdef") == DEVICE_TOKEN_LENGTH &&
        strspn(token, "0") != DEVICE_TOKEN_LENGTH) {
        strcpy(config->token, token);
    }
    if (sta_ssid[0] && (!sta_pass[0] || strlen(sta_pass) >= DEVICE_AP_PASS_MIN)) {
        strcpy(config->sta_ssid, sta_ssid);
        strcpy(config->sta_pass, sta_pass);
    }

    size_t cert_len = 0, key_len = 0;
    char *cert = DeviceConfig_ReadPem(nvs, "tls_cert", &cert_len);
    char *key = DeviceConfig_ReadPem(nvs, "tls_key", &key_len);
    nvs_close(nvs);

    if (cert && key) {
        config->tls_cert = cert;
        config->tls_key = key;
        config->tls_cert_len = cert_len;
        config->tls_key_len = key_len;
        if (DeviceConfig_ValidateTls(config)) {
            config->has_tls = true;
        } else {
            free(cert);
            free(key);
            config->tls_cert = NULL;
            config->tls_key = NULL;
            config->tls_cert_len = 0;
            config->tls_key_len = 0;
        }
    } else {
        free(cert);
        free(key);
    }
}

static esp_err_t DeviceConfig_InitDefaultNvs(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        err = nvs_flash_erase();
        if (err == ESP_OK) {
            err = nvs_flash_init();
        }
    }
    return err;
}

DeviceConfigResult DeviceConfig_Load(DeviceConfig *config)
{
    if (!config) {
        return DEVICE_CONFIG_MALFORMED;
    }
    memset(config, 0, sizeof(*config));
    if (DeviceConfig_InitDefaultNvs() != ESP_OK) {
        return DEVICE_CONFIG_STORAGE_ERROR;
    }

    DeviceConfig_FillDefaults(config);
    DeviceConfig_TryLoadFactory(config);

    nvs_handle_t nvs;
    if (nvs_open(DEVICE_NVS_NAMESPACE, NVS_READWRITE, &nvs) != ESP_OK) {
        return DEVICE_CONFIG_STORAGE_ERROR;
    }
    char saved_ssid[sizeof(config->sta_ssid)] = {0};
    char saved_pass[sizeof(config->sta_pass)] = {0};
    char saved_ota[sizeof(config->ota_pass)] = {0};
    size_t len = sizeof(saved_ssid);
    if (nvs_get_str(nvs, "sta_ssid", saved_ssid, &len) == ESP_OK) {
        strcpy(config->sta_ssid, saved_ssid);
        len = sizeof(saved_pass);
        if (nvs_get_str(nvs, "sta_pass", saved_pass, &len) == ESP_OK) {
            strcpy(config->sta_pass, saved_pass);
        } else {
            config->sta_pass[0] = '\0';
        }
    }
    len = sizeof(saved_ota);
    if (nvs_get_str(nvs, "ota_pass", saved_ota, &len) == ESP_OK &&
        strlen(saved_ota) >= DEVICE_PASS_MIN) {
        strcpy(config->ota_pass, saved_ota);
    }
    nvs_close(nvs);

    /* Password-based simplified mode is ready out of the box without QR claim ceremony. */
    atomic_store(&device_claimed, true);
    return DEVICE_CONFIG_OK;
}

bool DeviceConfig_IsClaimed(void)
{
    return atomic_load(&device_claimed);
}

DeviceConfigResult DeviceConfig_Claim(void)
{
    atomic_store(&device_claimed, true);
    return DEVICE_CONFIG_OK;
}

bool DeviceConfig_CheckPassword(const DeviceConfig *config, const char *candidate)
{
    if (!config || !candidate) {
        return false;
    }
    return DeviceConfig_ConstEqual(config->ota_pass, candidate);
}

bool DeviceConfig_CheckAuth(const DeviceConfig *config, const char *candidate)
{
    if (!config || !candidate) {
        return false;
    }
    if (DeviceConfig_ConstEqual(config->ota_pass, candidate)) {
        return true;
    }
    return config->token[0] != '\0' && DeviceConfig_ConstEqual(config->token, candidate);
}

DeviceConfigResult DeviceConfig_SaveSta(DeviceConfig *config, const char *ssid, const char *pass)
{
    if (!config || !ssid || !pass) {
        return DEVICE_CONFIG_MALFORMED;
    }
    size_t ssid_len = strlen(ssid);
    size_t pass_len = strlen(pass);
    if (ssid_len >= sizeof(config->sta_ssid) || pass_len >= sizeof(config->sta_pass) ||
        (ssid_len > 0 && pass_len > 0 && pass_len < DEVICE_AP_PASS_MIN)) {
        return DEVICE_CONFIG_MALFORMED;
    }
    nvs_handle_t nvs;
    if (nvs_open(DEVICE_NVS_NAMESPACE, NVS_READWRITE, &nvs) != ESP_OK) {
        return DEVICE_CONFIG_STORAGE_ERROR;
    }
    esp_err_t err = nvs_set_str(nvs, "sta_ssid", ssid);
    if (err == ESP_OK) {
        err = nvs_set_str(nvs, "sta_pass", pass);
    }
    if (err == ESP_OK) {
        err = nvs_commit(nvs);
    }
    nvs_close(nvs);
    if (err != ESP_OK) {
        return DEVICE_CONFIG_STORAGE_ERROR;
    }
    strcpy(config->sta_ssid, ssid);
    strcpy(config->sta_pass, pass);
    return DEVICE_CONFIG_OK;
}

DeviceConfigResult DeviceConfig_ResetRuntime(DeviceConfig *config)
{
    if (!config) {
        return DEVICE_CONFIG_MALFORMED;
    }
    nvs_handle_t nvs;
    if (nvs_open(DEVICE_NVS_NAMESPACE, NVS_READWRITE, &nvs) != ESP_OK) {
        return DEVICE_CONFIG_STORAGE_ERROR;
    }
    (void)nvs_erase_key(nvs, "sta_ssid");
    (void)nvs_erase_key(nvs, "sta_pass");
    (void)nvs_erase_key(nvs, "ota_pass");
    esp_err_t err = nvs_commit(nvs);
    nvs_close(nvs);
    if (err != ESP_OK) {
        return DEVICE_CONFIG_STORAGE_ERROR;
    }
    config->sta_ssid[0] = '\0';
    config->sta_pass[0] = '\0';
    snprintf(config->ota_pass, sizeof(config->ota_pass), "%s", CONFIG_LINQIAO_OTA_PASSWORD);
    return DEVICE_CONFIG_OK;
}
