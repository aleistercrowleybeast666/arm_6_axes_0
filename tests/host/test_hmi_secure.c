#include "hmi_gui.h"
#include "command_manager.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>
/* Deliberately explicit, deterministic HOST-ONLY entropy fixture; never linked to firmware. */
static uint32_t entropy_counter=0xAA125500;
static bool entropy_failed,entropy_fixed;
static bool Entropy(void *context,uint32_t words[4])
{
    (void)context;if(entropy_failed)return false;
    for(unsigned i=0;i<4;i++)words[i]=entropy_fixed?(0x01010101U+i):++entropy_counter;
    return true;
}
static HmiDgus h;
static HmiGui g;
static LocalUi u;
static AppSnapshot a;
static StorageSnapshot s;
static uint8_t memory[0x20000],rx[8192];
static size_t rx_used;
static uint8_t historical_label[84];
static bool replay_label_read,replay_page_read;
static uint8_t old_page_response[4]={0,1,0,0};
static uint32_t now;
static unsigned dispatches,soft_stops,config_writes;
static bool config_write_fault,page_write_fault,helper_missing,helper_copy_lost,helper_busy,replay_proof_read;
static uint8_t old_page_proof[24];
static unsigned helper_calls;
static bool drop_proof_reads,drop_seed_reads,drop_proof_read_once,drop_seed_read_once;
static unsigned dropped_proof_reads;
static uint16_t drop_once_vp;
static unsigned dropped_slabs;
static bool block_tx,drop_name_write,drop_reply_write,control_dispatch,had_link;
static size_t Frame(uint8_t *out,uint16_t vp,const uint8_t *data,unsigned words)
{
    out[0]=0x5a;out[1]=0xa5;out[2]=(uint8_t)(4+2*words+(h.parser.crc?2:0));
    out[3]=0x83;out[4]=(uint8_t)(vp>>8);out[5]=(uint8_t)vp;out[6]=(uint8_t)words;
    memcpy(out+7,data,words*2);
    size_t n=7+words*2;
    if(h.parser.crc){uint16_t crc=Dgus_Crc16(out+3,n-3);out[n++]=(uint8_t)crc;out[n++]=(uint8_t)(crc>>8);}
    return n;
}
static void PushBytes(const uint8_t *p,size_t n)
{for(size_t i=0;i<n;i++)HmiDgus_Push(&h,p[i],now);}
static void Report(uint16_t vp,const uint8_t *p,unsigned words)
{uint8_t frame[DGUS_MAX_FRAME];PushBytes(frame,Frame(frame,vp,p,words));}
static bool Write(void *ctx,const uint8_t *p,size_t n)
{
    (void)ctx;if(block_tx)return false;
    assert(n==(size_t)p[2]+3);assert(n<=DGUS_MAX_FRAME);
    if(h.parser.crc){uint16_t crc=Dgus_Crc16(p+3,n-5);assert(p[n-2]==(uint8_t)crc&&p[n-1]==(uint8_t)(crc>>8));}
    uint16_t vp=Dgus_GetWord(p+4);
    if(p[3]==0x82)
    {
        size_t bytes=n-6-(h.parser.crc?2:0);
        if(drop_once_vp && vp==drop_once_vp)
        {drop_once_vp=0;++dropped_slabs;return true;} /* real serial loss after MCU enqueue success */
        if(vp==HMI_SECURE_VP_TOUCH_SIM)
        {
            const uint8_t trigger[]={0x5a,0xa5,0,4,0xff,HMI_SECURE_PAGE_HELPER_KEY,0,1};
            assert(bytes==sizeof(trigger)&&!memcmp(p+6,trigger,sizeof(trigger)));++helper_calls;
            if(!helper_missing&&!helper_copy_lost)
            {
                memcpy(memory+2U*(HMI_SECURE_VP_PAGE_PROOF+10U),memory+2U*HMI_SECURE_VP_PAGE_NOW,4);
                if(helper_busy)memory[2U*(HMI_SECURE_VP_PAGE_PROOF+11U)+1]=1;
            }
        }
        else if(vp==HMI_SECURE_VP_PAGE_SET)
        {
            assert(bytes==4 && p[6]==0x5a && p[7]==0x01 && p[8]==0 && p[9]<=7);
            if(!page_write_fault){memory[2U*HMI_SECURE_VP_PAGE_NOW]=0;memory[2U*HMI_SECURE_VP_PAGE_NOW+1]=p[9];}
        }
        else if(vp==HMI_SECURE_VP_SYSTEM_CONFIG)
        {
            assert(bytes==4 && p[6]==0x5a && p[7]==0 && p[8]==0 && !(p[9]&0x40));
            ++config_writes;
            if(!config_write_fault)memory[2U*vp+3]=(uint8_t)((memory[2U*vp+3]&0xa0U)|(p[9]&0x1fU));
        }
        else if(!(drop_name_write && vp==GUI_SECURE_VP_TEXT-10U) && !(drop_reply_write && vp==HMI_SECURE_VP_REPLY))memcpy(memory+2U*vp,p+6,bytes);
    }
    else
    {
        assert(p[3]==0x83);uint8_t frame[DGUS_MAX_FRAME];
        if(vp==HMI_SECURE_VP_PAGE_PROOF &&
           ((h.secure.page_pending&&(drop_proof_reads||drop_proof_read_once)) ||
            (!h.secure.page_pending&&(drop_seed_reads||drop_seed_read_once))))
        {
            if(h.secure.page_pending)drop_proof_read_once=false;else drop_seed_read_once=false;
            ++dropped_proof_reads;return true;
        }
        size_t count=Frame(frame,vp,(replay_proof_read && vp==HMI_SECURE_VP_PAGE_PROOF && h.secure.page_pending)?old_page_proof:(replay_page_read && vp==HMI_SECURE_VP_PAGE_NOW)?old_page_response:(replay_label_read && vp==GUI_SECURE_VP_TEXT-10U)?historical_label:memory+2U*vp,p[6]);
        assert(rx_used+count<=sizeof(rx));memcpy(rx+rx_used,frame,count);rx_used+=count;
    }
    return true;
}
static void Sync(void)
{
    HmiGui_Sync(&g,&u,&a,&s);HmiGui_SecureSync(&g,&h,&u,&a,&s);
    HmiDgus_Sync(&h,&u,&a,&s);HmiDgus_SyncGui(&h,g.revision);
}
static void Step(void)
{
    now+=10;
    if(HmiDgus_PollLink(&h,now))HmiGui_ResetLink(&g,&u);
    ArmResult result;bool was_dispatched;
    if(g.wait_ticket&&CommandManager_TakeResultEx(g.wait_ticket,&result,&was_dispatched))
    {HmiDgus_SecureCommandResult(&h,g.wait_ticket,result,was_dispatched);HmiGui_Acknowledge(&g,&u,g.wait_ticket,result);}
    Sync();
    size_t count=rx_used;rx_used=0;
    for(size_t i=0;i<count;i++)HmiDgus_Push(&h,rx[i],now);
    HmiGui_ObserveNavigation(&g,&h,&u,&a);
    bool stop;UiEvent event;uint16_t action;
    AppCommand command;bool submitted=false,ordinary=false;
    if(HmiDgus_TakeEvent(&h,&event,&stop)&&stop)
    {submitted=HmiGui_Handle(&g,&u,HMI_KEY_SOFT_STOP,&a,&s,&command);++soft_stops;CommandManager_Clear();}
    else if(HmiDgus_TakeGuiEvent(&h,&action))
    {ordinary=action!=HMI_GUI_HELLO;submitted=HmiGui_Handle(&g,&u,action,&a,&s,&command);}
    if(submitted&&command.type!=CMD_SOFT_STOP)
    {
        uint32_t ticket;result=CommandManager_SubmitTracked(&command,&ticket);
        if(result==ARM_OK){g.wait_ticket=ticket;++dispatches;}
        HmiGui_SubmitResult(&g,&u,result);HmiDgus_SecureActionResult(&h,g.last_action_accepted,ticket,result);
    }
    else if(ordinary)HmiDgus_SecureActionResult(&h,g.last_action_accepted,0,g.last_action_accepted?ARM_OK:ARM_NOT_READY);
    if(control_dispatch)
    {
        AppCommand c;if(CommandManager_Take(&c))
        {CommandManager_Complete(c.request_ticket,ARM_OK);++a.command_revision;a.command_result=ARM_OK;}
    }
    Sync();HmiDgus_SecureService(&h,now,Write,0);
    if(had_link&&!h.gui_connected){++soft_stops;CommandManager_Clear();HmiGui_ResetLink(&g,&u);}
    had_link=h.gui_connected;
    (void)HmiGui_Publish(&g,&h,&u,&a,&s,now,Write,0);
}
static void Ready(void)
{
    for(unsigned i=0;i<1200&&!h.exposed;i++)Step();
    assert(h.exposed&&h.gui_connected&&h.secure.publication_ready);
}
static void ConfigDefaults(bool crc)
{
    memory[2U*HMI_SECURE_VP_SYSTEM_CONFIG]=0;
    memory[2U*HMI_SECURE_VP_SYSTEM_CONFIG+1]=0x14;
    memory[2U*HMI_SECURE_VP_SYSTEM_CONFIG+2]=0x10;
    memory[2U*HMI_SECURE_VP_SYSTEM_CONFIG+3]=(uint8_t)(0x2e|(crc?0x80:0));
}
static void Setup(bool crc)
{
    memset(memory,0,sizeof(memory));rx_used=0;replay_label_read=replay_page_read=false;now=100;dispatches=soft_stops=0;
    entropy_failed=entropy_fixed=block_tx=drop_name_write=drop_reply_write=control_dispatch=had_link=false;
    ConfigDefaults(crc);config_writes=dropped_slabs=0;drop_once_vp=0;config_write_fault=page_write_fault=helper_missing=helper_copy_lost=helper_busy=replay_proof_read=false;helper_calls=0;drop_proof_reads=drop_seed_reads=drop_proof_read_once=drop_seed_read_once=false;dropped_proof_reads=0;
    HmiDgus_InitSecure(&h,crc,Entropy,0);HmiGui_Init(&g);LocalUi_Init(&u);CommandManager_Init();
    a=(AppSnapshot){.startup=STARTUP_READY,.robot=ROBOT_READY,.operation={.state=OP_IDLE,.factory_index=-1}};
    s=(StorageSnapshot){.mounted=true,.count=2,.revision=1,.factory_available={true,true,true}};
    strcpy(s.names[0],"long_track_name_12345678901.bin");strcpy(s.names[1],"second.bin");
    u.device=(UiDeviceStatus){.motors_configured=true,.output_armed=true,.can_ready=true,.force_online=true,
        .force_calibrated=true,.force_valid=true,.online_motors=6};
    Sync();Ready();
}
static void CopySlab(uint16_t action,bool press,uint8_t packet[24])
{memcpy(packet,memory+2U*HmiSecure_Slab(action,press),24);}
static void Touch(uint16_t action)
{
    Ready();uint8_t down[24],up[24];CopySlab(action,true,down);CopySlab(action,false,up);
    Report(HMI_SECURE_VP_REQUEST,down,12);Step();Report(HMI_SECURE_VP_REQUEST,up,12);Step();
}
static const HmiCachedReply *Reply(const uint8_t packet[24])
{
    uint32_t permit=((uint32_t)Dgus_GetWord(packet+20)<<16)|Dgus_GetWord(packet+22);
    uint32_t nonce[4];
    for(unsigned i=0;i<4;i++)nonce[i]=((uint32_t)Dgus_GetWord(packet+4+4*i)<<16)|Dgus_GetWord(packet+6+4*i);
    for(unsigned i=0;i<HMI_SECURE_CACHE;i++)if(h.secure.cache[i].used&&h.secure.cache[i].permit==permit&&
        h.secure.cache[i].action==Dgus_GetWord(packet+2)&&!memcmp(nonce,h.secure.cache[i].session,16))return &h.secure.cache[i];
    return 0;
}
static void NativeAndReplay(bool crc)
{
    Setup(crc);assert(Dgus_GetWord(memory+2U*GUI_SECURE_VP_STATUS)==HMI_SECURE_VERSION);
    uint8_t old_down[24],old_up[24];CopySlab(HMI_GUI_FILES,true,old_down);CopySlab(HMI_GUI_FILES,false,old_up);
    Report(HMI_SECURE_VP_REQUEST,old_up,12);Step();
    assert(g.page==GUI_OPERATIONS); /* no real press */
    Report(HMI_SECURE_VP_REQUEST,old_down,12);Step();
    assert(g.page==GUI_OPERATIONS); /* execute on release */
    for(unsigned i=0;i<40;i++)Step();
    assert(g.page==GUI_OPERATIONS); /* holding is not a request */
    Report(HMI_SECURE_VP_REQUEST,old_up,12);Step();
    assert(g.page==GUI_FILES);
    assert(Reply(old_up)&&Reply(old_up)->state==HMI_REPLY_APPLIED);
    Touch(HMI_GUI_OPERATIONS);assert(g.page==GUI_OPERATIONS);
    for(unsigned i=0;i<20;i++){Report(HMI_SECURE_VP_REQUEST,old_up,12);Step();}
    assert(g.page==GUI_OPERATIONS&&dispatches==0); /* cached reply, no replay */
    /* Ordinary old token/menu events, including unversioned HELLO, are closed. */
    uint8_t legacy[]={0,0,HMI_GUI_HELLO>>8,HMI_GUI_HELLO};
    Report(HMI_VP_GUI_EVENT,legacy,2);Step();
    assert(g.page==GUI_OPERATIONS);
    Touch(HMI_GUI_FILES);Touch(HMI_GUI_FILE_0);Touch(HMI_GUI_USE_FILE);
    assert(g.choice==CMD_EXEC_CUSTOM&&!strcmp(g.custom,s.names[0]));
    Touch(HMI_GUI_START);assert(g.dialog==GUI_START_CONFIRM);
    Ready();uint8_t up[24];CopySlab(HMI_GUI_START_YES,false,up);
    Touch(HMI_GUI_START_YES);assert(dispatches==1&&g.wait_ticket&&g.waiting);
    /* Global revision from another producer must not acknowledge this exact ticket. */
    ++a.command_revision;a.command_result=ARM_FAULT;Step();
    assert(g.wait_ticket&&g.waiting);
    for(unsigned i=0;i<5;i++){Report(HMI_SECURE_VP_REQUEST,up,12);Step();}assert(dispatches==1);
    AppCommand c;assert(CommandManager_Take(&c));assert(c.request_ticket==g.wait_ticket&&!strcmp(c.name,s.names[0]));
    CommandManager_Complete(c.request_ticket,ARM_OUTPUT_DISABLED);Step();
    assert(!g.wait_ticket&&!g.waiting&&g.last_result==ARM_OUTPUT_DISABLED);
    assert(Reply(up)->state==HMI_REPLY_DISPATCHED&&Reply(up)->result==ARM_OUTPUT_DISABLED);
}
static void RejectedAndStale(bool crc)
{
    Setup(crc);Ready();uint8_t down[24],up[24];CopySlab(HMI_GUI_FILES,true,down);CopySlab(HMI_GUI_FILES,false,up);
    down[2]=(uint8_t)((HMI_GUI_DELETE_YES|HMI_SECURE_PRESS)>>8);down[3]=(uint8_t)HMI_GUI_DELETE_YES;
    up[2]=(uint8_t)(HMI_GUI_DELETE_YES>>8);up[3]=(uint8_t)HMI_GUI_DELETE_YES;
    Report(HMI_SECURE_VP_REQUEST,down,12);Report(HMI_SECURE_VP_REQUEST,up,12);
    assert(!h.exposed);assert(Reply(up)&&Reply(up)->state==HMI_REPLY_REJECTED);Step();
    assert(dispatches==0);
    Touch(HMI_GUI_FILES);Touch(HMI_GUI_FILE_0);Touch(HMI_GUI_DELETE);assert(g.dialog==GUI_DELETE_CONFIRM);
    Report(HMI_SECURE_VP_REQUEST,up,12);Step();
    assert(dispatches==0); /* previously denied request never becomes allowed */
    Ready();CopySlab(HMI_GUI_DELETE_YES,true,down);CopySlab(HMI_GUI_DELETE_YES,false,up);
    /* Catalogue bytes change without a revision: revoke the exact target binding. */
    strcpy(s.names[0],"replacement.bin");Sync();assert(g.dialog==GUI_NORMAL);Report(HMI_SECURE_VP_REQUEST,down,12);Report(HMI_SECURE_VP_REQUEST,up,12);Step();
    assert(dispatches==0);
    Setup(crc);Ready();CopySlab(HMI_GUI_FILES,true,down);CopySlab(HMI_GUI_FILES,false,up);
    h.pending_gui=HMI_GUI_HELLO;Report(HMI_SECURE_VP_REQUEST,down,12);Report(HMI_SECURE_VP_REQUEST,up,12);
    assert(Reply(up)&&Reply(up)->state==HMI_REPLY_REJECTED&&Reply(up)->result==ARM_QUEUE_FULL);
    Step();Report(HMI_SECURE_VP_REQUEST,up,12);Step();
    assert(g.page==GUI_OPERATIONS);
}
static void Resets(bool crc)
{
    Setup(crc);assert(h.secure.guard_written);
    HmiDgus_Invalidate(&h);assert(h.secure.guard_written);Ready();
    uint8_t down[24],up[24];CopySlab(HMI_GUI_FILES,true,down);CopySlab(HMI_GUI_FILES,false,up);
    uint32_t nonce[4];memcpy(nonce,h.secure.session,16);
    HmiDgus_ResetLink(&h);HmiGui_ResetLink(&g,&u);assert(memcmp(nonce,h.secure.session,16));
    Report(HMI_SECURE_VP_REQUEST,down,12);Report(HMI_SECURE_VP_REQUEST,up,12);assert(!h.pending_gui);Ready();
    Report(HMI_SECURE_VP_REQUEST,down,12);Report(HMI_SECURE_VP_REQUEST,up,12);Step();
    assert(g.page==GUI_OPERATIONS);
    Touch(HMI_GUI_FILES);assert(g.page==GUI_FILES);
    /* Screen reboot: XRAM erased, stale source cannot keep a session alive. */
    memcpy(nonce,h.secure.session,16);memset(memory,0,sizeof(memory));ConfigDefaults(crc);
    for(unsigned i=0;i<260;i++)Step();
    assert(memcmp(nonce,h.secure.session,16));Ready();
    assert(g.page==GUI_OPERATIONS); /* reconnect cancels old confirmations */
    CopySlab(HMI_GUI_FILES,true,down);CopySlab(HMI_GUI_FILES,false,up);
    memcpy(nonce,h.secure.session,16);HmiDgus_InitSecure(&h,crc,Entropy,0);HmiGui_ResetLink(&g,&u);assert(memcmp(nonce,h.secure.session,16));
    Report(HMI_SECURE_VP_REQUEST,down,12);Report(HMI_SECURE_VP_REQUEST,up,12);assert(!h.pending_gui);Ready();assert(dispatches==0);
    /* Permit and clocks wrap without session reuse. */
    memcpy(nonce,h.secure.session,16);h.secure.permit=UINT32_MAX;HmiDgus_Invalidate(&h);assert(memcmp(nonce,h.secure.session,16));
    now=UINT32_MAX-50U;Ready();for(unsigned i=0;i<120;i++)Step();
    assert(h.gui_connected);
}
static void PublicationFailure(bool crc)
{
    Setup(crc);Touch(HMI_GUI_FILES);Touch(HMI_GUI_FILE_0);Touch(HMI_GUI_USE_FILE);
    Ready();strcpy(g.custom,"new_target.bin");drop_name_write=true;Sync();
    for(unsigned i=0;i<150;i++)Step();
    assert(!h.exposed&&dispatches==0); /* new permit never accompanies old label */
    drop_name_write=false;Ready();
    block_tx=true;HmiDgus_Invalidate(&h);for(unsigned i=0;i<300;i++)Step();
    assert(!h.exposed&&!h.gui_connected);
    assert(soft_stops);block_tx=false;Ready();
}
static void StopAndRecovery(bool crc)
{
    Setup(crc);uint8_t stop[24]={3,1,0,5},frame[DGUS_MAX_FRAME];size_t n=Frame(frame,HMI_SECURE_VP_REQUEST,stop,12);
    HmiDgus_ResetLink(&h);PushBytes(frame,n);bool stopped;UiEvent event;
    assert(HmiDgus_TakeEvent(&h,&event,&stopped)&&stopped); /* no session or release */
    /* Valid STOP hidden behind a plausible incomplete long frame, then silence. */
    const uint8_t prefix[]={0x5a,0xa5,0x60,0x83,0x60,0,(uint8_t)(crc?45:46)};
    PushBytes(prefix,sizeof(prefix));PushBytes(frame,n);assert(!h.pending_stop);
    assert(HmiDgus_PollRxTimeout(&h,now+DGUS_FRAME_TIMEOUT_MS));
    assert(HmiDgus_TakeEvent(&h,&event,&stopped)&&stopped);
    /* Complete legal outer payload owns its bytes: it must not be scanned for STOP. */
    uint8_t payload[80]={0};memcpy(payload+4,frame,n);uint8_t outer[DGUS_MAX_FRAME];
    size_t bytes=Frame(outer,0x6100,payload,40);PushBytes(outer,bytes);assert(!h.pending_stop);
    if(crc){frame[n-1]^=1;PushBytes(frame,n);assert(!h.pending_stop);}
}
static void EntropyFailure(bool crc)
{
    Setup(crc);entropy_failed=true;HmiDgus_InitSecure(&h,crc,Entropy,0);Sync();
    for(unsigned i=0;i<300;i++)Step();
    assert(!h.gui_connected&&!h.exposed&&!h.secure.entropy_ok);
    entropy_failed=false;entropy_fixed=true;HmiDgus_InitSecure(&h,crc,Entropy,0);assert(h.secure.entropy_ok);
    HmiDgus_ResetLink(&h);assert(!h.secure.entropy_ok); /* identical fresh session detected; never use fallback */
}
static void CacheAndQueries(bool crc)
{
    Setup(crc);Ready();uint8_t down[24],up[24];CopySlab(HMI_GUI_FILES,true,down);CopySlab(HMI_GUI_FILES,false,up);
    Touch(HMI_GUI_FILES);assert(Reply(up)&&Reply(up)->state==HMI_REPLY_APPLIED);
    HmiDgus_ResetLink(&h);HmiGui_ResetLink(&g,&u);Ready();
    uint8_t query[24];memcpy(query,up,24);query[2]|=0x40;
    Report(HMI_SECURE_VP_REQUEST,query,12);Step();
    assert(Dgus_GetWord(memory+2U*HMI_SECURE_VP_REPLY+24)==HMI_REPLY_APPLIED);
    for(unsigned i=0;i<12;i++)Touch(i%2?HMI_GUI_FILES:HMI_GUI_OPERATIONS);
    assert(!Reply(up));Report(HMI_SECURE_VP_REQUEST,query,12);Step();
    assert(Dgus_GetWord(memory+2U*HMI_SECURE_VP_REPLY+24)==HMI_REPLY_UNKNOWN);
    assert(dispatches==0);
    /* A pending business reply is pinned despite later navigation and reconnection. */
    Setup(crc);Touch(HMI_GUI_START);Ready();CopySlab(HMI_GUI_START_YES,false,up);Touch(HMI_GUI_START_YES);
    uint32_t ticket=g.wait_ticket;assert(ticket&&Reply(up)->state==HMI_REPLY_QUEUED);
    for(unsigned i=0;i<12;i++)Touch(i%2?HMI_GUI_FILES:HMI_GUI_OPERATIONS);
    assert(Reply(up)&&Reply(up)->state==HMI_REPLY_QUEUED);
    HmiDgus_ResetLink(&h);HmiGui_ResetLink(&g,&u);Ready();assert(!g.wait_ticket);
    AppCommand c;assert(!CommandManager_Take(&c));
    assert(Reply(up)->state==HMI_REPLY_CANCELLED&&Reply(up)->result==ARM_NOT_READY); /* exact cancellation on link loss */
}
static void PhysicalEdgesAndReplyLoss(bool crc)
{
    Setup(crc);uint8_t down[24],up[24];CopySlab(HMI_GUI_START,true,down);
    Report(HMI_SECURE_VP_REQUEST,down,12);Step();
    g.choice=CMD_EXEC_FACTORY_SMALL;Sync();Ready(); /* context changes while finger remains down */
    CopySlab(HMI_GUI_START,false,up);Report(HMI_SECURE_VP_REQUEST,up,12);Step();
    assert(g.dialog==GUI_NORMAL); /* new source bytes are not evidence of a new press */
    Touch(HMI_GUI_START);assert(g.dialog==GUI_START_CONFIRM);
    Touch(HMI_GUI_BACK);Ready();
    /* Whole OFF upload lost: no autonomous business request, same immutable permit stays live. */
    CopySlab(HMI_GUI_FILES,true,down);Report(HMI_SECURE_VP_REQUEST,down,12);Step();
    for(unsigned i=0;i<40;i++)Step();
    assert(g.page==GUI_OPERATIONS);Touch(HMI_GUI_FILES);assert(g.page==GUI_FILES);
    /* Whole reply write lost: no next ordinary permit, repeated same request cannot run twice. */
    Ready();CopySlab(HMI_GUI_OPERATIONS,true,down);CopySlab(HMI_GUI_OPERATIONS,false,up);
    drop_reply_write=true;Report(HMI_SECURE_VP_REQUEST,down,12);Step();Report(HMI_SECURE_VP_REQUEST,up,12);Step();
    for(unsigned i=0;i<140;i++)Step();
    assert(!h.exposed&&g.page==GUI_OPERATIONS&&dispatches==0);
    Report(HMI_SECURE_VP_REQUEST,up,12);Step();assert(g.page==GUI_OPERATIONS);
    drop_reply_write=false;Ready();assert(h.secure.cache[h.secure.reply_ack_entry].verified);
    /* Real STOP frame drip-fed below the inter-byte deadline, then silence, including tick wrap. */
    uint8_t stop[24]={3,1,0,5},frame[DGUS_MAX_FRAME];size_t bytes=Frame(frame,HMI_SECURE_VP_REQUEST,stop,12);
    const uint8_t prefix[]={0x5a,0xa5,0x60,0x83,0x60,0,(uint8_t)(crc?45:46)};
    now=UINT32_MAX-80U;PushBytes(prefix,sizeof(prefix));
    for(size_t i=0;i<bytes;i++){now+=49;HmiDgus_Push(&h,frame[i],now);}
    assert(!h.pending_stop);assert(HmiDgus_PollRxTimeout(&h,now+50));assert(h.pending_stop);
}
static void SystemConfig(bool crc)
{
    Setup(crc);assert(config_writes==1&&h.secure.config_ready);
    assert(memory[2U*HMI_SECURE_VP_SYSTEM_CONFIG+3]==(uint8_t)(0x3e|(crc?0x80:0)));
    assert(memory[2U*HMI_SECURE_VP_SYSTEM_CONFIG+1]==0x14);
    assert(memory[2U*HMI_SECURE_VP_SYSTEM_CONFIG+2]==0x10);
    /* All writable orientation/audio/standby combinations are preserved. */
    for(unsigned bits=0;bits<16;bits++)
    {
        ConfigDefaults(crc);memory[2U*HMI_SECURE_VP_SYSTEM_CONFIG+3]=(uint8_t)((crc?0x80:0)|0x20|bits);
        HmiDgus_InitSecure(&h,crc,Entropy,0);HmiGui_ResetLink(&g,&u);had_link=false;Ready();
        assert(memory[2U*HMI_SECURE_VP_SYSTEM_CONFIG+3]==(uint8_t)((crc?0x80:0)|0x30|bits));
    }
    /* An already-enabled screen requires no write. */
    HmiDgus_InitSecure(&h,crc,Entropy,0);HmiGui_ResetLink(&g,&u);had_link=false;unsigned before=config_writes;Ready();
    assert(config_writes==before);
    /* Write/readback failure leaves all ordinary actions disabled and reports it. */
    ConfigDefaults(crc);config_write_fault=true;HmiDgus_InitSecure(&h,crc,Entropy,0);HmiGui_ResetLink(&g,&u);had_link=false;
    for(unsigned i=0;i<120;i++)Step();
    assert(h.secure.config_failed&&!h.gui_connected&&!h.exposed&&dispatches==0);
}
static void HistoricalDisplayReply(bool crc)
{
    Setup(crc);Touch(HMI_GUI_SMALL);Ready();
    memcpy(historical_label,memory+2U*(GUI_SECURE_VP_TEXT-10U),84);
    Touch(HMI_GUI_HOME);Ready();
    uint8_t actual_label[64];memcpy(actual_label,memory+2U*GUI_SECURE_VP_TEXT,64);
    drop_name_write=true;replay_label_read=true;g.choice=CMD_EXEC_FACTORY_SMALL;Sync();
    for(unsigned i=0;i<160;i++)Step();
    assert(!h.exposed);assert(!memcmp(actual_label,memory+2U*GUI_SECURE_VP_TEXT,64));
    assert(dispatches==0); /* same historical name + old permit cannot verify a fresh context */
    drop_name_write=false;replay_label_read=false;Ready();
}
static void NativePages(bool crc)
{
    Setup(crc);assert(Dgus_GetWord(memory+2U*HMI_SECURE_VP_PAGE_NOW)==0);
    Touch(HMI_GUI_FILES);Ready();assert(Dgus_GetWord(memory+2U*HMI_SECURE_VP_PAGE_NOW)==1);
    Touch(HMI_GUI_FILE_0);Touch(HMI_GUI_DELETE);Ready();assert(Dgus_GetWord(memory+2U*HMI_SECURE_VP_PAGE_NOW)==3);
    Touch(HMI_GUI_BACK);Touch(HMI_GUI_OPERATIONS);Touch(HMI_GUI_START);Ready();assert(Dgus_GetWord(memory+2U*HMI_SECURE_VP_PAGE_NOW)==2);
    Touch(HMI_GUI_START_YES);Ready();assert(Dgus_GetWord(memory+2U*HMI_SECURE_VP_PAGE_NOW)==4);
    CommandManager_Clear();Step();g.last_result=ARM_OK;u.show_error=false;
    a.operation.state=OP_RECORDING;a.robot=ROBOT_READY;Sync();Ready();assert(Dgus_GetWord(memory+2U*HMI_SECURE_VP_PAGE_NOW)==5);
    a.operation.state=OP_ERROR;a.operation.result=ARM_FAULT;a.robot=ROBOT_FAULT;Sync();Ready();assert(Dgus_GetWord(memory+2U*HMI_SECURE_VP_PAGE_NOW)==6);
    /* No page write/read acknowledgement means no ordinary authorization. STOP still works. */
    Setup(crc);page_write_fault=true;g.page=GUI_FILES;Sync();
    for(unsigned i=0;i<150;i++)Step();
    assert(!h.exposed&&Dgus_GetWord(memory+2U*HMI_SECURE_VP_PAGE_NOW)==0);
    uint8_t stop[24];memcpy(stop,memory+2U*HmiSecure_Slab(HMI_KEY_SOFT_STOP,false),24);
    Report(HMI_SECURE_VP_REQUEST,stop,12);assert(h.pending_stop);
}
static void RepairDroppedSource(bool crc)
{
    for(unsigned press=0;press<2;press++)
    {
        Setup(crc);Ready();HmiDgus_Invalidate(&h);
        drop_once_vp=HmiSecure_Slab(HMI_GUI_FILES,press!=0);
        Ready();assert(dropped_slabs==1&&!drop_once_vp);
        uint8_t down[24],up[24];CopySlab(HMI_GUI_FILES,true,down);CopySlab(HMI_GUI_FILES,false,up);
        uint32_t permit=((uint32_t)Dgus_GetWord(down+20)<<16)|Dgus_GetWord(down+22);
        assert(permit==h.secure.permit&&!memcmp(down+4,up+4,20));
        Touch(HMI_GUI_FILES);assert(g.page==GUI_FILES&&dispatches==0);
    }
}
static void HistoricalPageReply(bool crc)
{
    Setup(crc);page_write_fault=true;replay_page_read=true;g.page=GUI_FILES;Sync();
    for(unsigned i=0;i<240;i++)Step();
    assert(Dgus_GetWord(memory+2U*HMI_SECURE_VP_PAGE_NOW)==0);
    assert(!h.exposed); /* a legitimate old page1/idle response is not evidence of current page1 */
    assert(dispatches==0);
    page_write_fault=false;replay_page_read=false;Ready();
    assert(Dgus_GetWord(memory+2U*HMI_SECURE_VP_PAGE_NOW)==1);
}
static void PageProofLossAndIsolation(bool crc)
{
    const uint16_t lost[]={HMI_SECURE_VP_PAGE_PROOF,HMI_SECURE_VP_TOUCH_SIM};
    for(unsigned i=0;i<2;i++)
    {
        Setup(crc);drop_once_vp=lost[i];g.page=GUI_FILES;Sync();Ready();
        assert(dropped_slabs==1&&h.secure.page_verified);
        assert(Dgus_GetWord(memory+2U*HMI_SECURE_VP_PAGE_NOW)==1);
    }
    for(unsigned failure=0;failure<3;failure++)
    {
        Setup(crc);helper_missing=failure==0;helper_copy_lost=failure==1;helper_busy=failure==2;
        g.page=GUI_FILES;Sync();
        for(unsigned i=0;i<250;i++)Step();
        assert(!h.exposed&&!h.secure.page_verified&&dispatches==0);
        helper_missing=helper_copy_lost=helper_busy=false;Ready();
    }
    for(unsigned seed=0;seed<2;seed++)
    {
        Setup(crc);drop_seed_read_once=seed!=0;drop_proof_read_once=seed==0;
        g.page=GUI_FILES;Sync();Ready();assert(dropped_proof_reads==1&&h.secure.page_verified);
        Setup(crc);drop_seed_reads=seed!=0;drop_proof_reads=seed==0;g.page=GUI_FILES;Sync();
        for(unsigned i=0;i<250;i++)Step();
        assert(!h.exposed&&dropped_proof_reads>1);
        drop_seed_reads=drop_proof_reads=false;Ready();
    }
    /* Old fully formed page1 proof has the wrong permit in a later page1 context. */
    Setup(crc);Touch(HMI_GUI_FILES);Ready();memcpy(old_page_proof,memory+2U*HMI_SECURE_VP_PAGE_PROOF,24);
    Touch(HMI_GUI_OPERATIONS);Ready();page_write_fault=true;replay_proof_read=true;g.page=GUI_FILES;Sync();
    for(unsigned i=0;i<250;i++)Step();
    assert(!h.exposed&&Dgus_GetWord(memory+2U*HMI_SECURE_VP_PAGE_NOW)==0);
    page_write_fault=false;replay_proof_read=false;Ready();
    /* A helper's automatic two-word upload cannot create/cancel an ordinary press. */
    Setup(crc);uint8_t down[24],up[24],helper[4]={0};CopySlab(HMI_GUI_FILES,true,down);CopySlab(HMI_GUI_FILES,false,up);
    Report(HMI_SECURE_VP_REQUEST,down,12);Step();uint32_t permit=h.secure.pressed_permit;
    Report(HMI_SECURE_VP_PAGE_PROOF+10U,helper,2);assert(h.secure.pressed_action==HMI_GUI_FILES&&h.secure.pressed_permit==permit);
    Report(HMI_SECURE_VP_REQUEST,up,12);Step();assert(g.page==GUI_FILES);
}
static void DeveloperNative(bool crc)
{
    Setup(crc);a.robot=ROBOT_DISABLED;u.device.output_armed=false;Sync();Ready();
    Touch(HMI_DEV_ENTER);Ready();assert(g.page==GUI_DEVELOPER&&g.developer.active);
    assert(Dgus_GetWord(memory+2U*HMI_SECURE_VP_PAGE_NOW)==7);
    uint8_t down[24],up[24];CopySlab(HMI_DEV_KP_UP,true,down);CopySlab(HMI_DEV_KP_UP,false,up);
    Report(HMI_SECURE_VP_REQUEST,down,12);Step();Report(HMI_SECURE_VP_REQUEST,up,12);Step();
    assert(g.developer.kp==1);Ready();
    Report(HMI_SECURE_VP_REQUEST,down,12);Report(HMI_SECURE_VP_REQUEST,up,12);Step();
    assert(g.developer.kp==1&&dispatches==0); /* duplicate edit never repeats */
    Touch(HMI_DEV_APPLY_RAM);assert(g.developer.ram[0].valid&&g.developer.ram[0].kp==1);
    Touch(HMI_DEV_AXIS_NEXT);Touch(HMI_DEV_KD_UP);assert(g.developer.axis==1&&g.developer.kd_tenths==1);
    HmiGui_ResetLink(&g,&u);assert(!g.developer.active&&!g.developer.dirty&&g.developer.ram[0].valid);
    assert(dispatches==0); /* no business/motor command in developer flow */
}
static void ConnectionIndicator(bool crc)
{
    Setup(crc);
    uint16_t before=h.secure.link_count;
    for(unsigned i=0;i<50;i++)Step();
    assert(h.secure.link_count!=before);
    assert(Dgus_GetWord(memory+2U*HMI_SECURE_VP_LINK_COUNT)==h.secure.link_count_written);
    /* Freeze both directions: the last displayed number remains, never falsely advances. */
    block_tx=true;before=h.secure.link_count;rx_used=0;
    for(unsigned i=0;i<30;i++)Step();
    assert(h.secure.link_count==before);
}
static void Tickets(void)
{
    CommandManager_Init();AppCommand c={.source=CONTROL_SOURCE_LOCAL,.type=CMD_SCAN_TRACKS};
    uint32_t first,second;assert(CommandManager_SubmitTracked(&c,&first)==ARM_OK);
    assert(CommandManager_SubmitTracked(&c,&second)==ARM_OK&&first!=second);
    AppCommand taken;assert(CommandManager_Take(&taken)&&taken.request_ticket==first);
    CommandManager_Complete(first,ARM_FAULT);ArmResult r;
    assert(!CommandManager_TakeResult(second,&r));assert(CommandManager_TakeResult(first,&r)&&r==ARM_FAULT);
    CommandManager_Clear();assert(CommandManager_TakeResult(second,&r)&&r==ARM_NOT_READY);
    assert(!CommandManager_TakeResult(first,&r));
}
static void LocalNavigation40(bool crc)
{
    Setup(crc);h.secure.local_navigation=true;g.local_navigation=true;
    a.robot=ROBOT_DISABLED;u.device.output_armed=false;
    for(unsigned variant=0;variant<4;variant++) {
        const unsigned pages[]={0,1,7,8,9};
        for(unsigned j=0;j<5;j++) {
            unsigned physical=variant*10+pages[j];
            memory[2U*HMI_SECURE_VP_PAGE_NOW]=0;
            memory[2U*HMI_SECURE_VP_PAGE_NOW+1]=(uint8_t)physical;
            for(unsigned k=0;k<15;k++)Step();
            Ready();
            assert(g.variant==variant && g.local_logical==pages[j]);
            assert(h.secure.picture==physical);
            assert(Dgus_GetWord(memory+2U*HMI_SECURE_VP_PAGE_NOW)==physical);
            assert(dispatches==0);
            SingleAxis live;HmiSingle_Get(&live);
            assert(live.mode!=SA_ENABLING && live.mode!=SA_HOLDING && live.mode!=SA_MOVING);
            if(pages[j]!=8U)assert(!live.open);
        }
    }
    for(unsigned physical=40;physical<48;physical++) {
        memory[2U*HMI_SECURE_VP_PAGE_NOW+1]=(uint8_t)physical;
        for(unsigned k=0;k<15;k++){Step();} Ready();
        assert(g.variant==(physical-40)/2 && g.local_logical==10+(physical-40)%2);
        assert(h.secure.picture==physical && dispatches==0);
        CascadeTrial ct;HmiCascade_Get(&ct);assert(!ct.io.permitted);
    }
    memory[2U*HMI_SECURE_VP_PAGE_NOW+1]=39;
    for(unsigned k=0;k<15;k++){Step();} Ready();
    uint8_t old_down[24],old_up[24];CopySlab(HMI_DEV_APPLY_RAM,true,old_down);CopySlab(HMI_DEV_APPLY_RAM,false,old_up);
    uint8_t stale_page[]={0,8,0,0};Report(HMI_SECURE_VP_PAGE_NOW,stale_page,2);
    Report(HMI_SECURE_VP_REQUEST,old_down,12);Report(HMI_SECURE_VP_REQUEST,old_up,12);
    assert(!h.exposed && dispatches==0);
    for(unsigned k=0;k<20;k++){Step();} Ready();
    HmiGui_ResetLink(&g,&u);
    for(unsigned k=0;k<20;k++){Step();} Ready();
    assert(g.variant==3 && g.page==9);
    /* Old raw page observations can revoke, not authorize; missing helper locks business. */
    helper_missing=true;
    uint8_t page[]={0,28,0,0};
    Report(HMI_SECURE_VP_PAGE_NOW,page,2);
    assert(!h.exposed && !h.secure.publication_ready);
    for(unsigned k=0;k<100;k++)Step();
    assert(!h.exposed && dispatches==0);
    helper_missing=false;
    memory[2U*HMI_SECURE_VP_PAGE_NOW+1]=29;
    for(unsigned k=0;k<15;k++){Step();} Ready();
    assert(g.page==9 && h.secure.allowed==0);
    page[1]=99;Report(HMI_SECURE_VP_PAGE_NOW,page,2);
    assert(!h.secure.observed_page_valid && !h.exposed);
    page[1]=29;page[3]=1;Report(HMI_SECURE_VP_PAGE_NOW,page,2);
    assert(!h.secure.observed_page_valid && !h.exposed);
}
int main(int argc,char **argv)
{
    bool crc=argc>1&&!strcmp(argv[1],"--crc=1");
    NativeAndReplay(crc);RejectedAndStale(crc);Resets(crc);PublicationFailure(crc);StopAndRecovery(crc);EntropyFailure(crc);CacheAndQueries(crc);PhysicalEdgesAndReplyLoss(crc);SystemConfig(crc);HistoricalDisplayReply(crc);NativePages(crc);RepairDroppedSource(crc);HistoricalPageReply(crc);PageProofLossAndIsolation(crc);DeveloperNative(crc);LocalNavigation40(crc);ConnectionIndicator(crc);Tickets();
    printf("secure DGUS0301 CRC=%u: native FE08/readback, real release, replay/reboots/reject/busy, exact tickets, idle STOP, entropy failure PASS\n",crc);
    return 0;
}
