#include "transfer.h"

#include <string.h>

#include "board_link.h"
#include "device_config.h"
#include "esp_app_desc.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "mbedtls/sha256.h"
#include "nvs.h"
#include "sdkconfig.h"
#include "track_format.h"

#define TRANSFER_FLASH_SECTOR 4096U
#define TRANSFER_ACTION_SLOT_SIZE 0x40000U
#define TRANSFER_ACTION_SLOTS (TRANSFER_ACTION_CAPACITY + 1U)
#define TRANSFER_METADATA_VERSION 1U
#define TRANSFER_IDLE_US (300LL * 1000 * 1000)
#define TRANSFER_CATALOG_KEY "action_idx"
#define TRANSFER_ESP_KEY "esp_stage"
#define TRANSFER_STM_KEY "stm_stage"
#define TRANSFER_STM_SRAM_MIN 0x20000400UL
#define TRANSFER_STM_SRAM_MAX 0x20020000UL
#define TRANSFER_STM_RESET_MIN 0x08008100UL
#define TRANSFER_STM_RESET_MAX 0x0803FFFFUL

typedef struct {
    TransferSpec spec;
    uint8_t slot;
} TransferAction;

typedef struct {
    uint32_t version;
    uint32_t count;
    TransferAction entries[TRANSFER_ACTION_CAPACITY];
} TransferCatalog;

typedef struct {
    uint32_t version;
    TransferSpec spec;
    esp_partition_subtype_t partition_subtype;
} TransferStage;

typedef struct {
    TransferSpec spec;
    TransferOffset offset;
    const esp_partition_t *partition;
    esp_ota_handle_t ota;
    uint32_t base;
    int64_t last_activity;
    bool active;
    bool committed;
    bool esp_handle_valid;
} TransferUpload;

static nvs_handle_t transfer_nvs;
static const esp_partition_t *transfer_actions;
static const esp_partition_t *transfer_stm;
static TransferUpload transfer_upload;
static TransferCatalog transfer_catalog;

bool Transfer_SignedEspEnabled(void)
{
    /* Simplified password-based OTA works directly with standard A/B partitions. */
    return esp_ota_get_next_update_partition(NULL) != NULL;
}

bool Transfer_ValidStm32Header(const uint8_t header[8])
{
    if (!header) {
        return false;
    }
    uint32_t initial_sp = MotionWire_ReadU32(header);
    uint32_t reset_vec = MotionWire_ReadU32(header + 4);
    if ((initial_sp & 7UL) != 0UL || initial_sp < TRANSFER_STM_SRAM_MIN ||
        initial_sp > TRANSFER_STM_SRAM_MAX) {
        return false;
    }
    if ((reset_vec & 1UL) == 0UL) {
        return false;
    }
    uint32_t reset_addr = reset_vec & ~1UL;
    return reset_addr >= TRANSFER_STM_RESET_MIN && reset_addr <= TRANSFER_STM_RESET_MAX;
}

static const char transfer_hex[] = "0123456789abcdef";

static void Transfer_FormatHex(const uint8_t *data, size_t length, char *hex)
{
    for (size_t index = 0; index < length; ++index) {
        hex[2 * index] = transfer_hex[data[index] >> 4];
        hex[2 * index + 1] = transfer_hex[data[index] & 15];
    }
    hex[2 * length] = '\0';
}

void Transfer_FormatDigest(const uint8_t digest[TRANSFER_SHA_BYTES],
                           char hex[TRANSFER_SHA_HEX + 1])
{
    Transfer_FormatHex(digest, TRANSFER_SHA_BYTES, hex);
}

bool Transfer_ParseDigest(const char *hex, uint8_t digest[TRANSFER_SHA_BYTES])
{
    if (!hex || strlen(hex) != TRANSFER_SHA_HEX) {
        return false;
    }
    for (size_t index = 0; index < TRANSFER_SHA_BYTES; ++index) {
        const char *high = strchr(transfer_hex, hex[2 * index]);
        const char *low = strchr(transfer_hex, hex[2 * index + 1]);
        if (!high || !low) {
            return false;
        }
        digest[index] = (uint8_t)(((high - transfer_hex) << 4) | (low - transfer_hex));
    }
    return true;
}

