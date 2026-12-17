#include <stdbool.h>

#include "api.h"
#include "board_link.h"
#include "device_config.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "network.h"
#include "transfer.h"

static const char *const main_tag = "linqiao_wireless";
static DeviceConfig main_config;

static bool Main_IsPendingVerification(void)
{
    const esp_partition_t *running = esp_ota_get_running_partition();
    esp_ota_img_states_t state;
    return running && esp_ota_get_state_partition(running, &state) == ESP_OK &&
           state == ESP_OTA_IMG_PENDING_VERIFY;
}

static void Main_RollBack(const char *reason)
{
    ESP_LOGE(main_tag, "%s", reason);
    if (Main_IsPendingVerification()) {
        esp_err_t result = esp_ota_mark_app_invalid_rollback_and_reboot();
        ESP_LOGE(main_tag, "Rollback request failed (%s)", esp_err_to_name(result));
    }
}

void app_main(void)
{
    if (DeviceConfig_Load(&main_config) != DEVICE_CONFIG_OK || Transfer_Init() != TRANSFER_OK) {
        Main_RollBack("Factory identity or storage is unavailable");
        return;
    }

    if (Network_Init(&main_config) != NETWORK_OK) {
        Main_RollBack("Radio initialization failed");
        return;
    }

    if (Main_IsPendingVerification() &&
        (!Transfer_SignedEspEnabled() || !Network_IsOtaInterlocked())) {
        Main_RollBack("Verified OTA profile or motion interlock feedback is unavailable");
        return;
    }

    if (BoardLink_Init() == BOARD_LINK_ERROR) {
        ESP_LOGW(main_tag, "STM32 control link setup failed");
    }

    if (Api_Init(&main_config) != API_OK) {
        Main_RollBack("HTTPS could not start");
        return;
    }

    if (Main_IsPendingVerification()) {
        if (!Network_IsOtaInterlocked() || esp_ota_mark_app_valid_cancel_rollback() != ESP_OK) {
            Main_RollBack("OTA health check or confirmation failed");
            return;
        }
        ESP_LOGI(main_tag, "Running ESP app confirmed");
    }

}
