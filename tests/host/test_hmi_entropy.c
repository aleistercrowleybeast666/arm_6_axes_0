#include "hmi_entropy.h"
#include "stm32f4xx_hal.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
FakeRcc fake_rcc;
FakeRng fake_rng;
static uint32_t tick;
static bool duplicate;
uint32_t HAL_GetTick(void)
{
    if(!duplicate)fake_rng.DR+=0x10201U;
    return tick++;
}
int main(int argc,char **argv)
{
    assert(argc==2);const char *mode=argv[1];
    fake_rcc.CR=RCC_CR_PLLRDY;fake_rng.SR=RNG_SR_DRDY;fake_rng.DR=0xAABBCCDD;
    tick=UINT32_MAX-3U;
    if(!strcmp(mode,"clock"))fake_rcc.CR=0;
    else if(!strcmp(mode,"seed"))fake_rng.SR|=RNG_SR_SEIS;
    else if(!strcmp(mode,"clock_error"))fake_rng.SR|=RNG_SR_CECS;
    else if(!strcmp(mode,"timeout"))fake_rng.SR=0;
    else if(!strcmp(mode,"duplicate"))duplicate=true;
    uint32_t out[4]={0};bool ok=HmiEntropy_Hardware(0,out);
    bool normal=!strcmp(mode,"normal");assert(ok==normal);
    if(normal)
    {
        for(unsigned i=1;i<4;i++)assert(out[i]!=out[i-1]);
        uint32_t previous=out[3];assert(HmiEntropy_Hardware(0,out));assert(out[0]!=previous);
    }
    else if(strcmp(mode,"clock"))
    {
        fake_rng.SR=RNG_SR_DRDY;duplicate=false;
        assert(!HmiEntropy_Hardware(0,out));assert(fake_rng.CR==0); /* sticky failure, no synthetic fallback */
    }
    printf("STM32F407 RNG register fixture %s PASS (no hardware access)\n",mode);return 0;
}
