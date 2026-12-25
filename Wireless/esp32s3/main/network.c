#include "network.h"

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "driver/gpio.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "host/ble_gap.h"
#include "host/ble_hs.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "sdkconfig.h"

#define NETWORK_PAIR_WINDOW_US (120LL * 1000 * 1000)
#define NETWORK_PAIR_DEBOUNCE_MS 80
#define NETWORK_TICK_MS 20
#define NETWORK_STA_RETRY_MS 3000
#define NETWORK_TASK_STACK 4096
#define NETWORK_AP_CONNECTIONS 2
#define NETWORK_AP_CHANNEL 1
#define NETWORK_BLE_INTERVAL 1600

static const DeviceConfig *network_config;
static char network_name[DEVICE_ID_MAX + sizeof("LQ-")];
static portMUX_TYPE network_lock = portMUX_INITIALIZER_UNLOCKED;
static int64_t network_pair_until_us;
static atomic_bool network_ble_ready;
static atomic_bool network_sta_waiting;
static uint8_t network_ble_addr_type;
static bool network_wifi_started;
static bool network_direct_on_boot;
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
    return Network_HasOtaInterlock() &&
           gpio_get_level(CONFIG_LINQIAO_OTA_INTERLOCK_GPIO) == 0;
}

static esp_err_t Network_SetWifi(bool direct)
{
    bool lan = network_config->sta_ssid[0] != '\0';
    wifi_mode_t mode = direct ? (lan ? WIFI_MODE_APSTA : WIFI_MODE_AP) :
                                (lan ? WIFI_MODE_STA : WIFI_MODE_NULL);
    if (mode == WIFI_MODE_NULL) {
        if (!network_wifi_started) {
            return ESP_OK;
        }
        esp_err_t status = esp_wifi_stop();
        if (status == ESP_OK) {
            network_wifi_started = false;
        }
        return status;
    }
    esp_err_t result = esp_wifi_set_mode(mode);
    if (result != ESP_OK) {
        return result;
    }
    if (lan) {
        wifi_config_t config = {0};
        memcpy(config.sta.ssid, network_config->sta_ssid, strlen(network_config->sta_ssid));
        memcpy(config.sta.password, network_config->sta_pass, strlen(network_config->sta_pass));
        config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
        result = esp_wifi_set_config(WIFI_IF_STA, &config);
        if (result != ESP_OK) {
            return result;
        }
    }
    if (direct) {
        wifi_config_t config = {0};
        config.ap.ssid_len = strlen(network_name);
        memcpy(config.ap.ssid, network_name, config.ap.ssid_len);
        memcpy(config.ap.password, network_config->ap_pass, strlen(network_config->ap_pass));
        config.ap.channel = NETWORK_AP_CHANNEL;
        config.ap.max_connection = NETWORK_AP_CONNECTIONS;
        config.ap.authmode = WIFI_AUTH_WPA2_WPA3_PSK;
        result = esp_wifi_set_config(WIFI_IF_AP, &config);
        if (result != ESP_OK) {
            return result;
        }
    }
    if (!network_wifi_started) {
        result = esp_wifi_start();
        if (result == ESP_OK) {
            network_wifi_started = true;
        }
    }
    return result;
}

static void Network_OnWifi(void *ignored, esp_event_base_t base, int32_t event, void *data)
{
    (void)ignored;
    (void)data;
    if (base == WIFI_EVENT) {
        if (event == WIFI_EVENT_STA_START || event == WIFI_EVENT_STA_DISCONNECTED) {
            atomic_store(&network_sta_waiting, true);
        } else if (event == WIFI_EVENT_STA_STOP || event == WIFI_EVENT_STA_CONNECTED) {
            atomic_store(&network_sta_waiting, false);
        }
    }
}

static void Network_OnBleSync(void)
{
    if (ble_hs_id_infer_auto(0, &network_ble_addr_type) == 0) {
        atomic_store(&network_ble_ready, true);
    }
}

static void Network_OnBleReset(int reason)
{
    (void)reason;
    atomic_store(&network_ble_ready, false);
}

