#include "api.h"
#include "action_control.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "board_link.h"
#include "cJSON.h"
#include "esp_app_desc.h"
#include "esp_https_server.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mbedtls/base64.h"
#include "mbedtls/constant_time.h"
#include "network.h"
#include "transfer.h"
#include "track_format.h"

#define API_URI_MAX 100
#define API_JSON_MAX 1536
#define API_TLS_STACK_SIZE 12288
#define API_SOCKET_TIMEOUT_SECONDS 4
#define API_READ_DEADLINE_US (8LL * 1000 * 1000)
#define API_RESTART_DELAY_MS 500
#define API_STATUS_CONFLICT "409 Conflict"
#define API_UPLOAD_PREFIX "/v1/uploads/"
#define API_UPLOAD_COMMIT "/commit"

static const DeviceConfig *api_config;

static esp_err_t Api_SendJson(httpd_req_t *req, const char *status, cJSON *document)
{
    char *encoded = document ? cJSON_PrintUnformatted(document) : NULL;
    cJSON_Delete(document);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    if (!encoded) {
        httpd_resp_set_status(req, "500 Internal Server Error");
        return httpd_resp_sendstr(req, "{\"error\":{\"code\":\"response_error\"}}");
    }
    httpd_resp_set_status(req, status);
    esp_err_t result = httpd_resp_sendstr(req, encoded);
    cJSON_free(encoded);
    return result;
}

static esp_err_t Api_Error(httpd_req_t *req, const char *status, const char *code)
{
    cJSON *document = cJSON_CreateObject();
    cJSON *error = document ? cJSON_AddObjectToObject(document, "error") : NULL;
    if (error) {
        cJSON_AddStringToObject(error, "code", code);
    }
    return Api_SendJson(req, status, document);
}

static esp_err_t Api_TransferError(httpd_req_t *req, TransferResult result)
{
    switch (result) {
    case TRANSFER_BAD_ARGUMENT:
        return Api_Error(req, "400 Bad Request", "invalid_upload");
    case TRANSFER_MISSING:
        return Api_Error(req, "404 Not Found", "upload_not_found");
    case TRANSFER_BUSY:
        return Api_Error(req, API_STATUS_CONFLICT, "upload_busy");
    case TRANSFER_OFFSET:
        return Api_Error(req, API_STATUS_CONFLICT, "offset_conflict");
    case TRANSFER_INTEGRITY:
        return Api_Error(req, API_STATUS_CONFLICT, "integrity_check_failed");
    case TRANSFER_FULL:
        return Api_Error(req, "413 Payload Too Large", "storage_limit");
    case TRANSFER_LOCKED:
        return Api_Error(req, API_STATUS_CONFLICT, "hardware_locked");
    default:
        return Api_Error(req, "503 Service Unavailable", "storage_error");
    }
}

static bool Api_HasToken(httpd_req_t *req)
{
    const char prefix[] = "Bearer ";
    char authorization[sizeof(prefix) + DEVICE_TOKEN_LENGTH];
    return httpd_req_get_hdr_value_len(req, "Authorization") == sizeof(authorization) - 1 &&
           httpd_req_get_hdr_value_str(req, "Authorization", authorization, sizeof(authorization)) == ESP_OK &&
           memcmp(authorization, prefix, sizeof(prefix) - 1) == 0 &&
           mbedtls_ct_memcmp(authorization + sizeof(prefix) - 1, api_config->token, DEVICE_TOKEN_LENGTH) == 0;
}

static cJSON *Api_ReadJson(httpd_req_t *req)
{
    if (!req->content_len || req->content_len > API_JSON_MAX) {
        return NULL;
    }
    char body[API_JSON_MAX + 1];
    size_t read = 0;
    int64_t deadline = esp_timer_get_time() + API_READ_DEADLINE_US;
    while (read < req->content_len && esp_timer_get_time() < deadline) {
        int count = httpd_req_recv(req, body + read, req->content_len - read);
        if (count <= 0) {
            return NULL;
        }
        read += count;
    }
    if (read != req->content_len || memchr(body, '\0', read)) {
        return NULL;
    }
    body[read] = '\0';
    if (strstr(body, "\\u0000")) {
        return NULL;
    }
    cJSON *json = cJSON_ParseWithLengthOpts(body, read + 1, NULL, true);
    if (!cJSON_IsObject(json)) {
        cJSON_Delete(json);
        return NULL;
    }
    return json;
}

