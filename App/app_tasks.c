#include "hmi_single_axis.h"
#include "hmi_cascade.h"
#include "commission_cli.h"
#include "velocity_cli.h"
#include "identity_cli.h"
#include "pid_cli.h"
#include "path_execution_cli.h"
#include <string.h>
#include "hmi_entropy.h"
#include "app_main.h"
#include "app_snapshot.h"
#include "service_tasks.h"
#include "app_config.h"
#include "robot_control.h"
#include "robot_hw_config.h"
#include "bsp_can.h"
#include "can_transport.h"
#include "platform_lock.h"
#include "board_config.h"
#include "FreeRTOS.h"
#include "task.h"
#include "stm32f4xx_hal.h"
static StaticTask_t control_tcb, supervisor_tcb;
static StackType_t control_stack[APP_CONTROL_STACK_WORDS], supervisor_stack[APP_SUPERVISOR_STACK_WORDS];
#if !ARM_NO_MOTOR_BRINGUP
static StaticTask_t can_tcb;
static StackType_t can_stack[APP_CAN_STACK_WORDS];
#endif
static RobotControl robot;
static OperationManager operation;
static AppSnapshot app_snapshot;
static volatile bool soft_stop_latched;
static RobotState published_state;
static ArmResult pending_fault;
static uint32_t control_heartbeat;
static volatile AppFatalReason fatal_reason;
void Platform_EnterCritical(void)
{
    taskENTER_CRITICAL();
}
void Platform_ExitCritical(void)
{
    taskEXIT_CRITICAL();
}
AppFatalReason App_GetFatalReason(void)
{
    return fatal_reason;
}
void App_Fatal(AppFatalReason reason)
{
    __disable_irq();
    fatal_reason = reason;
    /* No RTOS access here: usable before scheduler, from faults, or corrupt stacks. */
    if ((RCC->APB1ENR & RCC_APB1ENR_CAN1EN) != 0)
    {
        CAN1->TSR = CAN_TSR_ABRQ0 | CAN_TSR_ABRQ1 | CAN_TSR_ABRQ2;
        CAN1->MCR |= CAN_MCR_INRQ;
    }
    for (;;)
    {
        __NOP();
    }
}
RobotState App_GetRobotState(void)
{
    taskENTER_CRITICAL();
    RobotState s = published_state;
    taskEXIT_CRITICAL();
    return s;
}
ArmResult RobotCommand_GetLastResult(uint32_t *sequence)
{
    if (sequence)
        *sequence = 0;
    return ARM_OUTPUT_DISABLED;
}
ArmResult RobotCommand_Submit(const RobotCommand *cmd)
{
    (void)cmd;
    return ARM_OUTPUT_DISABLED; /* v0.0.2: business authority only through CommandManager. */
}
void App_GetSnapshot(AppSnapshot *s)
{
    if (s)
    {
        taskENTER_CRITICAL();
        *s = app_snapshot;
        taskEXIT_CRITICAL();
    }
}
static ArmResult identity_send(void*c,const CanFrame*f){(void)c;return CanTransport_IdentitySubmit(f);}
static ArmResult velocity_arm(void*c){(void)c;return CanTransport_CommissionArm();}
static ArmResult velocity_send(void*c,const CanFrame*f,size_t n){(void)c;for(size_t i=0;i<n;i++){ArmResult r=CanTransport_CommissionSubmit(f+i);if(r!=ARM_OK)return r;}return ARM_OK;}
static void velocity_revoke(void*c){(void)c;CanTransport_RevokeOutput();}
static ArmResult path_arm(void*c){(void)c;return CanTransport_PathArm();}
static ArmResult path_send(void*c,const CanFrame*f,size_t n){(void)c;return CanTransport_PathSubmit(f,n);}
static bool path_available(void){return !CanTransport_HasFault()&&!CanTransport_IsArmed()&&!CanTransport_CommissionOwned()&&!CanTransport_IdentityOwned()&&!CanTransport_PathOwned()&&robot.machine.state==ROBOT_DISABLED&&!operation.storage_ticket&&(operation.snapshot.state==OP_IDLE||operation.snapshot.state==OP_DONE||operation.snapshot.state==OP_ERROR);}

