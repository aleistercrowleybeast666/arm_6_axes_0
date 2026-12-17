#include "action_control.h"
#include "consumer_board.h"
#include "consumer_wire_fixture.h"
#include "esp_random.h"
#include "mbedtls/sha256.h"
#include "nvs.h"
#include <assert.h>
#include <stdio.h>

/* Exercise the ESP command service through the real G4 UART decoder and
 * trajectory engine. Only IDF hardware, flash and digest primitives are faked. */
typedef struct
{
    TransferSpec spec;
    uint8_t bytes[1024];
} TestAction;

static TestAction library[TRANSFER_ACTION_CAPACITY], staging;
static size_t library_count;
static uint32_t staged_bytes;
static bool stage_open, fail_commit, lose_start_reply;
static unsigned starts, chunk_reads;
static ActionControlEntry nvs_committed, nvs_pending;
static bool nvs_has_entry;

BoardLinkResult BoardLink_Exchange(MotionWireCommand command, uint32_t boot, const uint8_t *payload,
                                   size_t length, uint8_t *extra, size_t extra_length, BoardLinkStatus *out)
{
    uint8_t *data = TestWire_Transact(command, boot, payload, length);
    *out = (BoardLinkStatus){.fresh = true, .boot = ConsumerBoard_GetBootId(), .result = data[0],
                            .state = data[1], .flags = data[2], .motion_result = data[3],
                            .count = MotionWire_ReadU32(data + 4), .file_bytes = MotionWire_ReadU32(data + 8),
                            .model_id = MotionWire_ReadU32(data + 12), .owner = MotionWire_ReadU32(data + 16)};
    if (command == MOTION_WIRE_START || command == MOTION_WIRE_TEACH_START)
    {
        ++starts;
        if (lose_start_reply)
        {
            lose_start_reply = false;
            *out = (BoardLinkStatus){0};
            return BOARD_LINK_ERROR;
        }
    }
    if (out->result != MOTION_PROGRAM_OK)
        return BOARD_LINK_REJECTED;
    assert(MotionWire_GetLength(data - MOTION_WIRE_HEADER) == MOTION_WIRE_STATUS_BYTES + extra_length);
    if (extra_length)
    {
        memcpy(extra, data + MOTION_WIRE_STATUS_BYTES, extra_length);
        ++chunk_reads;
    }
    return BOARD_LINK_OK;
}

void esp_fill_random(void *data, size_t length)
{
    static uint8_t value;
    memset(data, ++value, length);
}

esp_err_t nvs_open(const char *name, int mode, nvs_handle_t *handle)
{
    assert(name && mode == NVS_READWRITE);
    *handle = 1;
    return ESP_OK;
}

esp_err_t nvs_get_blob(nvs_handle_t handle, const char *key, void *data, size_t *length)
{
    assert(handle && key && *length == sizeof(nvs_committed));
    if (!nvs_has_entry)
        return ESP_ERR_NVS_NOT_FOUND;
    memcpy(data, &nvs_committed, *length);
    return ESP_OK;
}

esp_err_t nvs_set_blob(nvs_handle_t handle, const char *key, const void *data, size_t length)
{
    assert(handle && key && length == sizeof(nvs_pending));
    memcpy(&nvs_pending, data, length);
    return ESP_OK;
}

esp_err_t nvs_commit(nvs_handle_t handle)
{
    assert(handle);
    nvs_committed = nvs_pending;
    nvs_has_entry = true;
    return ESP_OK;
}

void mbedtls_sha256_init(mbedtls_sha256_context *ctx) { ctx->crc = 0; }
void mbedtls_sha256_free(mbedtls_sha256_context *ctx) { ctx->crc = 0; }

int mbedtls_sha256_starts(mbedtls_sha256_context *ctx, int sha224)
{
    assert(!sha224);
    ctx->crc = UINT32_MAX;
    return 0;
}

int mbedtls_sha256_update(mbedtls_sha256_context *ctx, const uint8_t *data, size_t length)
{
    ctx->crc = TrackCrc_Update(ctx->crc, data, length);
    return 0;
}

int mbedtls_sha256_finish(mbedtls_sha256_context *ctx, uint8_t digest[TRANSFER_SHA_BYTES])
{
    memset(digest, 0, TRANSFER_SHA_BYTES);
    MotionWire_WriteU32(digest, ctx->crc ^ UINT32_MAX);
    return 0;
}

static TestAction *Test_FindAction(const char *id)
{
    for (size_t i = 0; i < library_count; ++i)
        if (strcmp(library[i].spec.id, id) == 0)
            return &library[i];
    return NULL;
}

