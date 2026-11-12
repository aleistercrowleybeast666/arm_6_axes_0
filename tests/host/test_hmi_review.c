#include "hmi_gui.h"
#include "hmi_uart.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Compile actual, unchanged production modules. These stubs only emulate HAL. */
static uint32_t tick;
static UART_HandleTypeDef *uart;
static uint8_t *rx_byte;
static unsigned aborts, abort_inject_count;
static const unsigned char *abort_inject;
void Fake_Clock(void) {}
uint32_t HAL_GetTick(void) { return tick; }
void HAL_GPIO_Init(void *p, const GPIO_InitTypeDef *c) {(void)p;(void)c;}
void HAL_NVIC_SetPriority(unsigned a,unsigned b,unsigned c){(void)a;(void)b;(void)c;}
void HAL_NVIC_EnableIRQ(unsigned a){(void)a;}
HAL_StatusTypeDef HAL_UART_Init(UART_HandleTypeDef *u){uart=u;return HAL_OK;}
HAL_StatusTypeDef HAL_UART_Receive_IT(UART_HandleTypeDef *u,uint8_t *b,uint16_t n)
{assert(u==uart&&n==1);rx_byte=b;return HAL_OK;}
HAL_StatusTypeDef HAL_UART_Transmit_IT(UART_HandleTypeDef *u,uint8_t *b,uint16_t n)
{(void)u;(void)b;(void)n;return HAL_OK;}
HAL_StatusTypeDef HAL_UART_Abort(UART_HandleTypeDef *u)
{
    assert(u==uart);
    for(unsigned i=0;i<abort_inject_count;++i){*rx_byte=abort_inject[i];HmiUart_RxComplete(u);}
    abort_inject_count=0;++aborts;return HAL_OK;
}
void HAL_UART_IRQHandler(UART_HandleTypeDef *u){(void)u;}

/* Independent arithmetic CRC, not Dgus_Crc16 or screen_bridge_model.crc16. */
static unsigned crc_ref(const unsigned char *p,unsigned n)
{
    unsigned r=65535;
    for(unsigned i=0;i<n;i++){
        r^=p[i];
        for(unsigned j=0;j<8;j++) r=(r%2)?(r/2)^40961:r/2;
    }
    return r;
}
static unsigned packet(unsigned char *p,int crc,unsigned vp,unsigned tok,unsigned act)
{
    const unsigned char f[]={90,165,8,131,(unsigned char)(vp/256),(unsigned char)vp,2,
        (unsigned char)(tok/256),(unsigned char)tok,(unsigned char)(act/256),(unsigned char)act};
    memcpy(p,f,11);
    if(!crc)return 11;
    p[2]=10;unsigned r=crc_ref(p+3,8);p[11]=r%256;p[12]=r/256;return 13;
}
static void bytes(HmiDgus *h,const unsigned char *p,unsigned n,uint32_t time)
{for(unsigned i=0;i<n;i++)HmiDgus_Push(h,p[i],time);}
static void input(HmiDgus *h,unsigned tok,unsigned act)
{unsigned char p[13];unsigned n=packet(p,h->parser.crc,0x5020,tok,act);bytes(h,p,n,tick);}
static bool sink(void *ctx,const uint8_t *p,size_t n){(void)ctx;(void)p;(void)n;return true;}

