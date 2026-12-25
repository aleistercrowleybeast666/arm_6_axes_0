#include "action_control.h"
#include "device_config.h"
#include "esp_random.h"
#include "mbedtls/sha256.h"
#include "nvs.h"

/* The HTTPS server serializes all transfers and commands. Persist the intended
 * operation before its single dispatch so a reset can recover its identity. */
static ActionControlEntry entry;
static nvs_handle_t control_nvs;
static char current_ticket[CONTROL_TICKET_HEX + 1];
static const char control_record_key[] = "motion_v2";

static void ActionControl_RotateTicket(void)
{
    uint8_t bytes[CONTROL_TICKET_HEX / 2];
    const char digits[] = "0123456789abcdef";
    esp_fill_random(bytes, sizeof(bytes));
    for (size_t i = 0; i < sizeof(bytes); i++) {
        current_ticket[i * 2] = digits[bytes[i] >> 4];
        current_ticket[i * 2 + 1] = digits[bytes[i] & 15];
    }
}

static bool ActionControl_IsId(const char *id)
{
    return id && id[0] && strlen(id) <= TRANSFER_ID_MAX &&
           strspn(id, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_") == strlen(id);
}

static bool ActionControl_Store(void)
{
    return nvs_set_blob(control_nvs, control_record_key, &entry, sizeof(entry)) == ESP_OK &&
           nvs_commit(control_nvs) == ESP_OK;
}

ActionControlResult ActionControl_Init(void)
{
    if (nvs_open(DEVICE_NVS_NAMESPACE, NVS_READWRITE, &control_nvs) != ESP_OK) return CONTROL_STORAGE_ERROR;
    size_t size = sizeof(entry);
    esp_err_t err = nvs_get_blob(control_nvs, control_record_key, &entry, &size);
    if (err != ESP_ERR_NVS_NOT_FOUND &&
        (err != ESP_OK || size != sizeof(entry) || entry.kind > CONTROL_TEACH || entry.state > CONTROL_CANCELLED ||
         !memchr(entry.id, 0, sizeof(entry.id)) || !memchr(entry.action, 0, sizeof(entry.action)) ||
         !memchr(entry.name, 0, sizeof(entry.name)) || !ActionControl_IsId(entry.id))) return CONTROL_STORAGE_ERROR;
    ActionControl_RotateTicket();
    return CONTROL_OK;
}

const char *ActionControl_GetTicket(void) { return current_ticket; }

static ActionControlResult ActionControl_CheckLink(BoardLinkResult result, BoardLinkStatus status)
{
    if (result == BOARD_LINK_OK) return CONTROL_OK;
    if (result != BOARD_LINK_REJECTED) return CONTROL_LINK_LOST;
    switch (status.result) {
    case MOTION_PROGRAM_BUSY: return CONTROL_BUSY;
    case MOTION_PROGRAM_LIMIT: return CONTROL_LIMIT;
    case MOTION_PROGRAM_START_POSE: return CONTROL_START_POSE;
    default: return CONTROL_LOCKED;
    }
}

static ActionControlResult ActionControl_Command(MotionWireCommand cmd, uint32_t boot, uint32_t value,
                                                BoardLinkStatus *status)
{
    uint8_t payload[4];
    MotionWire_WriteU32(payload, value);
    BoardLinkResult result = BoardLink_Exchange(cmd, boot, payload, sizeof(payload), NULL, 0, status);
    return ActionControl_CheckLink(result, *status);
}

static bool ActionControl_IsTerminal(void)
{
    return entry.state == CONTROL_COMPLETED || entry.state == CONTROL_STOPPED ||
           entry.state == CONTROL_SAVED || entry.state == CONTROL_CANCELLED;
}

static ActionControlResult ActionControl_Refresh(void)
{
    if (!entry.id[0] || ActionControl_IsTerminal()) return CONTROL_OK;
    /* The catalogue is the commit point. If both processors reset between its
     * commit and the operation journal update, the saved recording still exists. */
    TransferSpec saved;
    if (entry.kind == CONTROL_TEACH && Transfer_GetAction(entry.id, &saved) == TRANSFER_OK) {
        entry.state = CONTROL_SAVED;
        entry.stop_confirmed = true;
        entry.samples = (saved.size - TRACK_HEADER_BYTES) / TRACK_SAMPLE_BYTES;
        return ActionControl_Store() ? CONTROL_OK : CONTROL_STORAGE_ERROR;
    }
    BoardLinkStatus status = {0};
    ActionControlResult result = ActionControl_Command(MOTION_WIRE_STATUS, 0, 0, &status);
    if (result != CONTROL_OK) return result;
    if (status.boot != entry.boot || status.owner != entry.owner || status.state == MOTION_PROGRAM_FAULT ||
        (status.motion_result != MOTION_PROGRAM_OK &&
         !(entry.kind == CONTROL_TEACH && status.state == MOTION_PROGRAM_RECORDED &&
           status.motion_result == MOTION_PROGRAM_LIMIT))) {
        entry.state = CONTROL_FAULT;
        entry.stop_confirmed = false;
        return CONTROL_OK;
    }
    entry.samples = status.count;
    if (entry.kind == CONTROL_PLAY && status.state == MOTION_PROGRAM_PLAYING) entry.state = CONTROL_RUNNING;
    else if (entry.kind == CONTROL_TEACH && status.state == MOTION_PROGRAM_TEACHING) entry.state = CONTROL_RECORDING;
    else if (entry.kind == CONTROL_TEACH && status.state == MOTION_PROGRAM_RECORDED) entry.state = CONTROL_FROZEN;
    else if (entry.kind == CONTROL_PLAY && status.state == MOTION_PROGRAM_DONE) entry.state = CONTROL_COMPLETED;
    else if (status.state == MOTION_PROGRAM_IDLE || status.state == MOTION_PROGRAM_READY)
        entry.state = entry.kind == CONTROL_PLAY ? CONTROL_STOPPED : CONTROL_CANCELLED;
    else entry.state = CONTROL_FAULT;
    if (ActionControl_IsTerminal()) {
        entry.stop_confirmed = true;
        if (!ActionControl_Store()) return CONTROL_STORAGE_ERROR;
    }
    return CONTROL_OK;
}

bool ActionControl_IsReserved(const char *action_id)
{
    if (!entry.id[0] || ActionControl_IsTerminal()) return false;
    if (ActionControl_Refresh() == CONTROL_OK && ActionControl_IsTerminal()) return false;
    if (!action_id) return true;
    /* Keep the staging workspace and last catalogue slot available to Save. */
    if (entry.kind == CONTROL_TEACH && entry.state != CONTROL_FAULT) return true;
    return strcmp(action_id, entry.kind == CONTROL_TEACH ? entry.id : entry.action) == 0;
}

ActionControlResult ActionControl_GetEntry(ActionControlKind kind, const char *id, ActionControlEntry *out)
{
    if (!out || !entry.id[0] || entry.kind != kind || (id && strcmp(id, entry.id))) return CONTROL_MISSING;
    ActionControlResult result = ActionControl_Refresh();
    if (result == CONTROL_OK) *out = entry;
    return result;
}

static ActionControlResult ActionControl_Load(const TransferSpec *spec, BoardLinkStatus *stm)
{
    ActionControlResult result = ActionControl_Command(MOTION_WIRE_BEGIN, stm->boot, spec->size, stm);
    if (result != CONTROL_OK) return result;
    uint8_t payload[4 + MOTION_WIRE_CHUNK];
    for (uint32_t offset = 0; offset < spec->size;) {
        size_t count = spec->size - offset;
        if (count > MOTION_WIRE_CHUNK) count = MOTION_WIRE_CHUNK;
        MotionWire_WriteU32(payload, offset);
        if (Transfer_ReadAction(spec->id, offset, payload + 4, count) != TRANSFER_OK) return CONTROL_STORAGE_ERROR;
        BoardLinkResult sent = BoardLink_Exchange(MOTION_WIRE_WRITE, stm->boot, payload, 4 + count, NULL, 0, stm);
        if (sent != BOARD_LINK_OK) return ActionControl_CheckLink(sent, *stm);
        offset += count;
    }
    BoardLinkResult commit = BoardLink_Exchange(MOTION_WIRE_COMMIT, stm->boot, NULL, 0, NULL, 0, stm);
    return ActionControl_CheckLink(commit, *stm);
}

ActionControlResult ActionControl_Start(ActionControlKind kind, const char *id, const char *action_or_name,
                                       const char *ticket, ActionControlEntry *out)
{
    if (!out || !ActionControl_IsId(id) || !action_or_name || !action_or_name[0]) return CONTROL_INVALID;
    if (entry.id[0] && strcmp(id, entry.id) == 0) {
        const char *previous = entry.kind == CONTROL_TEACH ? entry.name : entry.action;
        if (entry.kind != kind || strcmp(previous, action_or_name)) return CONTROL_CONFLICT;
        return ActionControl_GetEntry(kind, id, out);
    }
    if (!ticket || strcmp(ticket, current_ticket)) return CONTROL_STALE_TICKET;
    const size_t length = strlen(action_or_name);
    if (kind == CONTROL_TEACH && (length <= 4 || length > TRANSFER_NAME_MAX ||
        strcmp(action_or_name + length - 4, ".bin"))) return CONTROL_INVALID;
    TransferSpec spec = {0};
    if (kind == CONTROL_PLAY && (!ActionControl_IsId(action_or_name) ||
        Transfer_GetAction(action_or_name, &spec) != TRANSFER_OK)) return CONTROL_MISSING;
    if (kind == CONTROL_TEACH) {
        TransferSpec actions[TRANSFER_ACTION_CAPACITY];
        if (Transfer_GetAction(id, &spec) == TRANSFER_OK) return CONTROL_CONFLICT;
        if (Transfer_HasPendingUpload() || Transfer_GetActions(actions) >= TRANSFER_ACTION_CAPACITY) return CONTROL_BUSY;
    }
    ActionControlResult result = ActionControl_Refresh();
    if (result != CONTROL_OK) return result;
    if (entry.id[0] && !ActionControl_IsTerminal() && entry.state != CONTROL_FAULT) return CONTROL_BUSY;
    BoardLinkStatus stm = {0};
    result = ActionControl_Command(MOTION_WIRE_STATUS, 0, 0, &stm);
    if (result != CONTROL_OK) return result;
    if (stm.owner == UINT32_MAX || stm.state == MOTION_PROGRAM_PLAYING || stm.state == MOTION_PROGRAM_TEACHING ||
        stm.state == MOTION_PROGRAM_FAULT) return CONTROL_BUSY;
    if (!(stm.flags & (kind == CONTROL_TEACH ? MOTION_WIRE_TEACH : MOTION_WIRE_EXECUTE))) return CONTROL_LOCKED;
    ActionControl_RotateTicket();
    if (kind == CONTROL_PLAY) {
        if (spec.size > MOTION_PROGRAM_MAX_BYTES || spec.model_id != stm.model_id) return CONTROL_INVALID;
        result = ActionControl_Load(&spec, &stm);
        if (result != CONTROL_OK) return result;
    }
    ActionControlEntry next = {.kind = kind, .state = CONTROL_ACCEPTED, .boot = stm.boot, .owner = stm.owner + 1};
    strcpy(next.id, id);
    if (kind == CONTROL_TEACH) strcpy(next.name, action_or_name);
    else strcpy(next.action, action_or_name);
    ActionControlEntry previous = entry;
    entry = next;
    if (!ActionControl_Store()) {
        entry = previous;
        return CONTROL_STORAGE_ERROR;
    }
    result = ActionControl_Command(kind == CONTROL_PLAY ? MOTION_WIRE_START : MOTION_WIRE_TEACH_START,
                                   entry.boot, entry.owner, &stm);
    if (result != CONTROL_OK) {
        if (result != CONTROL_LINK_LOST) {
            entry.state = CONTROL_FAULT;
            (void)ActionControl_Store();
        }
        return result;
    }
    entry.state = kind == CONTROL_PLAY ? CONTROL_RUNNING : CONTROL_RECORDING;
    entry.samples = stm.count;
    *out = entry;
    return CONTROL_OK;
}

ActionControlResult ActionControl_Stop(ActionControlKind kind, const char *id, ActionControlEntry *out)
{
    if (!id || !out) return CONTROL_INVALID;
    ActionControlResult result = ActionControl_GetEntry(kind, id, out);
    if (result != CONTROL_OK || ActionControl_IsTerminal()) return result;
    BoardLinkStatus stm = {0};
    result = ActionControl_Command(MOTION_WIRE_STOP, entry.boot, entry.owner, &stm);
    if (result != CONTROL_OK) return result;
    entry.samples = stm.count;
    entry.stop_confirmed = true;
    entry.state = kind == CONTROL_TEACH ? CONTROL_CANCELLED : CONTROL_STOPPED;
    *out = entry;
    return ActionControl_Store() ? CONTROL_OK : CONTROL_STORAGE_ERROR;
}

static ActionControlResult ActionControl_StoreRecording(const BoardLinkStatus *frozen)
{
    TransferSpec spec = {.kind = TRANSFER_ACTION, .model_id = frozen->model_id, .size = frozen->file_bytes};
    strcpy(spec.id, entry.id);
    strcpy(spec.name, entry.name);
    if (spec.size > MOTION_PROGRAM_MAX_BYTES || !spec.size) return CONTROL_INVALID;
    TransferOffset upload;
    if (Transfer_Begin(&spec, &upload) != TRANSFER_OK) return CONTROL_STORAGE_ERROR;
    uint8_t chunk[MOTION_WIRE_CHUNK], digest[TRANSFER_SHA_BYTES];
    mbedtls_sha256_context sha;
    mbedtls_sha256_init(&sha);
    ActionControlResult result = mbedtls_sha256_starts(&sha, 0) ? CONTROL_STORAGE_ERROR : CONTROL_OK;
    for (uint32_t offset = 0; result == CONTROL_OK && offset < spec.size;) {
        uint8_t payload[8];
        uint32_t count = spec.size - offset;
        if (count > sizeof(chunk)) count = sizeof(chunk);
        MotionWire_WriteU32(payload, offset);
        MotionWire_WriteU32(payload + 4, count);
        BoardLinkStatus stm = {0};
        BoardLinkResult read = BoardLink_Exchange(MOTION_WIRE_READ, entry.boot, payload, sizeof(payload), chunk, count, &stm);
        if (read != BOARD_LINK_OK || stm.owner != entry.owner) result = CONTROL_LINK_LOST;
        else if (mbedtls_sha256_update(&sha, chunk, count) ||
                 Transfer_Write(upload.upload_id, offset, chunk, count, &upload) != TRANSFER_OK)
            result = CONTROL_STORAGE_ERROR;
        offset += count;
    }
    if (result == CONTROL_OK && (mbedtls_sha256_finish(&sha, digest) ||
        Transfer_CommitRecording(upload.upload_id, digest) != TRANSFER_OK)) result = CONTROL_STORAGE_ERROR;
    mbedtls_sha256_free(&sha);
    if (result != CONTROL_OK) Transfer_AbortRecording(upload.upload_id);
    return result;
}

ActionControlResult ActionControl_SaveTeach(const char *id, ActionControlEntry *out)
{
    if (!id || !out) return CONTROL_INVALID;
    ActionControlResult result = ActionControl_GetEntry(CONTROL_TEACH, id, out);
    if (result != CONTROL_OK || entry.state == CONTROL_SAVED) return result;
    if (entry.state != CONTROL_RECORDING && entry.state != CONTROL_FROZEN) return CONTROL_LOCKED;
    BoardLinkStatus stm = {0};
    result = ActionControl_Command(MOTION_WIRE_TEACH_FINISH, entry.boot, entry.owner, &stm);
    if (result != CONTROL_OK) return result;
    entry.state = CONTROL_FROZEN;
    entry.samples = stm.count;
    result = ActionControl_StoreRecording(&stm);
    if (result != CONTROL_OK) return result;
    entry.state = CONTROL_SAVED;
    entry.stop_confirmed = true;
    *out = entry;
    return ActionControl_Store() ? CONTROL_OK : CONTROL_STORAGE_ERROR;
}
