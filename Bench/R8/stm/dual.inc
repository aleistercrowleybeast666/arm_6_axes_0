/* This profile supports only the two verified R8 test-bench motors.
 * Only a signed, fresh request can start each stage. No automatic retries.
 */
#define EACH for(unsigned j=0;j<2;j++)
#ifdef R8_TUNE
#define ACTIVE 3u
#define LAST_STAGE 6u
#define LEGS (r.stage==LAST_STAGE?8u:2u)
#define CRUISE (r.stage<=2u)
#define V_LIMIT (CRUISE?12.f:30.f)
#define OVER_LIMIT .20f
#else
#define ACTIVE r.stage
#define LAST_STAGE 3u
#define LEGS 8u
#define V_LIMIT 30.f
#define OVER_LIMIT .45f
#endif
#define SELECTED (ACTIVE&(1u<<j))
#define BOTH_IF_SELECTED EACH if(SELECTED)
#define HALF_TURN 3.14159265358979f
#define BENCH_KI .0018f
static const uint8_t keys[2][8]={{0xb8,0x20,0x31,0x31,0x30,0x33,0x31,0x0a},
                                 {0x99,0x62,0x31,0x31,0x30,0x33,0x31,0x03}};
static const uint8_t addr[2]={1,5};
typedef struct {
#ifdef R8_TUNE
    float origin,peak_iq,peak_speed,overshoot;
    uint16_t loc,spd100,onset,t90,settle,tail,avg,count;
#else
    float origin,position,peak_iq,peak_speed,min_v,max_v,overshoot,ki;
#endif
    int16_t end[8];
} AxisRecord;
typedef struct {
    uint32_t ticket,stage,phase,code,legs,disabled,samples,ms;
    AxisRecord axis[2];
} DualReport;
_Static_assert(sizeof(DualReport)==128,"report size");
static DualReport r;
enum {QUIET,BEGIN,DRIVE,REST};
static uint32_t started,leg_start,rest_at,stable,last_poll,configured;
static uint32_t next_stage;
static float goal[2],base_angle[2];
static volatile uint32_t armed;
static volatile bool expired;
bool CyberGear_Busy(void){return r.phase!=QUIET;}
static void append_pair(uint8_t *extra){
    r.ticket=HAL_GetTick();
    memcpy(extra,&r,sizeof r);
#ifdef R8_TUNE
    extra[7]=0x54;  // identify this report layout in the stage high byte
#endif
}
static uint32_t cmd(unsigned j,unsigned type){return (type<<24)|0xfd00u|addr[j];}
static bool sound(void){
    return !(bus.Instance->PSR&(FDCAN_PSR_BO|FDCAN_PSR_EP|FDCAN_PSR_EW)) &&
           !(bus.Instance->ECR&65535u);
}
static bool rf(unsigned j,uint16_t index,float *v){
    return read_reg(addr[j],index,v)&&isfinite(*v);
}
static bool match(unsigned j,uint16_t index,float x,float tol){
    float check;
    return rf(j,index,&check)&&fabsf(x-check)<tol;
}
static bool verify_node(unsigned j){
    uint8_t uid[8];
    return response(addr[j],uid,7) && !memcmp(uid,keys[j],8);
}
static bool valid_start(void){
    if(inv.count!=2 || inv.ecr || !sound())return false;
    EACH{
        Device *m=&inv.d[j];
#ifdef R8_TUNE
        if(!(m->loc_kp>=25.f && m->loc_kp<=(j?200.f:60.f)) ||
           !(m->spd_kp>=.85f && m->spd_kp<=1.2f) ||
           !(fabsf(m->lim_i-(j?20.f:23.f))<.01f))return false;
#endif
        if(m->id!=addr[j]||memcmp(m->uid,keys[j],8)||m->mask!=1023u||(m->mode&255u)||
           !verify_node(j)||!(m->voltage>20 && m->voltage<25.5f)||
           !(fabsf(m->speed)<.25f && fabsf(m->iq)<.15f)||
           !(fabsf(m->spd_ki-.002f)<.000001f && fabsf(m->lim_spd-8.f)<.01f)||
           !(m->lim_i>0 && m->lim_i<=23.f) || !match(j,0x7019,m->angle,.01f))return false;
    }
    return true;
}
// Never clear fault bits or change motor ID / mechanical zero.
static bool feedback(unsigned j,uint32_t id,bool on){
    return (id&0x1f00ffffu)==(0x020000fdu|(addr[j]<<8)) &&
           !(id&0x3f0000u) && ((id>>22)&3u)==(on?2u:0u);
}
static bool exchange(unsigned j,unsigned type,uint16_t reg,uint32_t raw,bool on){
    uint8_t d[8]={reg&255u,reg>>8};
    memcpy(d+4,&raw,4);
    drain();
    if(!tx8(cmd(j,type),d))return false;
    uint32_t t=HAL_GetTick();
    do{
        uint32_t id;
        if(!rx8(&id,d))continue;
        if((id>>24)==21)return false;
        if((id&0x1f00ffffu)!=(0x020000fdu|(addr[j]<<8)))continue;
        return (feedback(j,id,on)||(type==3 && feedback(j,id,false))) && (type==4 || (((d[6]<<8)|d[7])<550 && sound()));
    }while(HAL_GetTick()-t<8u);
    return false;
}
static bool write_f(unsigned j,uint16_t ix,float v,bool on){
    uint32_t raw;
    memcpy(&raw,&v,4);
    return exchange(j,18,ix,raw,on)&&match(j,ix,v,ix==0x7020?.0000005f:.002f);
}
static bool mode(unsigned j,unsigned x){
    uint32_t check;
    return exchange(j,18,0x7005,x,false)&&read_reg(addr[j],0x7005,&check)&&(check&255u)==x;
}
static bool off(unsigned j){
    for(unsigned k=0;k<4;k++)if(exchange(j,4,0,0,false))return true;
    return false;
}
static void stop_now(uint32_t mask){
    EACH if(mask&(1u<<j))(void)tx8(cmd(j,4),zeros);
}
void TIM6_DAC_IRQHandler(void){
    TIM6->SR=0;
    TIM6->DIER=0;
    expired=true;
    stop_now(armed);
}
static bool timer_start(uint32_t mask){
    __HAL_RCC_TIM6_CLK_ENABLE();
    if(HAL_RCC_GetPCLK1Freq()!=60000000u||HAL_RCC_GetHCLKFreq()!=120000000u)return false;
    TIM6->CR1=TIM_CR1_OPM;
    TIM6->DIER=0;
    TIM6->PSC=11999u;
    TIM6->ARR=19999u;
    TIM6->EGR=TIM_EGR_UG;
    TIM6->SR=0;
    NVIC_ClearPendingIRQ(TIM6_DAC_IRQn);
    HAL_NVIC_SetPriority(TIM6_DAC_IRQn,1,0);
    HAL_NVIC_EnableIRQ(TIM6_DAC_IRQn);
    expired=false;
    armed=mask;
    TIM6->DIER=TIM_DIER_UIE;
    TIM6->CR1=TIM_CR1_OPM|TIM_CR1_CEN;
    return true;
}
#ifdef R8_TUNE
#include "tune.inc"
#endif
static bool restore(void){
    uint32_t mask=r.stage?ACTIVE:3u;
    stop_now(mask);
    HAL_Delay(2);
    bool ok=true;
    EACH if(mask&(1u<<j)){
        if(off(j))r.disabled|=1u<<j;
        else {ok=false;r.disabled&=~(1u<<j);}
    }
    if((r.disabled&mask)!=mask){stop_now(mask);return false;}
    TIM6->DIER=0;TIM6->CR1=0;armed=0;
    EACH if(configured&(1u<<j)){
#ifdef R8_TUNE
        if(!gains(j,false))ok=false;
#else
        if(!write_f(j,0x7020,inv.d[j].spd_ki,false))ok=false;
#endif
        if(!write_f(j,0x7017,inv.d[j].lim_spd,false))ok=false;
        if(!mode(j,0))ok=false;
        if(!off(j))ok=false;
    }
    configured=0;
    return ok&&sound();
}
static bool setup(unsigned j){
    uint32_t current;
    float v;
    if(!verify_node(j) || !read_reg(addr[j],0x7005,&current) || (current&255u) ||
       !rf(j,0x7019,&base_angle[j])||!match(j,0x701b,0,.25f)||!match(j,0x701a,0,.15f)||
       !rf(j,0x701c,&v)||v<20||v>25.5f||!off(j))return false;
    configured|=1u<<j;
    if(!mode(j,1) || !write_f(j,0x7017,.5f,false) ||
       !write_f(j,0x7016,base_angle[j],false)||!match(j,0x7018,inv.d[j].lim_i,.01f))return false;
#ifdef R8_TUNE
    return gains(j,true);
#else
    r.axis[j].ki=BENCH_KI;
    return write_f(j,0x7020,BENCH_KI,false);
#endif
}
#include "dual_run.inc"
