#ifndef ARM_HMI_DGUS_H
#define ARM_HMI_DGUS_H
#include "dgus_protocol.h"
#include "app_snapshot.h"
#include "local_ui.h"
#include "hmi_secure.h"
#define HMI_STOP_RECOVERY_API 1
#define HMI_IDLE_TIMEOUT_API 1
#define HMI_VP_EVENT 0x5000U
#define HMI_VP_GUI_EVENT 0x5020U
#define HMI_GUI_LINK_TIMEOUT_MS 2000U
#define HMI_VP_STATUS 0x5100U
#define HMI_VP_TEXT 0x5200U
#define HMI_TEXT_WORDS 32U
#define HMI_STATUS_WORDS 16U
typedef enum
{
    HMI_KEY_NONE, HMI_KEY_NEXT, HMI_KEY_PREVIOUS, HMI_KEY_CONFIRM,
    HMI_KEY_BACK, HMI_KEY_SOFT_STOP, HMI_KEY_RECORD_FINISH
} HmiKey;
/* GUI v2 requests share token/release protection with the legacy menu keys. */
typedef enum
{
    HMI_GUI_OPERATIONS = 0x10, HMI_GUI_FILES = 0x11,
    HMI_GUI_HOME = 0x20, HMI_GUI_SMALL, HMI_GUI_MEDIUM, HMI_GUI_LARGE,
    HMI_GUI_START = 0x30, HMI_GUI_START_YES, HMI_GUI_BACK,
    HMI_GUI_REFRESH = 0x40, HMI_GUI_FILE_PREV, HMI_GUI_FILE_NEXT,
    HMI_GUI_FILE_0 = 0x50, HMI_GUI_FILE_1, HMI_GUI_FILE_2,
    HMI_GUI_USE_FILE = 0x60, HMI_GUI_DELETE, HMI_GUI_DELETE_YES,
    HMI_GUI_HELLO = 0x7E, HMI_GUI_HEARTBEAT = 0x7F
} HmiGuiAction;
typedef bool (*HmiWrite)(void *context, const uint8_t *bytes, size_t count);
typedef struct
{
    uint32_t page, selected, startup, robot, operation, command_revision, catalog_revision;
    uint32_t error, start_command;
    bool show_error, pending;
} HmiView;
typedef struct HmiDgus
{
    DgusParser parser;
    HmiSecure secure;
    HmiView view;
    uint16_t token;
    HmiKey pending_key;
    uint16_t pending_gui;
    uint32_t gui_revision, last_gui_ms;
    bool have_gui, gui_connected;
    bool pending_stop, have_view, exposed, touch_released;
    uint32_t stale_events, bad_events, tx_failures;
} HmiDgus;
/* Legacy initializer is retained for isolated pre-v3 host fixtures only. */
void HmiDgus_Init(HmiDgus *hmi, bool crc);
void HmiDgus_InitSecure(HmiDgus *hmi, bool crc, HmiEntropy entropy, void *context);
void HmiDgus_SecureBind(HmiDgus *hmi, const void *context, size_t bytes, uint32_t allowed);
void HmiDgus_SecureService(HmiDgus *hmi, uint32_t now_ms, HmiWrite write, void *context);
bool HmiDgus_SecurePublish(HmiDgus *hmi, const char text[][64], const uint16_t status[32], HmiWrite write, void *context);
void HmiDgus_SecureActionResult(HmiDgus *hmi, bool accepted, uint32_t ticket, ArmResult result);
void HmiDgus_SecureCommandResult(HmiDgus *hmi, uint32_t ticket, ArmResult result, bool dispatched);
void HmiDgus_Invalidate(HmiDgus *hmi); /* Task context: invalidate input after UI changes. */
void HmiDgus_ResetLink(HmiDgus *hmi); /* Also discard any partial frame. */
void HmiDgus_Sync(HmiDgus *hmi, const LocalUi *ui, const AppSnapshot *app, const StorageSnapshot *storage);
/* Quarantined contiguous pre-gap bytes are parsed in task context, for complete STOP frames only. */
/* Begin quarantining without dropping a partial prefix contiguous with queued pre-gap bytes. */
void HmiDgus_BeginRecovery(HmiDgus *hmi);
void HmiDgus_PushRecovery(HmiDgus *hmi, uint8_t byte, uint32_t now_ms);
void HmiDgus_EndRecovery(HmiDgus *hmi);
void HmiDgus_SyncGui(HmiDgus *hmi, uint32_t gui_revision);
/* Periodic RX silence expiry, independent of GUI connection. STOP-only recovery. */
bool HmiDgus_PollRxTimeout(HmiDgus *hmi, uint32_t idle_cutoff_ms);
bool HmiDgus_PollLink(HmiDgus *hmi, uint32_t now_ms);
bool HmiDgus_TakeGuiEvent(HmiDgus *hmi, uint16_t *action);
void HmiDgus_EncodeText(const char *text, uint8_t out[HMI_TEXT_WORDS * 2U]);
void HmiDgus_Push(HmiDgus *hmi, uint8_t byte, uint32_t now_ms);
bool HmiDgus_TakeEvent(HmiDgus *hmi, UiEvent *event, bool *soft_stop);
bool HmiDgus_Publish(HmiDgus *hmi, const LocalUi *ui, const AppSnapshot *app,
                     const StorageSnapshot *storage, const UiModel *model, HmiWrite write, void *context);
#endif
