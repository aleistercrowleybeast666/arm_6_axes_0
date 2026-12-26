#include "board_link.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#define BOARD_UART UART_NUM_1
#define BOARD_UART_BAUD 115200
#define BOARD_UART_RECEIVE_BUFFER 1024
#define BOARD_TASK_STACK 4096
#define BOARD_INTERVAL_MS 200
#define BOARD_TIMEOUT_MS 180
#define BOARD_OTA_ERASE_TIMEOUT_MS 6000
#define BOARD_OTA_WRITE_TIMEOUT_MS 500
#define BOARD_OTA_APPLY_TIMEOUT_MS 4000
#define BOARD_OTA_RETRIES 3U
#define BOARD_STATUS_FRESH_US 850000

static const char *const board_link_tag = "linqiao_link";
static portMUX_TYPE board_lock = portMUX_INITIALIZER_UNLOCKED;
static SemaphoreHandle_t board_uart_mutex;
static BoardLinkStatus board_status;
static int64_t last_reply_us;
static uint32_t request_id, heartbeat_owner, heartbeat_boot;

BoardLinkStatus BoardLink_GetStatus(void)
{
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&board_lock);
    BoardLinkStatus status = board_status;
    status.fresh = last_reply_us && now - last_reply_us < BOARD_STATUS_FRESH_US;
    portEXIT_CRITICAL(&board_lock);
    return status;
}

static BoardLinkResult BoardLink_TransferWithTimeout(MotionWireCommand command, uint32_t boot,
                                                     const uint8_t *payload, size_t length,
                                                     uint8_t *extra, size_t extra_length,
                                                     uint32_t timeout_ms, BoardLinkStatus *out)
{
    uint8_t frame[MOTION_WIRE_MAX_FRAME];
    if (length) memcpy(frame + MOTION_WIRE_HEADER, payload, length);
    size_t tx_size = MotionWire_Seal(frame, command, boot, ++request_id, length);
    uart_flush_input(BOARD_UART);
    TickType_t wait = pdMS_TO_TICKS(timeout_ms);
    if (uart_write_bytes(BOARD_UART, frame, tx_size) != (int)tx_size ||
        uart_read_bytes(BOARD_UART, frame, MOTION_WIRE_HEADER, wait) != MOTION_WIRE_HEADER)
        return BOARD_LINK_ERROR;
    size_t response_len = MotionWire_GetLength(frame);
    size_t tail = response_len + MOTION_WIRE_CRC;
    if (response_len < MOTION_WIRE_STATUS_BYTES || response_len > MOTION_WIRE_MAX_PAYLOAD ||
        uart_read_bytes(BOARD_UART, frame + MOTION_WIRE_HEADER, tail, pdMS_TO_TICKS(BOARD_TIMEOUT_MS)) != (int)tail ||
        !MotionWire_IsValid(frame, MOTION_WIRE_HEADER + tail) || frame[3] != (command | MOTION_WIRE_RESPONSE) ||
        MotionWire_ReadU32(frame + 10) != request_id) return BOARD_LINK_ERROR;
    uint32_t reply_boot = MotionWire_ReadU32(frame + 6);
    if (!reply_boot || (boot && boot != reply_boot)) return BOARD_LINK_ERROR;
    const uint8_t *data = frame + MOTION_WIRE_HEADER;
    BoardLinkStatus status = {
        .fresh = true, .boot = reply_boot, .result = data[0], .state = data[1], .flags = data[2],
        .motion_result = data[3], .count = MotionWire_ReadU32(data + 4), .file_bytes = MotionWire_ReadU32(data + 8),
        .model_id = MotionWire_ReadU32(data + 12), .owner = MotionWire_ReadU32(data + 16)
    };
    if (data[0] == MOTION_PROGRAM_OK && response_len != MOTION_WIRE_STATUS_BYTES + extra_length)
        return BOARD_LINK_ERROR;
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&board_lock);
    board_status = status;
    last_reply_us = now;
    portEXIT_CRITICAL(&board_lock);
    *out = status;
    if (data[0] != MOTION_PROGRAM_OK) return BOARD_LINK_REJECTED;
    if (extra_length) memcpy(extra, data + MOTION_WIRE_STATUS_BYTES, extra_length);
    return BOARD_LINK_OK;
}

