#ifndef HMI_CASCADE_H
#define HMI_CASCADE_H
#include "cascade_trial.h"
#include "hmi_dgus.h"
#include "pid_cli.h"
void HmiCascade_Init(void);
void HmiCascade_Snapshot(PidCliSnapshot*);
void HmiCascade_Bind(uint32_t context[24]);
uint32_t HmiCascade_Controls(bool settings);
void HmiCascade_Open(unsigned,const uint32_t[4],uint32_t);
void HmiCascade_Close(void);
void HmiCascade_Get(CascadeTrial*);
ArmResult HmiCascade_Configure(unsigned,const CascadeTrialConfig*);
ArmResult HmiCascade_Reference(unsigned,float,uint32_t);
ArmResult HmiCascade_Handle(uint16_t,bool,const uint32_t[4],uint32_t,uint32_t,bool);
void HmiCascade_Feedback(const CanFrame*);
void HmiCascade_Tick(uint32_t,bool);
void HmiCascade_Link(HmiDgus*,bool);
#endif
