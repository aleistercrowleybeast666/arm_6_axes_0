#ifndef ARM_HMI_DEVELOPER_H
#define ARM_HMI_DEVELOPER_H
#include "robot_math_types.h"
/* CyberGear motion-command gains, NOT a three-term PID controller.
 * Wire maxima are encoding limits, not commissioned safe motor settings. */
#define HMI_DEV_KP_MAX 500U
#define HMI_DEV_KD_TENTHS_MAX 50U
#define HMI_DEV_ENTER 0x70U
#define HMI_DEV_EXIT 0x71U
#define HMI_DEV_AXIS_PREV 0x72U
#define HMI_DEV_AXIS_NEXT 0x73U
#define HMI_DEV_KP_DOWN 0x74U
#define HMI_DEV_KP_UP 0x75U
#define HMI_DEV_KD_DOWN 0x76U
#define HMI_DEV_KD_UP 0x77U
#define HMI_DEV_APPLY_RAM 0x78U
#define HMI_DEV_DISCARD 0x79U

typedef struct { uint16_t kp, kd_tenths; bool valid; } HmiDeveloperGains;
typedef struct {
    HmiDeveloperGains ram[AXIS_COUNT];
    uint16_t axis, kp, kd_tenths;
    uint32_t revision;
    ArmResult last_result;
    bool active, dirty;
} HmiDeveloper;
/* Volatile staging only. No CAN, motor enable, persistent write or live tuning. */
void HmiDeveloper_Init(HmiDeveloper *dev);
/* Invalidate on disconnect, STOP, fault, disabled -> enabled, or leaving idle.
 * Retains explicitly applied RAM candidates, discards uncommitted edits. */
void HmiDeveloper_Invalidate(HmiDeveloper *dev);
bool HmiDeveloper_IsAction(uint16_t action);
/* Caller MUST authenticate a fresh action using secure0301 before calling.
 * disabled means actual robot DISABLED, idle means no pending/running operation.
 * No telemetry/health is inferred from these booleans. */
ArmResult HmiDeveloper_Handle(HmiDeveloper *dev, uint16_t action, bool disabled, bool idle);
/* Pure validation helper for future numeric-entry integration; no state write. */
bool HmiDeveloper_ValidGains(float kp, float kd);
#endif