static void Network_RunBle(void *ignored)
{
    (void)ignored;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

static void Network_UpdateAdvertisement(bool open)
{
    if (!atomic_load(&network_ble_ready) || (bool)ble_gap_adv_active() == open) {
        return;
    }
    if (!open) {
        ble_gap_adv_stop();
        return;
    }
    struct ble_hs_adv_fields fields = {
        .flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP,
        .name = (const uint8_t *)network_name,
        .name_len = strlen(network_name),
        .name_is_complete = 1
    };
    const struct ble_gap_adv_params params = {
        .conn_mode = BLE_GAP_CONN_MODE_NON,
        .disc_mode = BLE_GAP_DISC_MODE_GEN,
        .itvl_min = NETWORK_BLE_INTERVAL,
        .itvl_max = NETWORK_BLE_INTERVAL
    };
    if (ble_gap_adv_set_fields(&fields) == 0) {
        ble_gap_adv_start(network_ble_addr_type, NULL, BLE_HS_FOREVER, &params, NULL, NULL);
    }
}

static void Network_Run(void *input_ready)
{
    bool ready = input_ready != NULL;
    bool raw_pressed = ready && !gpio_get_level(CONFIG_LINQIAO_PAIR_GPIO);
    bool stable_pressed = raw_pressed;
    bool direct = network_direct_on_boot;
    TickType_t last_change = xTaskGetTickCount();
    TickType_t last_attempt = last_change - pdMS_TO_TICKS(NETWORK_STA_RETRY_MS);
    for (;;) {
        TickType_t now = xTaskGetTickCount();
        bool pressed = ready && !gpio_get_level(CONFIG_LINQIAO_PAIR_GPIO);
        if (pressed != raw_pressed) {
            raw_pressed = pressed;
            last_change = now;
        }
        if (pressed != stable_pressed && now - last_change >= pdMS_TO_TICKS(NETWORK_PAIR_DEBOUNCE_MS)) {
            stable_pressed = pressed;
            if (pressed && (direct || Network_SetWifi(true) == ESP_OK)) {
                direct = true;
                Network_SetPairDeadline(esp_timer_get_time() + NETWORK_PAIR_WINDOW_US);
            }
        }
        bool open = Network_IsPairingOpen();
        Network_UpdateAdvertisement(open || DeviceConfig_IsClaimed());
        if (direct && !open && !DeviceConfig_IsClaimed() && Network_SetWifi(false) == ESP_OK) {
            direct = false;
        }
        if (atomic_load(&network_sta_waiting) && now - last_attempt >= pdMS_TO_TICKS(NETWORK_STA_RETRY_MS)) {
            last_attempt = now;
            esp_wifi_connect();
        }
        vTaskDelay(pdMS_TO_TICKS(NETWORK_TICK_MS));
    }
}

NetworkResult Network_Init(const DeviceConfig *config)
{
    if (!config) {
        return NETWORK_SETUP_ERROR;
    }
    network_config = config;
    snprintf(network_name, sizeof(network_name), "LQ-%s", config->device_id);
    network_direct_on_boot = DeviceConfig_IsClaimed() && !config->sta_ssid[0];
    wifi_init_config_t wifi = WIFI_INIT_CONFIG_DEFAULT();
    if (esp_netif_init() != ESP_OK || esp_event_loop_create_default() != ESP_OK ||
        !esp_netif_create_default_wifi_sta() || !esp_netif_create_default_wifi_ap() ||
        esp_wifi_init(&wifi) != ESP_OK || esp_wifi_set_storage(WIFI_STORAGE_RAM) != ESP_OK ||
        esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, Network_OnWifi, NULL) != ESP_OK ||
        Network_SetWifi(network_direct_on_boot) != ESP_OK || nimble_port_init() != ESP_OK) {
        return NETWORK_SETUP_ERROR;
    }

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
    return xTaskCreate(Network_Run, "local_network", NETWORK_TASK_STACK,
                       pair_ready ? &network_config : NULL, tskIDLE_PRIORITY + 1, NULL) == pdPASS ?
           NETWORK_OK : NETWORK_SETUP_ERROR;
}
