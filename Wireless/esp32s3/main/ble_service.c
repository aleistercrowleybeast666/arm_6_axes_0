#include "ble_service.h"

#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mbedtls/constant_time.h"
#include "mbedtls/md.h"

#define SERVICE_NONCE_BYTES 12U
#define SERVICE_SECOND_US 1000000LL
#define SERVICE_PAIR_US (120LL * SERVICE_SECOND_US)
#define SERVICE_LIVE_US 700000LL
#define SERVICE_MAX_QUEUE_US 350000LL
#define SERVICE_ASSEMBLY_US 600000LL
#define SERVICE_SNAPSHOT_US 500000LL
#define SERVICE_INTERVAL_MS 120U
#define SERVICE_STACK_BYTES 6144U

typedef struct {
    uint16_t connection;
    uint32_t generation;
    int64_t pair_until, last_read, submitted, updated;
    bool connected, pending, running;
    int64_t staged_at;
    uint8_t staged;
    uint8_t from[BLE_REMOTE_BYTES], to[BLE_REMOTE_BYTES];
    char password[DEVICE_PASS_MAX + 1];
    uint8_t challenge[BLE_REMOTE_BYTES], command[BLE_REMOTE_BYTES], snapshot[BLE_REMOTE_BYTES];
} BleMailbox;

static BleMailbox mailbox;
static portMUX_TYPE service_lock = portMUX_INITIALIZER_UNLOCKED;
static TaskHandle_t service_task;

void BleService_Connect(uint16_t connection)
{
    portENTER_CRITICAL(&service_lock);
    mailbox = (BleMailbox){.generation = mailbox.generation + 1U, .connection = connection, .connected = true};
    portEXIT_CRITICAL(&service_lock);
    xTaskNotifyGive(service_task);
}

void BleService_Disconnect(void)
{
    portENTER_CRITICAL(&service_lock);
    mailbox = (BleMailbox){.generation = mailbox.generation + 1U};
    portEXIT_CRITICAL(&service_lock);
    xTaskNotifyGive(service_task);
}

uint32_t BleService_GetConnectionEpoch(void)
{
    portENTER_CRITICAL(&service_lock);
    uint32_t epoch = mailbox.connected ? mailbox.generation : 0;
    portEXIT_CRITICAL(&service_lock);
    return epoch;
}

void BleService_OpenWindow(uint32_t epoch, const DeviceConfig *config)
{
    if (!epoch || !config) return;
    uint8_t nonce[SERVICE_NONCE_BYTES];
    esp_fill_random(nonce, sizeof(nonce));
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&service_lock);
    /* Require one continuous connection from press to release. A new window
     * has a different nonce, including after the client stops polling. */
    if (mailbox.connected && epoch == mailbox.generation && now >= mailbox.pair_until &&
        !mailbox.running && !mailbox.pending && !(mailbox.snapshot[1] & BLE_REMOTE_OWNED)) {
        memcpy(mailbox.challenge, nonce, sizeof(nonce));
        ++mailbox.generation;
        mailbox.staged = 0;
        memcpy(mailbox.password, config->ota_pass, sizeof(mailbox.password));
        mailbox.pair_until = now + SERVICE_PAIR_US;
    }
    portEXIT_CRITICAL(&service_lock);
    xTaskNotifyGive(service_task);
}

void BleService_CloseWindow(void)
{
    portENTER_CRITICAL(&service_lock);
    mailbox.pair_until = 0;
    mailbox.staged = 0;
    memset(mailbox.password, 0, sizeof(mailbox.password));
    portEXIT_CRITICAL(&service_lock);
    xTaskNotifyGive(service_task);
}

static bool BleService_HasReader(int64_t now)
{
    return mailbox.connected && mailbox.last_read && now - mailbox.last_read < SERVICE_LIVE_US;
}

bool BleService_IsCurrent(uint32_t generation)
{
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&service_lock);
    bool current = generation == mailbox.generation && BleService_HasReader(now) && now < mailbox.pair_until &&
                   !(mailbox.pending && mailbox.command[1] == BLE_REMOTE_STOP);
    portEXIT_CRITICAL(&service_lock);
    return current;
}

