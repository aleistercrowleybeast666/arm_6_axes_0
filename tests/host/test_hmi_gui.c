#include "hmi_gui.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static HmiGui gui;
static HmiDgus hmi;
static LocalUi ui;
static AppSnapshot app;
static StorageSnapshot storage;
static AppCommand command;
static unsigned writes, blocked, buffer_used, seen_status;
static uint32_t now;
static uint16_t last_status[GUI_STATUS_WORDS];
static bool Write(void *context, const uint8_t *bytes, size_t count)
{
    (void)context;
    assert(count <= DGUS_MAX_FRAME);
    if (blocked || buffer_used+count >= 512) return false;
    buffer_used += (unsigned)count;
    ++writes;
    uint16_t vp = Dgus_GetWord(bytes+4);
    if (vp == GUI_VP_STATUS)
    {
        for (unsigned i=0; i<GUI_STATUS_WORDS; ++i) last_status[i] = Dgus_GetWord(bytes+6+2*i);
        ++seen_status;
    }
    return true;
}
static void Sync(void)
{
    HmiGui_Sync(&gui, &ui, &app, &storage);
    HmiDgus_Sync(&hmi, &ui, &app, &storage);
    HmiDgus_SyncGui(&hmi, gui.revision);
}
static void TickPublish(void)
{
    if (buffer_used > 64) buffer_used -= 64; else buffer_used = 0;
    now += 10;
    (void)HmiGui_Publish(&gui, &hmi, &ui, &app, &storage, now, Write, NULL);
}
static void Publish(void)
{
    Sync();
    for (unsigned i=0; i<30 && !hmi.exposed; ++i) TickPublish();
    assert(hmi.exposed);
}
static void Push(uint16_t vp, uint16_t token, uint16_t action)
{
    uint8_t frame[16] = {0x5A,0xA5,8,0x83,(uint8_t)(vp>>8),(uint8_t)vp,2,
        (uint8_t)(token>>8),(uint8_t)token,(uint8_t)(action>>8),(uint8_t)action};
    unsigned n=11;
    if (hmi.parser.crc)
    {
        frame[2] += 2;
        uint16_t crc=Dgus_Crc16(frame+3,8);
        frame[11]=(uint8_t)crc;frame[12]=(uint8_t)(crc>>8);n=13;
    }
    for (unsigned i=0;i<n;++i) HmiDgus_Push(&hmi,frame[i],now);
}
static bool Dispatch(uint16_t action)
{
    return HmiGui_Handle(&gui,&ui,action,&app,&storage,&command);
}
static void Setup(bool crc, bool ready, unsigned count)
{
    HmiGui_Init(&gui);HmiDgus_Init(&hmi,crc);LocalUi_Init(&ui);
    app=(AppSnapshot){.startup=ready?STARTUP_READY:STARTUP_WAIT_MOTORS,
        .robot=ready?ROBOT_READY:ROBOT_DISABLED,.operation={.state=OP_IDLE}};
    storage=(StorageSnapshot){.mounted=true,.count=count,.revision=1,.factory_available={true,true,true}};
    for (unsigned i=0;i<count;++i) (void)snprintf(storage.names[i],STORAGE_NAME_BYTES,"personal_track_%02u.bin",i);
    ui.device=(UiDeviceStatus){.motors_configured=ready,.output_armed=ready,.can_ready=true,
        .force_online=true,.force_calibrated=true,.force_valid=true,.online_motors=ready?6:0};
    writes=blocked=buffer_used=seen_status=0;now=100;
    Sync();
}
static void Hello(void)
{
    Push(HMI_VP_GUI_EVENT,0,HMI_GUI_HELLO);
    uint16_t action;
    assert(HmiDgus_TakeGuiEvent(&hmi,&action)&&action==HMI_GUI_HELLO);
    assert(!Dispatch(action));Publish();
}
static bool Press(uint16_t action)
{
    Publish();
    Push(HMI_VP_GUI_EVENT,hmi.token,HMI_KEY_NONE);
    Push(HMI_VP_GUI_EVENT,hmi.token,action);
    uint16_t taken;
    assert(HmiDgus_TakeGuiEvent(&hmi,&taken)&&taken==action);
    bool result=Dispatch(taken);Sync();return result;
}
static void Actions(bool crc)
{
    Setup(crc,false,2);Hello();
    assert(!Press(HMI_GUI_SMALL));assert(gui.choice==CMD_EXEC_FACTORY_SMALL);
    assert(!Press(HMI_GUI_START)&&gui.dialog==GUI_START_CONFIRM&&ui.selected==1);
    assert(!Press(HMI_GUI_START_YES));assert(!gui.waiting&&!ui.pending_command);
    assert(!Dispatch(HMI_GUI_DELETE_YES)); /* A Start dialog cannot authorize deletion. */
    assert(!Press(HMI_GUI_BACK)&&gui.dialog==GUI_NORMAL);
    ui.device.output_armed=ui.device.motors_configured=true;ui.device.online_motors=6;
    app.startup=STARTUP_READY;app.robot=ROBOT_READY;
    assert(!Press(HMI_GUI_START));
    ui.device.can_ready=false;Sync();Publish();assert(!(gui.controls&(1UL<<4)));
    assert(!Dispatch(HMI_GUI_START_YES));
    ui.device.can_ready=true;Sync();
    assert(Press(HMI_GUI_START_YES)&&command.type==CMD_EXEC_FACTORY_SMALL&&gui.waiting);
    assert(!Press(HMI_GUI_START_YES)&&gui.waiting); /* Fresh token cannot duplicate an in-flight request. */
    assert(!Dispatch(HMI_GUI_REFRESH));
    ++app.command_revision;app.command_result=ARM_NOT_READY;LocalUi_SetCommandResult(&ui,ARM_NOT_READY);Sync();
    assert(!gui.waiting&&gui.last_result==ARM_NOT_READY);
    assert(!Press(HMI_GUI_BACK)&&!ui.show_error);
    assert(!Press(HMI_GUI_HOME));assert(!Press(HMI_GUI_START));
    assert(Press(HMI_GUI_START_YES)&&command.type==CMD_GO_HOME);
    HmiGui_SubmitResult(&gui,&ui,ARM_NOT_READY);assert(!gui.waiting&&ui.show_error);
}
static void Files(bool crc)
{
    Setup(crc,false,32);Hello();
    assert(!Press(HMI_GUI_FILES)&&gui.page==GUI_FILES);
    assert(!Dispatch(HMI_GUI_FILE_PREV)&&gui.first==0);
    for (unsigned i=0;i<10;++i) assert(!Press(HMI_GUI_FILE_NEXT));
    assert(gui.first==30&&!(gui.controls&(1UL<<8))&&!(gui.controls&(1UL<<11)));
    assert(!Dispatch(HMI_GUI_FILE_2)&&gui.selected==GUI_NO_FILE);
    assert(!Press(HMI_GUI_FILE_1)&&gui.selected==31);
    strcpy(storage.names[31],"123456789012345678901234567.bin");
    assert(!Press(HMI_GUI_USE_FILE)&&gui.page==GUI_OPERATIONS&&gui.choice==CMD_EXEC_CUSTOM);
    Publish();assert(strlen(gui.text[0])==31&&strlen(gui.text[11])==16&&strlen(gui.text[12])==15);
    char full[128];(void)snprintf(full,sizeof(full),"%s%s",gui.text[11],gui.text[12]);assert(!strcmp(full,gui.custom));
    assert(!strcmp(gui.custom,storage.names[31]));
    assert(!Press(HMI_GUI_START));
    assert(!Press(HMI_GUI_START_YES)); /* Offline robot cannot execute a selected personal track. */
    assert(!Press(HMI_GUI_BACK));assert(!Press(HMI_GUI_FILES));
    assert(!Press(HMI_GUI_DELETE)&&gui.dialog==GUI_DELETE_CONFIRM&&ui.selected==1);
    assert(!Press(HMI_GUI_BACK)&&!gui.waiting);
    assert(!Press(HMI_GUI_DELETE));
    uint16_t old=hmi.token;
    ++storage.revision;strcpy(storage.names[31],"different_file.bin");Sync();
    assert(gui.dialog==GUI_NORMAL&&gui.selected==GUI_NO_FILE&&gui.first==0&&gui.choice==CMD_GO_HOME);
    Push(HMI_VP_GUI_EVENT,old,HMI_GUI_DELETE_YES);uint16_t action;
    assert(!HmiDgus_TakeGuiEvent(&hmi,&action));
    assert(!Press(HMI_GUI_FILE_0));assert(!Press(HMI_GUI_DELETE));
    assert(Press(HMI_GUI_DELETE_YES)&&command.type==CMD_DELETE_CUSTOM&&!strcmp(command.name,storage.names[0]));
    assert(!Dispatch(HMI_GUI_DELETE_YES));
    HmiGui_ResetLink(&gui,&ui);assert(gui.waiting); /* Link reset must preserve an in-flight gate. */
    ++app.command_revision;app.operation.state=OP_LOADING;app.operation.storage_only=true;Sync();
    assert(!Dispatch(HMI_GUI_REFRESH));
    app.operation.state=OP_DONE;Sync();
    assert(Press(HMI_GUI_BACK)&&command.type==CMD_ACKNOWLEDGE);
    ++app.command_revision;app.operation.state=OP_IDLE;ui.pending_command=false;Sync();
    assert(!Press(HMI_GUI_FILES));assert(Press(HMI_GUI_REFRESH)&&command.type==CMD_SCAN_TRACKS);
    HmiGui_SubmitResult(&gui,&ui,ARM_NOT_READY);assert(ui.show_error);
    assert(!Press(HMI_GUI_BACK));storage.mounted=false;Sync();
    assert(!Dispatch(HMI_GUI_REFRESH)&&!Dispatch(HMI_GUI_DELETE));
}
static void FastCompletion(bool crc)
{
    Setup(crc,true,1);Hello();assert(!Press(HMI_GUI_START));
    assert(Press(HMI_GUI_START_YES)&&ui.pending_command&&gui.waiting);
    ++app.command_revision;app.operation.state=OP_DONE;Sync();
    assert(!gui.waiting&&!ui.pending_command&&(gui.controls&(1UL<<5)));
    assert(Press(HMI_GUI_BACK)&&command.type==CMD_ACKNOWLEDGE);
    ++app.command_revision;app.operation.state=OP_IDLE;Sync();
    assert(!Press(HMI_GUI_FILES));assert(Press(HMI_GUI_REFRESH));
    ++app.command_revision;app.operation.state=OP_DONE;app.operation.storage_only=true;Sync();
    assert(!gui.waiting&&!ui.pending_command);
    assert(Press(HMI_GUI_BACK)&&command.type==CMD_ACKNOWLEDGE);
}
static void Recording(bool crc)
{
    Setup(crc,true,1);Hello();app.operation.state=OP_RECORDING;app.robot=ROBOT_RUNNING;Sync();
    assert(Press(HMI_KEY_RECORD_FINISH)&&command.type==CMD_RECORD_FINISH);
    assert(!Press(HMI_KEY_RECORD_FINISH));
    ++app.command_revision;ui.pending_command=false;Sync();
    assert(Press(HMI_KEY_BACK)&&command.type==CMD_RECORD_CANCEL);
    assert(Dispatch(HMI_KEY_SOFT_STOP)&&command.type==CMD_SOFT_STOP&&gui.stop_pending&&!gui.waiting);
    assert(!Dispatch(HMI_KEY_RECORD_FINISH));app.operation.aborted=true;
    app.operation.state=OP_DONE;app.robot=ROBOT_SOFT_STOPPED;Sync();
    assert(Press(HMI_GUI_BACK)&&command.type==CMD_ACKNOWLEDGE);
}
static void ErrorMessages(bool crc)
{
    Setup(crc,true,1);Hello();HmiGui_SubmitResult(&gui,&ui,ARM_OUT_OF_LIMIT);Sync();Publish();
    assert(strstr(gui.text[1],"限位")&&last_status[28]==ARM_OUT_OF_LIMIT);
    assert(!Press(HMI_GUI_BACK));
    app.operation.state=OP_ERROR;app.operation.result=ARM_NOT_READY;app.operation.track_result=TRACK_BAD_CRC;
    Sync();Publish();assert(strstr(gui.text[1],"校验")&&last_status[20]==TRACK_BAD_CRC);
    assert(Press(HMI_GUI_BACK)&&command.type==CMD_ACKNOWLEDGE);
}
static void Session(bool crc)
{
    Setup(crc,true,1);Publish();
    Push(HMI_VP_GUI_EVENT,hmi.token,HMI_KEY_NONE);Push(HMI_VP_GUI_EVENT,hmi.token,HMI_GUI_START);
    uint16_t action;assert(!HmiDgus_TakeGuiEvent(&hmi,&action));Hello();
    Push(HMI_VP_GUI_EVENT,hmi.token,HMI_GUI_HEARTBEAT);
    Push(HMI_VP_GUI_EVENT,hmi.token,HMI_GUI_START);
    assert(!HmiDgus_TakeGuiEvent(&hmi,&action)); /* Heartbeat never releases a held touch. */
    uint16_t old=hmi.token;
    assert(!Press(HMI_GUI_START));Publish();
    for(unsigned i=0;i<40;++i) Push(HMI_VP_GUI_EVENT,hmi.token,HMI_GUI_START_YES);
    assert(!HmiDgus_TakeGuiEvent(&hmi,&action));
    Push(HMI_VP_GUI_EVENT,old,HMI_KEY_NONE);assert(!hmi.touch_released);
    Push(HMI_VP_GUI_EVENT,hmi.token,HMI_KEY_NONE);Push(HMI_VP_GUI_EVENT,hmi.token,HMI_GUI_START_YES);
    ui.device.output_armed=false;Sync();assert(!HmiDgus_TakeGuiEvent(&hmi,&action));
    Publish();Push(HMI_VP_GUI_EVENT,hmi.token,HMI_KEY_NONE);Push(HMI_VP_GUI_EVENT,hmi.token,HMI_GUI_BACK);
    Push(HMI_VP_GUI_EVENT,old,HMI_KEY_SOFT_STOP);
    assert(!HmiDgus_TakeGuiEvent(&hmi,&action));
    UiEvent event;bool stop;assert(HmiDgus_TakeEvent(&hmi,&event,&stop)&&stop);
    Hello();assert(gui.dialog==GUI_NORMAL);
    hmi.last_gui_ms=UINT32_MAX-1000U;
    assert(!HmiDgus_PollLink(&hmi,500));assert(HmiDgus_PollLink(&hmi,1000));
    HmiGui_ResetLink(&gui,&ui);assert(!hmi.exposed&&!hmi.gui_connected&&gui.dialog==GUI_NORMAL);
    Push(HMI_VP_GUI_EVENT,hmi.token,HMI_GUI_HEARTBEAT);assert(!hmi.gui_connected);
    Publish();Push(HMI_VP_GUI_EVENT,hmi.token,HMI_KEY_NONE);Push(HMI_VP_GUI_EVENT,hmi.token,HMI_GUI_START_YES);
    assert(!HmiDgus_TakeGuiEvent(&hmi,&action));
}
static void Publishing(bool crc)
{
    Setup(crc,true,32);Hello();
    HmiDgus_Invalidate(&hmi);unsigned base=seen_status;
    for(unsigned i=0;i<4;++i) TickPublish();
    assert(!hmi.exposed);
    blocked=1;unsigned cursor=gui.cursor;for(unsigned i=0;i<3;++i) TickPublish();
    assert(gui.cursor==cursor&&!hmi.exposed);
    blocked=0;Publish();assert(seen_status==base+1&&last_status[1]==hmi.token);
    assert(last_status[0]==0x0200&&last_status[9]==32);
    assert(last_status[29]==1&&last_status[30]==(crc?1:0)&&last_status[31]==3);
    base=seen_status;
    for(unsigned i=0;i<150;++i) TickPublish();
    assert(seen_status>=base+4&&buffer_used<512);
    HmiDgus_Invalidate(&hmi);
    for(unsigned i=0;i<3;++i) TickPublish();
    HmiDgus_Invalidate(&hmi);
    for(unsigned i=0;i<GUI_TEXT_FIELDS;++i) TickPublish();
    assert(!hmi.exposed);
    TickPublish();assert(hmi.exposed&&last_status[1]==hmi.token);
    assert(strstr(gui.text[3],"6/6")&&gui.text[6][0]);
    assert(!Press(HMI_GUI_START));Publish();assert(last_status[3]==GUI_START_CONFIRM);
    assert(Press(HMI_GUI_START_YES));Publish();assert(last_status[22]&64U);
}
static void CascadeSelectionAcrossPages(void)
{
    Setup(false,false,0);
    HmiSingle_Init();HmiCascade_Init();
    const uint32_t session[4]={11,22,33,44};
    memcpy(hmi.secure.session,session,sizeof(session));
    hmi.secure.local_navigation=true;
    gui.local_navigation=true;gui.page=11;gui.local_logical=11;
    HmiCascade_Open(4,session,100);
    hmi.secure.navigation_changed=true;hmi.secure.observed_page=40;
    HmiGui_ObserveNavigation(&gui,&hmi,&ui,&app);
    CascadeTrial state;HmiCascade_Get(&state);
    assert(gui.page==10&&gui.developer.axis==4&&state.axis==4&&state.open);
    PidCliSnapshot shared;PidCli_Snapshot(&shared);assert(shared.owner==PID_OWNER_NONE && shared.trial.mode==CPT_IDLE); /* browsing has no motor owner */
    hmi.secure.navigation_changed=true;hmi.secure.observed_page=7;
    HmiGui_ObserveNavigation(&gui,&hmi,&ui,&app);
    HmiCascade_Get(&state);
    assert(gui.page==7&&gui.developer.axis==4&&!state.open);
    hmi.secure.navigation_changed=true;hmi.secure.observed_page=41;
    HmiGui_ObserveNavigation(&gui,&hmi,&ui,&app);
    HmiCascade_Get(&state);
    assert(gui.page==11&&state.axis==4&&state.open);
    assert(state.target_tenths==0); /* do not restore an old movement target */
}
static void UnifiedDirectory(void)
{
    Setup(false,false,3);gui.local_navigation=true;gui.variant=2;gui.page=GUI_OPERATIONS;gui.local_logical=0;
    Publish();assert(!strcmp(gui.text[6],"Home")&&!strcmp(gui.text[7],"Factory small")&&!strcmp(gui.text[8],"Factory medium"));
    assert(gui.status[9]==7&&gui.status[10]==1&&gui.status[11]==3);
    assert(strstr(gui.text[1],"Six-axis"));
    assert(!Dispatch(HMI_GUI_FILE_1)&&gui.choice==CMD_EXEC_FACTORY_SMALL&&gui.selected==GUI_NO_FILE);
    assert(!Dispatch(HMI_GUI_DELETE)&&!gui.last_action_accepted);
    assert(!Dispatch(HMI_GUI_START)&&gui.dialog==GUI_START_CONFIRM);
    assert(!Dispatch(HMI_GUI_START_YES)&&!gui.last_action_accepted&&!gui.waiting&&!ui.pending_command);
    assert(!Dispatch(HMI_GUI_BACK));
    assert(!Dispatch(HMI_GUI_FILE_NEXT)&&gui.first==3);
    Publish();assert(!strcmp(gui.text[6],"Factory large")&&!strcmp(gui.text[7],storage.names[0]));
    assert(!Dispatch(HMI_GUI_FILE_1)&&gui.choice==CMD_EXEC_CUSTOM&&gui.selected==0&&!strcmp(gui.custom,storage.names[0]));
    Publish();assert(!strcmp(gui.text[9],storage.names[0]));
    assert(!Dispatch(HMI_GUI_USE_FILE)&&!gui.last_action_accepted); /* removed extra step */
    gui.page=GUI_FILES;gui.local_logical=1;Sync(); /* page1 is the same directory alias */
    assert(!Dispatch(HMI_GUI_FILE_0)&&gui.choice==CMD_EXEC_FACTORY_LARGE&&gui.selected==GUI_NO_FILE);
    assert(!Dispatch(HMI_GUI_FILE_2)&&gui.choice==CMD_EXEC_CUSTOM&&gui.selected==1);
    assert(!Dispatch(HMI_GUI_START)&&gui.dialog==GUI_START_CONFIRM&&!strcmp(ui.custom_name,storage.names[1]));
    storage.revision++;Sync();assert(gui.dialog==GUI_NORMAL&&gui.choice==CMD_GO_HOME&&gui.selected==GUI_NO_FILE);
    /* Builtins remain browsable without TF; malformed custom names never grant a row. */
    gui.first=6;storage.mounted=false;Sync();assert(gui.first==3);gui.first=0;Publish();assert(gui.status[9]==4&&gui.status[11]==2);
    assert(!Dispatch(HMI_GUI_FILE_NEXT)&&gui.first==3);Sync();assert(!(gui.controls&(1UL<<10)));
    storage.mounted=true;strcpy(storage.names[0],"../bad.bin");Sync();assert(!(gui.controls&(1UL<<10)));
    PidCliSnapshot ps;PidCli_Snapshot(&ps);assert(ps.owner==PID_OWNER_NONE); /* never routes to single PID */
    puts("Native unified builtins/custom directory, page alias, preview/refusal and safe selection PASS");
}
static void CommissionedPath(void)
{
    Setup(true,false,2);Hello();
    app.startup=STARTUP_UI_ONLY;app.robot=ROBOT_DISABLED;
    app.path_configured=true;
    gui.choice=CMD_EXEC_CUSTOM;gui.selected=0;
    strcpy(gui.custom,storage.names[0]);Sync();
    assert(!Dispatch(HMI_GUI_START));
    app.path_configured=false;Sync();assert(!(gui.controls&(1UL<<4)));
    assert(!Dispatch(HMI_GUI_START_YES));
    app.path_configured=true;ui.device.can_ready=false;Sync();
    assert(!Dispatch(HMI_GUI_START_YES));
    ui.device.can_ready=true;Sync();
    assert(Dispatch(HMI_GUI_START_YES)&&command.type==CMD_EXEC_CUSTOM);
    assert(app.startup==STARTUP_UI_ONLY&&app.robot==ROBOT_DISABLED);
    assert(!Dispatch(HMI_GUI_START_YES));
    ++app.command_revision;app.command_result=ARM_OK;
    app.path_session=app.path_active=true;app.operation.state=OP_EXECUTING;Sync();
    assert(HmiGui_Mode(&gui,&ui,&app)==GUI_RUNNING);
    assert(!Dispatch(HMI_GUI_DELETE));
    assert(Dispatch(HMI_KEY_SOFT_STOP)&&command.type==CMD_SOFT_STOP);
    app.path_active=false;app.path_stop_confirmed=true;app.operation.state=OP_DONE;Sync();
    assert(!gui.stop_pending&&HmiGui_Mode(&gui,&ui,&app)==GUI_RESULT);
    Publish();assert(strstr(gui.text[1],"电机禁用"));
    assert(Dispatch(HMI_GUI_BACK)&&command.type==CMD_ACKNOWLEDGE);
    app.path_session=false;app.operation.state=OP_IDLE;++app.command_revision;Sync();
    assert(!Dispatch(HMI_GUI_HOME));assert(!Dispatch(HMI_GUI_START));
    assert(!Dispatch(HMI_GUI_START_YES)); /* No guessed home motion. */
    assert(!Dispatch(HMI_GUI_BACK));assert(!Dispatch(HMI_GUI_SMALL));
    assert(!Dispatch(HMI_GUI_START));assert(!Dispatch(HMI_GUI_START_YES));
    /* Encoder has an independent stop path even while startup stays UI_ONLY. */
    ui.device.path_active=true;assert(LocalUi_Handle(&ui,ENCODER_PRESS,app.startup,app.robot,&app.operation,&storage,&command));
    assert(command.type==CMD_SOFT_STOP);
    puts("Commissioned custom path UI/start/stop/status/legacy home refusal PASS");
}
int main(void)
{
    CommissionedPath();
    UnifiedDirectory();
    CascadeSelectionAcrossPages();
    for(unsigned crc=0;crc<2;++crc)
    {
        Actions(crc!=0);Files(crc!=0);FastCompletion(crc!=0);Recording(crc!=0);ErrorMessages(crc!=0);Session(crc!=0);Publishing(crc!=0);
    }
    puts("GUI v2 action/file/confirmation/readiness/catalog-change/offline-maintenance/record/stop/replay/hold/reconnect/backpressure PASS");
    return 0;
}
