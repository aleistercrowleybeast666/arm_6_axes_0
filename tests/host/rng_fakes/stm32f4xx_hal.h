#ifndef RNG_HOST_FAKE_HAL_H
#define RNG_HOST_FAKE_HAL_H
#include <stdint.h>
typedef struct { volatile uint32_t CR,AHB2ENR; } FakeRcc;
typedef struct { volatile uint32_t CR,SR,DR; } FakeRng;
extern FakeRcc fake_rcc;
extern FakeRng fake_rng;
#define RCC (&fake_rcc)
#define RNG (&fake_rng)
#define RCC_CR_PLLRDY (1U<<25)
#define RCC_AHB2ENR_RNGEN (1U<<6)
#define RNG_CR_RNGEN (1U<<2)
#define RNG_SR_DRDY 1U
#define RNG_SR_CECS 2U
#define RNG_SR_SECS 4U
#define RNG_SR_CEIS (1U<<5)
#define RNG_SR_SEIS (1U<<6)
uint32_t HAL_GetTick(void);
#endif