static bool Transfer_ValidSpec(const TransferSpec *spec)
{
    const char *id_alphabet = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_";
    size_t name_length = spec ? strnlen(spec->name, sizeof(spec->name)) : 0;
    bool track_file = spec && name_length < sizeof(spec->name) && name_length >= sizeof(".bin") &&
                      strcmp(spec->name + name_length - (sizeof(".bin") - 1), ".bin") == 0;
    return spec && spec->kind >= TRANSFER_ACTION && spec->kind <= TRANSFER_STM &&
           spec->size && spec->id[0] && spec->name[0] &&
           memchr(spec->id, '\0', sizeof(spec->id)) &&
           memchr(spec->name, '\0', sizeof(spec->name)) &&
           strspn(spec->id, id_alphabet) == strlen(spec->id) &&
           (spec->kind != TRANSFER_ACTION ||
            (track_file && spec->model_id != 0 &&
             spec->size >= TRACK_HEADER_BYTES + 2U * TRACK_SAMPLE_BYTES &&
             spec->size <= TRACK_HEADER_BYTES + TRACK_MAX_SAMPLES * TRACK_SAMPLE_BYTES));
}

static bool Transfer_ValidCatalog(const TransferCatalog *catalog)
{
    if (catalog->version != TRANSFER_METADATA_VERSION || catalog->count > TRANSFER_ACTION_CAPACITY) {
        return false;
    }
    uint32_t used = 0;
    for (size_t index = 0; index < catalog->count; ++index) {
        const TransferAction *action = &catalog->entries[index];
        if (!Transfer_ValidSpec(&action->spec) || action->spec.kind != TRANSFER_ACTION ||
            action->spec.size > TRANSFER_ACTION_SLOT_SIZE || action->slot >= TRANSFER_ACTION_SLOTS ||
            (used & (1U << action->slot))) {
            return false;
        }
        used |= 1U << action->slot;
    }
    return true;
}

TransferResult Transfer_Init(void)
{
    transfer_actions = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "actions");
    transfer_stm = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "stmstage");
    if (!transfer_actions || !transfer_stm ||
        transfer_actions->size < TRANSFER_ACTION_SLOT_SIZE * TRANSFER_ACTION_SLOTS ||
        nvs_open(DEVICE_NVS_NAMESPACE, NVS_READWRITE, &transfer_nvs) != ESP_OK) {
        return TRANSFER_STORAGE_ERROR;
    }
    size_t size = sizeof(transfer_catalog);
    esp_err_t result = nvs_get_blob(transfer_nvs, TRANSFER_CATALOG_KEY, &transfer_catalog, &size);
    if (result == ESP_ERR_NVS_NOT_FOUND) {
        transfer_catalog.version = TRANSFER_METADATA_VERSION;
    } else if (result != ESP_OK || size != sizeof(transfer_catalog) ||
               !Transfer_ValidCatalog(&transfer_catalog)) {
        return TRANSFER_STORAGE_ERROR;
    }
    return TRANSFER_OK;
}

size_t Transfer_GetActions(TransferSpec actions[TRANSFER_ACTION_CAPACITY])
{
    for (size_t index = 0; index < transfer_catalog.count; ++index) {
        actions[index] = transfer_catalog.entries[index].spec;
    }
    return transfer_catalog.count;
}

static size_t Transfer_FindAction(const char *id)
{
    for (size_t index = 0; index < transfer_catalog.count; ++index) {
        if (strcmp(transfer_catalog.entries[index].spec.id, id) == 0) {
            return index;
        }
    }
    return transfer_catalog.count;
}

TransferResult Transfer_GetAction(const char *id, TransferSpec *out)
{
    if (!id || !out) return TRANSFER_BAD_ARGUMENT;
    size_t index = Transfer_FindAction(id);
    if (index == transfer_catalog.count) return TRANSFER_MISSING;
    *out = transfer_catalog.entries[index].spec;
    return TRANSFER_OK;
}

