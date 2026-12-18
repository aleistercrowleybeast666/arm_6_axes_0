#pragma once
#include "stm32g474xx.h"
#include <stdbool.h>
#include <string.h>
#include <stdint.h>
#define SLOT_A 0x08008800u
#define SLOT_B 0x08040800u
#define OBS ((volatile uint32_t *)0x20017f00u)
#define CLOCK 16000000u
#define MSP 0x20017e00u
static inline uint32_t read32(const void *p) {
    uint32_t n;
    memcpy(&n,p,4);
    return n;
}
int image_verify(const uint8_t *blob, uint32_t bytes, uint32_t target, uint32_t current);
void main_entry(void);
static inline bool vector_ok(const uint8_t *blob,uint32_t bytes,uint32_t base){
    uint32_t pc=read32(blob+100);
    return read32(blob+96)==0x20018000u && (pc&1u) && pc>base && pc<base+bytes-96;
}