static const char *Api_GetString(cJSON *document, const char *name)
{
    return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(document, name));
}

static bool Api_GetU32(cJSON *document, const char *name, uint32_t *value)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(document, name);
    if (!cJSON_IsNumber(item) || !isfinite(item->valuedouble) ||
        item->valuedouble < 0 || item->valuedouble > UINT32_MAX ||
        trunc(item->valuedouble) != item->valuedouble) {
        return false;
    }
    *value = (uint32_t)item->valuedouble;
    return true;
}

static bool Api_ReadKind(const char *kind, TransferKind *out)
{
    if (kind && strcmp(kind, "action") == 0) {
        *out = TRANSFER_ACTION;
    } else if (kind && strcmp(kind, "esp32") == 0) {
        *out = TRANSFER_ESP;
    } else if (kind && strcmp(kind, "stm32") == 0) {
        *out = TRANSFER_STM;
    } else {
        return false;
    }
    return true;
}

static bool Api_ReadModel(const char *value, uint32_t *model)
{
    if (!value || strlen(value) != 8 || strspn(value, "0123456789abcdefABCDEF") != 8) {
        return false;
    }
    *model = (uint32_t)strtoul(value, NULL, 16);
    return *model != 0;
}

static esp_err_t Api_Device(httpd_req_t *req)
{
    BoardLinkStatus stm = BoardLink_GetStatus();
    cJSON *document = cJSON_CreateObject();
    if (!document) {
        return Api_Error(req, "500 Internal Server Error", "response_error");
    }
    cJSON_AddNumberToObject(document, "protocol", 1);
    cJSON_AddStringToObject(document, "kind", "device");
    cJSON_AddStringToObject(document, "deviceId", api_config->device_id);
    cJSON_AddStringToObject(document, "espVersion", esp_app_get_description()->version);
    bool current = stm.fresh && stm.model_id == TrackFormat_GetModelId();
    bool idle = current && stm.state != MOTION_PROGRAM_PLAYING && stm.state != MOTION_PROGRAM_TEACHING &&
                stm.state != MOTION_PROGRAM_FAULT;
    cJSON_AddBoolToObject(document, "ready", idle && (stm.flags & MOTION_WIRE_EXECUTE));
    cJSON_AddStringToObject(document, "motionTicket", ActionControl_GetTicket());
    cJSON_AddNumberToObject(document, "periodUs", MOTION_PROGRAM_TEACH_PERIOD_MS * 1000U);
    cJSON_AddNumberToObject(document, "maxSamples", MOTION_PROGRAM_MAX_SAMPLES);
    if (current && stm.model_id == api_config->editor_model_id)
        cJSON_AddStringToObject(document, "editorModelSha256", api_config->editor_sha);
    cJSON_AddBoolToObject(document, "developerAllowed", false);
    cJSON_AddBoolToObject(document, "stmLink", stm.fresh);
    if (stm.fresh && stm.model_id) {
        char model[9];
        snprintf(model, sizeof(model), "%08lx", (unsigned long)stm.model_id);
        cJSON_AddStringToObject(document, "modelId", model);

    } else {
        cJSON_AddNullToObject(document, "modelId");
        cJSON_AddNullToObject(document, "calibrationRev");
    }
    cJSON *capabilities = cJSON_AddObjectToObject(document, "capabilities");
    if (!capabilities) {
        cJSON_Delete(document);
        return Api_Error(req, "500 Internal Server Error", "response_error");
    }
    cJSON_AddBoolToObject(capabilities, "upload", true);
    cJSON_AddBoolToObject(capabilities, "execute", current && (stm.flags & MOTION_WIRE_EXECUTE));
    cJSON_AddBoolToObject(capabilities, "teach", current && (stm.flags & MOTION_WIRE_TEACH));
    cJSON_AddBoolToObject(capabilities, "deleteAction", true);
    cJSON_AddBoolToObject(capabilities, "developer", false);
    cJSON_AddBoolToObject(capabilities, "otaEsp", Transfer_SignedEspEnabled() && Network_HasOtaInterlock());
    cJSON_AddBoolToObject(capabilities, "otaStm", false);
    cJSON_AddBoolToObject(capabilities, "otaStmStage", true);
    return Api_SendJson(req, "200 OK", document);
}

