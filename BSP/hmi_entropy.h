#ifndef ARM_HMI_ENTROPY_H
#define ARM_HMI_ENTROPY_H
#include <stdint.h>
#include <stdbool.h>
bool HmiEntropy_Hardware(void *context,uint32_t words[4]);
#endif
