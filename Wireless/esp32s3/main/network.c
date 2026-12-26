#include "network.h"

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "api.h"
#include "board_link.h"
#include "ble_service.h"
#include "cJSON.h"
#include "driver/gpio.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "host/ble_att.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "host/ble_hs.h"
#include "host/ble_uuid.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "os/os_mbuf.h"
#include "sdkconfig.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#define NETWORK_PAIR_WINDOW_US (120LL * 1000 * 1000)
#define NETWORK_PAIR_DEBOUNCE_MS 80U
#define NETWORK_RESET_HOLD_MS 3000U
#define NETWORK_TICK_MS 20U
#define NETWORK_STA_RETRY_MS 4000U
#define NETWORK_STA_INITIAL_DELAY_MS 800U
#define NETWORK_RADIO_STAGGER_MS 150U
#define NETWORK_WIFI_MAX_TX_POWER_QDBM 56
#define NETWORK_TASK_STACK 4096U
#define NETWORK_AP_CONNECTIONS 4U
#define NETWORK_AP_CHANNEL 1U
#define NETWORK_BLE_INTERVAL_MIN 160U
#define NETWORK_BLE_INTERVAL_MAX 320U
#define NETWORK_BLE_WRITE_MAX 256U

static const char *const network_tag = "linqiao_net";

/* Custom 128-bit Linqiao Arm BLE service & characteristics (little-endian byte order). */
static const ble_uuid128_t network_svc_uuid =
    BLE_UUID128_INIT(0x01, 0x00, 0x00, 0x66, 0x39, 0x72, 0x36, 0x6d, 0x72, 0x41, 0x71, 0x6c, 0x00, 0xa6, 0x00, 0x00);
static const ble_uuid128_t network_info_uuid =
    BLE_UUID128_INIT(0x02, 0x00, 0x00, 0x66, 0x39, 0x72, 0x36, 0x6d, 0x72, 0x41, 0x71, 0x6c, 0x00, 0xa6, 0x00, 0x00);
static const ble_uuid128_t network_wifi_uuid =
    BLE_UUID128_INIT(0x03, 0x00, 0x00, 0x66, 0x39, 0x72, 0x36, 0x6d, 0x72, 0x41, 0x71, 0x6c, 0x00, 0xa6, 0x00, 0x00);
static const ble_uuid128_t network_challenge_uuid =
    BLE_UUID128_INIT(0x04, 0x00, 0x00, 0x66, 0x39, 0x72, 0x36, 0x6d, 0x72, 0x41, 0x71, 0x6c, 0x00, 0xa6, 0x00, 0x00);
static const ble_uuid128_t network_command_uuid =
    BLE_UUID128_INIT(0x05, 0x00, 0x00, 0x66, 0x39, 0x72, 0x36, 0x6d, 0x72, 0x41, 0x71, 0x6c, 0x00, 0xa6, 0x00, 0x00);
static const ble_uuid128_t network_snapshot_uuid =
    BLE_UUID128_INIT(0x06, 0x00, 0x00, 0x66, 0x39, 0x72, 0x36, 0x6d, 0x72, 0x41, 0x71, 0x6c, 0x00, 0xa6, 0x00, 0x00);

static DeviceConfig *network_config;
static char network_name[DEVICE_ID_MAX + sizeof("LQ-")];
static char network_sta_ip[16];
static portMUX_TYPE network_lock = portMUX_INITIALIZER_UNLOCKED;
static int64_t network_pair_until_us;
static atomic_bool network_ble_ready;
static atomic_bool network_ble_connected;
static atomic_bool network_sta_waiting;
static atomic_bool network_sta_connected;
static uint8_t network_ble_addr_type;
static bool network_wifi_started;
static bool network_ota_gpio_ready;

static bool Network_InitInput(int pin)
{
    if (!GPIO_IS_VALID_GPIO(pin)) {
        return false;
    }
    const gpio_config_t config = {
        .pin_bit_mask = 1ULL << pin,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE
    };
    return gpio_config(&config) == ESP_OK;
}

