#ifndef VELOCITY_TRIAL_H
#define VELOCITY_TRIAL_H
#include "cybergear_protocol.h"
#define VT_FEEDBACK_MS 100U
#define VT_PARAM_MS 200U
#define VT_PREPARE_MS 2000U
#define VT_POWER_MS 3000U
#define VT_MAX_RUN_MS 2000U
#define VT_MAX_SPEED 0.1f
#define VT_MAX_CURRENT 0.5f
#define VT_MAX_ACCEL 0.25f
#define VT_MAX_WINDOW 0.175f
#define VT_MAX_TRAVEL 0.1f
typedef enum { VT_IDLE,VT_PREPARING,VT_READY,VT_ENABLING,VT_VERIFYING,VT_HOLDING,VT_RUNNING,VT_STOPPING,VT_DONE,VT_TRIPPED } VelocityTrialMode;
typedef struct {uint8_t motor_id,host_id;CyberGearProfile profile;float current_a,max_speed,acceleration,lower_delta,upper_delta,max_temperature;bool isolated_supported_confirmed;} VelocityTrialConfig;
typedef struct {ArmResult(*arm)(void*);ArmResult(*send)(void*,const CanFrame*,size_t);void(*revoke)(void*);void*context;bool permitted;} VelocityTrialIo;
typedef struct {
 VelocityTrialIo io;VelocityTrialConfig config;VelocityTrialMode mode;ArmResult result;CyberGearState feedback;
 uint32_t session,last_nonce,stage_ms,start_ms,last_step_ms,power_ms,run_ms,duration_ms;
 uint32_t feedback_seq,stop_feedback_seq,arm_feedback_seq,last_stop_poll;
 uint8_t setup_stage;bool pending,param_ok,reference_confirmed,ever_enabled,stop_confirmed,fault_latched;
 float reference_rad,start_rad,target_speed,command_speed,max_travel;
} VelocityTrial;
void VelocityTrial_Init(VelocityTrial*,VelocityTrialIo);
bool VelocityTrial_ValidConfig(const VelocityTrialConfig*);
ArmResult VelocityTrial_Prepare(VelocityTrial*,const VelocityTrialConfig*,uint32_t session,uint32_t nonce,uint32_t now,bool exclusive);
/* Explicit human confirmation of physical clearance around current raw motor position.
 Not a mechanical zero or persistent calibration. */
ArmResult VelocityTrial_ConfirmReference(VelocityTrial*,uint32_t session,uint32_t nonce,uint32_t now);
ArmResult VelocityTrial_Arm(VelocityTrial*,uint32_t session,uint32_t nonce,uint32_t now,bool exclusive);
ArmResult VelocityTrial_Run(VelocityTrial*,uint32_t session,uint32_t nonce,float speed,uint32_t duration_ms,float travel,uint32_t now,bool exclusive);
ArmResult VelocityTrial_Receive(VelocityTrial*,const CanFrame*);
void VelocityTrial_Step(VelocityTrial*,uint32_t now,bool exclusive);
void VelocityTrial_Stop(VelocityTrial*,ArmResult reason,uint32_t now);
/* Serialized single owner required. IO.send must allow selected-ID zero speed
 and Type4 after revoke; wrapper releases its transport lease only after stop
 confirmation/timeout. No hardware stop guarantee on lost CAN. */
#endif
