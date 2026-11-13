#ifndef __CAN_TRANSPORT_H
#define __CAN_TRANSPORT_H
#include "can_frame.h"
#include "robot_math_types.h"
ArmResult CanTransport_Init(void);
ArmResult CanTransport_Submit(const CanFrame *frames, size_t count);
ArmResult CanTransport_ReadMode(const CanFrame *frame); /* Exact Type17 read7005 only, requires unarmed. */
ArmResult CanTransport_CommissionBegin(uint8_t motor,uint8_t host);
ArmResult CanTransport_CommissionArm(void);
ArmResult CanTransport_PidBegin(uint8_t motor,uint8_t host);
ArmResult CanTransport_CommissionSubmit(const CanFrame *frame);
void CanTransport_CommissionEnd(void);
bool CanTransport_CommissionOwned(void);
ArmResult CanTransport_IdentityBegin(uint8_t old_id,uint8_t new_id,uint8_t host);
ArmResult CanTransport_IdentitySubmit(const CanFrame*);
void CanTransport_IdentityEnd(void);
bool CanTransport_IdentityOwned(void);
ArmResult CanTransport_PathBegin(const uint8_t ids[6],uint8_t host);
ArmResult CanTransport_PathArm(void);
ArmResult CanTransport_PathSubmit(const CanFrame*,size_t count);
void CanTransport_PathEnd(void);
bool CanTransport_PathOwned(void);
void CanTransport_RevokeOutput(void);
ArmResult CanTransport_ArmOutput(void);
void CanTransport_Pump(uint32_t now_ms);
bool CanTransport_HasFault(void);
bool CanTransport_IsArmed(void);
#endif
