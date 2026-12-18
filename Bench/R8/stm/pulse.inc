/* Bounded single-axis bench test. Only included by the explicit pulse profile.
 * Separate from track execution. No trigger on reset, status or image verify.
 */
#include "consumer_board.h"
#include <math.h>
#define BENCH_ID 5u
#define CMD(t) (((uint32_t)(t)<<24) | 0xfd05u)
#define MAX_MS 2000u
static const uint8_t expected_uid[]={0x99,0x62,0x31,0x31,0x30,0x33,0x31,0x03};
#ifndef R8_CYCLES
static const uint8_t clear_iq[]={6,112,0,0,0,0,0,0};
#endif
static const uint8_t blank[8]={0};
static volatile bool expired,dry;
static bool tested;
static uint32_t challenge;
static bool spent;
typedef struct {
    uint32_t stamp,used,code,active_ms,disabled,samples,feedback,timer;
    float p0,pos,peak_speed,peak_iq,min_v,max_v,temp,post_speed,post_iq,post_pos;
#ifdef R8_CYCLES
    float trace[16];
#else
    float trace[10];
#endif
} PulseReport;
static PulseReport report;
_Static_assert(sizeof(PulseReport)<=136,"wire limit");
static void append_report(uint8_t *extra,size_t *n){
    challenge=HAL_GetTick();
    report.stamp=challenge;
    report.used=spent;
    memcpy(extra+*n,&report,sizeof report);
    *n+=sizeof report;
}
// Independent of network, UART and the polling loop. One-shot TIM6 interrupt.
void TIM6_DAC_IRQHandler(void){
    TIM6->SR=0;
    TIM6->DIER=0;
    expired=true;
    if(dry)return;
#ifndef R8_CYCLES
    (void)tx8(CMD(18),clear_iq);
#endif
    (void)tx8(CMD(4),blank);
}
static bool prepare_timer(void){
    __HAL_RCC_TIM6_CLK_ENABLE();
    if(HAL_RCC_GetPCLK1Freq()!=60000000u || HAL_RCC_GetHCLKFreq()!=120000000u)return false;
    TIM6->CR1=TIM_CR1_OPM;
    TIM6->DIER=0;
    TIM6->PSC=11999u;
    TIM6->ARR=MAX_MS*10u-1u;
    TIM6->EGR=TIM_EGR_UG;
    TIM6->SR=0;
    NVIC_ClearPendingIRQ(TIM6_DAC_IRQn);
    HAL_NVIC_SetPriority(TIM6_DAC_IRQn,1,0);
    HAL_NVIC_EnableIRQ(TIM6_DAC_IRQn);
    expired=false;
    return TIM6->ARR==19999u && TIM6->PSC==11999u;
}
static bool tell(unsigned type, uint16_t index, uint32_t value){
    uint8_t frame[8]={index&255,index>>8};
    memcpy(frame+4,&value,4);
    drain();
    if(!tx8(CMD(type),frame))return false;
    uint32_t start=HAL_GetTick();
    while(HAL_GetTick()-start<10){
        uint32_t id;
        uint8_t data[8];
        if(!rx8(&id,data))continue;
        if((id>>24)==21u)return false;
        if((id&0x1f00ffffu)!=0x020005fdu)continue;
        report.feedback=id;
        report.temp=(float)((data[6]<<8)|data[7])*.1f;
        return true;
    }
    return false;
}
static bool healthy(void){
    return !(report.feedback&0x3f0000u) && report.temp<55.0f &&
        !(bus.Instance->PSR&(FDCAN_PSR_BO|FDCAN_PSR_EP|FDCAN_PSR_EW)) &&
        !(bus.Instance->ECR&65535u);
}
static unsigned state(void){return (report.feedback>>22)&3u;}
static bool stop_motor(void){
    for(unsigned i=0;i<5;i++){
        if(tell(4,0,0) && !state())return true;
        HAL_Delay(3);
    }
    return false;
}
static bool read_f(uint16_t index,float *v){
    return read_reg(BENCH_ID,index,v)&&isfinite(*v);
}
static bool verify_physical(void){
    if(!up || echo_count!=16 || (bus.Instance->ECR&65535u))return false;
    uint8_t data[8];uint32_t id;
    drain();
    if(!tx8(CMD(0),blank))return false;
    uint32_t t=HAL_GetTick();
    while(HAL_GetTick()-t<8){
        if(rx8(&id,data) && id==0x05fe)return !memcmp(data,expected_uid,8);
    }
    return false;
}
static bool stationary(void){
    float v,speed,iq;uint32_t mode;
    if(!verify_physical() || !read_reg(BENCH_ID,0x7005,&mode) || (mode&255)!=0 ||
       !read_f(0x701c,&v)||v<20||v>25.5f || !read_f(0x7019,&report.p0))return false;
    report.min_v=report.max_v=v;
    HAL_Delay(80);
    if(!read_f(0x7019,&report.pos) || fabsf(report.pos-report.p0)>.005f ||
       !read_f(0x701b,&speed) || fabsf(speed)>.25f ||
       !read_f(0x701a,&iq)||fabsf(iq)>.12f)return false;
    return true;
}
#ifdef R8_CYCLES
#include "cycles.inc"
#else
static uint32_t observe(uint32_t t){
    float speed,iq,v;
    if(!read_f(0x701b,&speed)||!read_f(0x7019,&report.pos)||
       !read_f(0x701a,&iq)||!read_f(0x701c,&v))return 23;
    if(fabsf(speed)>report.peak_speed)report.peak_speed=fabsf(speed);
    if(fabsf(iq)>report.peak_iq)report.peak_iq=fabsf(iq);
    if(v>report.max_v)report.max_v=v;
    if(v<report.min_v)report.min_v=v;
    report.samples++;
    if(t/200<10)report.trace[t/200]=report.pos-report.p0;
    if(!healthy())return 24;
    if(v<19.f || v>26.5f)return 25;
    if(speed>32.0f || speed< -1.f)return 26;
    if(report.pos-report.p0>62.83f || report.pos-report.p0< -.10f)return 27;
    if(fabsf(iq)>4.5f)return 28;
    if(t>200 && fabsf(report.pos-report.p0)<.01f)return 29;
    return 0;
}
static void do_pulse(void){
    uint32_t mode,start=0;
    float ref;
    bool fired=false;
    report.code=11;
    if(!prepare_timer() || !tell(18,0x7005,3) || !healthy() || state() ||
       !read_reg(BENCH_ID,0x7005,&mode) || (mode&255)!=3)goto off;
    report.code=12;
    if(!tell(18,0x7006,0)||!healthy()||state()||
       !read_f(0x7006,&ref)||fabsf(ref)>.001f)goto off;
    report.code=13;
    if(!tell(3,0,0)||!healthy())goto off;
    HAL_Delay(15);
    report.code=14;
    if(!tell(18,0x7006,0)||!healthy()||state()!=2||
       !read_f(0x701b,&ref)||fabsf(ref)>.3f)goto off;
    report.code=15;
    // Exactly one nonzero setpoint. 0x40500000 is +3.25f in IEEE 754.
    TIM6->DIER=TIM_DIER_UIE;
    start=HAL_GetTick();
    TIM6->CR1=TIM_CR1_OPM|TIM_CR1_CEN;
    fired=true;
    if(!tell(18,0x7006,0x40500000u) || !healthy() || state()!=2)goto off;
    report.code=0;
    while(!expired){
        uint32_t t=HAL_GetTick()-start;
        if(t>MAX_MS){report.code=30;break;}
        // Avoid contending with the timer over the TX queue at cut-off.
        if(t>MAX_MS-24u)continue;
        report.code=observe(t);
        if(report.code)break;
        while(!expired && HAL_GetTick()-start<t+4u){}
    }
off:
    if(fired)report.active_ms=HAL_GetTick()-start;
    report.timer=expired;
    if(!expired)(void)tx8(CMD(18),clear_iq);
    (void)tx8(CMD(4),blank);
    HAL_Delay(3);
    report.disabled=stop_motor();
    if(report.disabled){
        TIM6->DIER=0;
        TIM6->CR1=0;
        (void)tell(18,0x7006,0);
        (void)tell(18,0x7005,0);
        report.disabled=stop_motor();
    }
    if(!report.disabled){report.code=31;return;}
    HAL_Delay(400);
    if(!read_f(0x701b,&report.post_speed)||!read_f(0x701a,&report.post_iq)||
       !read_f(0x7019,&report.post_pos)||!read_reg(BENCH_ID,0x7005,&mode)||
       (mode&255)!=0){report.code=32;return;}
}
#endif
int CyberGear_SignedPulse(const uint8_t *body){
    uint32_t params[6];
    memcpy(params,body+16,24);
    bool test=params[2]==0 && params[3]==0;
#ifdef R8_CYCLES
    if(memcmp(body,CYCLE_TAG,8)||(!test && (params[2]!=SETPOINT || params[3]!=MAX_MS)))return 41;
#else
    if(memcmp(body,"IQONLY01",8)||(!test && (params[2]!=3250 || params[3]!=MAX_MS)))return 41;
#endif
    if(!challenge || HAL_GetTick()-challenge>9000u ||
        memcmp(body+8,expected_uid,8) || params[0]!=ConsumerBoard_GetBootId() ||
        params[1]!=challenge || params[4]!=APP_VERSION || params[5]!=BENCH_ID ||
        spent)return 41;
    challenge=0;
    memset(&report,0,sizeof report);
    report.code=8;
    if(!stationary())return 42;
    report.code=9;
    report.disabled=stop_motor();
    if(!report.disabled||!healthy())return 43;
    report.code=0;
    if(test){
        tested=false;
        dry=true;
        if(!prepare_timer())return 45;
        uint32_t start=HAL_GetTick();
        TIM6->DIER=TIM_DIER_UIE;
        TIM6->CR1=TIM_CR1_OPM|TIM_CR1_CEN;
        while(!expired && HAL_GetTick()-start<2050u){}
        TIM6->DIER=0;
        TIM6->CR1=0;
        report.timer=HAL_GetTick()-start;
        dry=false;
        tested=expired && report.timer>=1999 && report.timer<=2001 && stop_motor() && healthy();
#ifdef R8_POSITION
        if(tested && !position_dry()){tested=false;report.code=34;return 47;}
#endif
        if(!tested){report.code=33;return 45;}
    }else{
        if(!tested)return 46;
        tested=false;
        spent=true;
        report.disabled=0;
#ifdef R8_CYCLES
        start_cycles();
#else
        do_pulse();
#endif
    }
    return report.code?44:0;
}
