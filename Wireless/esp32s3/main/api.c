#include "api.h"
#include "action_control.h"

#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "board_link.h"
#include "ble_remote.h"
#include "cJSON.h"
#include "esp_app_desc.h"
#include "esp_http_server.h"
#include "esp_https_server.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mbedtls/base64.h"
#include "network.h"
#include "pin_diag.h"
#include "robot_fk.h"
#include "robot_geometry.h"
#include "robot_limits.h"
#include "track_format.h"
#include "transfer.h"

#define API_URI_MAX 128
#define API_JSON_MAX 1536
#define API_HTTP_STACK_SIZE 8192
#define API_TLS_STACK_SIZE 12288
#define API_SOCKET_TIMEOUT_SECONDS 10
#define API_READ_DEADLINE_US (8LL * 1000 * 1000)
#define API_OTA_STREAM_DEADLINE_US (120LL * 1000 * 1000)
#define API_OTA_STREAM_BUF 2048U
#define API_RESTART_DELAY_MS 500U
#define API_STATUS_CONFLICT "409 Conflict"
#define API_UPLOAD_PREFIX "/v1/uploads/"
#define API_UPLOAD_COMMIT "/commit"

static const char *const api_tag = "linqiao_api";
static DeviceConfig *api_config;

static const char api_ota_html[] =
    "<!DOCTYPE html><html lang='zh-CN'><head><meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>Arm-R9F 无线烧录与配置</title><style>"
    "body{font-family:system-ui,sans-serif;max-width:560px;margin:20px auto;padding:0 14px;background:#0f172a;color:#e2e8f0}"
    "h1{font-size:20px;margin:0 0 12px}.card{background:#1e293b;border-radius:10px;padding:16px;margin-bottom:14px}"
    "label{display:block;font-size:13px;color:#94a3b8;margin:8px 0 4px}"
    "input,select,button{width:100%;box-sizing:border-box;padding:10px;border-radius:8px;border:1px solid #334155;background:#0f172a;color:#f8fafc;font-size:14px}"
    "button{background:#0284c7;border:none;font-weight:600;margin-top:12px;cursor:pointer}button:disabled{opacity:.5}"
    "pre{background:#020617;padding:10px;border-radius:8px;overflow:auto;font-size:12px;margin:8px 0 0}"
    ".bar{height:8px;background:#334155;border-radius:4px;overflow:hidden;margin-top:10px}"
    ".fill{height:100%;width:0;background:#38bdf8;transition:width .15s}"
    "</style></head><body><h1>Arm-R9F 无线烧录 / Wi-Fi 配置</h1>"
    "<div class='card'><strong>设备状态</strong><pre id='st'>读取中...</pre>"
    "<button onclick='refresh()'>刷新状态</button></div>"
    "<div class='card'><strong>无线烧录 (OTA)</strong>"
    "<label>烧录密码</label><input id='pw' type='password' placeholder='默认密码'>"
    "<label>目标芯片</label><select id='tgt'>"
    "<option value='stm32'>STM32G474 主控固件 (consumer_g474.bin)</option>"
    "<option value='esp32'>ESP32-S3 无线固件 (linqiao_wireless.bin)</option></select>"
    "<label>固件文件 (.bin)</label><input id='bin' type='file' accept='.bin'>"
    "<button id='fbtn' onclick='flash()'>开始无线烧录</button>"
    "<div class='bar'><div class='fill' id='prog'></div></div>"
    "<pre id='flog'>就绪</pre></div>"
    "<div class='card'><strong>机械臂快捷控制 (SRA_ver1.4)</strong>"
    "<button onclick=\"robotCmd('/robot/return-init')\">回初始姿态（往前趴平）</button>"
    "<button style='background:#dc2626' onclick=\"robotCmd('/robot/stop')\">软件停止 / 保持（非实体急停）</button>"
    "<pre id='rlog'>就绪（输入上方密码后可操控）</pre></div>"
    "<div class='card'><strong>连接路由器 Wi-Fi (可选)</strong>"
    "<label>路由器 SSID (留空清除)</label><input id='ssid' placeholder='Wi-Fi 名称'>"
    "<label>路由器密码</label><input id='wpass' type='password' placeholder='Wi-Fi 密码'>"
    "<button onclick='saveWifi()'>保存并连接</button>"
    "<pre id='wlog'>直连热点 192.168.4.1 始终可用</pre></div>"
    "<script>"
    "async function refresh(){try{let r=await fetch('/status');document.getElementById('st').textContent="
    "JSON.stringify(await r.json(),null,2);}catch(e){document.getElementById('st').textContent='错误: '+e;}}"
    "function flash(){let f=document.getElementById('bin').files[0],pw=document.getElementById('pw').value,"
    "tgt=document.getElementById('tgt').value,log=document.getElementById('flog'),btn=document.getElementById('fbtn');"
    "if(!pw){log.textContent='请先输入密码';return;}if(!f){log.textContent='请选择 .bin 文件';return;}"
    "btn.disabled=true;log.textContent='上传并烧录中...';let x=new XMLHttpRequest();"
    "x.open('POST','/ota/'+tgt,true);x.setRequestHeader('X-OTA-Password',pw);"
    "x.setRequestHeader('Content-Type','application/octet-stream');"
    "x.upload.onprogress=e=>{if(e.lengthComputable)document.getElementById('prog').style.width="
    "(e.loaded*100/e.total).toFixed(1)+'%';};"
    "x.onload=()=>{btn.disabled=false;log.textContent='HTTP '+x.status+'\\n'+x.responseText;setTimeout(refresh,1500);};"
    "x.onerror=()=>{btn.disabled=false;log.textContent='网络中断（设备可能正在重启）';};"
    "x.send(f);}"
    "async function robotCmd(path){let pw=document.getElementById('pw').value,log=document.getElementById('rlog');"
    "if(!pw){log.textContent='请先输入上方密码';return;}"
    "let r=await fetch(path,{method:'POST',headers:{'Content-Type':'application/json','X-OTA-Password':pw},body:'{}'});"
    "log.textContent='HTTP '+r.status+'\\n'+await r.text();setTimeout(refresh,500);}"
    "async function saveWifi(){let pw=document.getElementById('pw').value,log=document.getElementById('wlog');"
    "if(!pw){log.textContent='请在上方输入烧录密码';return;}"
    "let r=await fetch('/wifi',{method:'POST',headers:{'Content-Type':'application/json','X-OTA-Password':pw},"
    "body:JSON.stringify({password:pw,ssid:document.getElementById('ssid').value,pass:document.getElementById('wpass').value})});"
    "log.textContent='HTTP '+r.status+'\\n'+await r.text();setTimeout(refresh,1500);}"
    "refresh();</script></body></html>";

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