static void Network_InitIdleOutput(int pin)
{
    if (!GPIO_IS_VALID_OUTPUT_GPIO(pin) || pin == CONFIG_LINQIAO_PAIR_GPIO ||
        pin == CONFIG_LINQIAO_STM_TX_GPIO || pin == CONFIG_LINQIAO_STM_RX_GPIO) {
        return;
    }
    const gpio_config_t config = {
        .pin_bit_mask = 1ULL << pin,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE
    };
    if (gpio_config(&config) == ESP_OK) {
        gpio_set_level(pin, 0);
    }
}

static void Network_SetPairDeadline(int64_t until)
{
    portENTER_CRITICAL(&network_lock);
    network_pair_until_us = until;
    portEXIT_CRITICAL(&network_lock);
}

bool Network_IsPairingOpen(void)
{
    portENTER_CRITICAL(&network_lock);
    int64_t deadline = network_pair_until_us;
    portEXIT_CRITICAL(&network_lock);
    return esp_timer_get_time() < deadline;
}

bool Network_HasOtaInterlock(void)
{
    return network_ota_gpio_ready;
}

bool Network_IsOtaInterlocked(void)
{
    return !network_ota_gpio_ready ||
           gpio_get_level(CONFIG_LINQIAO_OTA_INTERLOCK_GPIO) == 0;
}

void Network_GetInfo(NetworkInfo *info)
{
    if (!info) {
        return;
    }
    memset(info, 0, sizeof(*info));
    snprintf(info->ap_ssid, sizeof(info->ap_ssid), "%s", network_name);
    snprintf(info->ap_ip, sizeof(info->ap_ip), "192.168.4.1");
    portENTER_CRITICAL(&network_lock);
    if (network_config) {
        snprintf(info->sta_ssid, sizeof(info->sta_ssid), "%s", network_config->sta_ssid);
    }
    snprintf(info->sta_ip, sizeof(info->sta_ip), "%s", network_sta_ip);
    portEXIT_CRITICAL(&network_lock);
    info->sta_connected = atomic_load(&network_sta_connected);
    info->ble_connected = atomic_load(&network_ble_connected);
}