static esp_err_t Api_Actions(httpd_req_t *req)
{
    TransferSpec actions[TRANSFER_ACTION_CAPACITY];
    size_t count = Transfer_GetActions(actions);
    cJSON *document = cJSON_CreateObject();
    cJSON *entries = document ? cJSON_AddArrayToObject(document, "actions") : NULL;
    if (!entries) {
        cJSON_Delete(document);
        return Api_Error(req, "500 Internal Server Error", "response_error");
    }
    for (size_t index = 0; index < count; ++index) {
        char digest[TRANSFER_SHA_HEX + 1];
        Transfer_FormatDigest(actions[index].digest, digest);
        cJSON *action = cJSON_CreateObject();
        if (!action) {
            cJSON_Delete(document);
            return Api_Error(req, "500 Internal Server Error", "response_error");
        }
        cJSON_AddStringToObject(action, "id", actions[index].id);
        cJSON_AddStringToObject(action, "name", actions[index].name);
        cJSON_AddNumberToObject(action, "bytes", actions[index].size);
        cJSON_AddStringToObject(action, "sha256", digest);
        cJSON_AddItemToArray(entries, action);
    }
    return Api_SendJson(req, "200 OK", document);
}

static esp_err_t Api_Offset(httpd_req_t *req, const TransferOffset *offset, bool include_id)
{
    cJSON *document = cJSON_CreateObject();
    if (!document) {
        return Api_Error(req, "500 Internal Server Error", "response_error");
    }
    if (include_id) {
        cJSON_AddStringToObject(document, "uploadId", offset->upload_id);
    }
    cJSON_AddNumberToObject(document, "nextOffset", offset->next_offset);
    return Api_SendJson(req, "200 OK", document);
}

static esp_err_t Api_NewUpload(httpd_req_t *req)
{
    TransferSpec spec = {0};
    cJSON *json = Api_ReadJson(req);
    const char *id = Api_GetString(json, "id");
    const char *name = Api_GetString(json, "name");
    bool valid = Api_ReadKind(Api_GetString(json, "kind"), &spec.kind) &&
                 Api_GetU32(json, "bytes", &spec.size) && id && strlen(id) <= TRANSFER_ID_MAX &&
                 name && strlen(name) <= TRANSFER_NAME_MAX &&
                 Transfer_ParseDigest(Api_GetString(json, "sha256"), spec.digest);
    if (valid && spec.kind == TRANSFER_ACTION) {
        valid = Api_ReadModel(Api_GetString(json, "modelId"), &spec.model_id);
    }
    if (valid) {
        strcpy(spec.id, id);
        strcpy(spec.name, name);
    }
    cJSON_Delete(json);
    if (!valid) {
        return Api_Error(req, "400 Bad Request", "invalid_upload");
    }
    BoardLinkStatus stm = BoardLink_GetStatus();
    if (spec.kind == TRANSFER_ACTION &&
        (spec.model_id != TrackFormat_GetModelId() ||
         (stm.fresh && stm.model_id && spec.model_id != stm.model_id))) {
        return Api_Error(req, API_STATUS_CONFLICT, "model_mismatch");
    }
    if (spec.kind == TRANSFER_ACTION && spec.size > MOTION_PROGRAM_MAX_BYTES)
        return Api_Error(req, "413 Payload Too Large", "too_many_samples");
    if (ActionControl_IsReserved(spec.id))
        return Api_Error(req, API_STATUS_CONFLICT, "device_busy");
    TransferOffset offset;
    TransferResult result = Transfer_Begin(&spec, &offset);
    return result == TRANSFER_OK ? Api_Offset(req, &offset, true) : Api_TransferError(req, result);
}

static bool Api_ReadUploadId(const char *uri, char id[TRANSFER_UPLOAD_ID_HEX + 1], bool commit)
{
    const char *path = uri + sizeof(API_UPLOAD_PREFIX) - 1;
    if (strspn(path, "0123456789abcdef") != TRANSFER_UPLOAD_ID_HEX ||
        strcmp(path + TRANSFER_UPLOAD_ID_HEX, commit ? API_UPLOAD_COMMIT : "") != 0) {
        return false;
    }
    memcpy(id, path, TRANSFER_UPLOAD_ID_HEX);
    id[TRANSFER_UPLOAD_ID_HEX] = '\0';
    return true;
}