typedef struct {HmiGui g;HmiDgus h;LocalUi u;AppSnapshot a;StorageSnapshot s;AppCommand c;} Fixture;
static void sync_all(Fixture *f)
{HmiGui_Sync(&f->g,&f->u,&f->a,&f->s);HmiDgus_Sync(&f->h,&f->u,&f->a,&f->s);HmiDgus_SyncGui(&f->h,f->g.revision);}
static void publish(Fixture *f)
{sync_all(f);for(unsigned i=0;i<80&&!f->h.exposed;i++)HmiGui_Publish(&f->g,&f->h,&f->u,&f->a,&f->s,tick+=10,sink,NULL);assert(f->h.exposed);}
static int dispatch(Fixture *f)
{uint16_t act;if(!HmiDgus_TakeGuiEvent(&f->h,&act))return -1;return HmiGui_Handle(&f->g,&f->u,act,&f->a,&f->s,&f->c);}
static int tap(Fixture *f,unsigned act)
{publish(f);input(&f->h,f->h.token,0);input(&f->h,f->h.token,act);int r=dispatch(f);sync_all(f);return r;}
static void init(Fixture *f,int crc)
{
    memset(f,0,sizeof(*f));HmiGui_Init(&f->g);HmiDgus_Init(&f->h,crc);LocalUi_Init(&f->u);
    f->a.startup=STARTUP_READY;f->a.robot=ROBOT_READY;
    f->u.device=(UiDeviceStatus){.motors_configured=true,.output_armed=true,.can_ready=true,
        .force_online=true,.force_calibrated=true,.force_valid=true,.online_motors=6};
    f->s=(StorageSnapshot){.mounted=true,.count=4,.revision=1,.factory_available={true,true,true}};
    strcpy(f->s.names[0],"alpha.bin");strcpy(f->s.names[1],"beta.bin");
    strcpy(f->s.names[2],"gamma.bin");strcpy(f->s.names[3],"delta.bin");
    sync_all(f);input(&f->h,0,0x7e);assert(dispatch(f)==0);publish(f);
}
static void malformed_stop(int crc)
{
    HmiDgus h;HmiDgus_Init(&h,crc);unsigned char p[13];unsigned n=packet(p,crc,0x5020,0,5);
    const unsigned char impossible[]={0x5a,0xa5,0x60,0x83};
    bytes(&h,impossible,sizeof(impossible),0);bytes(&h,p,n,1);assert(h.pending_stop);
    const unsigned char viable[]={0x5a,0xa5,0x60,0x83,0x60,0,(unsigned char)(crc?45:46)};
    HmiDgus_Init(&h,crc);bytes(&h,viable,sizeof(viable),0);bytes(&h,p,n,1);assert(!h.pending_stop);
    unsigned char hb[13];unsigned hn=packet(hb,crc,0x5020,0,0x7f);
    bytes(&h,hb,hn,60);assert(h.pending_stop&&h.parser.timeouts==1);
    HmiDgus_Init(&h,crc);bytes(&h,viable,sizeof(viable),0);bytes(&h,p,n,1);
    HmiDgus_ResetLink(&h);assert(h.pending_stop);
    /* A valid outer payload owns nested STOP-looking bytes, including while fragmented. */
    unsigned char outer[40]={0x5a,0xa5,0,0x83,0x60,0,0};
    unsigned data_bytes=(n+1)/2*2;outer[6]=(unsigned char)(data_bytes/2);
    memcpy(outer+7,p,n);unsigned payload=4+data_bytes;outer[2]=(unsigned char)(payload+(crc?2:0));
    if(crc){unsigned r=crc_ref(outer+3,payload);outer[3+payload]=r%256;outer[4+payload]=r/256;}
    unsigned total=3+outer[2];HmiDgus_Init(&h,crc);
    bytes(&h,outer,total-1,0);assert(!h.pending_stop);bytes(&h,outer+total-1,1,1);assert(!h.pending_stop);
    bytes(&h,hb,hn,60);assert(!h.pending_stop);
    HmiDgus_Init(&h,crc);unsigned char hello[13];unsigned hello_n=packet(hello,crc,0x5020,0,0x7e);
    bytes(&h,viable,sizeof(viable),0);bytes(&h,hello,hello_n,1);bytes(&h,hb,hn,60);
    assert(!h.gui_connected); /* Expired-buffer salvage cannot handshake ordinary input. */
    printf("PASS bounded_prefix_and_expired_recovery_valid_outer_ownership crc=%d\n",crc);
}
static void inject(const unsigned char *p,unsigned n)
{for(unsigned i=0;i<n;i++){*rx_byte=p[i];HmiUart_RxComplete(uart);}}
static void begin_recovery(HmiDgus *h)
{
#ifdef HMI_STOP_RECOVERY_API
    HmiDgus_BeginRecovery(h);
#else
    HmiDgus_ResetLink(h);
#endif
}
static unsigned recover(HmiDgus *h)
{
    uint8_t byte;unsigned count=0;
#ifdef HMI_STOP_RECOVERY_API
    uint32_t received;while(HmiUart_ReadRecoveryTimed(&byte,&received)){++count;HmiDgus_PushRecovery(h,byte,received);}
    HmiDgus_EndRecovery(h);
#else
    while(HmiUart_Read(&byte)){++count;HmiDgus_Push(h,byte,tick);}
#endif
    return count;
}
static void overflow_stop(int crc)
{
    assert(HmiUart_Init()==ARM_OK);HmiDgus h;HmiDgus_Init(&h,crc);
    unsigned char p[13],noise[256];memset(noise,0,sizeof(noise));
    unsigned n=packet(p,crc,0x5020,0,5);inject(p,n);inject(noise,sizeof(noise));
    assert(HmiUart_Poll());begin_recovery(&h);unsigned drained=recover(&h);
    assert(h.pending_stop&&drained==255);UiEvent e;bool stop;
    assert(HmiDgus_TakeEvent(&h,&e,&stop)&&stop&&!h.gui_connected);
    assert(HmiUart_Init()==ARM_OK);HmiDgus_Init(&h,crc);
    unsigned char ordinary[13];unsigned on=packet(ordinary,crc,0x5020,0,0x7e);
    inject(ordinary,on);inject(noise,sizeof(noise));assert(HmiUart_Poll());begin_recovery(&h);recover(&h);
    uint16_t action;assert(!h.gui_connected&&!HmiDgus_TakeGuiEvent(&h,&action)&&!h.pending_stop);
    assert(HmiUart_Init()==ARM_OK);HmiDgus_Init(&h,crc);
    inject(p,n-1);inject(noise,sizeof(noise));assert(HmiUart_Poll());begin_recovery(&h);recover(&h);
    assert(!h.pending_stop);inject(p+n-1,1);uint8_t byte;
    while(HmiUart_Read(&byte))HmiDgus_Push(&h,byte,tick);
    assert(!h.pending_stop);inject(p,n);
    while(HmiUart_Read(&byte))HmiDgus_Push(&h,byte,tick);
    assert(h.pending_stop);
    /* A receive IRQ racing between observing gap and Abort cannot append post-gap suffix. */
    assert(HmiUart_Init()==ARM_OK);HmiDgus_Init(&h,crc);tick=1;inject(p,5);
    HmiUart_Error(uart);abort_inject=p+5;abort_inject_count=n-5;
    assert(HmiUart_Poll());begin_recovery(&h);recover(&h);assert(!h.pending_stop);
    /* Prefix already in the parser plus queued suffix: use receive time, not delayed task time. */
    for(unsigned separated=0;separated<2;separated++){
        assert(HmiUart_Init()==ARM_OK);HmiDgus_Init(&h,crc);
        bytes(&h,p,5,1);tick=separated?100:2;inject(p+5,n-5);inject(noise,sizeof(noise));
        tick=200;assert(HmiUart_Poll());begin_recovery(&h);recover(&h);
        assert(h.pending_stop==(separated==0));
    }
    printf("PASS overflow_prefix_stop_only_no_cross_gap_splice crc=%d retained=%u\n",crc,drained);
}
static void rollover(int crc)
{
    Fixture f;init(&f,crc);assert(tap(&f,0x11)==0);assert(tap(&f,0x50)==0);assert(tap(&f,0x61)==0);publish(&f);
    uint16_t old=f.h.token;unsigned char up[13],yes[13];unsigned n=packet(up,crc,0x5020,old,0);packet(yes,crc,0x5020,old,0x62);
    for(unsigned i=0;i<65535;i++)HmiDgus_Invalidate(&f.h);
    assert(f.h.token==old);publish(&f);bytes(&f.h,up,n,tick);bytes(&f.h,yes,n,tick);
    assert(dispatch(&f)==1&&f.c.type==CMD_DELETE_CUSTOM&&!strcmp(f.c.name,"alpha.bin"));
    printf("REPRO token_wrap_replay crc=%d increments=65535 token=%u command=DELETE name=%s\n",crc,old,f.c.name);
}
static void reboot_replay(int crc)
{
    Fixture f;init(&f,crc);uint16_t start=f.h.token;assert(tap(&f,0x30)==0);publish(&f);uint16_t yes=f.h.token;
    init(&f,crc);assert(f.h.token==start);input(&f.h,start,0);input(&f.h,start,0x30);assert(dispatch(&f)==0);publish(&f);
    assert(f.h.token==yes);input(&f.h,yes,0);input(&f.h,yes,0x31);assert(dispatch(&f)==1&&f.c.type==CMD_GO_HOME);
    printf("REPRO reinit_replay crc=%d start_token=%u confirm_token=%u command=GO_HOME readiness_fixture=1\n",crc,start,yes);
}
static void catalog_and_queue(int crc)
{
    Fixture f;init(&f,crc);assert(tap(&f,0x11)==0);assert(tap(&f,0x50)==0);assert(tap(&f,0x61)==0);publish(&f);
    unsigned old=f.h.token;++f.s.revision;strcpy(f.s.names[0],"changed.bin");sync_all(&f);
    input(&f.h,old,0);input(&f.h,old,0x62);assert(dispatch(&f)==-1&&f.g.dialog==GUI_NORMAL);
    CommandManager_Init();AppCommand c={.source=CONTROL_SOURCE_LOCAL,.type=CMD_SCAN_TRACKS};
    for(unsigned i=0;i<APP_BUSINESS_QUEUE_DEPTH;i++)assert(CommandManager_Submit(&c)==ARM_OK);
    assert(CommandManager_Submit(&c)==ARM_QUEUE_FULL);CommandManager_Clear();assert(!CommandManager_Take(&c));
    printf("CONTROL catalog_change_cancels_delete_and_queue_clear crc=%d ok=1\n",crc);
}
static void timeout_resume(int crc)
{
    HmiDgus h;HmiDgus_Init(&h,crc);unsigned char p[13];unsigned n=packet(p,crc,0x5020,0,5);
    for(unsigned cut=1;cut<n;cut++){
        HmiDgus_Init(&h,crc);bytes(&h,p,cut,0);bytes(&h,p+cut,n-cut,50);assert(!h.pending_stop);
        bytes(&h,p,n,100);assert(h.pending_stop);
    }
    printf("CONTROL partial_timeout_and_fresh_recovery crc=%d cuts=%u ok=1\n",crc,n-1);
}
static void cancelled_request(int crc)
{
    Fixture f;init(&f,crc);CommandManager_Init();assert(tap(&f,0x30)==0);assert(tap(&f,0x31)==1);
    assert(CommandManager_Submit(&f.c)==ARM_OK);unsigned revision=f.a.command_revision;
    CommandManager_Clear();f.a.robot=ROBOT_FAULT;f.a.operation.state=OP_ERROR;f.a.operation.result=ARM_FAULT;
    sync_all(&f);publish(&f);
    assert(!f.g.waiting&&!f.u.pending_command&&f.a.command_revision==revision);
    assert(HmiGui_Mode(&f.g,&f.u,&f.a)==GUI_RESULT&&(f.g.controls&(1UL<<5)));
    assert(tap(&f,0x32)==0&&f.g.page==GUI_FILES);AppCommand command;
    assert(!CommandManager_Take(&command)&&f.a.robot==ROBOT_FAULT);
    assert(HmiGui_Mode(&f.g,&f.u,&f.a)==GUI_NORMAL); /* Read-only device view; fault was not reset. */
    /* ACK is legitimately queued while ERROR/STOPPED persists; do not revoke or duplicate it. */
    init(&f,crc);f.a.operation.state=OP_ERROR;f.a.operation.result=ARM_NOT_READY;
    sync_all(&f);assert(tap(&f,0x32)==1&&f.c.type==CMD_ACKNOWLEDGE&&f.g.waiting);
    assert(tap(&f,0x32)==0&&f.g.waiting);
    ++f.a.command_revision;f.a.operation.state=OP_IDLE;sync_all(&f);assert(!f.g.waiting);
    printf("PASS fault_revokes_wait_without_fake_command_ack crc=%d\n",crc);
}
static void protocol_controls(int crc)
{
    HmiDgus h;unsigned char p[16];unsigned n=packet(p,crc,0x5020,0x1234,5);
    for(unsigned cut=1;cut<n;cut++){
        HmiDgus_Init(&h,crc);bytes(&h,p,cut,0);assert(!h.pending_stop);
        bytes(&h,p+cut,n-cut,49);assert(h.pending_stop&&h.parser.accepted==1);
    }
    unsigned addresses[]={0,0x501f,0x5021,0x5500,0xffff};
    for(unsigned i=0;i<sizeof(addresses)/sizeof(addresses[0]);i++){
        HmiDgus_Init(&h,crc);n=packet(p,crc,addresses[i],0,5);bytes(&h,p,n,0);assert(!h.pending_stop);
    }
    HmiDgus_Init(&h,crc);n=packet(p,crc,0x5020,0,0x0500);bytes(&h,p,n,0);assert(!h.pending_stop);
    HmiDgus_Init(&h,crc);n=packet(p,crc,0x5020,0,5);p[6]=3;
    if(crc){unsigned r=crc_ref(p+3,8);p[11]=r%256;p[12]=r/256;}
    bytes(&h,p,n,0);assert(!h.pending_stop&&h.parser.rejected);
    HmiDgus_Init(&h,crc);n=packet(p,!crc,0x5020,0,5);bytes(&h,p,n,0);assert(!h.pending_stop);
    printf("CONTROL fragment_49ms_address_count_endian_crc_mode crc=%d ok=1\n",crc);
}
int main(int argc,char **argv)
{
    setvbuf(stdout,NULL,_IONBF,0);
    for(int crc=0;crc<2;crc++){
        if(argc==2&&!strcmp(argv[1],"--limits")){rollover(crc);reboot_replay(crc);continue;}
        if(argc==1||!strcmp(argv[1],"--parser"))malformed_stop(crc);
        if(argc==1||!strcmp(argv[1],"--uart"))overflow_stop(crc);
        if(argc==1||!strcmp(argv[1],"--fault"))cancelled_request(crc);
        catalog_and_queue(crc);timeout_resume(crc);protocol_controls(crc);
    }
    puts(argc==2&&!strcmp(argv[1],"--limits")?"LIMIT: protocol 0200 still conditionally permits cross-session/wrap replay; NOT an acceptance PASS.":"Review regressions PASS; actual parser/UART/GUI modules; no hardware.");return 0;
}
