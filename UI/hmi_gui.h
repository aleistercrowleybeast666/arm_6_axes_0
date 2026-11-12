#ifndef ARM_HMI_GUI_H
#define ARM_HMI_GUI_H
#include "hmi_dgus.h"
#include "hmi_developer.h"
#include "hmi_single_axis.h"
#include "hmi_cascade.h"
#define GUI_FILE_ROWS 3U
#define GUI_TEXT_FIELDS 13U
#define GUI_STATUS_WORDS 32U
#define GUI_VP_TEXT 0x5300U
#define GUI_VP_STATUS 0x5500U
#define GUI_SECURE_VP_TEXT 0x700AU
#define GUI_SECURE_TEXT_STRIDE 0x30U
#define GUI_SECURE_VP_STATUS 0x750AU
#define GUI_SECURE_BLOCK_WORDS 42U
#define GUI_NO_FILE UINT16_MAX
typedef enum { GUI_OPERATIONS, GUI_FILES, GUI_DEVELOPER = 7 } HmiGuiPage;
typedef enum { GUI_NORMAL, GUI_START_CONFIRM, GUI_DELETE_CONFIRM, GUI_RUNNING, GUI_RECORDING, GUI_RESULT } HmiGuiMode;
typedef struct
{
    bool local_navigation, navigation_resync;
    uint16_t variant, local_logical;
    uint32_t single_session[4],single_permit;
    HmiDeveloper developer;
    bool developer_secure_channel;
    HmiGuiPage page;
    HmiGuiMode dialog;
    AppCommandType choice;
    char custom[STORAGE_NAME_BYTES];
    char wait_name[STORAGE_NAME_BYTES];
    unsigned first, selected;
    uint32_t catalog_revision, revision, wait_revision, controls, wait_ticket, publish_permit;
    bool last_action_accepted;
    bool waiting, stop_pending, fault_dismissed, offline_startup_dismissed;
    ArmResult last_result;
    AppCommandType wait_command;
    uint16_t publish_token;
    unsigned cursor;
    uint32_t publish_started_ms;
    char text[GUI_TEXT_FIELDS][64];
    uint16_t status[GUI_STATUS_WORDS];
} HmiGui;
void HmiGui_ObserveNavigation(HmiGui*, HmiDgus*, LocalUi*, const AppSnapshot*);
void HmiGui_Init(HmiGui *gui);
void HmiGui_ResetLink(HmiGui *gui, LocalUi *ui); /* Cancel dialogs; never replay or submit a command. */
void HmiGui_Sync(HmiGui *gui, LocalUi *ui, const AppSnapshot *app, const StorageSnapshot *storage);
bool HmiGui_Handle(HmiGui *gui, LocalUi *ui, uint16_t action, const AppSnapshot *app,
                    const StorageSnapshot *storage, AppCommand *command);
void HmiGui_SecureSync(HmiGui *gui, HmiDgus *hmi, const LocalUi *ui, const AppSnapshot *app, const StorageSnapshot *storage);
void HmiGui_Acknowledge(HmiGui *gui, LocalUi *ui, uint32_t ticket, ArmResult result);
void HmiGui_SubmitResult(HmiGui *gui, LocalUi *ui, ArmResult result);
HmiGuiMode HmiGui_Mode(const HmiGui *gui, const LocalUi *ui, const AppSnapshot *app);
bool HmiGui_Publish(HmiGui *gui, HmiDgus *hmi, const LocalUi *ui, const AppSnapshot *app,
                    const StorageSnapshot *storage, uint32_t now_ms, HmiWrite write, void *context);
#endif
