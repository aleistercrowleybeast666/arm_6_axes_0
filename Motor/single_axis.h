#ifndef ARM_SINGLE_AXIS_H
#define ARM_SINGLE_AXIS_H
#include "cybergear_protocol.h"
#define SINGLE_AXIS_TIMEOUT_MS 100U
#define SINGLE_AXIS_TOUCH_TIMEOUT_MS 500U
#define SINGLE_AXIS_CONFIG_PROOFS 0x7FU /* ID,zero,direction,ratio,limits,mode/current/torque, safe-enable behavior verified */
typedef struct {
 uint8_t motor_id,host_id,backend; /* backend 1 = CyberGear only */ CyberGearProfile profile; uint32_t proofs,revision;
 int sign; float zero_motor_rad,motor_per_joint;
 float lower_rad,upper_rad,velocity_rad_s,acceleration_rad_s2,max_tracking_rad;
 float kp,kd,max_temperature_c;
} SingleAxisConfig;
typedef struct {
 ArmResult (*arm)(void*); ArmResult (*send)(void*,const CanFrame*,size_t); void (*revoke)(void*); void *context;
 bool permitted; /* Compile/runtime output gate; false in UI_ONLY. */
} SingleAxisIo;
typedef enum { SA_CLOSED,SA_DISABLED,SA_ENABLING,SA_HOLDING,SA_MOVING,SA_TRIPPED } SingleAxisMode;
typedef struct {
 bool reference_confirmed[AXIS_COUNT]; /* RAM-only, explicit current-session operator reference. */
 SingleAxisConfig config[AXIS_COUNT]; CyberGearState feedback[AXIS_COUNT]; SingleAxisIo io;
 SingleAxisMode mode; unsigned axis; uint32_t session[4],last_permit,last_touch_ms,last_step_ms,enable_ms;
 float target_rad,active_target_rad,command_rad,command_velocity,start_rad,duration_s,elapsed_s;
 uint32_t last_sample_nonce;
 uint16_t draft; bool draft_valid,open; ArmResult result;
} SingleAxis;
void SingleAxis_Init(SingleAxis*,SingleAxisIo);
bool SingleAxis_ValidConfig(const SingleAxisConfig*);
ArmResult SingleAxis_Configure(SingleAxis*,unsigned,const SingleAxisConfig*);
ArmResult SingleAxis_ConfirmReference(SingleAxis*,unsigned,float zero_motor_rad,uint32_t now);
ArmResult SingleAxis_Open(SingleAxis*,unsigned,const uint32_t session[4],uint32_t now);
void SingleAxis_Touch(SingleAxis*,const uint32_t session[4],uint32_t now);
void SingleAxis_Stop(SingleAxis*,ArmResult reason);
void SingleAxis_Close(SingleAxis*);
ArmResult SingleAxis_Draft(SingleAxis*,float normalized);
ArmResult SingleAxis_Arm(SingleAxis*,const uint32_t session[4],uint32_t permit,uint32_t now,bool exclusive);
ArmResult SingleAxis_Run(SingleAxis*,const uint32_t session[4],uint32_t permit,uint32_t now,bool exclusive);
ArmResult SingleAxis_StreamTarget(SingleAxis*,const uint32_t session[4],uint32_t nonce,uint16_t value,uint32_t now);
ArmResult SingleAxis_Feedback(SingleAxis*,const CanFrame*);
void SingleAxis_Step(SingleAxis*,uint32_t now,bool exclusive);
#endif