TransferResult Transfer_ReadAction(const char *id, uint32_t offset, uint8_t *data, size_t length)
{
    if (!id || !data || !length) return TRANSFER_BAD_ARGUMENT;
    size_t index = Transfer_FindAction(id);
    if (index == transfer_catalog.count) return TRANSFER_MISSING;
    const TransferAction *action = &transfer_catalog.entries[index];
    if (offset > action->spec.size || length > action->spec.size - offset) return TRANSFER_OFFSET;
    uint32_t base = action->slot * TRANSFER_ACTION_SLOT_SIZE;
    return esp_partition_read(transfer_actions, base + offset, data, length) == ESP_OK ?
           TRANSFER_OK : TRANSFER_STORAGE_ERROR;
}

static uint32_t Transfer_FindSpareBase(void)
{
    uint32_t used = 0;
    for (size_t index = 0; index < transfer_catalog.count; ++index) {
        used |= 1U << transfer_catalog.entries[index].slot;
    }
    uint32_t slot = 0;
    while (used & (1U << slot)) {
        ++slot;
    }
    return slot * TRANSFER_ACTION_SLOT_SIZE;
}

static bool Transfer_SameSpec(const TransferSpec *left, const TransferSpec *right)
{
    return left->kind == right->kind && left->size == right->size &&
           left->model_id == right->model_id && strcmp(left->id, right->id) == 0 &&
           strcmp(left->name, right->name) == 0 &&
           memcmp(left->digest, right->digest, TRANSFER_SHA_BYTES) == 0;
}

static void Transfer_ResetUpload(void)
{
    if (transfer_upload.esp_handle_valid) {
        esp_ota_abort(transfer_upload.ota);
    }
    memset(&transfer_upload, 0, sizeof(transfer_upload));
}

static void Transfer_Expire(void)
{
    if (transfer_upload.active && esp_timer_get_time() - transfer_upload.last_activity > TRANSFER_IDLE_US) {
        Transfer_ResetUpload();
    }
}

bool Transfer_HasPendingUpload(void)
{
    Transfer_Expire();
    return transfer_upload.active && !transfer_upload.committed;
}

void Transfer_AbortRecording(const char *id)
{
    if (transfer_upload.active && !transfer_upload.committed &&
        strcmp(id, transfer_upload.offset.upload_id) == 0) Transfer_ResetUpload();
}

TransferResult Transfer_CommitRecording(const char *id, const uint8_t digest[TRANSFER_SHA_BYTES])
{
    TransferSpec committed;
    if (!transfer_upload.active || transfer_upload.spec.kind != TRANSFER_ACTION ||
        strcmp(id, transfer_upload.offset.upload_id) != 0) return TRANSFER_MISSING;
    memcpy(transfer_upload.spec.digest, digest, TRANSFER_SHA_BYTES);
    return Transfer_Commit(id, &committed);
}

static bool Transfer_ClearStage(const char *key)
{
    esp_err_t result = nvs_erase_key(transfer_nvs, key);
    return result == ESP_ERR_NVS_NOT_FOUND ||
           (result == ESP_OK && nvs_commit(transfer_nvs) == ESP_OK);
}

static bool Transfer_ValidEspProject(const esp_partition_t *partition)
{
    esp_app_desc_t target;
    const esp_app_desc_t *running = esp_app_get_description();
    return esp_ota_get_partition_description(partition, &target) == ESP_OK &&
           strncmp(target.project_name, running->project_name, sizeof(target.project_name)) == 0;
}

TransferResult Transfer_DirectEspBegin(uint32_t size, esp_ota_handle_t *out_handle,
                                       const esp_partition_t **out_part)
{
    if (!out_handle || !out_part || size == 0) {
        return TRANSFER_BAD_ARGUMENT;
    }
    const esp_partition_t *partition = esp_ota_get_next_update_partition(NULL);
    if (!partition || size > partition->size) {
        return partition ? TRANSFER_FULL : TRANSFER_STORAGE_ERROR;
    }
    Transfer_ResetUpload();
    if (!Transfer_ClearStage(TRANSFER_ESP_KEY)) {
        return TRANSFER_STORAGE_ERROR;
    }
    if (esp_ota_begin(partition, size, out_handle) != ESP_OK) {
        return TRANSFER_STORAGE_ERROR;
    }
    *out_part = partition;
    return TRANSFER_OK;
}

