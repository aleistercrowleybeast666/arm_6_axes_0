#ifndef __TRANSFER_H
#define __TRANSFER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_ota_ops.h"
#include "esp_partition.h"

#define TRANSFER_ID_MAX 48
#define TRANSFER_NAME_MAX 96
#define TRANSFER_SHA_BYTES 32
#define TRANSFER_SHA_HEX 64
#define TRANSFER_CHUNK_MAX 1024
#define TRANSFER_UPLOAD_ID_HEX 32
#define TRANSFER_ACTION_CAPACITY 4
#define TRANSFER_STM_MIN_BYTES 512U
#define TRANSFER_STM_MAX_BYTES (224U * 1024U)

typedef enum {
    TRANSFER_ACTION = 0,
    TRANSFER_ESP,
    TRANSFER_STM
} TransferKind;

typedef enum {
    TRANSFER_OK = 0,
    TRANSFER_BAD_ARGUMENT,
    TRANSFER_MISSING,
    TRANSFER_BUSY,
    TRANSFER_OFFSET,
    TRANSFER_INTEGRITY,
    TRANSFER_FULL,
    TRANSFER_LOCKED,
    TRANSFER_STORAGE_ERROR
} TransferResult;

typedef struct {
    TransferKind kind;
    uint32_t size;
    uint32_t model_id;
    char id[TRANSFER_ID_MAX + 1];
    char name[TRANSFER_NAME_MAX + 1];
    uint8_t digest[TRANSFER_SHA_BYTES];
} TransferSpec;

typedef struct {
    char upload_id[TRANSFER_UPLOAD_ID_HEX + 1];
    uint32_t next_offset;
} TransferOffset;

TransferResult Transfer_Init(void);
TransferResult Transfer_GetAction(const char *id, TransferSpec *out);
TransferResult Transfer_ReadAction(const char *id, uint32_t offset, uint8_t *data, size_t length);
/* Seal a board recording staged via Transfer_Begin / Write in the single HTTPS task. */
TransferResult Transfer_CommitRecording(const char *id, const uint8_t digest[TRANSFER_SHA_BYTES]);
void Transfer_AbortRecording(const char *id);
TransferResult Transfer_DeleteAction(const char *id);
bool Transfer_HasPendingUpload(void);
bool Transfer_SignedEspEnabled(void);
bool Transfer_ValidStm32Header(const uint8_t header[8]);
size_t Transfer_GetActions(TransferSpec actions[TRANSFER_ACTION_CAPACITY]);
TransferResult Transfer_Begin(const TransferSpec *spec, TransferOffset *offset);
TransferResult Transfer_GetOffset(const char *id, TransferOffset *offset);
TransferResult Transfer_Write(const char *id, uint32_t offset, const uint8_t *data,
                              size_t length, TransferOffset *progress);
TransferResult Transfer_Commit(const char *id, TransferSpec *committed);
TransferResult Transfer_ActivateEsp(const char *image_id);
TransferResult Transfer_ActivateStm(const char *image_id);
TransferResult Transfer_CheckEspReboot(void);
TransferResult Transfer_DirectEspBegin(uint32_t size, esp_ota_handle_t *out_handle,
                                       const esp_partition_t **out_part);
TransferResult Transfer_DirectEspCommit(esp_ota_handle_t handle, const esp_partition_t *part);
TransferResult Transfer_DirectStmBegin(uint32_t size, const esp_partition_t **out_part);
bool Transfer_ParseDigest(const char *hex, uint8_t digest[TRANSFER_SHA_BYTES]);
void Transfer_FormatDigest(const uint8_t digest[TRANSFER_SHA_BYTES],
                           char hex[TRANSFER_SHA_HEX + 1]);

#endif