BleServiceResult BleService_Read(uint16_t connection, bool challenge, uint8_t value[BLE_REMOTE_BYTES])
{
    int64_t now = esp_timer_get_time();
    BoardLinkStatus stm = BoardLink_GetStatus();
    bool wake = false;
    portENTER_CRITICAL(&service_lock);
    if (!mailbox.connected || connection != mailbox.connection) {
        portEXIT_CRITICAL(&service_lock);
        return BLE_SERVICE_UNAVAILABLE;
    }
    if (challenge) {
        MotionWire_WriteU32(mailbox.challenge + SERVICE_NONCE_BYTES, stm.fresh ? stm.boot : 0);
        MotionWire_WriteU32(mailbox.challenge + SERVICE_NONCE_BYTES + 4, stm.fresh ? stm.model_id : 0);
        memcpy(value, mailbox.challenge, BLE_REMOTE_BYTES);
    } else {
        wake = !BleService_HasReader(now);
        if (wake && mailbox.last_read) mailbox.pair_until = 0;
        mailbox.last_read = now;
        memcpy(value, mailbox.snapshot, BLE_REMOTE_BYTES);
        if (!mailbox.updated || now - mailbox.updated >= SERVICE_SNAPSHOT_US || !stm.fresh || wake) {
            /* A stuck UART task must never present an old sample as current. */
            value[0] = BLE_REMOTE_VERSION;
            value[1] &= BLE_REMOTE_OWNED;
            memset(value + 8, 0, BLE_REMOTE_BYTES - 8);
        }
    }
    portEXIT_CRITICAL(&service_lock);
    if (wake) xTaskNotifyGive(service_task);
    return BLE_SERVICE_OK;
}

BleServiceResult BleService_Submit(uint16_t connection, const uint8_t value[BLE_REMOTE_BYTES])
{
    if (value[0] != BLE_REMOTE_VERSION || !MotionWire_ReadU16(value + 2)) return BLE_SERVICE_INVALID;
    int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&service_lock);
    BleServiceResult result = BLE_SERVICE_OK;
    bool wake = false;
    uint8_t op = value[1];
    if (!mailbox.connected || mailbox.connection != connection) {
        result = BLE_SERVICE_UNAVAILABLE;
    } else if ((mailbox.pending || mailbox.running) && op != BLE_REMOTE_STOP) {
        result = BLE_SERVICE_BUSY;
    } else if (op == BLE_REMOTE_FROM || op == BLE_REMOTE_TO || op == BLE_REMOTE_POINT) {
        /* The first two writes have no side effects on control or ownership.
         * Only the final authenticated command can reach the worker. */
        uint8_t flags = mailbox.snapshot[1];
        if (!BleService_HasReader(now) || now >= mailbox.pair_until ||
            !(flags & BLE_REMOTE_CLAIMED) || !(flags & BLE_REMOTE_VALID) ||
            (flags & BLE_REMOTE_OWNED) || now - mailbox.updated >= SERVICE_SNAPSHOT_US) {
            mailbox.staged = 0;
            result = BLE_SERVICE_UNAVAILABLE;
        } else if (op == BLE_REMOTE_FROM) {
            mailbox.staged_at = now;
            mailbox.staged = BLE_REMOTE_FROM;
            memcpy(mailbox.from, value, BLE_REMOTE_BYTES);
        } else if (mailbox.staged != (op == BLE_REMOTE_TO ? BLE_REMOTE_FROM : BLE_REMOTE_TO) ||
                   now - mailbox.staged_at >= SERVICE_ASSEMBLY_US ||
                   MotionWire_ReadU16(mailbox.from + 2) != MotionWire_ReadU16(value + 2)) {
            mailbox.staged = 0;
            result = BLE_SERVICE_INVALID;
        } else if (op == BLE_REMOTE_TO) {
            mailbox.staged = BLE_REMOTE_TO;
            memcpy(mailbox.to, value, BLE_REMOTE_BYTES);
        } else {
            wake = true;
        }
    } else {
        wake = true;
    }
    if (wake) {
        mailbox.staged = 0;
        /* At most one request. A Stop supersedes any queued move. */
        memcpy(mailbox.command, value, BLE_REMOTE_BYTES);
        mailbox.pending = true;
        mailbox.submitted = now;
    }
    portEXIT_CRITICAL(&service_lock);
    if (wake) xTaskNotifyGive(service_task);
    return result;
}