static bool Api_ExtractCredential(httpd_req_t *req, char out[DEVICE_TOKEN_LENGTH + 1])
{
    size_t hdr_len = httpd_req_get_hdr_value_len(req, "X-OTA-Password");
    if (hdr_len > 0 && hdr_len <= DEVICE_TOKEN_LENGTH &&
        httpd_req_get_hdr_value_str(req, "X-OTA-Password", out, DEVICE_TOKEN_LENGTH + 1) == ESP_OK) {
        return true;
    }
    const char prefix[] = "Bearer ";
    size_t auth_len = httpd_req_get_hdr_value_len(req, "Authorization");
    if (auth_len > sizeof(prefix) - 1 && auth_len <= (sizeof(prefix) - 1) + DEVICE_TOKEN_LENGTH) {
        char buf[sizeof(prefix) + DEVICE_TOKEN_LENGTH];
        if (httpd_req_get_hdr_value_str(req, "Authorization", buf, sizeof(buf)) == ESP_OK &&
            memcmp(buf, prefix, sizeof(prefix) - 1) == 0) {
            strcpy(out, buf + sizeof(prefix) - 1);
            return true;
        }
    }
    size_t qlen = httpd_req_get_url_query_len(req);
    if (qlen > 0 && qlen < API_URI_MAX) {
        char query[API_URI_MAX + 1];
        if (httpd_req_get_url_query_str(req, query, sizeof(query)) == ESP_OK &&
            httpd_query_key_value(query, "password", out, DEVICE_TOKEN_LENGTH + 1) == ESP_OK) {
            return true;
        }
    }
    return false;
}

static bool Api_HasPassword(httpd_req_t *req)
{
    char cred[DEVICE_TOKEN_LENGTH + 1];
    return Api_ExtractCredential(req, cred) && DeviceConfig_CheckPassword(api_config, cred);
}

