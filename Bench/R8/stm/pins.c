/* R8 STM32G474RE package test backend. No CAN initialization, output modes or automatic pulses. */
#include "moteus_bus.h"
#include "stm32g4xx_hal.h"
#include <string.h>
#include <stdint.h>
static GPIO_TypeDef *const port[4]={GPIOA,GPIOB,GPIOC,GPIOD};
// PA2/3 UART, PA11/12 CAN, PA13/14 SWD, PB8 BOOT0 excluded.
static const uint16_t free_pins[4]={0x87f3,0xfeff,0xffff,0x0004};
static const uint16_t sense[4]={0x9ff3,0xffff,0xffff,0x0004};
static uint32_t masks[4];
static uint8_t list[42];
static unsigned count;
static uint32_t round_no, page, last;
static uint16_t pattern;
static bool init_ok;
static uint64_t allowed;
typedef struct {
    uint64_t follow[42];
    uint64_t low, high, coded_error, seen_low, seen_high;
    uint16_t own[42];
    uint32_t flag;
} Report;
static Report record;
_Static_assert(sizeof(Report)<=480,"wire size");

bool MoteusBus_CanExecute(void){return false;}
bool MoteusBus_CanTeach(void){return false;}
void MoteusBus_Poll(void){}
MotionProgramIo MoteusBus_GetIo(void){return (MotionProgramIo){.get_tick_ms=HAL_GetTick};}
MotionProgramResult MoteusBus_Init(void){
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();
    __HAL_RCC_PWR_CLK_ENABLE();
    count=0;allowed=0;
    for(unsigned i=0;i<4;i++){
        masks[i]=0;
        for(unsigned b=0;b<16;b++){
            if(sense[i]&(1u<<b))masks[i]|=3u<<(2*b);
            if(free_pins[i]&(1u<<b)){
                if(count>=42)return MOTION_PROGRAM_BUS_ERROR;
                list[count++]=16*i+b;
                allowed|=1ull<<(16*i+b);
            }
        }
        // Only change dedicated test pads to floating inputs, leaving the link intact.
        port[i]->MODER&=~masks[i];
        port[i]->PUPDR&=~masks[i];
    }
    init_ok=(count==42);
    return init_ok?MOTION_PROGRAM_OK:MOTION_PROGRAM_BUS_ERROR;
}
static uint64_t read_pins(void){
    uint64_t x=0;
    for(unsigned i=0;i<4;i++)x|=(uint64_t)(port[i]->IDR&sense[i])<<(16*i);
    record.seen_high|=x;
    record.seen_low|=~x;
    return x;
}
static void pull(uint64_t active,uint64_t polarity){
    uint32_t p[4]={0};
    for(unsigned n=0;n<count;n++){
        unsigned j=list[n];
        if(active&(1ull<<j))p[j/16]|=((polarity&(1ull<<j))?1u:2u)<<(2*(j%16));
    }
    for(unsigned i=0;i<4;i++){
        port[i]->PUPDR=(port[i]->PUPDR&~masks[i])|p[i];
        if((port[i]->PUPDR&masks[i])!=p[i] || (port[i]->MODER&masks[i])) record.flag|=1;
    }
}
static void scan(void){
    memset(&record,0,sizeof record);
    ++round_no;
    uint32_t was=PWR->CR3 & PWR_CR3_UCPD_DBDIS;
    PWR->CR3|=PWR_CR3_UCPD_DBDIS;
    if(!(PWR->CR3&PWR_CR3_UCPD_DBDIS))record.flag|=2;
    pattern=(round_no&1)?0xa695u:0x5935u;
    for(unsigned k=0;k<8;k++){
        uint64_t want=(0x9au>>k)&1u?allowed:0;
        pull(allowed,want);HAL_Delay(5);
        uint64_t x=read_pins();
        if(want)record.high|=~x&allowed;
        else record.low|=x&allowed;
    }
    // Every pair gets opposite pulls in both directions and 16 extra random patterns.
    uint32_t rng=round_no*0x76413567u;
    for(unsigned k=0;k<28;k++){
        uint64_t want=0;
        for(unsigned n=0;n<count;n++){
            rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;
            bool high=k<12?(((n>>(k/2))^k)&1u):(rng&1u);
            if(high)want|=1ull<<list[n];
        }
        pull(allowed,want);HAL_Delay(4);
        record.coded_error|=(read_pins()^want)&allowed;
    }
    unsigned delay=1u+(round_no-1u)%3u;
    for(unsigned i=0;i<count;i++){
        unsigned n=round_no&1?i:count-i-1;
        uint64_t bit=1ull<<list[n],matches=allowed;
        pull(0,0);HAL_Delay(1);
        for(unsigned k=0;k<16;k++){
            bool high=(pattern>>k)&1;
            pull(bit,high?bit:0);HAL_Delay(delay);
            uint64_t x=read_pins();
            matches&=high?x:~x;
            if(x&bit)record.own[n]|=1u<<k;
        }
        record.follow[n]=matches&~bit;
    }
    pull(0,0);
    if(!was)PWR->CR3&=~PWR_CR3_UCPD_DBDIS;
}
// The diagnostic image reuses the authenticated C request to page out the report.
MotionProgramResult CyberGear_Query(uint8_t *extra,size_t *len){
    if(!init_ok)return MOTION_PROGRAM_BUS_ERROR;
    if(!page||HAL_GetTick()-last>12000u){page=0;scan();}
    uint32_t header[4]={0x394e4950u,round_no,page,pattern};
    memcpy(extra,header,sizeof header);
    memset(extra+16,0,240);
    size_t remaining=sizeof record-page*240u;
    memcpy(extra+16,(const uint8_t*)&record+page*240u,remaining<240?remaining:240);
    *len=256;
    page^=1u;last=HAL_GetTick();
    return MOTION_PROGRAM_OK;
}
