#ifndef MOTOR_DISCOVERY_H
#define MOTOR_DISCOVERY_H
#include "cybergear_protocol.h"
/* Read-only commissioning subset. NOT proof of one physical device: two
   devices sharing one ID, silent devices, and IDs outside 0..127 can be missed.
   Physically isolate one motor before accepting a discovery result.
   CAN has no nonce; RX timestamps must be hardware/driver reception times.
   Driver reception timestamps provide a coarse window only; same-tick
   delayed replies cannot be distinguished. No replay-proof claim is made.
   Caller serializes mutation and excludes armed motor traffic. */
#define MOTOR_DISCOVERY_FIRST_ID 0U
#define MOTOR_DISCOVERY_LAST_ID 127U
#define MOTOR_DISCOVERY_REPLY_MS 20U
#define MOTOR_DISCOVERY_MAX_GAP_MS 100U
#define MOTOR_DISCOVERY_TOTAL_MS 10000U
typedef enum {
 MD_IDLE,MD_SCANNING,MD_UNIQUE,MD_NONE,MD_MULTIPLE,MD_FAILED
} MotorDiscoveryStatus;
typedef struct {
 ArmResult (*send)(void *context,const CanFrame *frame);
 void *context;
} MotorDiscoveryIo;
typedef struct {
 MotorDiscoveryIo io;
 MotorDiscoveryStatus status;
 ArmResult result;
 uint8_t host_id,candidate,unique_id;
 uint16_t response_ids;
 uint8_t seen[16];
 uint32_t start_ms,last_step_ms,request_ms;
 bool pending;
} MotorDiscovery;
void MotorDiscovery_Init(MotorDiscovery *d,MotorDiscoveryIo io);
ArmResult MotorDiscovery_Start(MotorDiscovery *d,uint8_t host,uint32_t now);
void MotorDiscovery_Cancel(MotorDiscovery *d);
/* Frequent service (<=100 ms), never blocks; only emits Type17 read7005. */
void MotorDiscovery_Step(MotorDiscovery *d,uint32_t now);
/* Call from same serialized task as Step; no ISR/concurrent state mutation. */
ArmResult MotorDiscovery_Receive(MotorDiscovery *d,const CanFrame *frame);
#endif