static bool Api_HasAuth(httpd_req_t *req)
{
    char cred[DEVICE_TOKEN_LENGTH + 1];
    return Api_ExtractCredential(req, cred) && DeviceConfig_CheckAuth(api_config, cred);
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
        if (count == HTTPD_SOCK_ERR_TIMEOUT) {
            continue;
        }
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

static esp_err_t Api_WebPage(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, api_ota_html, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t Api_DiagEspPins(httpd_req_t *req)
{
    if (!Api_HasPassword(req)) {
        return Api_Error(req, "401 Unauthorized", "invalid_password");
    }
    cJSON *doc = PinDiag_RunEsp32();
    if (!doc) {
        return Api_Error(req, "500 Internal Server Error", "diag_error");
    }
    return Api_SendJson(req, "200 OK", doc);
}

static esp_err_t Api_DiagStmPins(httpd_req_t *req)
{
    if (!Api_HasPassword(req)) {
        return Api_Error(req, "401 Unauthorized", "invalid_password");
    }
    cJSON *doc = PinDiag_ReadStm32();
    if (!doc) {
        return Api_Error(req, "503 Service Unavailable", "stm_diag_unavailable");
    }
    return Api_SendJson(req, "200 OK", doc);
}

static bool Api_ParseQueryU32(const char *query, const char *key, uint32_t *out)
{
    char val[24];
    if (httpd_query_key_value(query, key, val, sizeof(val)) != ESP_OK) {
        return false;
    }
    char *end = NULL;
    unsigned long parsed = strtoul(val, &end, 0);
    if (!end || *end != '\0') {
        return false;
    }
    *out = (uint32_t)parsed;
    return true;
}

static int Api_HexNibble(char ch)
{
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

static esp_err_t Api_BenchRead(httpd_req_t *req)
{
    if (!Api_HasPassword(req)) {
        return Api_Error(req, "401 Unauthorized", "invalid_password");
    }
    uint32_t offset = 0;
    uint32_t count = MOTION_WIRE_CHUNK;
    char query[96] = {0};
    if (httpd_req_get_url_query_str(req, query, sizeof(query)) == ESP_OK) {
        (void)Api_ParseQueryU32(query, "offset", &offset);
        (void)Api_ParseQueryU32(query, "len", &count);
    }
    if (count == 0 || count > MOTION_WIRE_CHUNK) {
        return Api_Error(req, "400 Bad Request", "invalid_length");
    }
    BoardLinkStatus stm = BoardLink_GetStatus();
    if (!stm.fresh || stm.boot == 0) {
        return Api_Error(req, "503 Service Unavailable", "stm_link_unconfirmed");
    }
    uint8_t payload[8];
    MotionWire_WriteU32(payload, offset);
    MotionWire_WriteU32(payload + 4, count);
    uint8_t raw[MOTION_WIRE_CHUNK];
    BoardLinkStatus reply = {0};
    BoardLinkResult res = BoardLink_Exchange(MOTION_WIRE_READ, stm.boot, payload, sizeof(payload),
                                             raw, count, &reply);
    if (res == BOARD_LINK_REJECTED) {
        return Api_Error(req, API_STATUS_CONFLICT, "bench_read_rejected");
    }
    if (res != BOARD_LINK_OK) {
        return Api_Error(req, "503 Service Unavailable", "stm_read_failed");
    }
    char hex[MOTION_WIRE_CHUNK * 2 + 1];
    static const char digits[] = "0123456789abcdef";
    for (uint32_t i = 0; i < count; ++i) {
        hex[i * 2] = digits[(raw[i] >> 4) & 0x0FU];
        hex[i * 2 + 1] = digits[raw[i] & 0x0FU];
    }
    hex[count * 2] = '\0';
    cJSON *doc = cJSON_CreateObject();
    if (!doc) {
        return Api_Error(req, "500 Internal Server Error", "response_error");
    }
    cJSON_AddBoolToObject(doc, "ok", true);
    cJSON_AddNumberToObject(doc, "stmBoot", reply.boot);
    cJSON_AddNumberToObject(doc, "stmState", reply.state);
    cJSON_AddNumberToObject(doc, "flags", reply.flags);
    cJSON_AddNumberToObject(doc, "offset", offset);
    cJSON_AddNumberToObject(doc, "len", count);
    cJSON_AddStringToObject(doc, "hex", hex);
    return Api_SendJson(req, "200 OK", doc);
}

static esp_err_t Api_BenchWrite(httpd_req_t *req)
{
    if (!Api_HasPassword(req)) {
        return Api_Error(req, "401 Unauthorized", "invalid_password");
    }
    cJSON *json = Api_ReadJson(req);
    uint32_t offset = 0;
    const char *hex = Api_GetString(json, "hex");
    if (!json || !Api_GetU32(json, "offset", &offset) || !hex) {
        cJSON_Delete(json);
        return Api_Error(req, "400 Bad Request", "invalid_bench_write");
    }
    size_t hex_len = strlen(hex);
    if (hex_len == 0 || (hex_len & 1U) != 0U || hex_len > MOTION_WIRE_CHUNK * 2U) {
        cJSON_Delete(json);
        return Api_Error(req, "400 Bad Request", "invalid_hex_length");
    }
    uint8_t payload[4 + MOTION_WIRE_CHUNK];
    MotionWire_WriteU32(payload, offset);
    size_t data_len = hex_len / 2U;
    for (size_t i = 0; i < data_len; ++i) {
        int hi = Api_HexNibble(hex[i * 2U]);
        int lo = Api_HexNibble(hex[i * 2U + 1U]);
        if (hi < 0 || lo < 0) {
            cJSON_Delete(json);
            return Api_Error(req, "400 Bad Request", "invalid_hex");
        }
        payload[4U + i] = (uint8_t)((hi << 4) | lo);
    }
    cJSON_Delete(json);

    BoardLinkStatus stm = BoardLink_GetStatus();
    if (!stm.fresh || stm.boot == 0) {
        return Api_Error(req, "503 Service Unavailable", "stm_link_unconfirmed");
    }
    BoardLinkStatus reply = {0};
    BoardLinkResult res = BoardLink_Exchange(MOTION_WIRE_WRITE, stm.boot, payload, 4U + data_len,
                                             NULL, 0, &reply);
    if (res == BOARD_LINK_REJECTED) {
        return Api_Error(req, API_STATUS_CONFLICT, "bench_write_rejected");
    }
    if (res != BOARD_LINK_OK) {
        return Api_Error(req, "503 Service Unavailable", "stm_write_failed");
    }
    cJSON *doc = cJSON_CreateObject();
    if (!doc) {
        return Api_Error(req, "500 Internal Server Error", "response_error");
    }
    cJSON_AddBoolToObject(doc, "ok", true);
    cJSON_AddNumberToObject(doc, "stmBoot", reply.boot);
    cJSON_AddNumberToObject(doc, "stmState", reply.state);
    cJSON_AddNumberToObject(doc, "result", reply.result);
    return Api_SendJson(req, "200 OK", doc);
}

static esp_err_t Api_Status(httpd_req_t *req)
{
    NetworkInfo net;
    Network_GetInfo(&net);
    BoardLinkStatus stm = BoardLink_GetStatus();
    cJSON *doc = cJSON_CreateObject();
    if (!doc) {
        return Api_Error(req, "500 Internal Server Error", "response_error");
    }
    const esp_partition_t *running = esp_ota_get_running_partition();
    cJSON_AddStringToObject(doc, "board", "Arm-R9F");
    cJSON_AddStringToObject(doc, "deviceId", api_config->device_id);
    cJSON_AddStringToObject(doc, "espVersion", esp_app_get_description()->version);
    cJSON_AddStringToObject(doc, "partition", running ? running->label : "unknown");
    cJSON_AddNumberToObject(doc, "resetReason", (int)esp_reset_reason());
    cJSON_AddStringToObject(doc, "apSsid", net.ap_ssid);
    cJSON_AddStringToObject(doc, "apIp", net.ap_ip);
    cJSON_AddStringToObject(doc, "staSsid", net.sta_ssid);
    cJSON_AddStringToObject(doc, "staIp", net.sta_ip);
    cJSON_AddBoolToObject(doc, "staConnected", net.sta_connected);
    cJSON_AddBoolToObject(doc, "bleConnected", net.ble_connected);
    cJSON_AddNumberToObject(doc, "bleControl", BLE_REMOTE_VERSION);
    cJSON_AddNumberToObject(doc, "bleChain", 1);
    cJSON_AddBoolToObject(doc, "stmLink", stm.fresh);
    cJSON_AddBoolToObject(doc, "stmReady", stm.fresh && (stm.flags & MOTION_WIRE_EXECUTE));
    cJSON_AddBoolToObject(doc, "stmOta", stm.fresh && (stm.flags & MOTION_WIRE_OTA_STM));
    cJSON_AddNumberToObject(doc, "stmBoot", stm.fresh ? stm.boot : 0);
    cJSON_AddNumberToObject(doc, "stmState", stm.fresh ? stm.state : 0);
    if (stm.fresh && stm.model_id) {
        char model[9];
        snprintf(model, sizeof(model), "%08lx", (unsigned long)stm.model_id);
        cJSON_AddStringToObject(doc, "modelId", model);
    } else {
        cJSON_AddNullToObject(doc, "modelId");
    }
    return Api_SendJson(req, "200 OK", doc);
}

static esp_err_t Api_WifiConfig(httpd_req_t *req)
{
    cJSON *json = Api_ReadJson(req);
    if (!json) {
        return Api_Error(req, "400 Bad Request", "invalid_json");
    }
    const char *body_pw = Api_GetString(json, "password");
    bool auth_ok = Api_HasPassword(req) || DeviceConfig_CheckPassword(api_config, body_pw);
    if (!auth_ok) {
        cJSON_Delete(json);
        return Api_Error(req, "401 Unauthorized", "invalid_password");
    }
    const char *ssid = Api_GetString(json, "ssid");
    const char *pass = Api_GetString(json, "pass");
    if (!ssid) {
        cJSON_Delete(json);
        return Api_Error(req, "400 Bad Request", "missing_ssid");
    }
    NetworkResult applied = Network_SetSta(ssid, pass ? pass : "");
    cJSON_Delete(json);
    if (applied == NETWORK_INVALID_ARGUMENT) {
        return Api_Error(req, "400 Bad Request", "invalid_wifi_credentials");
    }
    if (applied != NETWORK_OK) {
        return Api_Error(req, "503 Service Unavailable", "wifi_apply_error");
    }
    cJSON *doc = cJSON_CreateObject();
    if (doc) {
        cJSON_AddBoolToObject(doc, "ok", true);
        cJSON_AddStringToObject(doc, "staSsid", api_config->sta_ssid);
    }
    return Api_SendJson(req, "200 OK", doc);
}

static esp_err_t Api_DirectOtaEsp(httpd_req_t *req)
{
    if (!Api_HasPassword(req)) {
        return Api_Error(req, "401 Unauthorized", "invalid_password");
    }
    BoardLinkStatus stm = BoardLink_GetStatus();
    if (ActionControl_IsReserved(NULL) ||
        (stm.fresh && (stm.state == MOTION_PROGRAM_PLAYING || stm.state == MOTION_PROGRAM_TEACHING))) {
        return Api_Error(req, API_STATUS_CONFLICT, "device_busy");
    }
    if (req->content_len == 0) {
        return Api_Error(req, "400 Bad Request", "empty_firmware");
    }

    esp_ota_handle_t ota = 0;
    const esp_partition_t *part = NULL;
    TransferResult begin_res = Transfer_DirectEspBegin(req->content_len, &ota, &part);
    if (begin_res != TRANSFER_OK) {
        return Api_TransferError(req, begin_res);
    }

    uint8_t *buf = malloc(API_OTA_STREAM_BUF);
    if (!buf) {
        esp_ota_abort(ota);
        return Api_Error(req, "500 Internal Server Error", "out_of_memory");
    }

    size_t remaining = req->content_len;
    int64_t deadline = esp_timer_get_time() + API_OTA_STREAM_DEADLINE_US;
    bool stream_ok = true;
    while (remaining > 0) {
        if (esp_timer_get_time() >= deadline) {
            stream_ok = false;
            break;
        }
        size_t want = remaining > API_OTA_STREAM_BUF ? API_OTA_STREAM_BUF : remaining;
        int n = httpd_req_recv(req, (char *)buf, want);
        if (n == HTTPD_SOCK_ERR_TIMEOUT) {
            continue;
        }
        if (n <= 0 || esp_ota_write(ota, buf, (size_t)n) != ESP_OK) {
            stream_ok = false;
            break;
        }
        remaining -= (size_t)n;
    }
    free(buf);

    if (!stream_ok) {
        esp_ota_abort(ota);
        return Api_Error(req, "400 Bad Request", "upload_interrupted");
    }
    TransferResult commit_res = Transfer_DirectEspCommit(ota, part);
    if (commit_res != TRANSFER_OK) {
        return Api_TransferError(req, commit_res);
    }

    cJSON *doc = cJSON_CreateObject();
    if (doc) {
        cJSON_AddBoolToObject(doc, "ok", true);
        cJSON_AddStringToObject(doc, "target", "esp32");
        cJSON_AddNumberToObject(doc, "bytes", req->content_len);
        cJSON_AddStringToObject(doc, "state", "rebooting");
    }
    ESP_LOGI(api_tag, "ESP32 OTA complete (%u bytes), rebooting", (unsigned)req->content_len);
    esp_err_t resp = Api_SendJson(req, "200 OK", doc);
    vTaskDelay(pdMS_TO_TICKS(API_RESTART_DELAY_MS));
    esp_restart();
    return resp;
}

static esp_err_t Api_DirectOtaStm(httpd_req_t *req)
{
    if (!Api_HasPassword(req)) {
        return Api_Error(req, "401 Unauthorized", "invalid_password");
    }
    BoardLinkStatus stm = BoardLink_GetStatus();
    if (!stm.fresh) {
        return Api_Error(req, "503 Service Unavailable", "stm_link_unconfirmed");
    }
    if (!(stm.flags & MOTION_WIRE_OTA_STM)) {
        return Api_Error(req, API_STATUS_CONFLICT, "stm_ota_unsupported");
    }
    if (ActionControl_IsReserved(NULL) ||
        stm.state == MOTION_PROGRAM_PLAYING || stm.state == MOTION_PROGRAM_TEACHING) {
        return Api_Error(req, API_STATUS_CONFLICT, "device_busy");
    }
    if (req->content_len < TRANSFER_STM_MIN_BYTES || req->content_len > TRANSFER_STM_MAX_BYTES) {
        return Api_Error(req, "400 Bad Request", "invalid_stm32_size");
    }

    const esp_partition_t *part = NULL;
    TransferResult begin_res = Transfer_DirectStmBegin(req->content_len, &part);
    if (begin_res != TRANSFER_OK) {
        return Api_TransferError(req, begin_res);
    }

    uint8_t *buf = malloc(API_OTA_STREAM_BUF);
    if (!buf) {
        return Api_Error(req, "500 Internal Server Error", "out_of_memory");
    }

    uint8_t first8[8] = {0};
    size_t received = 0;
    uint32_t crc = UINT32_MAX;
    int64_t deadline = esp_timer_get_time() + API_OTA_STREAM_DEADLINE_US;
    bool stream_ok = true;
    bool header_ok = true;

    while (received < req->content_len) {
        if (esp_timer_get_time() >= deadline) {
            stream_ok = false;
            break;
        }
        size_t want = req->content_len - received;
        if (want > API_OTA_STREAM_BUF) want = API_OTA_STREAM_BUF;
        int n = httpd_req_recv(req, (char *)buf, want);
        if (n == HTTPD_SOCK_ERR_TIMEOUT) {
            continue;
        }
        if (n <= 0) {
            stream_ok = false;
            break;
        }
        if (received < sizeof(first8)) {
            size_t copy = sizeof(first8) - received;
            if (copy > (size_t)n) copy = (size_t)n;
            memcpy(first8 + received, buf, copy);
            if (received + copy == sizeof(first8) && !Transfer_ValidStm32Header(first8)) {
                header_ok = false;
                break;
            }
        }
        if (esp_partition_write(part, received, buf, (size_t)n) != ESP_OK) {
            stream_ok = false;
            break;
        }
        crc = TrackCrc_Update(crc, buf, (size_t)n);
        received += (size_t)n;
    }
    free(buf);

    if (!header_ok) {
        return Api_Error(req, "400 Bad Request", "invalid_stm32_image");
    }
    if (!stream_ok || received != req->content_len) {
        return Api_Error(req, "400 Bad Request", "upload_interrupted");
    }

    uint32_t final_crc = crc ^ UINT32_MAX;
    BoardLinkResult flashed = BoardLink_FlashStm32(part, req->content_len, final_crc);
    if (flashed == BOARD_LINK_REJECTED) {
        return Api_Error(req, API_STATUS_CONFLICT, "stm_ota_rejected");
    }
    if (flashed != BOARD_LINK_OK) {
        return Api_Error(req, "503 Service Unavailable", "stm_flash_failed");
    }

    char crc_hex[9];
    snprintf(crc_hex, sizeof(crc_hex), "%08lx", (unsigned long)final_crc);
    cJSON *doc = cJSON_CreateObject();
    if (doc) {
        cJSON_AddBoolToObject(doc, "ok", true);
        cJSON_AddStringToObject(doc, "target", "stm32");
        cJSON_AddNumberToObject(doc, "bytes", req->content_len);
        cJSON_AddStringToObject(doc, "crc32", crc_hex);
        cJSON_AddStringToObject(doc, "state", "flashed_rebooting");
    }
    return Api_SendJson(req, "200 OK", doc);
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
    cJSON_AddBoolToObject(capabilities, "otaEsp", Transfer_SignedEspEnabled());
    cJSON_AddBoolToObject(capabilities, "otaStm", stm.fresh && (stm.flags & MOTION_WIRE_OTA_STM));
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
    const char *body_pw = Api_GetString(json, "password");
    if (!Api_ReadKind(Api_GetString(json, "kind"), &kind) || kind == TRANSFER_ACTION ||
        !id || !id[0] || strlen(id) > TRANSFER_ID_MAX ||
        !cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(json, "confirm"))) {
        cJSON_Delete(json);
        return Api_Error(req, "400 Bad Request", "update_confirmation_required");
    }
    if (!Api_HasPassword(req) && !DeviceConfig_CheckPassword(api_config, body_pw)) {
        cJSON_Delete(json);
        return Api_Error(req, "401 Unauthorized", "invalid_password");
    }
    if (ActionControl_IsReserved(NULL)) {
        cJSON_Delete(json);
        return Api_Error(req, API_STATUS_CONFLICT, "device_busy");
    }
    if (kind == TRANSFER_STM) {
        TransferResult result = Transfer_ActivateStm(id);
        cJSON_Delete(json);
        if (result != TRANSFER_OK) {
            return Api_TransferError(req, result);
        }
        cJSON *document = cJSON_CreateObject();
        if (document) {
            cJSON_AddStringToObject(document, "id", id);
            cJSON_AddStringToObject(document, "state", "flashed_rebooting");
        }
        return Api_SendJson(req, "202 Accepted", document);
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
    esp_err_t response = Api_SendJson(req, "202 Accepted", document);
    vTaskDelay(pdMS_TO_TICKS(API_RESTART_DELAY_MS));
    esp_restart();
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

static esp_err_t Api_RobotState(httpd_req_t *req)
{
    BoardLinkStatus stm = BoardLink_GetStatus();
    cJSON *doc = cJSON_CreateObject();
    if (!doc) {
        return Api_Error(req, "500 Internal Server Error", "response_error");
    }
    cJSON_AddStringToObject(doc, "model", "SRA_ver1.4");
    cJSON_AddStringToObject(doc, "board", "Arm-R9F");
    bool compatible = stm.fresh && stm.model_id == TrackFormat_GetModelId();
    cJSON_AddBoolToObject(doc, "stmLink", stm.fresh);
    cJSON_AddBoolToObject(doc, "modelMatch", compatible);
    cJSON_AddBoolToObject(doc, "canExecute", compatible && (stm.flags & MOTION_WIRE_EXECUTE));
    cJSON_AddBoolToObject(doc, "canTeach", compatible && (stm.flags & MOTION_WIRE_TEACH));
    cJSON_AddNumberToObject(doc, "stmBoot", stm.fresh ? stm.boot : 0);
    cJSON_AddNumberToObject(doc, "stmState", stm.fresh ? stm.state : 0);
    cJSON_AddNumberToObject(doc, "motionResult", stm.fresh ? stm.motion_result : 0);
    cJSON_AddNumberToObject(doc, "owner", stm.fresh ? stm.owner : 0);

    JointVec6f init_pose, home_pose;
    if (RobotGeometry_GetFrozenPose(ROBOT_INIT_PRONE, &init_pose) == ARM_OK) {
        cJSON *arr = cJSON_AddArrayToObject(doc, "initProneDeg");
        for (unsigned i = 0; arr && i < AXIS_COUNT; ++i)
            cJSON_AddItemToArray(arr, cJSON_CreateNumber(round(RobotMath_RadToDeg(init_pose.q[i]) * 100.0) / 100.0));
    }
    if (RobotGeometry_GetFrozenPose(ROBOT_HOME, &home_pose) == ARM_OK) {
        cJSON *arr = cJSON_AddArrayToObject(doc, "homeReadyDeg");
        for (unsigned i = 0; arr && i < AXIS_COUNT; ++i)
            cJSON_AddItemToArray(arr, cJSON_CreateNumber(round(RobotMath_RadToDeg(home_pose.q[i]) * 100.0) / 100.0));
    }

    RobotLimits hard_lim, soft_lim;
    if (RobotLimits_MakeCad(&hard_lim, &soft_lim, RobotMath_DegToRad(ROBOT_DEFAULT_SOFT_MARGIN_DEG)) == ARM_OK) {
        cJSON *lim_arr = cJSON_AddArrayToObject(doc, "softLimitsDeg");
        for (unsigned i = 0; lim_arr && i < AXIS_COUNT; ++i) {
            cJSON *pair = cJSON_CreateArray();
            if (pair) {
                cJSON_AddItemToArray(pair, cJSON_CreateNumber(round(RobotMath_RadToDeg(soft_lim.lower_rad.q[i]) * 10.0) / 10.0));
                cJSON_AddItemToArray(pair, cJSON_CreateNumber(round(RobotMath_RadToDeg(soft_lim.upper_rad.q[i]) * 10.0) / 10.0));
                cJSON_AddItemToArray(lim_arr, pair);
            }
        }
    }

    bool joints_valid = false;
    if (compatible && stm.boot != 0U) {
        uint8_t telemetry[MOTION_WIRE_TELEMETRY_BYTES];
        BoardLinkStatus reply = {0};
        if (BoardLink_Exchange(MOTION_WIRE_GET_JOINTS, stm.boot, NULL, 0U, telemetry, sizeof(telemetry), &reply) ==
            BOARD_LINK_OK) {
            joints_valid = true;
            cJSON *q_arr = cJSON_AddArrayToObject(doc, "jointsDeg");
            cJSON *g_arr = cJSON_AddArrayToObject(doc, "gravityTorqueNm");
            JointVec6f q_rad;
            for (unsigned i = 0; i < AXIS_COUNT; ++i) {
                double deg = (double)MotionWire_ReadS16(telemetry + i * 2U) * 0.01;
                double nm = (double)MotionWire_ReadS16(telemetry + 12U + i * 2U) * 0.01;
                q_rad.q[i] = RobotMath_DegToRad((float)deg);
                if (q_arr) cJSON_AddItemToArray(q_arr, cJSON_CreateNumber(deg));
                if (g_arr) cJSON_AddItemToArray(g_arr, cJSON_CreateNumber(nm));
            }
            RobotPose tcp;
            if (RobotFK_Solve(&q_rad, &tcp) == ARM_OK) {
                cJSON *tcp_obj = cJSON_AddObjectToObject(doc, "tcp");
                if (tcp_obj) {
                    cJSON_AddNumberToObject(tcp_obj, "xMm", round((double)tcp.position_mm.x * 10.0) / 10.0);
                    cJSON_AddNumberToObject(tcp_obj, "yMm", round((double)tcp.position_mm.y * 10.0) / 10.0);
                    cJSON_AddNumberToObject(tcp_obj, "zMm", round((double)tcp.position_mm.z * 10.0) / 10.0);
                    cJSON *quat = cJSON_AddArrayToObject(tcp_obj, "quatWxyz");
                    if (quat) {
                        cJSON_AddItemToArray(quat, cJSON_CreateNumber(tcp.orientation.w));
                        cJSON_AddItemToArray(quat, cJSON_CreateNumber(tcp.orientation.x));
                        cJSON_AddItemToArray(quat, cJSON_CreateNumber(tcp.orientation.y));
                        cJSON_AddItemToArray(quat, cJSON_CreateNumber(tcp.orientation.z));
                    }
                }
            }
        }
    }
    cJSON_AddBoolToObject(doc, "jointsValid", joints_valid);
    return Api_SendJson(req, "200 OK", doc);
}

static esp_err_t Api_RobotReturnInit(httpd_req_t *req)
{
    if (ActionControl_IsReserved(NULL)) {
        return Api_Error(req, API_STATUS_CONFLICT, "device_busy");
    }
    BoardLinkStatus stm = {0};
    uint8_t zero[4] = {0};
    if (BoardLink_Exchange(MOTION_WIRE_STATUS, 0, zero, sizeof(zero), NULL, 0, &stm) != BOARD_LINK_OK ||
        stm.boot == 0U) {
        return Api_Error(req, "503 Service Unavailable", "stm_link_unconfirmed");
    }
    if (stm.model_id != TrackFormat_GetModelId()) {
        return Api_Error(req, API_STATUS_CONFLICT, "model_mismatch");
    }
    if (!(stm.flags & MOTION_WIRE_EXECUTE)) {
        return Api_Error(req, API_STATUS_CONFLICT, "hardware_locked");
    }
    if (stm.owner == UINT32_MAX || stm.state == MOTION_PROGRAM_PLAYING || stm.state == MOTION_PROGRAM_TEACHING ||
        stm.state == MOTION_PROGRAM_FAULT) {
        return Api_Error(req, API_STATUS_CONFLICT, "device_busy");
    }
    uint32_t next_owner = stm.owner + 1U;
    uint8_t payload[4];
    MotionWire_WriteU32(payload, next_owner);
    BoardLinkStatus reply = {0};
    BoardLinkResult res = BoardLink_Exchange(MOTION_WIRE_RETURN_INIT, stm.boot, payload, sizeof(payload),
                                             NULL, 0, &reply);
    if (res == BOARD_LINK_REJECTED) {
        return Api_Error(req, API_STATUS_CONFLICT,
                         reply.result == MOTION_PROGRAM_LIMIT ? "trajectory_limit" : "return_init_rejected");
    }
    if (res != BOARD_LINK_OK) {
        return Api_Error(req, "503 Service Unavailable", "stm_command_failed");
    }
    cJSON *doc = cJSON_CreateObject();
    if (doc) {
        cJSON_AddBoolToObject(doc, "ok", true);
        cJSON_AddStringToObject(doc, "command", "return_init");
        cJSON_AddNumberToObject(doc, "owner", reply.owner);
        cJSON_AddNumberToObject(doc, "stmState", reply.state);
        JointVec6f init_pose;
        if (RobotGeometry_GetFrozenPose(ROBOT_INIT_PRONE, &init_pose) == ARM_OK) {
            cJSON *arr = cJSON_AddArrayToObject(doc, "targetDeg");
            for (unsigned i = 0; arr && i < AXIS_COUNT; ++i)
                cJSON_AddItemToArray(arr, cJSON_CreateNumber(round(RobotMath_RadToDeg(init_pose.q[i]) * 100.0) / 100.0));
        }
    }
    return Api_SendJson(req, "200 OK", doc);
}

static esp_err_t Api_RobotMoveJoints(httpd_req_t *req)
{
    if (ActionControl_IsReserved(NULL)) {
        return Api_Error(req, API_STATUS_CONFLICT, "device_busy");
    }
    cJSON *json = Api_ReadJson(req);
    if (!json) {
        return Api_Error(req, "400 Bad Request", "invalid_json");
    }
    const cJSON *joints = cJSON_GetObjectItemCaseSensitive(json, "jointsDeg");
    if (!cJSON_IsArray(joints) || cJSON_GetArraySize(joints) != AXIS_COUNT) {
        cJSON_Delete(json);
        return Api_Error(req, "400 Bad Request", "invalid_joints");
    }
    int16_t target_cdeg[AXIS_COUNT];
    double target_deg[AXIS_COUNT];
    for (unsigned i = 0; i < AXIS_COUNT; ++i) {
        const cJSON *item = cJSON_GetArrayItem(joints, (int)i);
        if (!cJSON_IsNumber(item) || !isfinite(item->valuedouble) ||
            item->valuedouble < -320.0 || item->valuedouble > 320.0) {
            cJSON_Delete(json);
            return Api_Error(req, "400 Bad Request", "invalid_joint_value");
        }
        target_deg[i] = item->valuedouble;
        target_cdeg[i] = (int16_t)lround(item->valuedouble * 100.0);
    }
    uint32_t speed_pct = 50U;
    const cJSON *spd_item = cJSON_GetObjectItemCaseSensitive(json, "speedPct");
    if (spd_item != NULL) {
        if (!Api_GetU32(json, "speedPct", &speed_pct) ||
            speed_pct < MOTION_PROGRAM_SPEED_MIN_PCT || speed_pct > MOTION_PROGRAM_SPEED_MAX_PCT) {
            cJSON_Delete(json);
            return Api_Error(req, "400 Bad Request", "invalid_speed_pct");
        }
    }
    cJSON_Delete(json);

    BoardLinkStatus stm = {0};
    uint8_t zero[4] = {0};
    if (BoardLink_Exchange(MOTION_WIRE_STATUS, 0, zero, sizeof(zero), NULL, 0, &stm) != BOARD_LINK_OK ||
        stm.boot == 0U) {
        return Api_Error(req, "503 Service Unavailable", "stm_link_unconfirmed");
    }
    if (stm.model_id != TrackFormat_GetModelId()) {
        return Api_Error(req, API_STATUS_CONFLICT, "model_mismatch");
    }
    if (!(stm.flags & MOTION_WIRE_EXECUTE)) {
        return Api_Error(req, API_STATUS_CONFLICT, "hardware_locked");
    }
    if (stm.owner == UINT32_MAX || stm.state == MOTION_PROGRAM_PLAYING || stm.state == MOTION_PROGRAM_TEACHING ||
        stm.state == MOTION_PROGRAM_FAULT) {
        return Api_Error(req, API_STATUS_CONFLICT, "device_busy");
    }
    uint8_t payload[MOTION_WIRE_MOVE_JOINTS_BYTES];
    MotionWire_WriteU32(payload, stm.owner + 1U);
    for (unsigned i = 0; i < AXIS_COUNT; ++i) {
        MotionWire_WriteS16(payload + 4U + i * 2U, target_cdeg[i]);
    }
    MotionWire_WriteU16(payload + 16U, (uint16_t)speed_pct);
    BoardLinkStatus reply = {0};
    BoardLinkResult res = BoardLink_Exchange(MOTION_WIRE_MOVE_JOINTS, stm.boot, payload, sizeof(payload),
                                             NULL, 0, &reply);
    if (res == BOARD_LINK_REJECTED) {
        return Api_Error(req, API_STATUS_CONFLICT,
                         reply.result == MOTION_PROGRAM_LIMIT ? "trajectory_limit" : "move_joints_rejected");
    }
    if (res != BOARD_LINK_OK) {
        return Api_Error(req, "503 Service Unavailable", "stm_command_failed");
    }
    cJSON *doc = cJSON_CreateObject();
    if (doc) {
        cJSON_AddBoolToObject(doc, "ok", true);
        cJSON_AddStringToObject(doc, "command", "move_joints");
        cJSON_AddNumberToObject(doc, "owner", reply.owner);
        cJSON_AddNumberToObject(doc, "speedPct", speed_pct);
        cJSON_AddNumberToObject(doc, "stmState", reply.state);
        cJSON *arr = cJSON_AddArrayToObject(doc, "targetDeg");
        for (unsigned i = 0; arr && i < AXIS_COUNT; ++i)
            cJSON_AddItemToArray(arr, cJSON_CreateNumber(target_deg[i]));
    }
    return Api_SendJson(req, "200 OK", doc);
}

static esp_err_t Api_RobotStop(httpd_req_t *req)
{
    BoardLinkStatus stm = {0};
    uint8_t zero[4] = {0};
    if (BoardLink_Exchange(MOTION_WIRE_STATUS, 0, zero, sizeof(zero), NULL, 0, &stm) != BOARD_LINK_OK ||
        stm.boot == 0U) {
        return Api_Error(req, "503 Service Unavailable", "stm_link_unconfirmed");
    }
    if (stm.owner != 0U) {
        uint8_t payload[4];
        MotionWire_WriteU32(payload, stm.owner);
        BoardLinkStatus reply = {0};
        BoardLinkResult res = BoardLink_Exchange(MOTION_WIRE_STOP, stm.boot, payload, sizeof(payload),
                                                 NULL, 0, &reply);
        if (res != BOARD_LINK_OK || reply.state == MOTION_PROGRAM_PLAYING ||
            reply.state == MOTION_PROGRAM_TEACHING || reply.state == MOTION_PROGRAM_FAULT) {
            return Api_Error(req, "503 Service Unavailable", "stm_stop_failed");
        }
        stm = reply;
    }
    cJSON *doc = cJSON_CreateObject();
    if (doc) {
        cJSON_AddBoolToObject(doc, "ok", true);
        cJSON_AddStringToObject(doc, "command", "stop");
        cJSON_AddNumberToObject(doc, "stmState", stm.state);
    }
    return Api_SendJson(req, "200 OK", doc);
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
    bool require_v1_auth;
    bool large_body;
} ApiRoute;

/* HTTP, optional HTTPS and the BLE worker share a non-reentrant action journal
 * and OTA workspace. Reject contention instead of queuing a delayed start. */
static atomic_flag api_control_busy = ATOMIC_FLAG_INIT;
static atomic_bool api_control_ready;

bool Api_TryAcquireControl(void)
{
    return atomic_load(&api_control_ready) && !atomic_flag_test_and_set(&api_control_busy);
}

void Api_ReleaseControl(void)
{
    atomic_flag_clear(&api_control_busy);
}

static esp_err_t Api_Dispatch(httpd_req_t *req)
{
    const ApiRoute *route = req->user_ctx;
    if (strlen(req->uri) > API_URI_MAX || (!route->large_body && req->content_len > API_JSON_MAX)) {
        Api_Error(req, "413 Payload Too Large", "request_limit");
        return ESP_FAIL;
    }
    if (route->require_v1_auth && !Api_HasAuth(req)) {
        Api_Error(req, "401 Unauthorized", "authentication_required");
        return ESP_FAIL;
    }
    if (route->handler == Api_RobotStop || route->handler == Api_RobotState ||
        route->handler == Api_Status || route->handler == Api_WebPage)
        return route->handler(req);
    if (!Api_TryAcquireControl()) {
        Api_Error(req, API_STATUS_CONFLICT, "device_busy");
        return ESP_FAIL;
    }
    esp_err_t result = route->handler(req);
    Api_ReleaseControl();
    return result;
}

static bool Api_RegisterRoutes(httpd_handle_t server, const ApiRoute *routes, size_t count)
{
    for (size_t index = 0; index < count; ++index) {
        const httpd_uri_t endpoint = {
            .uri = routes[index].uri,
            .method = routes[index].method,
            .handler = Api_Dispatch,
            .user_ctx = (void *)&routes[index]
        };
        if (httpd_register_uri_handler(server, &endpoint) != ESP_OK) {
            return false;
        }
    }
    return true;
}

ApiResult Api_Init(DeviceConfig *config)
{
    static const ApiRoute routes[] = {
        {"/", HTTP_GET, Api_WebPage, false, false},
        {"/ota", HTTP_GET, Api_WebPage, false, false},
        {"/status", HTTP_GET, Api_Status, false, false},
        {"/wifi", HTTP_POST, Api_WifiConfig, false, false},
        {"/ota/esp32", HTTP_POST, Api_DirectOtaEsp, false, true},
        {"/ota/stm32", HTTP_POST, Api_DirectOtaStm, false, true},
        {"/diag/esp-pins", HTTP_GET, Api_DiagEspPins, false, false},
        {"/diag/stm-pins", HTTP_GET, Api_DiagStmPins, false, false},
        {"/bench/read", HTTP_GET, Api_BenchRead, false, false},
        {"/bench/write", HTTP_POST, Api_BenchWrite, false, false},
        {"/robot/state", HTTP_GET, Api_RobotState, true, false},
        {"/robot/return-init", HTTP_POST, Api_RobotReturnInit, true, false},
        {"/robot/move-joints", HTTP_POST, Api_RobotMoveJoints, true, false},
        {"/robot/stop", HTTP_POST, Api_RobotStop, true, false},
        {"/v1/device", HTTP_GET, Api_Device, true, false},
        {"/v1/actions", HTTP_GET, Api_Actions, true, false},
        {"/v1/uploads", HTTP_POST, Api_NewUpload, true, false},
        {API_UPLOAD_PREFIX "*", HTTP_GET, Api_Upload, true, false},
        {API_UPLOAD_PREFIX "*", HTTP_PUT, Api_Upload, true, false},
        {API_UPLOAD_PREFIX "*", HTTP_POST, Api_Upload, true, false},
        {"/v1/operations", HTTP_POST, Api_Control, true, false},
        {"/v1/operations/*", HTTP_GET, Api_Control, true, false},
        {"/v1/operations/*", HTTP_POST, Api_Control, true, false},
        {"/v1/teach", HTTP_GET, Api_Control, true, false},
        {"/v1/teach/start", HTTP_POST, Api_Control, true, false},
        {"/v1/teach/save", HTTP_POST, Api_Control, true, false},
        {"/v1/teach/cancel", HTTP_POST, Api_Control, true, false},
        {"/v1/actions/*", HTTP_POST, Api_DeleteAction, true, false},
        {"/v1/developer/*", HTTP_POST, Api_Locked, true, false},
        {"/v1/updates", HTTP_POST, Api_Update, true, false}
    };
    const size_t route_count = sizeof(routes) / sizeof(routes[0]);
    if (!config || ActionControl_Init() != CONTROL_OK) {
        return API_START_ERROR;
    }
    api_config = config;
    atomic_store(&api_control_ready, true);

    httpd_config_t http_cfg = HTTPD_DEFAULT_CONFIG();
    http_cfg.uri_match_fn = httpd_uri_match_wildcard;
    http_cfg.max_uri_handlers = (uint16_t)route_count;
    http_cfg.stack_size = API_HTTP_STACK_SIZE;
    http_cfg.recv_wait_timeout = API_SOCKET_TIMEOUT_SECONDS;
    http_cfg.send_wait_timeout = API_SOCKET_TIMEOUT_SECONDS;
    httpd_handle_t http_server = NULL;
    if (httpd_start(&http_server, &http_cfg) != ESP_OK ||
        !Api_RegisterRoutes(http_server, routes, route_count)) {
        if (http_server) {
            httpd_stop(http_server);
        }
        return API_START_ERROR;
    }
    ESP_LOGI(api_tag, "HTTP OTA/API ready on http://192.168.4.1/");

    if (config->has_tls) {
        httpd_ssl_config_t https_cfg = HTTPD_SSL_CONFIG_DEFAULT();
        https_cfg.servercert = (const unsigned char *)config->tls_cert;
        https_cfg.servercert_len = config->tls_cert_len;
        https_cfg.prvtkey_pem = (const unsigned char *)config->tls_key;
        https_cfg.prvtkey_len = config->tls_key_len;
        https_cfg.httpd.uri_match_fn = httpd_uri_match_wildcard;
        https_cfg.httpd.max_uri_handlers = (uint16_t)route_count;
        https_cfg.httpd.stack_size = API_TLS_STACK_SIZE;
        https_cfg.httpd.recv_wait_timeout = API_SOCKET_TIMEOUT_SECONDS;
        https_cfg.httpd.send_wait_timeout = API_SOCKET_TIMEOUT_SECONDS;
        httpd_handle_t https_server = NULL;
        if (httpd_ssl_start(&https_server, &https_cfg) == ESP_OK &&
            Api_RegisterRoutes(https_server, routes, route_count)) {
            ESP_LOGI(api_tag, "Optional factory HTTPS server also started on port 443");
        } else {
            ESP_LOGW(api_tag, "Optional HTTPS server failed to start; HTTP port 80 remains active");
            if (https_server) {
                httpd_ssl_stop(https_server);
            }
        }
    }
    return API_OK;
}