TransferResult Transfer_DirectEspCommit(esp_ota_handle_t handle, const esp_partition_t *part)
{
    if (!part) {
        return TRANSFER_BAD_ARGUMENT;
    }
    if (esp_ota_end(handle) != ESP_OK) {
        return TRANSFER_INTEGRITY;
    }
    if (!Transfer_ValidEspProject(part)) {
        return TRANSFER_INTEGRITY;
    }
    if (esp_ota_set_boot_partition(part) != ESP_OK) {
        return TRANSFER_STORAGE_ERROR;
    }
    return TRANSFER_OK;
}

TransferResult Transfer_DirectStmBegin(uint32_t size, const esp_partition_t **out_part)
{
    if (!out_part || !transfer_stm) {
        return TRANSFER_STORAGE_ERROR;
    }
    if (size < TRANSFER_STM_MIN_BYTES || size > TRANSFER_STM_MAX_BYTES || size > transfer_stm->size) {
        return TRANSFER_FULL;
    }
    Transfer_ResetUpload();
    if (!Transfer_ClearStage(TRANSFER_STM_KEY)) {
        return TRANSFER_STORAGE_ERROR;
    }
    uint32_t erase_size = (size + TRANSFER_FLASH_SECTOR - 1U) & ~(TRANSFER_FLASH_SECTOR - 1U);
    if (esp_partition_erase_range(transfer_stm, 0, erase_size) != ESP_OK) {
        return TRANSFER_STORAGE_ERROR;
    }
    *out_part = transfer_stm;
    return TRANSFER_OK;
}

TransferResult Transfer_Begin(const TransferSpec *spec, TransferOffset *offset)
{
    if (!Transfer_ValidSpec(spec) || !offset ||
        (spec->kind == TRANSFER_ACTION && spec->model_id != TrackFormat_GetModelId())) {
        return TRANSFER_BAD_ARGUMENT;
    }
    Transfer_Expire();
    if (transfer_upload.active &&
        (!transfer_upload.committed || Transfer_SameSpec(spec, &transfer_upload.spec))) {
        if (!Transfer_SameSpec(spec, &transfer_upload.spec)) {
            return TRANSFER_BUSY;
        }
        *offset = transfer_upload.offset;
        transfer_upload.last_activity = esp_timer_get_time();
        return TRANSFER_OK;
    }

    const esp_partition_t *partition = NULL;
    uint32_t base = 0;
    if (spec->kind == TRANSFER_ACTION) {
        if (spec->size > TRANSFER_ACTION_SLOT_SIZE ||
            (transfer_catalog.count == TRANSFER_ACTION_CAPACITY &&
             Transfer_FindAction(spec->id) == transfer_catalog.count)) {
            return TRANSFER_FULL;
        }
        partition = transfer_actions;
        base = Transfer_FindSpareBase();
    } else if (spec->kind == TRANSFER_STM) {
        if (spec->size < TRANSFER_STM_MIN_BYTES || spec->size > TRANSFER_STM_MAX_BYTES) {
            return TRANSFER_FULL;
        }
        partition = transfer_stm;
    } else {
        partition = esp_ota_get_next_update_partition(NULL);
        if (!partition) {
            return TRANSFER_LOCKED;
        }
    }

    if (spec->size > partition->size - base) {
        return TRANSFER_FULL;
    }
    if ((spec->kind == TRANSFER_STM && !Transfer_ClearStage(TRANSFER_STM_KEY)) ||
        (spec->kind == TRANSFER_ESP && !Transfer_ClearStage(TRANSFER_ESP_KEY))) {
        return TRANSFER_STORAGE_ERROR;
    }
    Transfer_ResetUpload();
    if (spec->kind == TRANSFER_ESP) {
        if (esp_ota_begin(partition, spec->size, &transfer_upload.ota) != ESP_OK) {
            return TRANSFER_STORAGE_ERROR;
        }
        transfer_upload.esp_handle_valid = true;
    } else {
        uint32_t erase_size = (spec->size + TRANSFER_FLASH_SECTOR - 1) & ~(TRANSFER_FLASH_SECTOR - 1);
        if (esp_partition_erase_range(partition, base, erase_size) != ESP_OK) {
            return TRANSFER_STORAGE_ERROR;
        }
    }

    uint8_t random[TRANSFER_UPLOAD_ID_HEX / 2];
    esp_fill_random(random, sizeof(random));
    Transfer_FormatHex(random, sizeof(random), transfer_upload.offset.upload_id);
    transfer_upload.spec = *spec;
    transfer_upload.partition = partition;
    transfer_upload.base = base;
    transfer_upload.active = true;
    transfer_upload.last_activity = esp_timer_get_time();
    *offset = transfer_upload.offset;
    return TRANSFER_OK;
}