static esp_err_t Network_ConfigureWifi(void)
{
    bool lan = network_config->sta_ssid[0] != '\0';
    wifi_mode_t mode = lan ? WIFI_MODE_APSTA : WIFI_MODE_AP;

    esp_err_t result = esp_wifi_set_mode(mode);
    if (result != ESP_OK) {
        return result;
    }

    wifi_config_t ap_cfg = {0};
    ap_cfg.ap.ssid_len = strlen(network_name);
    memcpy(ap_cfg.ap.ssid, network_name, ap_cfg.ap.ssid_len);
    memcpy(ap_cfg.ap.password, network_config->ap_pass, strlen(network_config->ap_pass));
    ap_cfg.ap.channel = NETWORK_AP_CHANNEL;
    ap_cfg.ap.max_connection = NETWORK_AP_CONNECTIONS;
    ap_cfg.ap.authmode = WIFI_AUTH_WPA2_PSK;
    result = esp_wifi_set_config(WIFI_IF_AP, &ap_cfg);
    if (result != ESP_OK) {
        return result;
    }

    if (lan) {
        wifi_config_t sta_cfg = {0};
        memcpy(sta_cfg.sta.ssid, network_config->sta_ssid, strlen(network_config->sta_ssid));
        memcpy(sta_cfg.sta.password, network_config->sta_pass, strlen(network_config->sta_pass));
        sta_cfg.sta.threshold.authmode =
            network_config->sta_pass[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
        result = esp_wifi_set_config(WIFI_IF_STA, &sta_cfg);
        if (result != ESP_OK) {
            return result;
        }
    } else {
        atomic_store(&network_sta_waiting, false);
        atomic_store(&network_sta_connected, false);
        portENTER_CRITICAL(&network_lock);
        network_sta_ip[0] = '\0';
        portEXIT_CRITICAL(&network_lock);
    }

    if (!network_wifi_started) {
        result = esp_wifi_start();
        if (result == ESP_OK) {
            network_wifi_started = true;
            (void)esp_wifi_set_max_tx_power(NETWORK_WIFI_MAX_TX_POWER_QDBM);
        }
    } else if (lan) {
        (void)esp_wifi_disconnect();
        atomic_store(&network_sta_waiting, true);
    }
    return result;
}

NetworkResult Network_SetSta(const char *ssid, const char *pass)
{
    if (!network_config || !ssid || !pass) {
        return NETWORK_INVALID_ARGUMENT;
    }
    /* Callers own the API gate. NVS can wait for flash and must not run inside a spinlock. */
    DeviceConfig updated = {0};
    DeviceConfigResult saved = DeviceConfig_SaveSta(&updated, ssid, pass);
    if (saved == DEVICE_CONFIG_MALFORMED) {
        return NETWORK_INVALID_ARGUMENT;
    }
    if (saved != DEVICE_CONFIG_OK) {
        return NETWORK_SETUP_ERROR;
    }
    portENTER_CRITICAL(&network_lock);
    memcpy(network_config->sta_ssid, updated.sta_ssid, sizeof(updated.sta_ssid));
    memcpy(network_config->sta_pass, updated.sta_pass, sizeof(updated.sta_pass));
    portEXIT_CRITICAL(&network_lock);
    return Network_ConfigureWifi() == ESP_OK ? NETWORK_OK : NETWORK_SETUP_ERROR;
}

static void Network_OnEvent(void *ignored, esp_event_base_t base, int32_t event, void *data)
{
    (void)ignored;
    if (base == WIFI_EVENT) {
        if (event == WIFI_EVENT_STA_START || event == WIFI_EVENT_STA_DISCONNECTED) {
            atomic_store(&network_sta_connected, false);
            portENTER_CRITICAL(&network_lock);
            network_sta_ip[0] = '\0';
            bool has_sta = network_config && network_config->sta_ssid[0] != '\0';
            portEXIT_CRITICAL(&network_lock);
            atomic_store(&network_sta_waiting, has_sta);
        } else if (event == WIFI_EVENT_STA_STOP) {
            atomic_store(&network_sta_waiting, false);
            atomic_store(&network_sta_connected, false);
            portENTER_CRITICAL(&network_lock);
            network_sta_ip[0] = '\0';
            portEXIT_CRITICAL(&network_lock);
        }
    } else if (base == IP_EVENT && event == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *got = (const ip_event_got_ip_t *)data;
        char ip[16] = {0};
        snprintf(ip, sizeof(ip), IPSTR, IP2STR(&got->ip_info.ip));
        portENTER_CRITICAL(&network_lock);
        snprintf(network_sta_ip, sizeof(network_sta_ip), "%s", ip);
        portEXIT_CRITICAL(&network_lock);
        atomic_store(&network_sta_waiting, false);
        atomic_store(&network_sta_connected, true);
        ESP_LOGI(network_tag, "Wi-Fi STA IP: %s", ip);
    }
}

static void Network_StartAdvertising(void);

static int Network_BleGapEvent(struct ble_gap_event *event, void *arg)
{
    (void)arg;
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0) {
            BleService_Connect(event->connect.conn_handle);
            atomic_store(&network_ble_connected, true);
        } else {
            atomic_store(&network_ble_connected, false);
            Network_StartAdvertising();
        }
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        BleService_Disconnect();
        atomic_store(&network_ble_connected, false);
        Network_StartAdvertising();
        break;
    case BLE_GAP_EVENT_ADV_COMPLETE:
        Network_StartAdvertising();
        break;
    default:
        break;
    }
    return 0;
}

