#ifndef __MOTEUS_BUS_H
#define __MOTEUS_BUS_H

#include "motion_program.h"

MotionProgramResult MoteusBus_Init(void);
void MoteusBus_Poll(void);
bool MoteusBus_CanExecute(void);
bool MoteusBus_CanTeach(void);
MotionProgramIo MoteusBus_GetIo(void);

#endif
