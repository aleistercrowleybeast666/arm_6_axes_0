#ifndef CURRENT_PID_TRIAL_H
#define CURRENT_PID_TRIAL_H
#include "cybergear_protocol.h"
#include "cascade_pid.h"
#define CPT_FEEDBACK_MS 100U
#define CPT_PARAM_MS 200U
#define CPT_PREPARE_MS 2000U
#define CPT_READY_MS 120000U /* Human-only disabled setup window; never extends power time. */
#define CPT_POWER_MS 3000U
#define CPT_MAX_RUN_MS 2000U
#define CPT_MAX_SPEED 0.1f
#define CPT_MAX_CURRENT 0.5f
#define CPT_MAX_ACCEL 0.25f
#define CPT_MAX_WINDOW 0.175f
#define CPT_MAX_TRAVEL 0.1f
typedef enum { CPT_IDLE,CPT_PREPARING,CPT_READY,CPT_ENABLING,CPT_VERIFYING,CPT_HOLDING,CPT_RUNNING,CPT_STOPPING,CPT_DONE,CPT_TRIPPED,CPT_SETTLING } CurrentPidTrialMode;
typedef struct {uint8_t motor_id,host_id;CyberGearProfile profile;float current_a,max_speed,acceleration,lower_delta,upper_delta,max_temperature;bool isolated_supported_confirmed;bool persistent_enable;float current_slew_a_s;CascadePidGains position_gains,velocity_gains;} CurrentPidTrialConfig;
typedef struct {ArmResult(*arm)(void*);ArmResult(*send)(void*,const CanFrame*,size_t);void(*revoke)(void*);void*context;bool permitted;} CurrentPidTrialIo;
typedef struct {
 CurrentPidTrialIo io;CurrentPidTrialConfig config;CurrentPidTrialMode mode;ArmResult result;CurrentPidTrialMode stop_from;ArmResult stop_reason;CyberGearState feedback;
 uint32_t session,last_nonce,stage_ms,start_ms,last_step_ms,power_ms,run_ms,duration_ms;
 uint32_t feedback_seq,stop_feedback_seq,arm_feedback_seq,last_stop_poll,settle_feedback_seq;
 uint8_t setup_stage;bool pending,param_ok,reference_confirmed,ever_enabled,stop_confirmed,fault_latched;
 float reference_rad,start_rad,target_speed,command_current,max_travel;
 float target_position,position_reference,desired_velocity;bool velocity_mode;
 CascadePid position_pid,velocity_pid;
 uint32_t control_feedback_seq,control_feedback_tick,iq_request_ms,iq_rx_ms,last_current_tx;
 bool iq_pending,iq_valid;float measured_iq_a;
} CurrentPidTrial;
void CurrentPidTrial_Init(CurrentPidTrial*,CurrentPidTrialIo);
bool CurrentPidTrial_ValidConfig(const CurrentPidTrialConfig*);
ArmResult CurrentPidTrial_Prepare(CurrentPidTrial*,const CurrentPidTrialConfig*,uint32_t session,uint32_t nonce,uint32_t now,bool exclusive);
/* Explicit human confirmation of physical clearance around current raw motor position.
 Not a mechanical zero or persistent calibration. */
ArmResult CurrentPidTrial_ConfirmReference(CurrentPidTrial*,uint32_t session,uint32_t nonce,uint32_t now);
ArmResult CurrentPidTrial_Arm(CurrentPidTrial*,uint32_t session,uint32_t nonce,uint32_t now,bool exclusive);
ArmResult CurrentPidTrial_Run(CurrentPidTrial*,uint32_t session,uint32_t nonce,bool velocity_mode,float target,uint32_t duration_ms,float travel,uint32_t now,bool exclusive);
ArmResult CurrentPidTrial_Receive(CurrentPidTrial*,const CanFrame*);
ArmResult CurrentPidTrial_SetGains(CurrentPidTrial*,uint32_t session,uint32_t nonce,const CascadePidGains*position,const CascadePidGains*velocity,uint32_t now);
bool CurrentPidTrial_CurrentFresh(const CurrentPidTrial*,uint32_t now);
void CurrentPidTrial_Step(CurrentPidTrial*,uint32_t now,bool exclusive);
void CurrentPidTrial_Stop(CurrentPidTrial*,ArmResult reason,uint32_t now);
/* persistent_enable keeps zero-current HOLDING enabled between bounded commands.
 * It is NOT position holding. SETTLING requires fresh low-speed feedback within
 * 200 ms; loss of feedback, faults and local boundary violations disable.
 * Serialized single owner required. IO.send must allow selected-ID zero current
 and Type4 after revoke; wrapper releases its transport lease only after stop
 confirmation/timeout. No hardware stop guarantee on lost CAN. */
#endif