static esp_err_t Api_WriteChunk(httpd_req_t *req, const char *id)
{
    cJSON *json = Api_ReadJson(req);
    const char *encoded = Api_GetString(json, "data");
    uint32_t offset;
    uint8_t bytes[TRANSFER_CHUNK_MAX];
    size_t length = 0;
    bool valid = Api_GetU32(json, "offset", &offset) && encoded &&
                 mbedtls_base64_decode(bytes, sizeof(bytes), &length,
                                       (const unsigned char *)encoded, strlen(encoded)) == 0;
    cJSON_Delete(json);
    if (!valid) {
        return Api_Error(req, "400 Bad Request", "invalid_chunk");
    }
    TransferOffset progress;
    TransferResult result = Transfer_Write(id, offset, bytes, length, &progress);
    return result == TRANSFER_OK ? Api_Offset(req, &progress, false) : Api_TransferError(req, result);
}

static esp_err_t Api_CommitUpload(httpd_req_t *req, const char *id)
{
    TransferSpec committed;
    TransferResult result = Transfer_Commit(id, &committed);
    if (result != TRANSFER_OK) {
        return Api_TransferError(req, result);
    }
    cJSON *document = cJSON_CreateObject();
    if (!document) {
        return Api_Error(req, "500 Internal Server Error", "response_error");
    }
    cJSON_AddStringToObject(document, "id", committed.id);
    cJSON_AddStringToObject(document, "state", committed.kind == TRANSFER_ACTION ? "stored" : "staged");
    return Api_SendJson(req, "200 OK", document);
}

static esp_err_t Api_Upload(httpd_req_t *req)
{
    char id[TRANSFER_UPLOAD_ID_HEX + 1];
    if (!Api_ReadUploadId(req->uri, id, req->method == HTTP_POST)) {
        return Api_Error(req, "404 Not Found", "unknown_endpoint");
    }
    if (req->method == HTTP_PUT) {
        return Api_WriteChunk(req, id);
    }
    if (req->method == HTTP_POST) {
        return Api_CommitUpload(req, id);
    }
    TransferOffset offset;
    TransferResult result = Transfer_GetOffset(id, &offset);
    return result == TRANSFER_OK ? Api_Offset(req, &offset, false) : Api_TransferError(req, result);
}

static esp_err_t Api_Update(httpd_req_t *req)
{
    cJSON *json = Api_ReadJson(req);
    TransferKind kind;
    const char *id = Api_GetString(json, "id");
    if (!Api_ReadKind(Api_GetString(json, "kind"), &kind) || kind == TRANSFER_ACTION ||
        !id || !id[0] || strlen(id) > TRANSFER_ID_MAX ||
        !cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(json, "confirm"))) {
        cJSON_Delete(json);
        return Api_Error(req, "400 Bad Request", "update_confirmation_required");
    }
    if (kind == TRANSFER_STM) {
        cJSON_Delete(json);
        return Api_Error(req, API_STATUS_CONFLICT, "stm_bootloader_unconfirmed");
    }
    if (ActionControl_IsReserved(NULL)) {
        cJSON_Delete(json);
        return Api_Error(req, API_STATUS_CONFLICT, "device_busy");
    }
    TransferResult result = Transfer_ActivateEsp(id);
    if (result != TRANSFER_OK) {
        cJSON_Delete(json);
        return Api_TransferError(req, result);
    }
    cJSON *document = cJSON_CreateObject();
    if (document) {
        cJSON_AddStringToObject(document, "id", id);
        cJSON_AddStringToObject(document, "state", "rebooting");
    }
    cJSON_Delete(json);
    vTaskDelay(pdMS_TO_TICKS(API_RESTART_DELAY_MS));
    result = Transfer_CheckEspReboot();
    if (result != TRANSFER_OK) {
        cJSON_Delete(document);
        return Api_TransferError(req, result);
    }
    esp_err_t response = Api_SendJson(req, "202 Accepted", document);
    if (Transfer_CheckEspReboot() == TRANSFER_OK) {
        esp_restart();
    }
    ESP_LOGE("linqiao_wireless", "ESP reboot cancelled after motion interlock changed");
    return response;
}