TransferResult Transfer_GetOffset(const char *id, TransferOffset *offset)
{
    Transfer_Expire();
    if (!id || !offset || !transfer_upload.active || strcmp(id, transfer_upload.offset.upload_id) != 0) {
        return TRANSFER_MISSING;
    }
    transfer_upload.last_activity = esp_timer_get_time();
    *offset = transfer_upload.offset;
    return TRANSFER_OK;
}

TransferResult Transfer_Write(const char *id, uint32_t offset, const uint8_t *data,
                              size_t length, TransferOffset *progress)
{
    if (!data || !length || length > TRANSFER_CHUNK_MAX) {
        return TRANSFER_BAD_ARGUMENT;
    }
    TransferResult result = Transfer_GetOffset(id, progress);
    if (result != TRANSFER_OK) {
        return result;
    }
    if (offset > progress->next_offset || length > transfer_upload.spec.size - offset) {
        return TRANSFER_OFFSET;
    }
    if (offset < progress->next_offset) {
        uint8_t previous[TRANSFER_CHUNK_MAX];
        if (length > progress->next_offset - offset ||
            esp_partition_read(transfer_upload.partition, transfer_upload.base + offset,
                               previous, length) != ESP_OK ||
            memcmp(previous, data, length) != 0) {
            return TRANSFER_OFFSET;
        }
        return TRANSFER_OK;
    }
    esp_err_t storage_result = transfer_upload.esp_handle_valid ?
        esp_ota_write(transfer_upload.ota, data, length) :
        esp_partition_write(transfer_upload.partition, transfer_upload.base + offset, data, length);
    if (storage_result != ESP_OK) {
        Transfer_ResetUpload();
        return TRANSFER_STORAGE_ERROR;
    }
    transfer_upload.offset.next_offset += length;
    *progress = transfer_upload.offset;
    return TRANSFER_OK;
}