static BoardLinkResult BoardLink_Transfer(MotionWireCommand command, uint32_t boot, const uint8_t *payload,
                                          size_t length, uint8_t *extra, size_t extra_length, BoardLinkStatus *out)
{
    bool slow = command == MOTION_WIRE_START || command == MOTION_WIRE_TEACH_START ||
                command == MOTION_WIRE_RETURN_INIT || command == MOTION_WIRE_MOVE_JOINTS ||
                command == MOTION_WIRE_COMMIT || command == MOTION_WIRE_TEACH_FINISH || command == MOTION_WIRE_STOP;
    return BoardLink_TransferWithTimeout(command, boot, payload, length, extra, extra_length,
                                         slow ? 2000U : BOARD_TIMEOUT_MS, out);
}

BoardLinkResult BoardLink_Exchange(MotionWireCommand command, uint32_t boot, const uint8_t *payload,
                                   size_t length, uint8_t *extra, size_t extra_length, BoardLinkStatus *out)
{
    if (!board_uart_mutex || !out || (length && !payload) || length > MOTION_WIRE_MAX_PAYLOAD ||
        (extra_length && !extra) || extra_length > MOTION_WIRE_CHUNK ||
        ((command == MOTION_WIRE_START || command == MOTION_WIRE_TEACH_START ||
          command == MOTION_WIRE_RETURN_INIT) && length != 4) ||
        (command == MOTION_WIRE_MOVE_JOINTS && length != MOTION_WIRE_MOVE_JOINTS_BYTES))
        return BOARD_LINK_ERROR;
    if (!xSemaphoreTake(board_uart_mutex, pdMS_TO_TICKS(BOARD_TIMEOUT_MS * 3))) return BOARD_LINK_ERROR;
    BoardLinkResult result = BoardLink_Transfer(command, boot, payload, length, extra, extra_length, out);
    if (result == BOARD_LINK_OK && (command == MOTION_WIRE_START || command == MOTION_WIRE_TEACH_START ||
        command == MOTION_WIRE_RETURN_INIT || command == MOTION_WIRE_MOVE_JOINTS)) {
        heartbeat_owner = out->owner;
        heartbeat_boot = out->boot;
    }
    xSemaphoreGive(board_uart_mutex);
    return result;
}

BoardLinkResult BoardLink_MoveManual(uint32_t boot, const uint8_t payload[MOTION_WIRE_MOVE_JOINTS_BYTES],
                                    BoardLinkStatus *out)
{
    if (!board_uart_mutex || !boot || !payload || !out ||
        !xSemaphoreTake(board_uart_mutex, pdMS_TO_TICKS(BOARD_TIMEOUT_MS)))
        return BOARD_LINK_ERROR;
    /* An unconfirmed command must not inherit the automatic board heartbeat. */
    BoardLinkResult result = BoardLink_Transfer(MOTION_WIRE_MOVE_JOINTS, boot, payload,
                                               MOTION_WIRE_MOVE_JOINTS_BYTES, NULL, 0, out);
    xSemaphoreGive(board_uart_mutex);
    return result;
}

