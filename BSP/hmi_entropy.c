#include "hmi_entropy.h"
#include "hmi_config.h"
#if ARM_ENABLE_DGUS_HMI
#include "stm32f4xx_hal.h"
/* STM32F407 RM0090 RNG: DRDY-gated reads, clock/seed error flags; no pseudo-RNG fallback.
 * PLL48CLK is shared with SDIO. Do not alter PLL or reset another peripheral here. */
bool HmiEntropy_Hardware(void *context,uint32_t words[4])
{
    (void)context;
    static bool initialized,failed,have_previous;
    static uint32_t previous;
    if(!words || failed)return false;
    if(!(RCC->CR&RCC_CR_PLLRDY))return false;
    if(!initialized)
    {
        RCC->AHB2ENR|=RCC_AHB2ENR_RNGEN;(void)RCC->AHB2ENR;
        RNG->CR=RNG_CR_RNGEN;initialized=true;
    }
    /* First value is used only by the continuous comparison test and discarded. */
    unsigned out=0;uint32_t started=HAL_GetTick();
    for(unsigned budget=0;budget<200000U && out<4;budget++)
    {
        uint32_t status=RNG->SR;
        if(status&(RNG_SR_CECS|RNG_SR_SECS|RNG_SR_CEIS|RNG_SR_SEIS))
        {failed=true;RNG->CR=0;return false;}
        if(status&RNG_SR_DRDY)
        {
            uint32_t v=RNG->DR;
            if(RNG->SR&(RNG_SR_CECS|RNG_SR_SECS|RNG_SR_CEIS|RNG_SR_SEIS))
            {failed=true;RNG->CR=0;return false;}
            if(have_previous && v==previous){failed=true;RNG->CR=0;return false;}
            bool emit=have_previous;previous=v;have_previous=true;
            if(emit)words[out++]=v;
        }
        if((uint32_t)(HAL_GetTick()-started)>=10U)break;
    }
    if(out!=4){failed=true;RNG->CR=0;return false;}
    return true;
}
#else
bool HmiEntropy_Hardware(void *context,uint32_t words[4])
{(void)context;(void)words;return false;}
#endif