static esp_err_t Api_ControlError(httpd_req_t *req, ActionControlResult result)
{
    switch (result) {
    case CONTROL_INVALID: return Api_Error(req, "400 Bad Request", "invalid_motion");
    case CONTROL_BUSY: return Api_Error(req, API_STATUS_CONFLICT, "device_busy");
    case CONTROL_MISSING: return Api_Error(req, "404 Not Found", "action_or_operation_missing");
    case CONTROL_CONFLICT: return Api_Error(req, API_STATUS_CONFLICT, "id_conflict");
    case CONTROL_LOCKED: return Api_Error(req, API_STATUS_CONFLICT, "hardware_locked");
    case CONTROL_LINK_LOST: return Api_Error(req, "503 Service Unavailable", "stm_link_unconfirmed");
    case CONTROL_STALE_TICKET: return Api_Error(req, API_STATUS_CONFLICT, "refresh_device_state");
    case CONTROL_START_POSE: return Api_Error(req, API_STATUS_CONFLICT, "start_pose_mismatch");
    case CONTROL_LIMIT: return Api_Error(req, API_STATUS_CONFLICT, "trajectory_limit");
    default: return Api_Error(req, "503 Service Unavailable", "storage_error");
    }
}

static bool Api_PathId(const char *path, const char *suffix, char id[TRANSFER_ID_MAX + 1])
{
    size_t n = strspn(path, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_");
    if (!n || n > TRANSFER_ID_MAX || strcmp(path + n, suffix)) return false;
    memcpy(id, path, n);
    id[n] = 0;
    return true;
}

static esp_err_t Api_DeleteAction(httpd_req_t *req)
{
    char id[TRANSFER_ID_MAX + 1];
    if (!Api_PathId(req->uri + strlen("/v1/actions/"), "/delete", id))
        return Api_Error(req, "404 Not Found", "unknown_endpoint");
    if (ActionControl_IsReserved(id)) return Api_ControlError(req, CONTROL_BUSY);
    TransferResult result = Transfer_DeleteAction(id);
    if (result != TRANSFER_OK) return Api_TransferError(req, result);
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "id", id);
    cJSON_AddStringToObject(json, "state", "deleted");
    return Api_SendJson(req, "200 OK", json);
}

static esp_err_t Api_Control(httpd_req_t *req)
{
    static const char *const states[] = {"accepted", "running", "completed", "stopped", "fault",
                                         "recording", "recorded", "saved", "cancelled"};
    bool teaching = strncmp(req->uri, "/v1/teach", 9) == 0;
    ActionControlKind kind = teaching ? CONTROL_TEACH : CONTROL_PLAY;
    ActionControlEntry entry = {0};
    ActionControlResult result = CONTROL_INVALID;
    bool teach_idle = false;
    cJSON *body = req->method == HTTP_POST ? Api_ReadJson(req) : NULL;
    if (teaching) {
        const char *id = Api_GetString(body, "id");
        if (req->method == HTTP_GET) {
            result = ActionControl_GetEntry(kind, NULL, &entry);
            teach_idle = result == CONTROL_MISSING;
        } else if (!strcmp(req->uri, "/v1/teach/start"))
            result = ActionControl_Start(kind, id, Api_GetString(body, "name"), Api_GetString(body, "ticket"), &entry);
        else if (!strcmp(req->uri, "/v1/teach/save")) result = ActionControl_SaveTeach(id, &entry);
        else if (!strcmp(req->uri, "/v1/teach/cancel")) result = ActionControl_Stop(kind, id, &entry);
    } else if (!strcmp(req->uri, "/v1/operations")) {
        result = ActionControl_Start(kind, Api_GetString(body, "operationId"), Api_GetString(body, "actionId"),
                                     Api_GetString(body, "ticket"), &entry);
    } else {
        char id[TRANSFER_ID_MAX + 1];
        bool stop = req->method == HTTP_POST;
        if (Api_PathId(req->uri + strlen("/v1/operations/"), stop ? "/stop" : "", id))
            result = stop ? ActionControl_Stop(kind, id, &entry) : ActionControl_GetEntry(kind, id, &entry);
    }
    cJSON_Delete(body);
    if (result != CONTROL_OK && !teach_idle) return Api_ControlError(req, result);
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, teaching ? "id" : "operationId", entry.id);
    if (teaching) cJSON_AddNumberToObject(json, "samples", entry.samples);
    else cJSON_AddStringToObject(json, "actionId", entry.action);
    cJSON_AddBoolToObject(json, "stopConfirmed", entry.stop_confirmed);
    cJSON_AddStringToObject(json, "state", teach_idle ? "idle" : states[entry.state]);
    return Api_SendJson(req, "200 OK", json);
}