BoardLinkResult BoardLink_FlashStm32(const esp_partition_t *partition, uint32_t image_bytes,
                                     uint32_t expected_crc)
{
    if (!board_uart_mutex || !partition || image_bytes == 0 || image_bytes > partition->size) {
        return BOARD_LINK_ERROR;
    }
    if (!xSemaphoreTake(board_uart_mutex, pdMS_TO_TICKS(3000))) {
        return BOARD_LINK_ERROR;
    }

    BoardLinkStatus stm = {0};
    uint8_t zero[4] = {0};
    BoardLinkResult result = BoardLink_TransferWithTimeout(
        MOTION_WIRE_STATUS, 0, zero, sizeof(zero), NULL, 0, BOARD_TIMEOUT_MS, &stm);
    if (result != BOARD_LINK_OK) {
        xSemaphoreGive(board_uart_mutex);
        return BOARD_LINK_ERROR;
    }
    if (!(stm.flags & MOTION_WIRE_OTA_STM) ||
        stm.state == MOTION_PROGRAM_PLAYING || stm.state == MOTION_PROGRAM_TEACHING) {
        xSemaphoreGive(board_uart_mutex);
        return BOARD_LINK_REJECTED;
    }

    uint32_t boot = stm.boot;
    uint8_t meta[8];
    MotionWire_WriteU32(meta, image_bytes);
    MotionWire_WriteU32(meta + 4, expected_crc);
    ESP_LOGI(board_link_tag, "Starting STM32 OTA: %lu bytes crc=0x%08lx",
             (unsigned long)image_bytes, (unsigned long)expected_crc);

    result = BoardLink_TransferWithTimeout(
        MOTION_WIRE_OTA_BEGIN, boot, meta, sizeof(meta), NULL, 0, BOARD_OTA_ERASE_TIMEOUT_MS, &stm);
    if (result != BOARD_LINK_OK) {
        xSemaphoreGive(board_uart_mutex);
        return result;
    }

    uint8_t payload[4 + MOTION_WIRE_CHUNK];
    for (uint32_t offset = 0; offset < image_bytes;) {
        uint32_t count = image_bytes - offset;
        if (count > MOTION_WIRE_CHUNK) count = MOTION_WIRE_CHUNK;
        MotionWire_WriteU32(payload, offset);
        if (esp_partition_read(partition, offset, payload + 4, count) != ESP_OK) {
            result = BOARD_LINK_ERROR;
            break;
        }
        result = BOARD_LINK_ERROR;
        for (unsigned attempt = 0; attempt < BOARD_OTA_RETRIES; ++attempt) {
            result = BoardLink_TransferWithTimeout(MOTION_WIRE_OTA_WRITE, boot, payload, 4 + count,
                                                   NULL, 0, BOARD_OTA_WRITE_TIMEOUT_MS, &stm);
            if (result == BOARD_LINK_OK || result == BOARD_LINK_REJECTED) {
                break;
            }
        }
        if (result != BOARD_LINK_OK) {
            break;
        }
        offset += count;
    }

    if (result == BOARD_LINK_OK) {
        result = BoardLink_TransferWithTimeout(MOTION_WIRE_OTA_APPLY, boot, meta, sizeof(meta),
                                               NULL, 0, BOARD_OTA_APPLY_TIMEOUT_MS, &stm);
    }

    if (result == BOARD_LINK_OK) {
        heartbeat_owner = 0;
        portENTER_CRITICAL(&board_lock);
        last_reply_us = 0;
        memset(&board_status, 0, sizeof(board_status));
        portEXIT_CRITICAL(&board_lock);
        ESP_LOGI(board_link_tag, "STM32 OTA applied; STM32 rebooting");
    }

    xSemaphoreGive(board_uart_mutex);
    return result;
}

static void BoardLink_Run(void *context)
{
    (void)context;
    uint32_t boot = 0;
    for (;;) {
        if (xSemaphoreTake(board_uart_mutex, pdMS_TO_TICKS(BOARD_INTERVAL_MS))) {
            uint8_t tag[4];
            BoardLinkStatus status;
            MotionWire_WriteU32(tag, boot == heartbeat_boot ? heartbeat_owner : 0);
            BoardLinkResult result = BoardLink_Transfer(MOTION_WIRE_STATUS, boot, tag, sizeof(tag), NULL, 0, &status);
            boot = result == BOARD_LINK_OK ? status.boot : 0;
            xSemaphoreGive(board_uart_mutex);
        }
        vTaskDelay(pdMS_TO_TICKS(BOARD_INTERVAL_MS));
    }
}

BoardLinkResult BoardLink_Init(void)
{
    int tx = CONFIG_LINQIAO_STM_TX_GPIO, rx = CONFIG_LINQIAO_STM_RX_GPIO;
    if (!GPIO_IS_VALID_OUTPUT_GPIO(tx) || !GPIO_IS_VALID_GPIO(rx) || tx == rx ||
        tx == CONFIG_LINQIAO_PAIR_GPIO || rx == CONFIG_LINQIAO_PAIR_GPIO ||
        tx == CONFIG_LINQIAO_OTA_INTERLOCK_GPIO || rx == CONFIG_LINQIAO_OTA_INTERLOCK_GPIO)
        return BOARD_LINK_UNCONFIGURED;
    const uart_config_t config = {
        .baud_rate = BOARD_UART_BAUD, .data_bits = UART_DATA_8_BITS, .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1, .flow_ctrl = UART_HW_FLOWCTRL_DISABLE, .source_clk = UART_SCLK_DEFAULT
    };
    if (uart_param_config(BOARD_UART, &config) != ESP_OK ||
        uart_set_pin(BOARD_UART, tx, rx, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK ||
        uart_driver_install(BOARD_UART, BOARD_UART_RECEIVE_BUFFER, 0, 0, NULL, 0) != ESP_OK)
        return BOARD_LINK_ERROR;
    board_uart_mutex = xSemaphoreCreateMutex();
    if (!board_uart_mutex || xTaskCreate(BoardLink_Run, "stm_link", BOARD_TASK_STACK, NULL,
                                        tskIDLE_PRIORITY + 1, NULL) != pdPASS) {
        if (board_uart_mutex) vSemaphoreDelete(board_uart_mutex);
        board_uart_mutex = NULL;
        uart_driver_delete(BOARD_UART);
        return BOARD_LINK_ERROR;
    }
    return BOARD_LINK_OK;
}