TransferResult Transfer_GetAction(const char *id, TransferSpec *out)
{
    TestAction *action = Test_FindAction(id);
    if (!action)
        return TRANSFER_MISSING;
    *out = action->spec;
    return TRANSFER_OK;
}

TransferResult Transfer_ReadAction(const char *id, uint32_t offset, uint8_t *data, size_t length)
{
    TestAction *action = Test_FindAction(id);
    assert(action && offset <= action->spec.size && length <= action->spec.size - offset);
    memcpy(data, action->bytes + offset, length);
    return TRANSFER_OK;
}

bool Transfer_HasPendingUpload(void) { return stage_open; }

size_t Transfer_GetActions(TransferSpec out[TRANSFER_ACTION_CAPACITY])
{
    for (size_t i = 0; i < library_count; ++i)
        out[i] = library[i].spec;
    return library_count;
}

TransferResult Transfer_Begin(const TransferSpec *spec, TransferOffset *out)
{
    assert(!stage_open && library_count < TRANSFER_ACTION_CAPACITY && spec->size <= sizeof(staging.bytes));
    staging.spec = *spec;
    strcpy(out->upload_id, "staged");
    out->next_offset = staged_bytes = 0;
    stage_open = true;
    return TRANSFER_OK;
}

TransferResult Transfer_Write(const char *id, uint32_t offset, const uint8_t *data, size_t length,
                              TransferOffset *out)
{
    assert(stage_open && strcmp(id, "staged") == 0 && offset == staged_bytes);
    assert(length <= staging.spec.size - offset);
    memcpy(staging.bytes + offset, data, length);
    staged_bytes += length;
    out->next_offset = staged_bytes;
    return TRANSFER_OK;
}

TransferResult Transfer_CommitRecording(const char *id, const uint8_t digest[TRANSFER_SHA_BYTES])
{
    assert(stage_open && strcmp(id, "staged") == 0 && staged_bytes == staging.spec.size);
    assert(MotionWire_ReadU32(digest) == TrackCrc_Compute(staging.bytes, staged_bytes));
    if (fail_commit)
        return TRANSFER_STORAGE_ERROR;
    library[library_count++] = staging;
    stage_open = false;
    return TRANSFER_OK;
}

void Transfer_AbortRecording(const char *id)
{
    assert(strcmp(id, "staged") == 0);
    stage_open = false;
}

static void Test_CreateDrawing(void)
{
    TestAction *action = &library[library_count++];
    TrackHeader h = {.count = 26, .period_us = 40000, .model_id = TrackFormat_GetModelId()};
    uint8_t *payload = action->bytes + TRACK_HEADER_BYTES;
    for (uint32_t i = 0; i < h.count; ++i)
    {
        TrackSample sample = {.q_cdeg = {(int16_t)i}};
        TrackFormat_EncodeSample(&sample, payload + i * TRACK_SAMPLE_BYTES);
    }
    h.payload_crc = TrackCrc_Compute(payload, h.count * TRACK_SAMPLE_BYTES);
    TrackFormat_EncodeHeader(&h, action->bytes);
    action->spec = (TransferSpec){.id = "drawing", .name = "draw.bin", .model_id = h.model_id,
                                  .size = TRACK_HEADER_BYTES + h.count * TRACK_SAMPLE_BYTES};
}

void Test_ExerciseNoJ3(void)
{
    ActionControlEntry entry;
    assert(ActionControl_Init() == CONTROL_OK);
    Test_CreateDrawing();
    assert(ActionControl_Start(CONTROL_PLAY, "play", "drawing", ActionControl_GetTicket(), &entry) == CONTROL_LOCKED);
    assert(ActionControl_Start(CONTROL_TEACH, "teach", "drag.bin", ActionControl_GetTicket(), &entry) == CONTROL_LOCKED);
    assert(!starts && !ActionControl_IsReserved("drawing"));

    /* Exercise the wire independently of the ESP's permission check before loading. */
    BoardLinkStatus stm;
    uint8_t payload[4 + MOTION_WIRE_CHUNK] = {0};
    assert(BoardLink_Exchange(MOTION_WIRE_STATUS, 0, payload, 4, NULL, 0, &stm) == BOARD_LINK_OK);
    assert(stm.boot && !stm.flags && stm.model_id == TrackFormat_GetModelId());
    uint32_t size = library[0].spec.size;
    MotionWire_WriteU32(payload, size);
    assert(BoardLink_Exchange(MOTION_WIRE_BEGIN, stm.boot, payload, 4, NULL, 0, &stm) == BOARD_LINK_OK);
    for (uint32_t offset = 0; offset < size; offset += MOTION_WIRE_CHUNK)
    {
        uint32_t count = size - offset < MOTION_WIRE_CHUNK ? size - offset : MOTION_WIRE_CHUNK;
        MotionWire_WriteU32(payload, offset);
        memcpy(payload + 4, library[0].bytes + offset, count);
        assert(BoardLink_Exchange(MOTION_WIRE_WRITE, stm.boot, payload, 4 + count, NULL, 0, &stm) == BOARD_LINK_OK);
    }
    assert(BoardLink_Exchange(MOTION_WIRE_COMMIT, stm.boot, NULL, 0, NULL, 0, &stm) == BOARD_LINK_OK);
    assert(stm.state == MOTION_PROGRAM_READY && !stm.flags && stm.file_bytes == size);
}

