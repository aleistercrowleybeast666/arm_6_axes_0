#include "hmi_gui.h"
#define main original_business_test_main
#include "test_business.c"
#undef main

/* Real business/GUI ordering, with only time, motor and filesystem host mocks. */
static HmiGui gui;
static HmiDgus hmi;
static LocalUi ui;
static AppSnapshot app;
static StorageSnapshot storage;
static bool use_crc;
static unsigned title_frames, message_frames;
static uint8_t title_wire[HMI_TEXT_WORDS*2U], message_wire[HMI_TEXT_WORDS*2U];
static bool Sink(void *context, const uint8_t *b, size_t n)
{
    (void)context;
    assert(n == (size_t)b[2]+3 && b[3] == 0x82);
    if (use_crc) assert(Dgus_Crc16(b+3, n-5) == ((uint16_t)b[n-2] | (uint16_t)b[n-1]<<8));
    uint16_t vp = Dgus_GetWord(b+4);
    if (vp == GUI_VP_TEXT) { memcpy(title_wire,b+6,sizeof(title_wire)); ++title_frames; }
    if (vp == GUI_VP_TEXT+HMI_TEXT_WORDS) { memcpy(message_wire,b+6,sizeof(message_wire)); ++message_frames; }
    return true;
}
static void Capture(const OperationManager *o, const RobotControl *c)
{
    app.startup=o->startup.state; app.robot=c->machine.state; app.operation=o->snapshot;
    StorageService_GetSnapshot(&storage);
    ui.device=(UiDeviceStatus){.output_armed=MotorManager_IsArmed(),.motors_configured=true,
        .can_ready=true,.online_motors=6,.force_online=true,.force_calibrated=true,.force_valid=true};
    HmiGui_Sync(&gui,&ui,&app,&storage);
}
static void InitGui(const OperationManager *o,const RobotControl *c)
{
    HmiGui_Init(&gui); HmiDgus_Init(&hmi,use_crc); LocalUi_Init(&ui);
    app=(AppSnapshot){0}; title_frames=message_frames=0; Capture(o,c);
}
static void Model(void)
{
    /* A new local publication token forces a fresh model, not stale text from a prior batch. */
    if (++hmi.token == 0) ++hmi.token;
    gui.cursor=GUI_TEXT_FIELDS+1;
    for (unsigned i=0;i<=GUI_TEXT_FIELDS;++i)
        assert(HmiGui_Publish(&gui,&hmi,&ui,&app,&storage,now_ms,Sink,NULL));
    assert(title_frames && message_frames);
    uint8_t expected[sizeof(title_wire)]; HmiDgus_EncodeText(gui.text[0],expected);
    assert(!memcmp(expected,title_wire,sizeof(expected)));
}
static ArmResult Dispatch(OperationManager *o,RobotControl *c,const AppCommand *cmd)
{
    assert(CommandManager_Submit(cmd)==ARM_OK);
    AppCommand taken; assert(CommandManager_Take(&taken));
    ArmResult r=OperationManager_Command(o,c,&taken,now_ms);
    app.command_result=r; ++app.command_revision; LocalUi_SetCommandResult(&ui,r);
    Capture(o,c); return r;
}
static void PutExample(void)
{
    size_t n=Test_BuildTrack(30);
    assert(BusinessMock_PutFile("/tracks/custom/Example.bin",file_bytes,n)==TRACK_OK);
}
static void StartupMaintenance(void)
{
    Test_Defaults(); Test_Mount(); BusinessMock_SetOnline(false);
    OperationManager o; RobotControl c;
    assert(RobotControl_Init(&c)==ARM_OK); OperationManager_Init(&o,now_ms);
    OperationManager_Step(&o,&c,now_ms); now_ms+=15001; OperationManager_Step(&o,&c,now_ms);
    assert(o.startup.state==STARTUP_FAILED && c.machine.state==ROBOT_DISABLED && !MotorManager_IsArmed());
    InitGui(&o,&c); assert(HmiGui_Mode(&gui,&ui,&app)==GUI_RESULT);
    AppCommand cmd;
    assert(!HmiGui_Handle(&gui,&ui,HMI_GUI_BACK,&app,&storage,&cmd));
    Capture(&o,&c); assert(gui.page==GUI_FILES && HmiGui_Mode(&gui,&ui,&app)==GUI_NORMAL);
    assert(o.startup.state==STARTUP_FAILED && o.snapshot.state==OP_ERROR); /* No fabricated ACK. */
    assert(gui.controls&(1UL<<6));
    assert(HmiGui_Handle(&gui,&ui,HMI_GUI_REFRESH,&app,&storage,&cmd) && cmd.type==CMD_SCAN_TRACKS);
    Capture(&o,&c); assert(gui.waiting && ui.pending_command); /* Existing startup error cannot revoke it. */
    assert(!HmiGui_Handle(&gui,&ui,HMI_GUI_REFRESH,&app,&storage,&cmd));
    cmd=(AppCommand){.type=CMD_SCAN_TRACKS,.source=CONTROL_SOURCE_LOCAL};
    assert(Dispatch(&o,&c,&cmd)==ARM_OK && !gui.waiting);
    assert(StorageService_ProcessOne()); OperationManager_Step(&o,&c,now_ms); Capture(&o,&c);
    assert(o.snapshot.state==OP_DONE && HmiGui_Mode(&gui,&ui,&app)==GUI_RESULT);
    assert(HmiGui_Handle(&gui,&ui,HMI_GUI_BACK,&app,&storage,&cmd) && cmd.type==CMD_ACKNOWLEDGE);
    assert(Dispatch(&o,&c,&cmd)==ARM_OK); Capture(&o,&c);
    assert(HmiGui_Mode(&gui,&ui,&app)==GUI_NORMAL && gui.controls&(1UL<<6));
    PutExample(); cmd=(AppCommand){.source=CONTROL_SOURCE_LOCAL,.type=CMD_SCAN_TRACKS};
    assert(Dispatch(&o,&c,&cmd)==ARM_OK); assert(StorageService_ProcessOne());
    OperationManager_Step(&o,&c,now_ms); Capture(&o,&c);
    assert(HmiGui_Handle(&gui,&ui,HMI_GUI_BACK,&app,&storage,&cmd)); assert(Dispatch(&o,&c,&cmd)==ARM_OK);
    assert(!HmiGui_Handle(&gui,&ui,HMI_GUI_FILE_0,&app,&storage,&cmd));
    assert(!HmiGui_Handle(&gui,&ui,HMI_GUI_DELETE,&app,&storage,&cmd));
    assert(HmiGui_Handle(&gui,&ui,HMI_GUI_DELETE_YES,&app,&storage,&cmd) && cmd.type==CMD_DELETE_CUSTOM);
    assert(Dispatch(&o,&c,&cmd)==ARM_OK); assert(StorageService_ProcessOne());
    OperationManager_Step(&o,&c,now_ms); Capture(&o,&c);
    assert(!BusinessMock_FileExists("/tracks/custom/Example.bin"));
    cmd=(AppCommand){.source=CONTROL_SOURCE_LOCAL,.type=CMD_GO_HOME};
    assert(OperationManager_Command(&o,&c,&cmd,now_ms)!=ARM_OK);
    assert(o.startup.state==STARTUP_FAILED && c.machine.state==ROBOT_DISABLED && !MotorManager_IsArmed());
    puts("D1 PASS: real startup timeout -> dismiss advisory -> scan/ACK/delete; motion stays disabled");
}
static void Labels(void)
{
    Test_Defaults(); Test_Mount(); OperationManager o; RobotControl c; Test_Startup(&o,&c);
    PutExample(); InitGui(&o,&c); gui.choice=CMD_GO_HOME;
    AppCommand cmd={.source=CONTROL_SOURCE_LOCAL,.type=CMD_SCAN_TRACKS};
    assert(Dispatch(&o,&c,&cmd)==ARM_OK); Model();
    assert(!strcmp(gui.text[0],"刷新文件列表") && strstr(gui.text[1],"刷新"));
    assert(Dgus_GetWord(title_wire)==0x5237 && Dgus_GetWord(title_wire+2)==0x65B0);
    assert(StorageService_ProcessOne()); OperationManager_Step(&o,&c,now_ms);
    cmd.type=CMD_ACKNOWLEDGE; assert(OperationManager_Command(&o,&c,&cmd,now_ms)==ARM_OK);
    cmd.type=CMD_DELETE_CUSTOM; strcpy(cmd.name,"Example.bin");
    assert(Dispatch(&o,&c,&cmd)==ARM_OK); gui.choice=CMD_EXEC_FACTORY_LARGE; Model();
    assert(!strcmp(gui.text[0],"Example.bin") && strstr(gui.text[1],"删除"));
    assert(StorageService_ProcessOne()); OperationManager_Step(&o,&c,now_ms);
    Capture(&o,&c); Model(); assert(!strcmp(gui.text[0],"Example.bin"));
    cmd.type=CMD_ACKNOWLEDGE; assert(OperationManager_Command(&o,&c,&cmd,now_ms)==ARM_OK);
    Capture(&o,&c); app.operation.state=OP_EXECUTING; app.operation.factory_index=1;
    gui.choice=CMD_GO_HOME; Model(); assert(!strcmp(gui.text[0],"中蛋糕"));
    assert(!strcmp(gui.text[11],"回待机")); /* Next choice is separate from active operation. */
    puts("D2 PASS: running and final context identify refresh/delete/actual motion, UTF16 wire verified");
}
static void StoppedIo(bool save,bool fail)
{
    Test_Defaults(); Test_Mount(); OperationManager o; RobotControl c; Test_Startup(&o,&c);
    AppCommand cmd={.source=CONTROL_SOURCE_LOCAL,.type=save?CMD_RECORD_START:CMD_DELETE_CUSTOM};
    if (save) {
        assert(OperationManager_Command(&o,&c,&cmd,now_ms)==ARM_OK);
        for(unsigned i=0;i<40;++i) Test_Tick(&o,&c);
        assert(o.snapshot.state==OP_RECORDING); cmd.type=CMD_RECORD_FINISH;
        assert(OperationManager_Command(&o,&c,&cmd,now_ms)==ARM_OK);
        for(unsigned i=0;i<100 && !o.storage_ticket;++i) Test_Tick(&o,&c);
    } else { PutExample(); strcpy(cmd.name,"Example.bin"); assert(OperationManager_Command(&o,&c,&cmd,now_ms)==ARM_OK); }
    assert(o.storage_ticket); InitGui(&o,&c); OperationManager_SoftStop(&o,&c,now_ms);
    Capture(&o,&c); Model(); assert(strstr(gui.text[1],save?"正在保存":"正在删除"));
    assert(HmiGui_Mode(&gui,&ui,&app)==GUI_RUNNING); /* A file operation remains pending after motion stop. */
    if (fail) BusinessMock_FailAfter(0);
    assert(StorageService_ProcessOne()); OperationManager_Step(&o,&c,now_ms);
    if (save) for(unsigned i=0;i<100 && o.snapshot.state!=OP_DONE;++i) Test_Tick(&o,&c);
    Capture(&o,&c); Model();
    const char *outcome=fail?"文件操作失败":save?"轨迹已保存":"文件已删除";
    assert(strstr(gui.text[1],outcome));
    assert(strstr(gui.text[1],"停止") && !strstr(gui.text[1],"硬件急停"));
    assert(o.snapshot.aborted && !gui.waiting);
    if (!fail) {
        assert(!strcmp(gui.text[0],save?"Custom_001.bin":"Example.bin"));
        assert(BusinessMock_FileExists(save?"/tracks/custom/Custom_001.bin":"/tracks/custom/Example.bin")==save);
    } else if (!save) assert(BusinessMock_FileExists("/tracks/custom/Example.bin"));
#ifdef OP_FILE_OUTCOME_API
    assert(o.snapshot.file_state==(fail?OP_FILE_ERROR:OP_FILE_DONE));
    assert(o.snapshot.file_result==(fail?TRACK_IO_ERROR:TRACK_OK));
    assert(gui.status[20]==o.snapshot.file_result);
#endif
    printf("D3 PASS: accepted %s, software stop, actual I/O %s independently reported\n",save?"save":"delete",fail?"error":"completion");
}
static void CanceledBeforeDispatch(void)
{
    Test_Defaults(); Test_Mount(); OperationManager o; RobotControl c; Test_Startup(&o,&c); PutExample();
    AppCommand cmd={.source=CONTROL_SOURCE_LOCAL,.type=CMD_DELETE_CUSTOM}; strcpy(cmd.name,"Example.bin");
    assert(CommandManager_Submit(&cmd)==ARM_OK); OperationManager_SoftStop(&o,&c,now_ms);
    assert(!CommandManager_Take(&cmd) && !o.storage_ticket && !StorageService_ProcessOne());
    InitGui(&o,&c); Model(); assert(!strstr(gui.text[1],"文件已删除"));
    assert(BusinessMock_FileExists("/tracks/custom/Example.bin"));
    puts("CONTROL PASS: software stop before business dispatch cancels queued delete without a file completion claim");
}
static void MessageWireEquals(const char *text)
{
    const unsigned char *p=(const unsigned char *)text; unsigned i=0;
    while(*p) {
        unsigned c=*p++;
        if(c>=0xe0) { assert((p[0]&0xc0U)==0x80U && (p[1]&0xc0U)==0x80U); c=((c&15U)<<12)|((p[0]&63U)<<6)|(p[1]&63U); p+=2; }
        else if(c>=0xc0) { assert((p[0]&0xc0U)==0x80U); c=((c&31U)<<6)|(p[0]&63U); ++p; }
        assert(i<HMI_TEXT_WORDS && (unsigned)Dgus_GetWord(message_wire+2*i)==c); ++i;
    }
    for(;i<HMI_TEXT_WORDS;++i) assert(message_wire[2*i]==255 && message_wire[2*i+1]==255);
}
static void FeedbackFailure(AppCommandType type, bool list_full, bool io_fail)
{
    Test_Defaults(); Test_Mount(); OperationManager o; RobotControl c; Test_Startup(&o,&c);
    AppCommand cmd={.source=CONTROL_SOURCE_LOCAL,.type=type};
    if(type==CMD_RECORD_FINISH) {
        cmd.type=CMD_RECORD_START; assert(OperationManager_Command(&o,&c,&cmd,now_ms)==ARM_OK);
        for(unsigned i=0;i<40;++i) Test_Tick(&o,&c);
        assert(o.snapshot.state==OP_RECORDING); cmd.type=CMD_RECORD_FINISH;
        assert(OperationManager_Command(&o,&c,&cmd,now_ms)==ARM_OK);
        for(unsigned i=0;i<100 && !o.storage_ticket;++i) Test_Tick(&o,&c);
    } else {
        if(type==CMD_DELETE_CUSTOM) { PutExample(); strcpy(cmd.name,"Example.bin"); }
        assert(OperationManager_Command(&o,&c,&cmd,now_ms)==ARM_OK);
    }
    assert(o.storage_ticket); if(io_fail) BusinessMock_FailAfter(0);
    assert(StorageService_ProcessOne()); OperationManager_Step(&o,&c,now_ms);
    if(type==CMD_RECORD_FINISH) for(unsigned i=0;i<100 && o.snapshot.state!=OP_DONE;++i) Test_Tick(&o,&c);
    if(list_full) { /* Formatting boundary fixture after a real completed scan. */
        assert(type==CMD_SCAN_TRACKS); o.snapshot.file_result=TRACK_LIST_FULL; o.snapshot.track_result=TRACK_LIST_FULL;
    }
    InitGui(&o,&c); Model();
    const char *outcome=io_fail?"文件操作失败":type==CMD_SCAN_TRACKS?"列表已刷新":type==CMD_DELETE_CUSTOM?"文件已删除":"轨迹已保存";
    assert(strstr(gui.text[1],outcome)); MessageWireEquals(gui.text[1]);
    OperationSnapshot original=o.snapshot; uint32_t revision=app.command_revision;
    cmd=(AppCommand){.source=CONTROL_SOURCE_LOCAL,.type=CMD_ACKNOWLEDGE};
    unsigned filled=0; while(CommandManager_Submit(&cmd)==ARM_OK) { assert(++filled<100); }
    assert(filled && HmiGui_Handle(&gui,&ui,HMI_GUI_BACK,&app,&storage,&cmd) && cmd.type==CMD_ACKNOWLEDGE);
    ArmResult r=CommandManager_Submit(&cmd); assert(r==ARM_QUEUE_FULL); HmiGui_SubmitResult(&gui,&ui,r);
    Capture(&o,&c); Model();
    assert(!gui.waiting && !ui.pending_command && ui.show_error && gui.last_result==ARM_QUEUE_FULL);
    assert(strstr(gui.text[1],"返回未受理") && strstr(gui.text[1],"队列已满") && strstr(gui.text[1],outcome));
    assert(strstr(gui.text[1],outcome)!=gui.text[1]); /* New failure is primary, prior outcome is retained. */
    if(list_full) assert(strstr(gui.text[1],"有省略"));
    assert(strlen(gui.text[1])<=63); MessageWireEquals(gui.text[1]);
    assert(!memcmp(&o.snapshot,&original,sizeof(original)) && app.command_revision==revision);
    assert(gui.status[20]==original.file_result && gui.status[28]==ARM_QUEUE_FULL);
    if(list_full) {
        /* Longest supported combined feedback is 21 BMP chars / 63 UTF-8 bytes. */
        HmiGui_SubmitResult(&gui,&ui,ARM_NOT_READY); Capture(&o,&c); Model();
        assert(strstr(gui.text[1],"返回未受理") && strstr(gui.text[1],"设备未就绪") && strstr(gui.text[1],"列表已刷新，有省略"));
        assert(strlen(gui.text[1])==63 && gui.status[28]==ARM_NOT_READY);
        MessageWireEquals(gui.text[1]); assert(!memcmp(&o.snapshot,&original,sizeof(original)));
    }
    if(!io_fail && type!=CMD_SCAN_TRACKS) {
        assert(!strcmp(gui.text[0],type==CMD_RECORD_FINISH?"Custom_001.bin":"Example.bin"));
        assert(BusinessMock_FileExists(type==CMD_RECORD_FINISH?"/tracks/custom/Custom_001.bin":"/tracks/custom/Example.bin")==(type==CMD_RECORD_FINISH));
    }
    unsigned drained=0; while(CommandManager_Take(&cmd)) { assert(cmd.type==CMD_ACKNOWLEDGE); ++drained; }
    assert(drained==filled && !StorageService_ProcessOne());
    /* DONE first dismisses the new UI error; ERROR may legitimately emit ACK immediately. */
    bool submit=HmiGui_Handle(&gui,&ui,HMI_GUI_BACK,&app,&storage,&cmd); Capture(&o,&c); Model();
    if(!submit) {
        assert(gui.last_result==ARM_OK && !ui.show_error && strstr(gui.text[1],outcome));
        assert(!strstr(gui.text[1],"队列已满")); MessageWireEquals(gui.text[1]);
        submit=HmiGui_Handle(&gui,&ui,HMI_GUI_BACK,&app,&storage,&cmd);
    }
    assert(submit && cmd.type==CMD_ACKNOWLEDGE && Dispatch(&o,&c,&cmd)==ARM_OK);
    assert(o.snapshot.file_kind==OP_FILE_NONE && !gui.waiting);
    printf("P3 PASS CRC=%u file_command=%u list_full=%u io_error=%u real_ACK_queue_full shown; prior_outcome/name/data preserved; dismiss/retry ACK succeeds\n",use_crc,type,list_full,io_fail);
}

