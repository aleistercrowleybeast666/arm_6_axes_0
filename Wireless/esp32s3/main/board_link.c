#include "board_link.h"

#include <stddef.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "track_format.h"

#define BOARD_UART UART_NUM_1
#define BOARD_UART_BAUD 115200
#define BOARD_UART_RECEIVE_BUFFER 512
#define BOARD_TASK_STACK 3072
#define BOARD_REQUEST_INTERVAL_MS 250
#define BOARD_REPLY_TIMEOUT_MS 150
#define BOARD_STATUS_FRESH_US (900LL * 1000)
#define BOARD_MAGIC_0 0xa6
#define BOARD_MAGIC_1 0x43
#define BOARD_PROTOCOL_VERSION 1
#define BOARD_STATUS 1
#define BOARD_HEARTBEAT 2
#define BOARD_REPLY_BIT 0x80
#define BOARD_HEADER_SIZE 18
#define BOARD_CRC_SIZE 4
#define BOARD_REPLY_PAYLOAD 24
#define BOARD_REPLY_SIZE (BOARD_HEADER_SIZE + BOARD_CRC_SIZE + BOARD_REPLY_PAYLOAD)
#define BOARD_REQUEST_SIZE (BOARD_HEADER_SIZE + BOARD_CRC_SIZE)

static portMUX_TYPE board_lock = portMUX_INITIALIZER_UNLOCKED;
static BoardLinkStatus board_status;
static int64_t board_last_reply_us;

static uint32_t BoardLink_ReadU32(const uint8_t *data)
{
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
           ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

static void BoardLink_WriteU32(uint8_t *data, uint32_t value)
{
    for (size_t byte = 0; byte < sizeof(value); ++byte) {
        data[byte] = (uint8_t)(value >> (8 * byte));
    }
}

static bool BoardLink_IsReply(const uint8_t *reply, uint8_t command, uint32_t request_id)
{
    return reply[0] == BOARD_MAGIC_0 && reply[1] == BOARD_MAGIC_1 &&
           reply[2] == BOARD_PROTOCOL_VERSION && reply[3] == (command | BOARD_REPLY_BIT) &&
           reply[4] == BOARD_REPLY_PAYLOAD && reply[5] == 0 &&
           BoardLink_ReadU32(reply + 14) == request_id &&
           BoardLink_ReadU32(reply + BOARD_REPLY_SIZE - BOARD_CRC_SIZE) ==
               TrackCrc_Compute(reply, BOARD_REPLY_SIZE - BOARD_CRC_SIZE);
}

static bool BoardLink_Request(uint8_t command, const uint8_t session[8], uint32_t request_id,
                              uint8_t reply[BOARD_REPLY_SIZE])
{
    uint8_t request[BOARD_REQUEST_SIZE] = {BOARD_MAGIC_0, BOARD_MAGIC_1, BOARD_PROTOCOL_VERSION, command};
    memcpy(request + 6, session, 8);
    BoardLink_WriteU32(request + 14, request_id);
    BoardLink_WriteU32(request + BOARD_HEADER_SIZE, TrackCrc_Compute(request, BOARD_HEADER_SIZE));
    if (uart_write_bytes(BOARD_UART, request, sizeof(request)) != (int)sizeof(request)) {
        return false;
    }

    size_t used = 0;
    TickType_t started = xTaskGetTickCount();
    while (xTaskGetTickCount() - started < pdMS_TO_TICKS(BOARD_REPLY_TIMEOUT_MS)) {
        if (uart_read_bytes(BOARD_UART, reply + used, 1, pdMS_TO_TICKS(20)) != 1) {
            continue;
        }
        if (++used == BOARD_REPLY_SIZE) {
            if (BoardLink_IsReply(reply, command, request_id)) {
                return true;
            }
            memmove(reply, reply + 1, --used);
        }
    }
    return false;
}

static void BoardLink_SaveReply(const uint8_t reply[BOARD_REPLY_SIZE])
{
    const uint8_t *data = reply + BOARD_HEADER_SIZE;
    if (data[0] != 0) {
        return;
    }
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&board_lock);
    board_status.state = data[1];
    board_status.flags = data[2];
    board_status.model_id = BoardLink_ReadU32(data + 12);
    board_status.calibration_rev = BoardLink_ReadU32(data + 16);
    board_last_reply_us = now;
    portEXIT_CRITICAL(&board_lock);
}

static void BoardLink_Run(void *context)
{
    (void)context;
    const uint8_t empty_session[8] = {0};
    uint8_t session[8] = {0};
    uint8_t reply[BOARD_REPLY_SIZE];
    uint32_t request_id = 1;
    TickType_t next_tick = xTaskGetTickCount();
    for (;;) {
        const bool discover = memcmp(session, empty_session, sizeof(session)) == 0;
        const uint8_t command = discover ? BOARD_STATUS : BOARD_HEARTBEAT;
        if (request_id == 0) {
            request_id = 1;
        }
        if (BoardLink_Request(command, session, request_id++, reply) &&
            reply[BOARD_HEADER_SIZE] == 0 &&
            (discover || memcmp(session, reply + 6, sizeof(session)) == 0)) {
            memcpy(session, reply + 6, sizeof(session));
            BoardLink_SaveReply(reply);
        } else {
            memset(session, 0, sizeof(session));
        }
        vTaskDelayUntil(&next_tick, pdMS_TO_TICKS(BOARD_REQUEST_INTERVAL_MS));
    }
}

BoardLinkStatus BoardLink_GetStatus(void)
{
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&board_lock);
    BoardLinkStatus status = board_status;
    status.fresh = board_last_reply_us != 0 && now - board_last_reply_us < BOARD_STATUS_FRESH_US;
    portEXIT_CRITICAL(&board_lock);
    return status;
}

static bool BoardLink_PinsConfigured(int tx, int rx)
{
    return GPIO_IS_VALID_OUTPUT_GPIO(tx) && GPIO_IS_VALID_GPIO(rx) && tx != rx &&
           tx != CONFIG_LINQIAO_PAIR_GPIO && rx != CONFIG_LINQIAO_PAIR_GPIO &&
           tx != CONFIG_LINQIAO_OTA_INTERLOCK_GPIO && rx != CONFIG_LINQIAO_OTA_INTERLOCK_GPIO;
}

BoardLinkResult BoardLink_Init(void)
{
    const int tx = CONFIG_LINQIAO_STM_TX_GPIO;
    const int rx = CONFIG_LINQIAO_STM_RX_GPIO;
    if (!BoardLink_PinsConfigured(tx, rx)) {
        return BOARD_LINK_UNCONFIGURED;
    }
    const uart_config_t config = {
        .baud_rate = BOARD_UART_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT
    };
    if (uart_param_config(BOARD_UART, &config) != ESP_OK ||
        uart_set_pin(BOARD_UART, tx, rx, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK ||
        uart_driver_install(BOARD_UART, BOARD_UART_RECEIVE_BUFFER, 0, 0, NULL, 0) != ESP_OK) {
        return BOARD_LINK_ERROR;
    }
    if (xTaskCreate(BoardLink_Run, "stm_status", BOARD_TASK_STACK, NULL,
                    tskIDLE_PRIORITY + 1, NULL) != pdPASS) {
        uart_driver_delete(BOARD_UART);
        return BOARD_LINK_ERROR;
    }
    return BOARD_LINK_OK;
}