void Test_ExerciseActionControl(void)
{
    ActionControlEntry entry;
    assert(ActionControl_Init() == CONTROL_OK);
    Test_CreateDrawing();
    assert(ActionControl_Start(CONTROL_PLAY, "run1", "drawing", "stale", &entry) == CONTROL_STALE_TICKET);
    char ticket[CONTROL_TICKET_HEX + 1];
    strcpy(ticket, ActionControl_GetTicket());
    lose_start_reply = true;
    assert(ActionControl_Start(CONTROL_PLAY, "run1", "drawing", ticket, &entry) == CONTROL_LINK_LOST);
    assert(ActionControl_Init() == CONTROL_OK); /* reboot after dispatch, before ACK */
    assert(ActionControl_Start(CONTROL_PLAY, "run1", "drawing", ticket, &entry) == CONTROL_OK);
    assert(entry.state == CONTROL_RUNNING && starts == 1);
    assert(ActionControl_Start(CONTROL_PLAY, "run1", "other", ticket, &entry) == CONTROL_CONFLICT);
    assert(ActionControl_Start(CONTROL_TEACH, "teach1", "drag.bin", ActionControl_GetTicket(), &entry) == CONTROL_BUSY);
    TestWire_Advance(1100);
    assert(ActionControl_GetEntry(CONTROL_PLAY, "run1", &entry) == CONTROL_OK);
    assert(entry.state == CONTROL_COMPLETED && entry.stop_confirmed);

    assert(ActionControl_Start(CONTROL_TEACH, "teach1", "drag.bin", ActionControl_GetTicket(), &entry) == CONTROL_OK);
    assert(starts == 2 && entry.state == CONTROL_RECORDING);
    for (unsigned i = 0; i < 24; ++i)
    {
        TestWire_SetJoint1((int16_t)(25 + i));
        TestWire_Advance(40);
    }
    fail_commit = true;
    assert(ActionControl_SaveTeach("teach1", &entry) == CONTROL_STORAGE_ERROR);
    assert(!stage_open && library_count == 1);
    assert(ActionControl_Init() == CONTROL_OK);
    assert(ActionControl_GetEntry(CONTROL_TEACH, "teach1", &entry) == CONTROL_OK && entry.state == CONTROL_FROZEN);
    fail_commit = false;
    assert(ActionControl_SaveTeach("teach1", &entry) == CONTROL_OK);
    assert(entry.state == CONTROL_SAVED && entry.stop_confirmed && library_count == 2 && chunk_reads >= 4);
    assert(ActionControl_SaveTeach("teach1", &entry) == CONTROL_OK && library_count == 2);
    assert(ActionControl_Start(CONTROL_PLAY, "run2", "teach1", ActionControl_GetTicket(), &entry) == CONTROL_OK);
    assert(entry.state == CONTROL_RUNNING && starts == 3);
    TestWire_Advance(40);
    assert(ActionControl_Stop(CONTROL_PLAY, "run2", &entry) == CONTROL_OK);
    assert(entry.state == CONTROL_STOPPED && entry.stop_confirmed);
    TestWire_SetJoint1(850);
    assert(ActionControl_Start(CONTROL_PLAY, "far", "drawing", ActionControl_GetTicket(), &entry) == CONTROL_START_POSE);
    assert(ActionControl_Init() == CONTROL_OK);
    assert(ActionControl_GetEntry(CONTROL_PLAY, "far", &entry) == CONTROL_OK);
    assert(entry.state == CONTROL_FAULT && !entry.stop_confirmed);
    TestWire_SetJoint1(0);
    assert(ActionControl_Start(CONTROL_PLAY, "recovered", "drawing", ActionControl_GetTicket(), &entry) == CONTROL_OK);
    assert(starts == 5 && entry.state == CONTROL_RUNNING);
    puts("ESP action commands through real G4 wire, replay, teach/save, NVS recovery and start gates passed");
}