static bool BleService_Verify(const char *password, const uint8_t *challenge, const uint8_t *command,
                              const BleRemoteInput *input)
{
    uint8_t data[3U * BLE_REMOTE_BYTES + BLE_REMOTE_HEADER], mac[32];
    size_t size = BLE_REMOTE_BYTES + BLE_REMOTE_HEADER;
    memcpy(data, challenge, BLE_REMOTE_BYTES);
    memcpy(data + BLE_REMOTE_BYTES, command, BLE_REMOTE_HEADER);
    if (command[1] == BLE_REMOTE_POINT) {
        memcpy(data + size, input->from, BLE_REMOTE_BYTES);
        memcpy(data + size + BLE_REMOTE_BYTES, input->to, BLE_REMOTE_BYTES);
        size += 2U * BLE_REMOTE_BYTES;
    }
    const mbedtls_md_info_t *md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    size_t length = strlen(password);
    return md && length >= DEVICE_PASS_MIN &&
           mbedtls_md_hmac(md, (const uint8_t *)password, length, data, size, mac) == 0 &&
           mbedtls_ct_memcmp(mac, command + BLE_REMOTE_HEADER, BLE_REMOTE_BYTES - BLE_REMOTE_HEADER) == 0;
}

static void BleService_Run(void *arg)
{
    (void)arg;
    BleRemote remote = {0};
    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(SERVICE_INTERVAL_MS));
        int64_t now = esp_timer_get_time();
        BleRemoteInput input = {0};
        char password[DEVICE_PASS_MAX + 1];
        uint8_t command[BLE_REMOTE_BYTES], challenge[BLE_REMOTE_BYTES], snapshot[BLE_REMOTE_BYTES];
        portENTER_CRITICAL(&service_lock);
        input.generation = mailbox.generation;
        input.live = BleService_HasReader(now);
        if (now < mailbox.pair_until)
            input.seconds = (uint8_t)((mailbox.pair_until - now + SERVICE_SECOND_US - 1) / SERVICE_SECOND_US);
        if (mailbox.pending) {
            input.received = true;
            mailbox.running = true;
            mailbox.pending = false;
            if (now - mailbox.submitted > SERVICE_MAX_QUEUE_US) input.live = false;
            memcpy(command, mailbox.command, sizeof(command));
            if (command[1] == BLE_REMOTE_POINT) {
                memcpy(input.from, mailbox.from, BLE_REMOTE_BYTES);
                memcpy(input.to, mailbox.to, BLE_REMOTE_BYTES);
            }
            memcpy(challenge, mailbox.challenge, sizeof(challenge));
            memcpy(password, mailbox.password, sizeof(password));
        }
        portEXIT_CRITICAL(&service_lock);
        if (!input.live && !input.received && !remote.owner && !remote.claimed &&
            remote.generation == input.generation) continue;
        if (input.received) {
            memcpy(input.command, command, sizeof(input.command));
            input.signed_boot = MotionWire_ReadU32(challenge + SERVICE_NONCE_BYTES);
            input.verified = BleService_Verify(password, challenge, command, &input);
        }
        BleRemote_Poll(&remote, &input, snapshot);
        portENTER_CRITICAL(&service_lock);
        if (input.generation == mailbox.generation) {
            memcpy(mailbox.snapshot, snapshot, sizeof(snapshot));
            mailbox.updated = now;
            mailbox.running = false;
        }
        portEXIT_CRITICAL(&service_lock);
    }
}

BleServiceResult BleService_Init(void)
{
    if (service_task) return BLE_SERVICE_INVALID;
    return xTaskCreate(BleService_Run, "ble_manual", SERVICE_STACK_BYTES, NULL,
                       tskIDLE_PRIORITY + 2, &service_task) == pdPASS ? BLE_SERVICE_OK : BLE_SERVICE_UNAVAILABLE;
}
