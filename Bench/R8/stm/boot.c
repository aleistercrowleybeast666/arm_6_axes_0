// No UART, flash writer or network in this stage. Verify BOTH slots on reset.
#include "platform.h"
static uint32_t version(uint32_t base) {
    const uint8_t *blob=(const uint8_t *)(base-96);
    uint32_t n=read32(blob+80);
    if(n>36864u-96 || n<64 || image_verify(blob,n+96,base,0))return 0;
    if(!vector_ok(blob,n+96,base))return 0;
    return read32(blob+72);
}
void main_entry(void){
    uint32_t a=version(SLOT_A),b=version(SLOT_B);
    if(!a&&!b){OBS[0]=0xbad81000;for(;;){}}
    uint32_t base=b>a?SLOT_B:SLOT_A;
    SCB->VTOR=base;
    __DSB(); __ISB();
    __asm volatile("msr msp, %0\n cpsie i\n bx %1"::"r"(*(uint32_t*)base),"r"(*(uint32_t*)(base+4)):"memory");
    __builtin_unreachable();
}
