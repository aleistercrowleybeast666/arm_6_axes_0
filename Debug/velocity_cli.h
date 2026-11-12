#ifndef VELOCITY_CLI_H
#define VELOCITY_CLI_H
#include "velocity_trial.h"
typedef struct {VelocityTrialIo motor;ArmResult(*begin)(uint8_t,uint8_t);void(*end)(void);uint32_t seed;} VelocityCliIo;
void VelocityCli_Init(VelocityCliIo);
bool VelocityCli_Execute(const char*,uint32_t,char*,size_t);
void VelocityCli_Step(uint32_t,bool);
void VelocityCli_Receive(const CanFrame*);
void VelocityCli_Stop(uint32_t);
#endif
