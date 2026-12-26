#include "action_control.h"
#include "api.h"
#include "ble_service.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/task.h"
#include <assert.h>
#include <stdlib.h>

#define TEST_CONN 7U
static TaskHandle_t worker;
static int64_t now_us = 1000000;
static bool reserved;
static unsigned moves, stops;
static BoardLinkStatus stm = {.fresh = true, .boot = 0x04030201U, .model_id = 0x4425ba64U,
                              .flags = MOTION_WIRE_EXECUTE};
static const DeviceConfig config = {.ota_pass = "test-key"};
/* BLE v1 client vectors, little endian, 12-byte HMAC-SHA256 tag. */
static const uint8_t claim[20] = {1,1,1,0,0,0,0,0,0x76,0x1e,0x20,0x3a,0x7e,0xed,0xfc,0xda,0xd6,0xd1,0x8e,0xb4};
static const uint8_t step[20]  = {1,2,2,0,0,0,50,0,0x43,0xbe,0x77,0x5a,0x66,0xcb,0x99,0xd2,0x41,0xa8,0x59,0x50};
static const uint8_t stop[20]  = {1,4,3,0,0,0,0,0,0x57,0x16,0x78,0xea,0x4e,0xf6,0x12,0x1f,0x03,0x4b,0x60,0x34};
static const uint8_t next[20]  = {1,2,4,0,0,0,50,0,0x09,0xaa,0x52,0x9a,0x31,0x72,0x91,0xb0,0x7b,0xf3,0xab,0xe4};

static const uint8_t point_from[20] = {1,129,4,0,0,0,172,13,0,0,0,0,0,0,0,0,0,0,0,0};
static const uint8_t point_to[20] = {1,130,4,0,50,0,172,13,0,0,0,0,0,0,0,0,0,0,0,0};
static const uint8_t point_commit[20] = {1,5,4,0,0,0,0,0,242,62,85,226,173,224,23,65,168,191,17,254};

int64_t esp_timer_get_time(void) { return now_us; }
void esp_fill_random(void *dst, size_t size)
{
    static unsigned nonce;
    memset(dst, (int)++nonce, size);
}
int xTaskCreate(TaskHandle_t task, const char *name, unsigned stack, void *arg, int priority, TaskHandle_t *out)
{
    assert(task && name && stack && !arg && priority > 0 && out);
    worker = *out = task;
    return pdPASS;
}
void xTaskNotifyGive(TaskHandle_t task) { assert(task == worker); }
bool Api_TryAcquireControl(void) { assert(!reserved); reserved = true; return true; }
void Api_ReleaseControl(void) { assert(reserved); reserved = false; }
bool ActionControl_IsReserved(const char *action) { assert(!action); return false; }
bool Transfer_HasPendingUpload(void) { return false; }
BoardLinkStatus BoardLink_GetStatus(void) { return stm; }

BoardLinkResult BoardLink_MoveManual(uint32_t boot, const uint8_t payload[MOTION_WIRE_MOVE_JOINTS_BYTES],
                                    BoardLinkStatus *out)
{
    assert(boot == stm.boot && reserved && MotionWire_ReadU32(payload) == stm.owner + 1U);
    assert(MotionWire_ReadS16(payload + 4) == 50 && MotionWire_ReadU16(payload + 16) == 10);
    ++moves;
    ++stm.owner;
    stm.state = MOTION_PROGRAM_PLAYING;
    *out = stm;
    return BOARD_LINK_OK;
}

BoardLinkResult BoardLink_Exchange(MotionWireCommand cmd, uint32_t boot, const uint8_t *payload,
                                   size_t length, uint8_t *extra, size_t extra_len, BoardLinkStatus *out)
{
    assert(boot == stm.boot);
    if (cmd == MOTION_WIRE_GET_JOINTS) {
        assert(!length && extra_len == MOTION_WIRE_TELEMETRY_BYTES);
        memset(extra, 0, extra_len);
        MotionWire_WriteS16(extra + 2, 3500);
    } else {
        assert(length == 4 && MotionWire_ReadU32(payload) == stm.owner);
        if (cmd == MOTION_WIRE_STOP) {
            ++stops;
            stm.state = MOTION_PROGRAM_IDLE;
        } else assert(cmd == MOTION_WIRE_STATUS);
    }
    *out = stm;
    return BOARD_LINK_OK;
}

