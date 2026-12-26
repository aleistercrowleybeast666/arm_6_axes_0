#ifndef __MOTEUS_BUS_H
#define __MOTEUS_BUS_H

#include "motion_program.h"

/* Arm-R9F mixed 6-axis motor bus:
 *   J1 (axis 0), J4 (axis 3), J5 (axis 4), J6 (axis 5): FDCAN1 (CyberGear, IDs 1, 4, 5, 6)
 *   The legacy interface name is shared with moteus_bus.c test fixtures.
 *   J2 (axis 1), J3 (axis 2): USART3 RS-485 4 Mbit/s (Unitree GO-M8010-6 IDs 2, 3) */
#define UNITREE_MOTOR_ID_J2 2U
#define UNITREE_MOTOR_ID_J3 3U

#define ARM_BUS_PERMIT_READ_ONLY 0
#define ARM_BUS_PERMIT_EXTERNAL_HW 1
#define ARM_BUS_PERMIT_GPIO_J3 2

MotionProgramResult MoteusBus_Init(void);
void MoteusBus_Poll(void);
bool MoteusBus_CanExecute(void);
bool MoteusBus_CanTeach(void);
void MoteusBus_EnterIdle(void);
void MoteusBus_ShutdownForOta(void);
MotionProgramIo MoteusBus_GetIo(void);

#endif
