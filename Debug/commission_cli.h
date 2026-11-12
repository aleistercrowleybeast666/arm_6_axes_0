#ifndef COMMISSION_CLI_H
#define COMMISSION_CLI_H
#include "motor_discovery.h"
void CommissionCli_Init(MotorDiscoveryIo io);
bool CommissionCli_Execute(const char*,uint32_t,char*,size_t);
void CommissionCli_Step(uint32_t,bool);
void CommissionCli_Receive(const CanFrame*);
void CommissionCli_Cancel(void);
bool CommissionCli_IsFireWater(void);
void CommissionCli_Unwatch(void);
void CommissionCli_SetPidStream(bool on);
bool CommissionCli_PidStream(void);
bool CommissionCli_Poll(uint32_t now,char*,size_t);
#endif