static void Network_StartAdvertising(void)
{
    if (!atomic_load(&network_ble_ready) || atomic_load(&network_ble_connected) || ble_gap_adv_active()) {
        return;
    }
    struct ble_hs_adv_fields fields = {
        .flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP,
        .name = (const uint8_t *)network_name,
        .name_len = strlen(network_name),
        .name_is_complete = 1
    };
    if (ble_gap_adv_set_fields(&fields) != 0) {
        return;
    }
    struct ble_hs_adv_fields rsp = {
        .uuids128 = &network_svc_uuid,
        .num_uuids128 = 1,
        .uuids128_is_complete = 1
    };
    (void)ble_gap_adv_rsp_set_fields(&rsp);
    const struct ble_gap_adv_params params = {
        .conn_mode = BLE_GAP_CONN_MODE_UND,
        .disc_mode = BLE_GAP_DISC_MODE_GEN,
        .itvl_min = NETWORK_BLE_INTERVAL_MIN,
        .itvl_max = NETWORK_BLE_INTERVAL_MAX
    };
    (void)ble_gap_adv_start(network_ble_addr_type, NULL, BLE_HS_FOREVER, &params,
                            Network_BleGapEvent, NULL);
}

static int Network_GattInfoAccess(uint16_t conn_handle, uint16_t attr_handle,
                                  struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)attr_handle;
    (void)arg;
    if (ctxt->op != BLE_GATT_ACCESS_OP_READ_CHR) {
        return BLE_ATT_ERR_UNLIKELY;
    }
    NetworkInfo info;
    Network_GetInfo(&info);
    BoardLinkStatus stm = BoardLink_GetStatus();
    char payload[192];
    int n = snprintf(payload, sizeof(payload),
                     "{\"id\":\"%s\",\"ssid\":\"%s\",\"ap\":\"%s\",\"ip\":\"%s\",\"stm\":%d,\"ota\":1,\"ble\":1,\"chain\":1}",
                     network_config ? network_config->device_id : "",
                     info.ap_ssid, info.ap_ip, info.sta_ip, stm.fresh ? 1 : 0);
    if (n < 0 || (size_t)n >= sizeof(payload)) {
        return BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    return os_mbuf_append(ctxt->om, payload, (uint16_t)n) == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

static int Network_GattWifiAccess(uint16_t conn_handle, uint16_t attr_handle,
                                  struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)attr_handle;
    (void)arg;
    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR) {
        return BLE_ATT_ERR_UNLIKELY;
    }
    char raw[NETWORK_BLE_WRITE_MAX + 1];
    uint16_t copied = 0;
    if (ble_hs_mbuf_to_flat(ctxt->om, raw, NETWORK_BLE_WRITE_MAX, &copied) != 0 || copied == 0) {
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    }
    raw[copied] = '\0';
    cJSON *json = cJSON_Parse(raw);
    if (!cJSON_IsObject(json)) {
        cJSON_Delete(json);
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    }
    const char *password = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(json, "password"));
    const char *ssid = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(json, "ssid"));
    const char *pass = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(json, "pass"));
    if (!DeviceConfig_CheckPassword(network_config, password)) {
        cJSON_Delete(json);
        return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    }
    if (!ssid) {
        cJSON_Delete(json);
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    }
    if (!Api_TryAcquireControl()) {
        cJSON_Delete(json);
        return BLE_ATT_ERR_UNLIKELY;
    }
    NetworkResult applied = Network_SetSta(ssid, pass ? pass : "");
    Api_ReleaseControl();
    cJSON_Delete(json);
    return applied == NETWORK_OK ? 0 : BLE_ATT_ERR_UNLIKELY;
}

static int Network_GattRemoteAccess(uint16_t connection, uint16_t attr_handle,
                                    struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)attr_handle;
    (void)arg;
    uint8_t value[BLE_REMOTE_BYTES];
    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        bool challenge = ble_uuid_cmp(ctxt->chr->uuid, &network_challenge_uuid.u) == 0;
        if (BleService_Read(connection, challenge, value) != BLE_SERVICE_OK) return BLE_ATT_ERR_UNLIKELY;
        return os_mbuf_append(ctxt->om, value, sizeof(value)) == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR || ble_uuid_cmp(ctxt->chr->uuid, &network_command_uuid.u))
        return BLE_ATT_ERR_UNLIKELY;
    uint16_t copied = 0;
    if (OS_MBUF_PKTLEN(ctxt->om) != sizeof(value) ||
        ble_hs_mbuf_to_flat(ctxt->om, value, sizeof(value), &copied) != 0 || copied != sizeof(value))
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    return BleService_Submit(connection, value) == BLE_SERVICE_OK ? 0 : BLE_ATT_ERR_UNLIKELY;
}

