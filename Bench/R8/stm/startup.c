#include "platform.h"
extern uint8_t _sbss,_ebss,_sdata,_edata,_load;
static void fault(void) {
    OBS[0]=0xfa170000;
    OBS[1]=SCB->CFSR;
    OBS[2]=SCB->HFSR;
    for(;;){}
}
void reset(void);
__attribute__((section(".vectors"))) const uintptr_t vectors[16]={
    MSP,(uintptr_t)reset,[2 ... 15]=(uintptr_t)fault
};
void reset(void) {
    __disable_irq();
    SCB->VTOR=(uint32_t)vectors;
    SCB->CPACR|=0xFu<<20;
    __DSB(); __ISB();
    if (&_load!=&_sdata) memcpy(&_sdata,&_load,(uintptr_t)&_edata-(uintptr_t)&_sdata);
    memset(&_sbss,0,(uintptr_t)&_ebss-(uintptr_t)&_sbss);
    main_entry();
    fault();
}