static ArmResult commission_read(void *ctx,const CanFrame*f){(void)ctx;return CanTransport_ReadMode(f);}
void App_RequestSoftStop(void)
{
    taskENTER_CRITICAL();
    HmiSingle_Close();HmiCascade_Close();CommissionCli_Cancel();VelocityCli_Stop(HAL_GetTick());IdentityCli_Cancel();PidCli_Stop(HAL_GetTick());PathExecution_Stop(HAL_GetTick());
    soft_stop_latched = true;
    CommandManager_Clear();
    taskEXIT_CRITICAL();
}
static void App_RequestFault(ArmResult reason)
{
    taskENTER_CRITICAL();
    pending_fault = reason;
    MotorManager_DisableAll();
    taskEXIT_CRITICAL();
}
static void RobotControlTask(void *argument)
{
    (void)argument;
    TickType_t last = xTaskGetTickCount();
    uint32_t previous = HAL_GetTick();
    for (;;)
    {
        uint32_t now = HAL_GetTick();
        taskENTER_CRITICAL();
        ArmResult fault = pending_fault;
        pending_fault = ARM_OK;
        bool soft_stop = soft_stop_latched;
        soft_stop_latched = false;
        taskEXIT_CRITICAL();
        if (fault != ARM_OK)
        {
            HmiSingle_Close();HmiCascade_Close();CommissionCli_Cancel();VelocityCli_Stop(HAL_GetTick());IdentityCli_Cancel();PidCli_Stop(HAL_GetTick());PathExecution_Stop(HAL_GetTick());
            RobotControl_Fault(&robot, fault);
            CommandManager_Clear();
        }
        if ((uint32_t)(now - previous) > ROBOT_CONTROL_PERIOD_MS * 2U &&
            (robot.machine.state == ROBOT_RUNNING || robot.machine.state == ROBOT_READY ||
             MotorManager_IsArmed()))
            RobotControl_Fault(&robot, ARM_TIMEOUT);
        previous = now;
        if (soft_stop)
            OperationManager_SoftStop(&operation, &robot, now);
        AppCommand business;
        uint32_t completed_ticket = 0;
        ArmResult completed_result = ARM_OK;
        if (!soft_stop && CommandManager_Take(&business))
        {
            ArmResult result;
            if(!PathExecution_Command(&business,now,&result))
                result=PathExecution_Busy()?ARM_NOT_READY:OperationManager_Command(&operation,&robot,&business,now);
            completed_ticket = business.request_ticket;
            completed_result = result;
            taskENTER_CRITICAL();
            app_snapshot.command_result = result;
            ++app_snapshot.command_revision;
            taskEXIT_CRITICAL();
        }
        OperationManager_Step(&operation, &robot, now);
        PathExecution_Step(now,!CanTransport_HasFault() && robot.machine.state==ROBOT_DISABLED && (operation.snapshot.state==OP_IDLE||operation.snapshot.state==OP_DONE||operation.snapshot.state==OP_ERROR));
        IdentityCli_Step(now,!CanTransport_HasFault() && robot.machine.state==ROBOT_DISABLED && operation.snapshot.state==OP_IDLE);
        PidCli_Step(now,!CanTransport_HasFault() && robot.machine.state==ROBOT_DISABLED && operation.snapshot.state==OP_IDLE);
        VelocityCli_Step(now,!CanTransport_HasFault() && robot.machine.state==ROBOT_DISABLED && operation.snapshot.state==OP_IDLE);
        CommissionCli_Step(now, !CanTransport_PathOwned() && !CanTransport_IdentityOwned() && !CanTransport_CommissionOwned() && !CanTransport_IsArmed() && !CanTransport_HasFault() && robot.machine.state==ROBOT_DISABLED && operation.snapshot.state==OP_IDLE);
        HmiCascade_Tick(now, ARM_SINGLE_AXIS_MODE && robot.machine.state == ROBOT_DISABLED && !robot.teach_active && !robot.enable_pending && !robot.stopping.active && operation.snapshot.state == OP_IDLE);
        HmiSingle_Tick(now, ARM_SINGLE_AXIS_MODE && robot.machine.state == ROBOT_DISABLED && !robot.teach_active && !robot.enable_pending && !robot.stopping.active && operation.snapshot.state == OP_IDLE);
#if !ARM_NO_MOTOR_BRINGUP && !ARM_SINGLE_AXIS_MODE
        (void)RobotControl_Step(&robot, now);
#endif
        taskENTER_CRITICAL();
        published_state = robot.machine.state;
        app_snapshot.robot = robot.machine.state;
        app_snapshot.startup = operation.startup.state;
        app_snapshot.operation = operation.snapshot;
        PathExecutionSnapshot path;PathExecution_Snapshot(&path);
        app_snapshot.path_configured=path.configured;app_snapshot.path_active=path.active;app_snapshot.path_session=path.session;app_snapshot.path_stop_confirmed=path.stop_confirmed;app_snapshot.path_result=path.result;app_snapshot.path_load_result=path.load_result;
        if(path.session)app_snapshot.operation=path.operation;
        control_heartbeat = now;
        taskEXIT_CRITICAL();
        CommandManager_Complete(completed_ticket, completed_result); /* Snapshot committed before its exact ACK. */
        vTaskDelayUntil(&last, pdMS_TO_TICKS(ROBOT_CONTROL_PERIOD_MS));
    }
}
#if !ARM_NO_MOTOR_BRINGUP
static void CanRxTask(void *argument)
{
    (void)argument;
    for (;;)
    {
        CanFrame f;
        if (BspCan_Receive(&f, 1) == ARM_OK)
        {
            { (void)MotorManager_ProcessFeedback(&f); HmiSingle_Feedback(&f);HmiCascade_Feedback(&f);CommissionCli_Receive(&f);VelocityCli_Receive(&f);IdentityCli_Receive(&f);PidCli_Receive(&f);PathExecution_Receive(&f); }
            /* Bounded burst, then give transport a chance to service mailboxes. */
            for (unsigned i = 0; i < 5 && BspCan_Receive(&f, 0) == ARM_OK; ++i)
                { (void)MotorManager_ProcessFeedback(&f); HmiSingle_Feedback(&f);HmiCascade_Feedback(&f);CommissionCli_Receive(&f);VelocityCli_Receive(&f);IdentityCli_Receive(&f);PidCli_Receive(&f);PathExecution_Receive(&f); }
        }
        CanTransport_Pump(HAL_GetTick());
    }
}
#endif
static void SupervisorTask(void *argument)
{
    (void)argument;
    TickType_t last = xTaskGetTickCount();
    for (;;)
    {
        uint32_t now = HAL_GetTick();
        MotorSnapshot s;
        MotorManager_GetSnapshot(now, &s);
        BspCanDiagnostics d;
        BspCan_GetDiagnostics(&d);
        taskENTER_CRITICAL();
        uint32_t heartbeat = control_heartbeat;
        RobotState state = published_state;
        taskEXIT_CRITICAL();
        if (state == ROBOT_READY || state == ROBOT_RUNNING || CanTransport_IsArmed())
        {
            if ((!ARM_SINGLE_AXIS_MODE && !MotorManager_IsHealthy(&s, false)) || d.hal_errors || d.rx_overflow ||
                CanTransport_HasFault() || (uint32_t)(now - heartbeat) > APP_CONTROL_DEADLINE_MS)
                App_RequestFault(ARM_FAULT);
        }
        /* IWDG intentionally disabled; future feed only after all heartbeat checks. */
        vTaskDelayUntil(&last, pdMS_TO_TICKS(ROBOT_SUPERVISOR_PERIOD_MS));
    }
}
void App_Init(void)
{
#if !ARM_NO_MOTOR_BRINGUP
    ArmResult can_result = BspCan_Init();
    if (can_result != ARM_OK && can_result != ARM_BUS_ERROR)
        App_Fatal(APP_FATAL_RTOS_OBJECT);
#endif
    /* A latched CAN hardware failure disables actuation but permits OLED/TF diagnostics. */
    const uint8_t ids[AXIS_COUNT] = {MOTOR_J1_ID, MOTOR_J2_ID, MOTOR_J3_ID,
                                     MOTOR_J4_ID, MOTOR_J5_ID, MOTOR_J6_ID};
    MotorAxisConfig configs[AXIS_COUNT] = {0};
    for (unsigned i = 0; i < AXIS_COUNT; ++i)
    {
        configs[i].motor_id = ids[i];
        configs[i].map.joint_sign = 1;
        configs[i].profile = 0;
    }
    (void)MotorManager_Init(configs); /* UNASSIGNED is the expected safe boot configuration. */
    if (RobotControl_Init(&robot) != ARM_OK || CanTransport_Init() != ARM_OK)
        App_Fatal(APP_FATAL_RTOS_OBJECT);
    HmiSingle_Init();HmiCascade_Init();CommissionCli_Init((MotorDiscoveryIo){commission_read,NULL});
    uint32_t velocity_seed[4]={0};bool entropy_ok=HmiEntropy_Hardware(NULL,velocity_seed);
    VelocityCli_Init((VelocityCliIo){.motor={velocity_arm,velocity_send,velocity_revoke,NULL,ARM_ENABLE_MOTOR_OUTPUT&&ARM_SINGLE_AXIS_MODE&&!ARM_NO_MOTOR_BRINGUP},.begin=CanTransport_CommissionBegin,.end=CanTransport_CommissionEnd,.seed=entropy_ok?velocity_seed[0]:0});
    IdentityCliIo identity_io={.motor={identity_send,NULL},.begin=CanTransport_IdentityBegin,.end=CanTransport_IdentityEnd};
    if(entropy_ok)memcpy(identity_io.seed,velocity_seed,sizeof velocity_seed);
    IdentityCli_Init(identity_io);
    PidCli_Init((PidCliIo){.motor={velocity_arm,velocity_send,velocity_revoke,NULL,ARM_ENABLE_MOTOR_OUTPUT&&ARM_SINGLE_AXIS_MODE&&!ARM_NO_MOTOR_BRINGUP},.begin=CanTransport_PidBegin,.end=CanTransport_CommissionEnd,.seed=entropy_ok?velocity_seed[1]:0});
    PathExecution_Init((PathExecutionIo){.motor={path_arm,path_send,velocity_revoke,NULL,ARM_ENABLE_MOTOR_OUTPUT&&ARM_SINGLE_AXIS_MODE&&!ARM_NO_MOTOR_BRINGUP},.begin=CanTransport_PathBegin,.end=CanTransport_PathEnd,.available=path_available});
    App_InitServices();
    OperationManager_Init(&operation, HAL_GetTick());
    published_state = ROBOT_DISABLED;
    control_heartbeat = HAL_GetTick();
}
void App_CreateTasks(void)
{
    App_CreateServiceTasks();
    if (xTaskCreateStatic(RobotControlTask, "RobotControl", APP_CONTROL_STACK_WORDS, NULL,
                          APP_CONTROL_PRIORITY, control_stack, &control_tcb) == NULL ||
#if !ARM_NO_MOTOR_BRINGUP
        xTaskCreateStatic(CanRxTask, "CanRx", APP_CAN_STACK_WORDS, NULL, APP_CAN_PRIORITY, can_stack,
                          &can_tcb) == NULL ||
#endif
        xTaskCreateStatic(SupervisorTask, "Supervisor", APP_SUPERVISOR_STACK_WORDS, NULL,
                          APP_SUPERVISOR_PRIORITY, supervisor_stack, &supervisor_tcb) == NULL)
        App_Fatal(APP_FATAL_RTOS_OBJECT);
}
void vApplicationStackOverflowHook(TaskHandle_t task, char *name)
{
    (void)task;
    (void)name;
    App_Fatal(APP_FATAL_STACK);
}
