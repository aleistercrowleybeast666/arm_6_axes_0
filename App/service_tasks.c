#include "service_tasks.h"
#include "robot_hw_config.h"
#include "app_snapshot.h"
#include "app_main.h"
#include "force_backend.h"
#include "debug_uart.h"
#include "board_config.h"
#include "platform_lock.h"
#include "FreeRTOS.h"
#include "task.h"
#include "version.h"
#include "text_format.h"
#include "hmi_uart.h"
#include "hmi_dgus.h"
#include "hmi_gui.h"
#include "hmi_entropy.h"
static StaticTask_t sensor_tcb, ui_tcb, storage_tcb, debug_tcb;
static StackType_t sensor_stack[512], ui_stack[1536], storage_stack[2048], debug_stack[1024];
static TaskHandle_t sensor_task, storage_task;
void Platform_NotifyStorage(void)
{
    if (storage_task)
        xTaskNotifyGive(storage_task);
}
static void SensorTask(void *argument)
{
    (void)argument;
    for (;;)
    {
        (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(20));
        int32_t raw;
        if (ForceBackend_Get()->read_raw(&raw) == ARM_OK)
            ForceSensor_PushRaw(raw, HAL_GetTick());
    }
}
void App_NotifySensorFromIsr(void)
{
    if (sensor_task)
    {
        BaseType_t wake = pdFALSE;
        vTaskNotifyGiveFromISR(sensor_task, &wake);
        portYIELD_FROM_ISR(wake);
    }
}
static void UiTask(void *argument)
{
    (void)argument;
    LocalUi ui;
    LocalUi_Init(&ui);
#if ARM_ENABLE_DGUS_HMI
    static HmiDgus hmi;
    HmiDgus_InitSecure(&hmi, ARM_DGUS_CRC != 0, HmiEntropy_Hardware, NULL);
    (void)HmiUart_Init(); /* Optional UI failure never changes robot readiness or motor output gates. */
    static HmiGui gui;
    HmiGui_Init(&gui);
    hmi.secure.local_navigation=true;gui.local_navigation=true;
    bool hmi_had_link = false;
#endif
    uint32_t revision = 0;
    for (;;)
    {
        uint32_t now = HAL_GetTick();
        AppSnapshot a;
        App_GetSnapshot(&a);
        StorageSnapshot s;
        StorageService_GetSnapshot(&s);
        MotorSnapshot motors;
        ForceSnapshot force;
        MotorManager_GetSnapshot(now, &motors);
        ForceSensor_GetSnapshot(now, &force);
        UiDeviceStatus device = {.motors_configured = motors.configured,
                                 .output_armed = MotorManager_IsArmed(),
                                 .force_online = !force.stale,
                                 .force_calibrated = force.calibrated,
                                 .force_valid = force.valid,
                                 .can_ready = !ARM_NO_MOTOR_BRINGUP && !MotorManager_HasBusFault(),
                                 .now_ms = now};
        for (unsigned axis = 0; axis < AXIS_COUNT; ++axis)
            if (motors.axes[axis].online)
                ++device.online_motors;
        (void)Text_Format(device.version, sizeof(device.version), "%s", Version_GetInfo()->version);
        device.path_configured=a.path_configured;device.path_active=a.path_active;device.path_session=a.path_session;device.path_stop_confirmed=a.path_stop_confirmed;device.path_result=a.path_result;device.path_load_result=a.path_load_result;
        LocalUi_SetDeviceStatus(&ui, &device);
        if (a.command_revision != revision)
        {
            revision = a.command_revision;
#if ARM_ENABLE_DGUS_HMI
            if (!gui.wait_ticket)
#endif
                LocalUi_SetCommandResult(&ui, a.command_result);
        }
#if ARM_ENABLE_DGUS_HMI
        if (HmiUart_Poll())
        {
            HmiDgus_BeginRecovery(&hmi);
            HmiGui_ResetLink(&gui, &ui);
            uint8_t recovered;
            uint32_t received_ms;
            for (unsigned budget = 0; budget < 256 && HmiUart_ReadRecoveryTimed(&recovered, &received_ms); ++budget)
                HmiDgus_PushRecovery(&hmi, recovered, received_ms);
            HmiDgus_EndRecovery(&hmi);
        }
        if (HmiDgus_PollLink(&hmi, now))
            HmiGui_ResetLink(&gui, &ui);
        ArmResult tracked_result;
        bool tracked_dispatched;
        if (gui.wait_ticket && CommandManager_TakeResultEx(gui.wait_ticket, &tracked_result, &tracked_dispatched))
        {
            App_GetSnapshot(&a); /* Refresh after ACK: its operation snapshot was committed first. */
            HmiDgus_SecureCommandResult(&hmi, gui.wait_ticket, tracked_result, tracked_dispatched);
            HmiGui_Acknowledge(&gui, &ui, gui.wait_ticket, tracked_result);
        }
        HmiGui_Sync(&gui, &ui, &a, &s);
        HmiGui_SecureSync(&gui, &hmi, &ui, &a, &s);
        HmiDgus_Sync(&hmi, &ui, &a, &s);
        HmiDgus_SyncGui(&hmi, gui.revision);
        for (unsigned budget = 0; budget < 256; ++budget)
        {
            uint8_t byte;
            uint32_t received_ms;
            if (!HmiUart_ReadTimed(&byte, &received_ms))
                break;
            HmiDgus_Push(&hmi, byte, received_ms);
        }
        uint32_t idle_cutoff;
        if (HmiUart_IdleTime(&idle_cutoff))
            (void)HmiDgus_PollRxTimeout(&hmi, idle_cutoff); /* No next byte/GUI session required. */
#endif
#if ARM_ENABLE_DGUS_HMI
        HmiGui_ObserveNavigation(&gui,&hmi,&ui,&a);
#endif
        UiEvent event = UI_EVENT_NONE; /* Only validated DGUS input can create an event. */
        AppCommand cmd;
        bool hmi_stop = false;
#if ARM_ENABLE_DGUS_HMI
        UiEvent touch_event;
        bool touch_stop;
        if (HmiDgus_TakeEvent(&hmi, &touch_event, &touch_stop))
        {
            hmi_stop = touch_stop;
            event = touch_event;
        }
#endif
        bool submitted;
#if ARM_ENABLE_DGUS_HMI
        bool secure_action = false;
#endif
#if ARM_ENABLE_DGUS_HMI
        uint16_t gui_action;
        if (hmi_stop)
            submitted = HmiGui_Handle(&gui, &ui, HMI_KEY_SOFT_STOP, &a, &s, &cmd);
        else if (HmiDgus_TakeGuiEvent(&hmi, &gui_action))
        {
            secure_action = gui_action != HMI_GUI_HELLO;
            submitted = HmiGui_Handle(&gui, &ui, gui_action, &a, &s, &cmd);
        }
        else if (event == FORWARD || event == BACK)
            submitted = HmiGui_Handle(&gui, &ui, event == FORWARD ? HMI_KEY_RECORD_FINISH : HMI_KEY_BACK, &a, &s, &cmd);
        else
            submitted = LocalUi_Handle(&ui, UI_EVENT_NONE, a.startup, a.robot, &a.operation, &s, &cmd);
#else
        (void)hmi_stop;
        submitted = LocalUi_Handle(&ui, event, a.startup, a.robot, &a.operation, &s, &cmd);
#endif
        if (submitted)
        {
            if (cmd.type == CMD_SOFT_STOP)
                App_RequestSoftStop(); /* Direct latch, never waits behind the business queue or a dialog. */
            else
            {
#if ARM_ENABLE_DGUS_HMI
                uint32_t ticket=0;
                ArmResult result = CommandManager_SubmitTracked(&cmd,&ticket);
                if (result==ARM_OK) gui.wait_ticket=ticket;
                HmiDgus_SecureActionResult(&hmi,gui.last_action_accepted,ticket,result);
#else
                ArmResult result = CommandManager_Submit(&cmd);
#endif
                LocalUi_SetCommandResult(&ui, result);
#if ARM_ENABLE_DGUS_HMI
                HmiGui_SubmitResult(&gui, &ui, result);
#endif
            }
        }
#if ARM_ENABLE_DGUS_HMI
        if (secure_action && !submitted)
            HmiDgus_SecureActionResult(&hmi,gui.last_action_accepted,0,gui.last_action_accepted?ARM_OK:ARM_NOT_READY);
        HmiGui_Sync(&gui, &ui, &a, &s);
        HmiGui_SecureSync(&gui, &hmi, &ui, &a, &s);
        HmiDgus_Sync(&hmi, &ui, &a, &s);
        HmiDgus_SyncGui(&hmi, gui.revision);
        HmiDgus_SecureService(&hmi,now,HmiUart_Write,NULL);
        if (hmi_had_link && !hmi.gui_connected)
        {
            HmiGui_ResetLink(&gui, &ui);
            App_RequestSoftStop(); /* Link loss revokes queued work; this is a software stop, not hardware E-stop. */
        }
        hmi_had_link = hmi.gui_connected;
        (void)HmiGui_Publish(&gui, &hmi, &ui, &a, &s, now, HmiUart_Write, NULL);
        HmiCascade_Link(&hmi,gui.page==10U||gui.page==11U);
        HmiSingle_Poll(&hmi,gui.page==HMI_SINGLE_PAGE,now,HmiUart_Write,NULL);
#endif
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
static void StorageTask(void *argument)
{
    (void)argument;
    StorageRequest request = {.type = STORAGE_MOUNT};
    uint32_t ticket = 0;
    (void)StorageService_Request(&request, &ticket);
    bool load_cal = true;
    for (;;)
    {
        if (!StorageService_ProcessOne())
            (void)ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(100));
        if (ticket)
        {
            StorageResponse response;
            if (StorageService_TakeResult(ticket, &response) == TRACK_OK)
            {
                ticket = 0;
                if (load_cal)
                {
                    load_cal = false;
                    if (response.result == TRACK_OK || response.result == TRACK_LIST_FULL)
                    {
                        request.type = STORAGE_LOAD_FORCE_CAL;
                        (void)StorageService_Request(&request, &ticket);
                    }
                }
                else if (response.result == TRACK_OK)
                    (void)ForceSensor_SetCalibration(&response.calibration);
            }
        }
    }
}
static void DebugUartTask(void *argument)
{
    (void)argument;
    (void)DebugUart_Init();
    for (;;)
    {
        DebugUart_Poll(HAL_GetTick());
        vTaskDelay(pdMS_TO_TICKS(2));
    }
}
void App_InitServices(void)
{
    ForceSensor_Init();
    StorageService_Init();
    CommandManager_Init();
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}
void App_CreateServiceTasks(void)
{
    sensor_task = xTaskCreateStatic(SensorTask, "Sensor", 512, NULL, 4, sensor_stack, &sensor_tcb);
    if (!sensor_task || !xTaskCreateStatic(UiTask, "UI", 1536, NULL, 3, ui_stack, &ui_tcb) ||
        !(storage_task =
              xTaskCreateStatic(StorageTask, "Storage", 2048, NULL, 2, storage_stack, &storage_tcb)) ||
        !xTaskCreateStatic(DebugUartTask, "DebugUart", 1024, NULL, 1, debug_stack, &debug_tcb))
        App_Fatal(APP_FATAL_RTOS_OBJECT);
}
void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
    if (pin == BOARD_HX_DOUT_PIN)
        App_NotifySensorFromIsr();
}
