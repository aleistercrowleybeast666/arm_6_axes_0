#pragma once
#include "motion_program.h"
MotionProgramResult R8_Update(uint8_t op,const uint8_t* data,size_t len,uint8_t *extra,size_t *extra_len);
void R8_ResetIfInstalled(void);