/* Drive one deterministic worker iteration per fake notification. */
uint32_t ulTaskNotifyTake(int clear, unsigned timeout_ms)
{
    static unsigned phase;
    static uint32_t old_epoch;
    uint8_t value[20] = {0};
    assert(clear == pdTRUE && timeout_ms <= 200);
    now_us += 100000;
    switch (phase++) {
    case 0:
        BleService_Connect(TEST_CONN);
        old_epoch = BleService_GetConnectionEpoch();
        assert(BleService_Read(TEST_CONN + 1, false, value) == BLE_SERVICE_UNAVAILABLE);
        assert(BleService_Read(TEST_CONN, false, value) == BLE_SERVICE_OK && !(value[1] & BLE_REMOTE_VALID));
        BleService_OpenWindow(old_epoch, &config);
        break;
    case 1:
        assert(BleService_Read(TEST_CONN, false, value) == BLE_SERVICE_OK);
        assert(value[7] == 120 && (value[1] & BLE_REMOTE_VALID) && MotionWire_ReadS16(value + 10) == 3500);
        assert(BleService_Read(TEST_CONN, true, value) == BLE_SERVICE_OK);
        assert(value[0] == 1 && MotionWire_ReadU32(value + 12) == stm.boot && MotionWire_ReadU32(value + 16) == stm.model_id);
        memcpy(value, claim, sizeof(value));
        value[12] ^= 1;
        assert(BleService_Submit(TEST_CONN, value) == BLE_SERVICE_OK);
        break;
    case 2:
        assert(BleService_Read(TEST_CONN, false, value) == BLE_SERVICE_OK && value[6] == BLE_REMOTE_AUTH && !reserved);
        assert(BleService_Submit(TEST_CONN, point_from) == BLE_SERVICE_UNAVAILABLE);
        assert(BleService_Submit(TEST_CONN, claim) == BLE_SERVICE_OK);
        assert(BleService_Submit(TEST_CONN, step) == BLE_SERVICE_BUSY);
        break;
    case 3:
        assert(BleService_Read(TEST_CONN, false, value) == BLE_SERVICE_OK && (value[1] & BLE_REMOTE_CLAIMED));
        assert(BleService_Submit(TEST_CONN, point_from) == BLE_SERVICE_OK);
        assert(reserved && BleService_Submit(TEST_CONN, step) == BLE_SERVICE_OK);
        assert(BleService_Submit(TEST_CONN, stop) == BLE_SERVICE_OK);
        break;
    case 4:
        assert(!moves && BleService_Read(TEST_CONN, false, value) == BLE_SERVICE_OK && value[4] == 3);
        assert(BleService_Submit(TEST_CONN, point_to) == BLE_SERVICE_INVALID);
        assert(BleService_Submit(TEST_CONN, point_from) == BLE_SERVICE_OK);
        assert(BleService_Submit(TEST_CONN, point_commit) == BLE_SERVICE_INVALID);
        assert(BleService_Submit(TEST_CONN, point_from) == BLE_SERVICE_OK);
        memcpy(value, point_to, sizeof(value));
        ++value[2];
        assert(BleService_Submit(TEST_CONN, value) == BLE_SERVICE_INVALID);
        assert(BleService_Submit(TEST_CONN, point_from) == BLE_SERVICE_OK);
        memcpy(value, point_to, sizeof(value));
        ++value[4];
        assert(BleService_Submit(TEST_CONN, value) == BLE_SERVICE_OK);
        assert(BleService_Submit(TEST_CONN, point_commit) == BLE_SERVICE_OK);
        assert(BleService_Submit(TEST_CONN, next) == BLE_SERVICE_BUSY);
        break;
    case 5:
        assert(!moves && BleService_Read(TEST_CONN, false, value) == BLE_SERVICE_OK && value[6] == BLE_REMOTE_AUTH);
        assert(BleService_Submit(TEST_CONN, point_from) == BLE_SERVICE_OK);
        break;
    case 6:
        now_us += 210000;
        assert(BleService_Read(TEST_CONN, false, value) == BLE_SERVICE_OK);
        break;
    case 7:
        now_us += 200000;
        assert(BleService_Read(TEST_CONN, false, value) == BLE_SERVICE_OK);
        assert(BleService_Submit(TEST_CONN, point_to) == BLE_SERVICE_INVALID);
        assert(!moves && BleService_Submit(TEST_CONN, point_from) == BLE_SERVICE_OK);
        assert(BleService_Submit(TEST_CONN, point_to) == BLE_SERVICE_OK);
        assert(BleService_Submit(TEST_CONN, point_commit) == BLE_SERVICE_OK);
        break;
    case 8:
        assert(moves == 1 && BleService_Read(TEST_CONN, false, value) == BLE_SERVICE_OK && (value[1] & BLE_REMOTE_OWNED));
        assert(BleService_Submit(TEST_CONN, point_from) == BLE_SERVICE_UNAVAILABLE);
        now_us += 800000;
        assert(BleService_Read(TEST_CONN, false, value) == BLE_SERVICE_OK && !(value[1] & BLE_REMOTE_VALID));
        break;
    case 9:
        assert(stops == 1 && !reserved);
        BleService_Disconnect();
        BleService_Connect(TEST_CONN);
        BleService_OpenWindow(old_epoch, &config);
        assert(BleService_Read(TEST_CONN, false, value) == BLE_SERVICE_OK);
        break;
    case 10:
        assert(BleService_Read(TEST_CONN, false, value) == BLE_SERVICE_OK && value[7] == 0);
        BleService_OpenWindow(BleService_GetConnectionEpoch(), &config);
        assert(BleService_Read(TEST_CONN, true, value) == BLE_SERVICE_OK && value[0] != 1);
        assert(BleService_Submit(TEST_CONN, claim) == BLE_SERVICE_OK);
        break;
    case 11:
        assert(BleService_Read(TEST_CONN, false, value) == BLE_SERVICE_OK && value[6] == BLE_REMOTE_AUTH && !reserved);
        assert(moves == 1 && stops == 1);
        exit(EXIT_SUCCESS);
    default:
        abort();
    }
    return 1;
}

int main(void)
{
    assert(BleService_Init() == BLE_SERVICE_OK && worker);
    worker(NULL);
    return EXIT_FAILURE;
}
