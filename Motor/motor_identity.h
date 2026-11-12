#ifndef MOTOR_IDENTITY_H
#define MOTOR_IDENTITY_H
#include "cybergear_protocol.h"
#define MOTOR_IDENTITY_WINDOW_MS 100U
#define MOTOR_IDENTITY_CONFIRM_MS 60000U
typedef enum { MI_IDLE,MI_STOP_OLD,MI_READ_OLD,MI_CHECK_NEW,MI_AWAIT_CONFIRM,
 MI_CONFIRM_STOP,MI_VERIFY_NEW,MI_VERIFY_OLD,MI_DONE,MI_REJECTED,MI_UNKNOWN } MotorIdentityState;
typedef struct { ArmResult (*send)(void*,const CanFrame*);void *context; } MotorIdentityIo;
typedef struct {
 MotorIdentityIo io;MotorIdentityState state;ArmResult result;
 uint8_t old_id,new_id,host_id,uid[8];
 uint32_t session[4],nonce,last_nonce,phase_ms,last_step_ms;
 MotorIdentityState failure_phase;
 uint32_t failure_age_ms,failure_gap_ms;
 bool uid_seen,reply_seen,write_attempted,stop_seen;
} MotorIdentity;
/* Physical single-device isolation is mandatory, not inferred from replies.
   Prepare sends STOP and can remove holding torque: support the load. Confirm sends another STOP before the one ID write. Caller must exclude other clients. Transport clears TX/mailboxes, not necessarily old RX.
   Type0 has fixed destination FE and no host/session/nonce echo; timestamp checks
   cannot prove CAN replay resistance or absence of silent duplicate-ID devices.
   Same-millisecond replies are accepted; coarse RX ticks cannot distinguish
   an old queued frame within the same millisecond.
   MI_UNKNOWN is latched: do not reinitialize automatically or retry a write. */
void MotorIdentity_Init(MotorIdentity*,MotorIdentityIo);
ArmResult MotorIdentity_Prepare(MotorIdentity*,uint8_t old_id,uint8_t new_id,
 uint8_t host_id,const uint32_t session[4],uint32_t nonce,bool isolated,uint32_t now);
ArmResult MotorIdentity_Confirm(MotorIdentity*,const uint8_t uid[8],
 const uint32_t session[4],uint32_t nonce,bool isolated,uint32_t now);
ArmResult MotorIdentity_Receive(MotorIdentity*,const CanFrame*);
void MotorIdentity_Step(MotorIdentity*,uint32_t now);
/* Cancelling after the write leaves UNKNOWN, never declares the old ID restored. */
void MotorIdentity_Cancel(MotorIdentity*);
#endif