static esp_err_t Api_Locked(httpd_req_t *req)
{
    return Api_Error(req, API_STATUS_CONFLICT, "hardware_locked");
}

typedef esp_err_t (*ApiHandler)(httpd_req_t *);
typedef struct {
    const char *uri;
    httpd_method_t method;
    ApiHandler handler;
} ApiRoute;

static esp_err_t Api_Authorize(httpd_req_t *req)
{
    const ApiRoute *route = req->user_ctx;
    if (strlen(req->uri) > API_URI_MAX || req->content_len > API_JSON_MAX) {
        Api_Error(req, "413 Payload Too Large", "request_limit");
        return ESP_FAIL;
    }
    if (!Api_HasToken(req)) {
        Api_Error(req, "401 Unauthorized", "authentication_required");
        return ESP_FAIL;
    }
    if (!DeviceConfig_IsClaimed()) {
        if (route->handler != Api_Device || !Network_IsPairingOpen()) {
            Api_Error(req, API_STATUS_CONFLICT, "physical_pairing_required");
            return ESP_FAIL;
        }
        if (DeviceConfig_Claim() != DEVICE_CONFIG_OK) {
            return Api_Error(req, "503 Service Unavailable", "claim_storage_error");
        }
    }
    return route->handler(req);
}

ApiResult Api_Init(const DeviceConfig *config)
{
    static const ApiRoute routes[] = {
        {"/v1/device", HTTP_GET, Api_Device},
        {"/v1/actions", HTTP_GET, Api_Actions},
        {"/v1/uploads", HTTP_POST, Api_NewUpload},
        {API_UPLOAD_PREFIX "*", HTTP_GET, Api_Upload},
        {API_UPLOAD_PREFIX "*", HTTP_PUT, Api_Upload},
        {API_UPLOAD_PREFIX "*", HTTP_POST, Api_Upload},
        {"/v1/operations", HTTP_POST, Api_Control},
        {"/v1/operations/*", HTTP_GET, Api_Control},
        {"/v1/operations/*", HTTP_POST, Api_Control},
        {"/v1/teach", HTTP_GET, Api_Control},
        {"/v1/teach/start", HTTP_POST, Api_Control},
        {"/v1/teach/save", HTTP_POST, Api_Control},
        {"/v1/teach/cancel", HTTP_POST, Api_Control},
        {"/v1/actions/*", HTTP_POST, Api_DeleteAction},
        {"/v1/developer/*", HTTP_POST, Api_Locked},
        {"/v1/updates", HTTP_POST, Api_Update}
    };
    if (!config || ActionControl_Init() != CONTROL_OK) {
        return API_START_ERROR;
    }
    api_config = config;
    httpd_ssl_config_t server_config = HTTPD_SSL_CONFIG_DEFAULT();
    server_config.servercert = (const unsigned char *)config->tls_cert;
    server_config.servercert_len = config->tls_cert_len;
    server_config.prvtkey_pem = (const unsigned char *)config->tls_key;
    server_config.prvtkey_len = config->tls_key_len;
    server_config.httpd.uri_match_fn = httpd_uri_match_wildcard;
    server_config.httpd.max_uri_handlers = sizeof(routes) / sizeof(routes[0]);
    server_config.httpd.stack_size = API_TLS_STACK_SIZE;
    server_config.httpd.recv_wait_timeout = API_SOCKET_TIMEOUT_SECONDS;
    server_config.httpd.send_wait_timeout = API_SOCKET_TIMEOUT_SECONDS;
    httpd_handle_t server = NULL;
    if (httpd_ssl_start(&server, &server_config) != ESP_OK) {
        return API_START_ERROR;
    }
    for (size_t index = 0; index < sizeof(routes) / sizeof(routes[0]); ++index) {
        const httpd_uri_t endpoint = {
            .uri = routes[index].uri,
            .method = routes[index].method,
            .handler = Api_Authorize,
            .user_ctx = (void *)&routes[index]
        };
        if (httpd_register_uri_handler(server, &endpoint) != ESP_OK) {
            httpd_ssl_stop(server);
            return API_START_ERROR;
        }
    }
    return API_OK;
}