static const struct ble_gatt_svc_def network_gatt_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &network_svc_uuid.u,
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = &network_info_uuid.u,
                .access_cb = Network_GattInfoAccess,
                .flags = BLE_GATT_CHR_F_READ,
            },
            {
                .uuid = &network_wifi_uuid.u,
                .access_cb = Network_GattWifiAccess,
                .flags = BLE_GATT_CHR_F_WRITE,
            },
            {.uuid = &network_challenge_uuid.u, .access_cb = Network_GattRemoteAccess,
             .flags = BLE_GATT_CHR_F_READ},
            {.uuid = &network_command_uuid.u, .access_cb = Network_GattRemoteAccess,
             .flags = BLE_GATT_CHR_F_WRITE},
            {.uuid = &network_snapshot_uuid.u, .access_cb = Network_GattRemoteAccess,
             .flags = BLE_GATT_CHR_F_READ},
            {0}
        }
    },
    {0}
};

static void Network_OnBleSync(void)
{
    if (ble_hs_id_infer_auto(0, &network_ble_addr_type) == 0) {
        atomic_store(&network_ble_ready, true);
        Network_StartAdvertising();
    }
}

static void Network_OnBleReset(int reason)
{
    (void)reason;
    BleService_Disconnect();
    atomic_store(&network_ble_ready, false);
    atomic_store(&network_ble_connected, false);
}