int main(int argc,char **argv)
{
    setvbuf(stdout,NULL,_IONBF,0); const char *only="all";
    for(int i=1;i<argc;++i) { if(!strcmp(argv[i],"--crc=1")) use_crc=true; else if(!strcmp(argv[i],"--crc=0")) use_crc=false; else only=argv[i]; }
    if(!strcmp(only,"all") || !strcmp(only,"--startup")) StartupMaintenance();
    if(!strcmp(only,"all") || !strcmp(only,"--labels")) Labels();
    if(!strcmp(only,"all") || !strcmp(only,"--stop")) {
        StoppedIo(false,false); StoppedIo(true,false); StoppedIo(false,true); StoppedIo(true,true); CanceledBeforeDispatch();
    }
    if(!strcmp(only,"all") || !strcmp(only,"--feedback")) {
        FeedbackFailure(CMD_SCAN_TRACKS,false,false); FeedbackFailure(CMD_DELETE_CUSTOM,false,false);
        FeedbackFailure(CMD_RECORD_FINISH,false,false); FeedbackFailure(CMD_SCAN_TRACKS,true,false);
        FeedbackFailure(CMD_DELETE_CUSTOM,false,true);
    }
    printf("GUI semantic regressions PASS CRC=%u\n",use_crc); return 0;
}
