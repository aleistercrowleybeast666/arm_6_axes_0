#ifndef CASCADE_TRIAL_H
#define CASCADE_TRIAL_H
#include "single_axis.h"
#include "cascade_pid.h"
typedef enum {CT_CLOSED,CT_DISABLED,CT_ENABLING,CT_RUNNING,CT_DONE,CT_TRIPPED,CT_CONFIGURING} CascadeTrialState;
typedef struct {
 SingleAxisConfig mechanics;
 float max_torque_nm,torque_slew_nm_s;
 bool motor_watchdog_verified, torque_mode_verified;
} CascadeTrialConfig;
typedef struct {
 SingleAxisIo io;CascadeTrialConfig config[AXIS_COUNT];CyberGearState feedback[AXIS_COUNT];
 bool reference[AXIS_COUNT],open,velocity_mode; bool mode_pending,mode_confirmed; uint32_t mode_request_ms,mode_permit;unsigned axis,field;
 CascadePidGains gains[AXIS_COUNT][2];CascadePid position_pid,velocity_pid;
 CascadeTrialState state;ArmResult result;
 uint32_t session[4],last_permit,start_ms,last_feedback_ms,last_service_ms,last_link_ms,duration_ms;
 int target_tenths;float start_rad,target_rad,reference_rad,desired_velocity,torque_nm;
} CascadeTrial;
void CascadeTrial_Init(CascadeTrial*,SingleAxisIo);
ArmResult CascadeTrial_Configure(CascadeTrial*,unsigned,const CascadeTrialConfig*);
ArmResult CascadeTrial_Reference(CascadeTrial*,unsigned,float,uint32_t);
void CascadeTrial_Open(CascadeTrial*,unsigned,const uint32_t[4],uint32_t);
void CascadeTrial_Close(CascadeTrial*);
void CascadeTrial_Stop(CascadeTrial*,ArmResult);
ArmResult CascadeTrial_Start(CascadeTrial*,const uint32_t[4],uint32_t,uint32_t,bool);
ArmResult CascadeTrial_Feedback(CascadeTrial*,const CanFrame*);
void CascadeTrial_Step(CascadeTrial*,uint32_t,bool);
#endif