static void Network_RunBle(void *ignored)
{
    (void)ignored;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

static void Network_Run(void *input_ready)
{
    bool ready = input_ready != NULL;
    bool raw_pressed = ready && !gpio_get_level(CONFIG_LINQIAO_PAIR_GPIO);
    bool stable_pressed = raw_pressed;
    bool hold_reset_done = false;
    bool reset_requested = false;
    uint32_t pair_epoch = 0;
    TickType_t last_change = xTaskGetTickCount();
    TickType_t press_start = last_change;
    /* Defer first active STA scan so SoftAP, BLE, and HTTP settle without a combined RF current surge. */
    TickType_t last_attempt = last_change - pdMS_TO_TICKS(NETWORK_STA_RETRY_MS - NETWORK_STA_INITIAL_DELAY_MS);

    for (;;) {
        TickType_t now = xTaskGetTickCount();
        bool pressed = ready && !gpio_get_level(CONFIG_LINQIAO_PAIR_GPIO);
        if (pressed != raw_pressed) {
            raw_pressed = pressed;
            last_change = now;
        }
        if (pressed != stable_pressed && now - last_change >= pdMS_TO_TICKS(NETWORK_PAIR_DEBOUNCE_MS)) {
            stable_pressed = pressed;
            if (pressed) {
                pair_epoch = BleService_GetConnectionEpoch();
                press_start = now;
                hold_reset_done = false;
                Network_SetPairDeadline(esp_timer_get_time() + NETWORK_PAIR_WINDOW_US);
                if (!atomic_load(&network_ble_connected)) {
                    Network_StartAdvertising();
                }
            } else if (!hold_reset_done && pair_epoch &&
                       now - press_start < pdMS_TO_TICKS(NETWORK_RESET_HOLD_MS)) {
                BleService_OpenWindow(pair_epoch, network_config);
            }
        }
        if (stable_pressed && !hold_reset_done &&
            now - press_start >= pdMS_TO_TICKS(NETWORK_RESET_HOLD_MS)) {
            hold_reset_done = true;
            BleService_CloseWindow();
            reset_requested = true;
        }
        if (reset_requested && Api_TryAcquireControl()) {
            reset_requested = false;
            ESP_LOGW(network_tag, "PAIR held >= 3 s: resetting Wi-Fi STA and password to defaults");
            DeviceConfig updated = {0};
            if (DeviceConfig_ResetRuntime(&updated) == DEVICE_CONFIG_OK) {
                portENTER_CRITICAL(&network_lock);
                network_config->sta_ssid[0] = '\0';
                network_config->sta_pass[0] = '\0';
                memcpy(network_config->ota_pass, updated.ota_pass, sizeof(updated.ota_pass));
                portEXIT_CRITICAL(&network_lock);
                (void)Network_ConfigureWifi();
            }
            Api_ReleaseControl();
        }
        if (atomic_load(&network_sta_waiting) &&
            now - last_attempt >= pdMS_TO_TICKS(NETWORK_STA_RETRY_MS)) {
            last_attempt = now;
            (void)esp_wifi_connect();
        }
        vTaskDelay(pdMS_TO_TICKS(NETWORK_TICK_MS));
    }
}

NetworkResult Network_Init(DeviceConfig *config)
{
    if (!config) {
        return NETWORK_SETUP_ERROR;
    }
    network_config = config;
    snprintf(network_name, sizeof(network_name), "LQ-%s", config->device_id);
    Network_InitIdleOutput(CONFIG_LINQIAO_LINK_RDY_GPIO);

    wifi_init_config_t wifi = WIFI_INIT_CONFIG_DEFAULT();
    if (esp_netif_init() != ESP_OK || esp_event_loop_create_default() != ESP_OK ||
        !esp_netif_create_default_wifi_sta() || !esp_netif_create_default_wifi_ap() ||
        esp_wifi_init(&wifi) != ESP_OK || esp_wifi_set_storage(WIFI_STORAGE_RAM) != ESP_OK ||
        esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, Network_OnEvent, NULL) != ESP_OK ||
        esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, Network_OnEvent, NULL) != ESP_OK ||
        Network_ConfigureWifi() != ESP_OK) {
        return NETWORK_SETUP_ERROR;
    }

    /* Stagger BLE controller bring-up after Wi-Fi PHY init to avoid simultaneous peak TX calibration surge. */
    vTaskDelay(pdMS_TO_TICKS(NETWORK_RADIO_STAGGER_MS));
    if (BleService_Init() != BLE_SERVICE_OK || nimble_port_init() != ESP_OK) {
        return NETWORK_SETUP_ERROR;
    }

    ble_svc_gap_init();
    ble_svc_gatt_init();
    if (ble_gatts_count_cfg(network_gatt_svcs) != 0 ||
        ble_gatts_add_svcs(network_gatt_svcs) != 0) {
        return NETWORK_SETUP_ERROR;
    }
    (void)ble_svc_gap_device_name_set(network_name);

    const int pair_pin = CONFIG_LINQIAO_PAIR_GPIO;
    const int ota_pin = CONFIG_LINQIAO_OTA_INTERLOCK_GPIO;
    bool pair_ready = pair_pin != CONFIG_LINQIAO_STM_TX_GPIO &&
                      pair_pin != CONFIG_LINQIAO_STM_RX_GPIO &&
                      Network_InitInput(pair_pin);
    network_ota_gpio_ready = ota_pin != pair_pin &&
                             ota_pin != CONFIG_LINQIAO_STM_TX_GPIO &&
                             ota_pin != CONFIG_LINQIAO_STM_RX_GPIO &&
                             Network_InitInput(ota_pin);

    ble_hs_cfg.sync_cb = Network_OnBleSync;
    ble_hs_cfg.reset_cb = Network_OnBleReset;
    nimble_port_freertos_init(Network_RunBle);

    ESP_LOGI(network_tag, "AP ready: SSID=%s IP=192.168.4.1 BLE=%s", network_name, network_name);
    return xTaskCreate(Network_Run, "local_network", NETWORK_TASK_STACK,
                       pair_ready ? &network_config : NULL, tskIDLE_PRIORITY + 1, NULL) == pdPASS
               ? NETWORK_OK
               : NETWORK_SETUP_ERROR;
}