static bool Transfer_Verify(const esp_partition_t *partition, size_t base, const TransferSpec *spec,
                            uint32_t *out_crc32)
{
    TrackHeader track = {0};
    if (!partition || base > partition->size || spec->size > partition->size - base) {
        return false;
    }
    if (spec->kind == TRANSFER_ACTION) {
        uint8_t header[TRACK_HEADER_BYTES];
        if (esp_partition_read(partition, base, header, sizeof(header)) != ESP_OK ||
            TrackFormat_DecodeHeader(header, &track) != TRACK_OK ||
            track.model_id != spec->model_id ||
            TRACK_HEADER_BYTES + track.count * TRACK_SAMPLE_BYTES != spec->size) {
            return false;
        }
    } else if (spec->kind == TRANSFER_STM) {
        uint8_t header[8];
        if (esp_partition_read(partition, base, header, sizeof(header)) != ESP_OK ||
            !Transfer_ValidStm32Header(header)) {
            return false;
        }
    }
    uint32_t crc = UINT32_MAX;
    uint32_t full_crc = UINT32_MAX;
    mbedtls_sha256_context sha;
    uint8_t chunk[TRANSFER_CHUNK_MAX];
    uint8_t digest[TRANSFER_SHA_BYTES];
    mbedtls_sha256_init(&sha);
    bool valid = mbedtls_sha256_starts(&sha, 0) == 0 && spec->size <= partition->size - base;
    for (size_t offset = 0; valid && offset < spec->size;) {
        size_t count = spec->size - offset;
        if (count > sizeof(chunk)) {
            count = sizeof(chunk);
        }
        valid = esp_partition_read(partition, base + offset, chunk, count) == ESP_OK &&
                mbedtls_sha256_update(&sha, chunk, count) == 0;
        if (valid) {
            full_crc = TrackCrc_Update(full_crc, chunk, count);
            if (spec->kind == TRANSFER_ACTION) {
                size_t skip = offset == 0 ? TRACK_HEADER_BYTES : 0;
                crc = TrackCrc_Update(crc, chunk + skip, count - skip);
            }
        }
        offset += count;
    }
    valid = valid && mbedtls_sha256_finish(&sha, digest) == 0 &&
            memcmp(digest, spec->digest, sizeof(digest)) == 0;
    if (spec->kind == TRANSFER_ACTION) {
        valid = valid && (crc ^ UINT32_MAX) == track.payload_crc;
    }
    if (valid && out_crc32) {
        *out_crc32 = full_crc ^ UINT32_MAX;
    }
    mbedtls_sha256_free(&sha);
    return valid;
}

static bool Transfer_WriteMetadata(const char *key, const void *data, size_t size)
{
    return nvs_set_blob(transfer_nvs, key, data, size) == ESP_OK && nvs_commit(transfer_nvs) == ESP_OK;
}

TransferResult Transfer_DeleteAction(const char *id)
{
    if (!id) return TRANSFER_BAD_ARGUMENT;
    Transfer_Expire();
    if (Transfer_HasPendingUpload()) return TRANSFER_BUSY;
    size_t index = Transfer_FindAction(id);
    if (index == transfer_catalog.count) return TRANSFER_MISSING;
    TransferCatalog next = transfer_catalog;
    next.entries[index] = next.entries[--next.count];
    memset(&next.entries[next.count], 0, sizeof(next.entries[0]));
    if (!Transfer_WriteMetadata(TRANSFER_CATALOG_KEY, &next, sizeof(next))) return TRANSFER_STORAGE_ERROR;
    transfer_catalog = next;
    if (transfer_upload.active && strcmp(transfer_upload.spec.id, id) == 0) Transfer_ResetUpload();
    return TRANSFER_OK;
}

static bool Transfer_StoreAction(void)
{
    TransferCatalog updated = transfer_catalog;
    size_t index = Transfer_FindAction(transfer_upload.spec.id);
    updated.entries[index] = (TransferAction){
        .spec = transfer_upload.spec, .slot = transfer_upload.base / TRANSFER_ACTION_SLOT_SIZE
    };
    if (index == updated.count) {
        ++updated.count;
    }
    if (!Transfer_WriteMetadata(TRANSFER_CATALOG_KEY, &updated, sizeof(updated))) {
        return false;
    }
    transfer_catalog = updated;
    return true;
}

