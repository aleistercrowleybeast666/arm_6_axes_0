/* Reuse arithmetic CRC/HAL/GUI fixtures, without replacing production parser or UART. */
#define main reviewed_regressions_main
#include "test_hmi_review.c"
#undef main

static bool poll_rx(HmiDgus *h,uint32_t cutoff)
{
#ifdef HMI_IDLE_TIMEOUT_API
    return HmiDgus_PollRxTimeout(h,cutoff);
#else
    (void)h;(void)cutoff;return false;
#endif
}
static void drain_rx(HmiDgus *h)
{
    uint8_t byte;uint32_t when;
    for(unsigned budget=0;budget<256&&HmiUart_ReadTimed(&byte,&when);++budget)
        HmiDgus_Push(h,byte,when);
}
static bool service_rx(HmiDgus *h)
{
    assert(!HmiUart_Poll());
    (void)HmiDgus_PollLink(h,tick);
    drain_rx(h);
#ifdef HMI_IDLE_TIMEOUT_API
    uint32_t cutoff;
    if(HmiUart_IdleTime(&cutoff))return poll_rx(h,cutoff);
#endif
    return false;
}
static unsigned viable_prefix(unsigned char *out,int crc)
{
    const unsigned char prefix[]={0x5a,0xa5,0x60,0x83,0x60,0,(unsigned char)(crc?45:46)};
    memcpy(out,prefix,sizeof(prefix));return sizeof(prefix);
}
static unsigned outer_frame(unsigned char *out,int crc)
{
    unsigned char stop[13];unsigned n=packet(stop,crc,0x5020,0,5);
    unsigned words=crc?45:46,payload=4+2*words;memset(out,0x69,99);
    out[0]=0x5a;out[1]=0xa5;out[2]=payload+(crc?2:0);out[3]=0x83;out[4]=0x60;out[5]=0;out[6]=words;
    memcpy(out+11,stop,n);
    if(crc){unsigned sum=crc_ref(out+3,payload);out[3+payload]=sum%256;out[4+payload]=sum/256;}
    return 3+out[2];
}
static void silent_tail_fixed(int crc,int connected)
{
    HmiDgus h;HmiDgus_Init(&h,crc);h.gui_connected=connected;h.last_gui_ms=0;
    assert(HmiUart_Init()==ARM_OK);unsigned char prefix[7],stop[13];unsigned pn=viable_prefix(prefix,crc),sn=packet(stop,crc,0x5020,0,5);
    tick=0;inject(prefix,pn);tick=1;inject(stop,sn);drain_rx(&h);assert(!h.pending_stop);
    unsigned first=0;
    for(unsigned now=10;now<=60000;now+=10){tick=now;service_rx(&h);if(h.pending_stop){first=now;break;}}
    assert(first==60&&h.parser.timeouts==1&&h.parser.used==0);
    UiEvent event;bool stopped;assert(HmiDgus_TakeEvent(&h,&event,&stopped)&&stopped);
    for(unsigned i=0;i<100;++i){tick+=10;service_rx(&h);assert(!h.pending_stop&&h.parser.timeouts==1);}
    printf("PASS silent_tail crc=%d connected=%d stop_at_ms=%u last_rx_ms=1 no_followup_byte=1\n",crc,connected,first);
}
static void thresholds_and_wrap(int crc)
{
    unsigned char prefix[7],stop[13];unsigned pn=viable_prefix(prefix,crc),sn=packet(stop,crc,0x5020,0,5);
    for(unsigned wrap=0;wrap<2;++wrap){
        uint32_t base=wrap?UINT32_MAX-20U:100U;HmiDgus h;HmiDgus_Init(&h,crc);
        bytes(&h,prefix,pn,base);bytes(&h,stop,sn,base+1U);
        assert(!poll_rx(&h,base+50U)&&!h.pending_stop); /* 49ms since actual last byte. */
        assert(poll_rx(&h,base+51U)&&h.pending_stop&&h.parser.timeouts==1);
        assert(!poll_rx(&h,base+100U)&&h.parser.timeouts==1);
    }
    /* A cached ordinary HELLO must not emerge during idle STOP-only recovery. */
    HmiDgus h;HmiDgus_Init(&h,crc);unsigned char hello[13];unsigned n=packet(hello,crc,0x5020,0,0x7e);
    bytes(&h,prefix,pn,0);bytes(&h,hello,n,1);assert(poll_rx(&h,51));
    uint16_t action;assert(!h.gui_connected&&!h.pending_stop&&!HmiDgus_TakeGuiEvent(&h,&action));
    Fixture f;init(&f,crc);publish(&f);input(&f.h,f.h.token,0);input(&f.h,f.h.token,0x11);
    assert(f.h.pending_gui==0x11);uint32_t when=tick;
    bytes(&f.h,prefix,pn,when);bytes(&f.h,stop,sn,when+1U);assert(poll_rx(&f.h,when+51U));
    UiEvent event;bool stopped;assert(HmiDgus_TakeEvent(&f.h,&event,&stopped)&&stopped);
    assert(!HmiDgus_TakeGuiEvent(&f.h,&action));
    printf("PASS idle_49_50ms_wrap_single_expiry_and_no_ordinary_replay crc=%d\n",crc);
}
static void queued_valid_frames(int crc)
{
    unsigned char frame[99];unsigned n=outer_frame(frame,crc),cases=0;
    for(unsigned cut=1;cut<n;++cut){
        HmiDgus h;HmiDgus_Init(&h,crc);assert(HmiUart_Init()==ARM_OK);
        bytes(&h,frame,cut,0);tick=49;inject(frame+cut,n-cut);tick=500;
#ifdef HMI_IDLE_TIMEOUT_API
        uint32_t cutoff=0;assert(!HmiUart_IdleTime(&cutoff)&&h.parser.timeouts==0);
#endif
        service_rx(&h);assert(!h.pending_stop&&h.parser.accepted==1&&h.parser.used==0&&h.parser.timeouts==0);++cases;
    }
    /* Incremental delivery, total duration above 50ms, with periodic service between bytes. */
    HmiDgus h;HmiDgus_Init(&h,crc);assert(HmiUart_Init()==ARM_OK);
    for(unsigned i=0;i<n;++i){tick=i;inject(frame+i,1);service_rx(&h);assert(!h.pending_stop);}
    assert(h.parser.accepted==1&&h.parser.used==0&&h.parser.timeouts==0);
    /* Parser-only drip at 49ms per byte: silence deadline follows last byte, not frame start. */
    HmiDgus_Init(&h,crc);
    for(unsigned i=0;i<n;++i){uint32_t when=i*49U;bytes(&h,frame+i,1,when);assert(!poll_rx(&h,when+48U)&&!h.pending_stop);}
    assert(h.parser.accepted==1&&h.parser.timeouts==0);
    /* GUI handshake timeout is not an RX framing gap during a continuously viable frame. */
    HmiDgus_Init(&h,crc);h.gui_connected=true;h.last_gui_ms=0;assert(HmiUart_Init()==ARM_OK);
    for(unsigned i=0;i<n;++i){tick=i*49U;inject(frame+i,1);service_rx(&h);assert(!h.pending_stop);}
    assert(h.parser.accepted==1&&h.parser.timeouts==0&&!h.gui_connected);
    printf("PASS queued_valid_outer_before_idle_expiry crc=%d all_cuts=%u drip_1ms_and_parser_49ms=1 false_stops=0\n",crc,cases);
}
int main(int argc,char **argv)
{
    setvbuf(stdout,NULL,_IONBF,0);
    for(int crc=(argc==2&&!strcmp(argv[1],"--crc1"))?1:0;crc<2;++crc){silent_tail_fixed(crc,0);silent_tail_fixed(crc,1);thresholds_and_wrap(crc);queued_valid_frames(crc);}
    puts("Idle timeout regressions PASS; no hardware or native UI.");return 0;
}
