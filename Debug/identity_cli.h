#ifndef IDENTITY_CLI_H
#define IDENTITY_CLI_H
#include "motor_identity.h"
typedef struct{MotorIdentityIo motor;ArmResult(*begin)(uint8_t,uint8_t,uint8_t);void(*end)(void);uint32_t seed[4];}IdentityCliIo;
void IdentityCli_Init(IdentityCliIo);
bool IdentityCli_Execute(const char*,uint32_t,char*,size_t);
void IdentityCli_Step(uint32_t,bool);
void IdentityCli_Receive(const CanFrame*);
void IdentityCli_Cancel(void);
#endif