TransferResult Transfer_Commit(const char *id, TransferSpec *committed)
{
    TransferOffset progress;
    TransferResult status = Transfer_GetOffset(id, &progress);
    if (status != TRANSFER_OK || !committed) {
        return status != TRANSFER_OK ? status : TRANSFER_BAD_ARGUMENT;
    }
    if (transfer_upload.committed) {
        *committed = transfer_upload.spec;
        return TRANSFER_OK;
    }
    if (progress.next_offset != transfer_upload.spec.size) {
        return TRANSFER_OFFSET;
    }
    if (transfer_upload.esp_handle_valid) {
        transfer_upload.esp_handle_valid = false;
        if (esp_ota_end(transfer_upload.ota) != ESP_OK ||
            !Transfer_ValidEspProject(transfer_upload.partition)) {
            Transfer_ResetUpload();
            return TRANSFER_INTEGRITY;
        }
    }
    if (!Transfer_Verify(transfer_upload.partition, transfer_upload.base, &transfer_upload.spec, NULL)) {
        Transfer_ResetUpload();
        return TRANSFER_INTEGRITY;
    }
    bool stored;
    if (transfer_upload.spec.kind == TRANSFER_ACTION) {
        stored = Transfer_StoreAction();
    } else {
        bool esp = transfer_upload.spec.kind == TRANSFER_ESP;
        TransferStage stage = {
            .version = TRANSFER_METADATA_VERSION,
            .spec = transfer_upload.spec,
            .partition_subtype = transfer_upload.partition->subtype
        };
        stored = Transfer_WriteMetadata(esp ? TRANSFER_ESP_KEY : TRANSFER_STM_KEY, &stage, sizeof(stage));
    }
    if (!stored) {
        Transfer_ResetUpload();
        return TRANSFER_STORAGE_ERROR;
    }
    transfer_upload.committed = true;
    *committed = transfer_upload.spec;
    return TRANSFER_OK;
}

TransferResult Transfer_ActivateEsp(const char *image_id)
{
    if (!image_id) {
        return TRANSFER_BAD_ARGUMENT;
    }
    Transfer_Expire();
    if (transfer_upload.active && !transfer_upload.committed) {
        return TRANSFER_BUSY;
    }
    TransferStage stage;
    size_t size = sizeof(stage);
    if (nvs_get_blob(transfer_nvs, TRANSFER_ESP_KEY, &stage, &size) != ESP_OK ||
        size != sizeof(stage) || stage.version != TRANSFER_METADATA_VERSION ||
        !Transfer_ValidSpec(&stage.spec) || stage.spec.kind != TRANSFER_ESP ||
        strcmp(stage.spec.id, image_id) != 0 ||
        (stage.partition_subtype != ESP_PARTITION_SUBTYPE_APP_OTA_0 &&
         stage.partition_subtype != ESP_PARTITION_SUBTYPE_APP_OTA_1)) {
        return TRANSFER_MISSING;
    }
    const esp_partition_t *partition = esp_partition_find_first(ESP_PARTITION_TYPE_APP,
                                                                 stage.partition_subtype, NULL);
    if (!partition || partition == esp_ota_get_running_partition() ||
        !Transfer_Verify(partition, 0, &stage.spec, NULL) || !Transfer_ValidEspProject(partition)) {
        return TRANSFER_INTEGRITY;
    }
    if (esp_ota_set_boot_partition(partition) != ESP_OK) {
        return TRANSFER_INTEGRITY;
    }
    return TRANSFER_OK;
}

TransferResult Transfer_ActivateStm(const char *image_id)
{
    if (!image_id || !transfer_stm) {
        return TRANSFER_BAD_ARGUMENT;
    }
    Transfer_Expire();
    if (transfer_upload.active && !transfer_upload.committed) {
        return TRANSFER_BUSY;
    }
    TransferStage stage;
    size_t size = sizeof(stage);
    if (nvs_get_blob(transfer_nvs, TRANSFER_STM_KEY, &stage, &size) != ESP_OK ||
        size != sizeof(stage) || stage.version != TRANSFER_METADATA_VERSION ||
        !Transfer_ValidSpec(&stage.spec) || stage.spec.kind != TRANSFER_STM ||
        strcmp(stage.spec.id, image_id) != 0) {
        return TRANSFER_MISSING;
    }
    uint32_t crc32 = 0;
    if (!Transfer_Verify(transfer_stm, 0, &stage.spec, &crc32)) {
        return TRANSFER_INTEGRITY;
    }
    BoardLinkResult flashed = BoardLink_FlashStm32(transfer_stm, stage.spec.size, crc32);
    if (flashed == BOARD_LINK_OK) {
        return TRANSFER_OK;
    }
    return flashed == BOARD_LINK_REJECTED ? TRANSFER_BUSY : TRANSFER_STORAGE_ERROR;
}

TransferResult Transfer_CheckEspReboot(void)
{
    return TRANSFER_OK;
}
