#include "current_pid_trial.h"
#include <math.h>
#include <string.h>
static bool powered(const CurrentPidTrial*s){return s->mode==CPT_ENABLING||s->mode==CPT_VERIFYING||s->mode==CPT_HOLDING||s->mode==CPT_RUNNING||s->mode==CPT_SETTLING;}
static bool fresh(const CurrentPidTrial*s,uint32_t now){return s->feedback.online&&(uint32_t)(now-s->feedback.last_rx_tick)<CPT_FEEDBACK_MS;}
static bool token(CurrentPidTrial*s,uint32_t session,uint32_t nonce){if(!s||!session||session!=s->session||!nonce||nonce<=s->last_nonce)return false;s->last_nonce=nonce;return true;}
void CurrentPidTrial_Init(CurrentPidTrial*s,CurrentPidTrialIo io){if(s){memset(s,0,sizeof(*s));s->io=io;s->mode=CPT_IDLE;}}
bool CurrentPidTrial_ValidConfig(const CurrentPidTrialConfig*c){
 if(!c||!CyberGear_IsValidId(c->motor_id)||c->host_id>127||c->host_id==c->motor_id||!isfinite(CyberGear_GetPositionRange(c->profile))||!c->isolated_supported_confirmed)return false;
 const float v[]={c->current_a,c->max_speed,c->acceleration,c->lower_delta,c->upper_delta,c->max_temperature,c->current_slew_a_s};
 for(unsigned i=0;i<sizeof(v)/sizeof(v[0]);++i)if(!isfinite(v[i]))return false;
 if(!CascadePid_ValidGains(&c->position_gains)||!CascadePid_ValidGains(&c->velocity_gains))return false;
 const float gains[]={c->position_gains.kp,c->position_gains.ki,c->position_gains.kd,c->velocity_gains.kp,c->velocity_gains.ki,c->velocity_gains.kd};
 for(unsigned i=0;i<6;++i)if(gains[i]>200.0f)return false;
 return c->current_slew_a_s>0&&c->current_slew_a_s<=1.0f&&c->current_a>0&&c->current_a<=CPT_MAX_CURRENT&&c->max_speed>0&&c->max_speed<=CPT_MAX_SPEED&&c->acceleration>0&&c->acceleration<=CPT_MAX_ACCEL&&c->lower_delta<0&&c->lower_delta>=-CPT_MAX_WINDOW&&c->upper_delta>0&&c->upper_delta<=CPT_MAX_WINDOW&&c->max_temperature>0&&c->max_temperature<=50;
}
static ArmResult send_parameter(CurrentPidTrial*s,CyberGearParameter p,float value){CanFrame f;ArmResult r=CyberGear_EncodeParameter(s->config.motor_id,s->config.host_id,p,value,&f);return r==ARM_OK?s->io.send(s->io.context,&f,1):r;}
/* Request a real Type2 through the current command; never integrate cached data.
   Called only after RUN safety/deadline checks. No retry survives Stop/revoke. */
static void refresh_current(CurrentPidTrial*s,uint32_t now){
 if(s->mode!=CPT_RUNNING||(uint32_t)(now-s->last_current_tx)<5U)return;
 s->last_current_tx=now;ArmResult r=send_parameter(s,CG_PARAM_CURRENT,s->command_current);
 if(r!=ARM_OK)CurrentPidTrial_Stop(s,r,now);
}
void CurrentPidTrial_Stop(CurrentPidTrial*s,ArmResult reason,uint32_t now){
 if(!s||s->mode==CPT_IDLE||s->mode==CPT_DONE||s->mode==CPT_TRIPPED)return;
 if(s->mode==CPT_STOPPING){if(reason!=ARM_OK)s->result=reason;return;}
 s->stop_from=s->mode;s->stop_reason=reason;
 s->reference_confirmed=false;s->pending=false;s->iq_pending=false;CascadePid_Reset(&s->position_pid);CascadePid_Reset(&s->velocity_pid);s->desired_velocity=0;s->command_current=0;s->result=reason;s->mode=CPT_STOPPING;s->stage_ms=now;s->stop_confirmed=false;s->stop_feedback_seq=s->feedback_seq;
 if(!s->io.permitted||!s->io.send||!s->io.revoke){s->mode=CPT_TRIPPED;s->result=ARM_OUTPUT_DISABLED;return;}
 s->io.revoke(s->io.context); /* Abort queued prior motion before stop traffic. */
 ArmResult a=send_parameter(s,CG_PARAM_CURRENT,0);CanFrame f;ArmResult b=CyberGear_EncodeSimple(s->config.motor_id,s->config.host_id,CG_DISABLE,&f);
 if(b==ARM_OK)b=s->io.send(s->io.context,&f,1); /* Attempt disable even if zero failed. */
 if(a!=ARM_OK||b!=ARM_OK)s->result=ARM_BUS_ERROR;
}
/* Cancel queued nonzero output before a normal finite command finishes. The
 * transport arm callback only restores permission; no motor ENABLE is emitted. */
static void settle(CurrentPidTrial*s,uint32_t now){
 s->mode=CPT_SETTLING;s->stage_ms=s->last_stop_poll=now;s->settle_feedback_seq=s->feedback_seq;
 s->desired_velocity=s->command_current=0;CascadePid_Reset(&s->position_pid);CascadePid_Reset(&s->velocity_pid);
 s->io.revoke(s->io.context);ArmResult r=s->io.arm(s->io.context);
 if(r==ARM_OK)r=send_parameter(s,CG_PARAM_CURRENT,0);
 if(r!=ARM_OK)CurrentPidTrial_Stop(s,r,now);
}
ArmResult CurrentPidTrial_Prepare(CurrentPidTrial*s,const CurrentPidTrialConfig*c,uint32_t session,uint32_t nonce,uint32_t now,bool exclusive){
 if(!s||!CurrentPidTrial_ValidConfig(c)||!session||!nonce)return ARM_INVALID_ARGUMENT;
 if(!exclusive||(s->mode!=CPT_IDLE&&s->mode!=CPT_DONE)||s->fault_latched)return ARM_NOT_READY;
 if(s->session==session&&nonce<=s->last_nonce)return ARM_NOT_READY;
 if(!s->io.permitted||!s->io.send||!s->io.revoke||!s->io.arm)return ARM_OUTPUT_DISABLED;
 s->config=*c;CascadePid_Reset(&s->position_pid);CascadePid_Reset(&s->velocity_pid);s->iq_pending=s->iq_valid=false;s->iq_request_ms=now;s->measured_iq_a=0;s->desired_velocity=0;s->command_current=0;s->session=session;s->last_nonce=nonce;s->mode=CPT_PREPARING;s->result=ARM_OK;s->stop_from=CPT_IDLE;s->stop_reason=ARM_OK;s->setup_stage=0;s->pending=false;s->param_ok=false;s->reference_confirmed=false;s->ever_enabled=false;s->stop_confirmed=false;
 memset(&s->feedback,0,sizeof(s->feedback));s->start_ms=s->stage_ms=s->last_step_ms=s->last_stop_poll=now;s->feedback_seq=0;
 CanFrame f;ArmResult r=CyberGear_EncodeSimple(c->motor_id,c->host_id,CG_DISABLE,&f);if(r==ARM_OK)r=s->io.send(s->io.context,&f,1);
 if(r!=ARM_OK){CurrentPidTrial_Stop(s,r,now);}
 return r;
}
static ArmResult health(const CurrentPidTrial*s,uint32_t now){
 if(!fresh(s,now))return ARM_TIMEOUT;
 if(s->fault_latched||s->feedback.fault||!isfinite(s->feedback.position_rad)||!isfinite(s->feedback.velocity_rad_s)||!isfinite(s->feedback.temperature_c)||s->feedback.temperature_c>=s->config.max_temperature)return ARM_FAULT;
 if(fabsf(s->feedback.velocity_rad_s)>s->config.max_speed*1.5f+0.01f)return ARM_OUT_OF_LIMIT;
 if(s->reference_confirmed){float d=s->feedback.position_rad-s->reference_rad;if(d<s->config.lower_delta||d>s->config.upper_delta)return ARM_OUT_OF_LIMIT;}
 return ARM_OK;
}
ArmResult CurrentPidTrial_ConfirmReference(CurrentPidTrial*s,uint32_t session,uint32_t nonce,uint32_t now){
 if(!token(s,session,nonce)||s->mode!=CPT_READY)return ARM_NOT_READY;
 ArmResult r=health(s,now);if(r!=ARM_OK)return r;
 if(s->feedback.enabled||fabsf(s->feedback.velocity_rad_s)>0.01f)return ARM_NOT_READY;
 float p=s->feedback.position_rad,range=CyberGear_GetPositionRange(s->config.profile);
 if(p+s->config.lower_delta<=-range||p+s->config.upper_delta>=range)return ARM_OUT_OF_LIMIT;
 s->reference_rad=p;s->reference_confirmed=true;return ARM_OK;
}
ArmResult CurrentPidTrial_Arm(CurrentPidTrial*s,uint32_t session,uint32_t nonce,uint32_t now,bool exclusive){
 if(!token(s,session,nonce)||!exclusive||s->mode!=CPT_READY||!s->reference_confirmed)return ARM_NOT_READY;
 ArmResult r=health(s,now);if(r!=ARM_OK)return r;
 if(s->feedback.enabled||fabsf(s->feedback.position_rad-s->reference_rad)>0.01f||fabsf(s->feedback.velocity_rad_s)>0.01f)return ARM_NOT_READY;
 if((uint32_t)(now-s->start_ms)>CPT_READY_MS){s->reference_confirmed=false;return ARM_TIMEOUT;}
 s->io.revoke(s->io.context); /* Discard queued disabled-state refresh STOP before Enable. */
 r=s->io.arm(s->io.context);if(r!=ARM_OK)return r;
 s->mode=CPT_ENABLING;s->power_ms=s->stage_ms=s->last_step_ms=now;s->ever_enabled=true;s->command_current=0;s->last_stop_poll=now;s->arm_feedback_seq=s->feedback_seq;
 CanFrame f;r=CyberGear_EncodeSimple(s->config.motor_id,s->config.host_id,CG_ENABLE,&f);if(r==ARM_OK)r=s->io.send(s->io.context,&f,1);
 if(r==ARM_OK)r=send_parameter(s,CG_PARAM_CURRENT,0);
 if(r!=ARM_OK){CurrentPidTrial_Stop(s,r,now);}
 return r;
}
ArmResult CurrentPidTrial_SetGains(CurrentPidTrial*s,uint32_t session,uint32_t nonce,const CascadePidGains*position,const CascadePidGains*velocity,uint32_t now){
 if(!token(s,session,nonce)||s->mode!=CPT_READY||!position||!velocity)return ARM_NOT_READY;
 ArmResult r=health(s,now);if(r!=ARM_OK||s->feedback.enabled)return r==ARM_OK?ARM_NOT_READY:r;
 CurrentPidTrialConfig c=s->config;c.position_gains=*position;c.velocity_gains=*velocity;if(!CurrentPidTrial_ValidConfig(&c))return ARM_INVALID_ARGUMENT;
 s->config=c;s->reference_confirmed=false;CascadePid_Reset(&s->position_pid);CascadePid_Reset(&s->velocity_pid);s->command_current=s->desired_velocity=0;return ARM_OK;
}
ArmResult CurrentPidTrial_Run(CurrentPidTrial*s,uint32_t session,uint32_t nonce,bool velocity_mode,float target,uint32_t duration,float travel,uint32_t now,bool exclusive){
 if(!token(s,session,nonce)||!exclusive||s->mode!=CPT_HOLDING)return ARM_NOT_READY;
 if(!isfinite(target)||!isfinite(travel)||target==0||!duration||duration>CPT_MAX_RUN_MS||travel<=0||travel>CPT_MAX_TRAVEL)return ARM_INVALID_ARGUMENT;
 if((velocity_mode&&fabsf(target)>s->config.max_speed)||(!velocity_mode&&fabsf(target)>travel))return ARM_OUT_OF_LIMIT;
 ArmResult r=health(s,now);if(r!=ARM_OK){CurrentPidTrial_Stop(s,r,now);return r;}
 if(!s->feedback.enabled)return ARM_NOT_READY;
 float d=s->feedback.position_rad-s->reference_rad;
 if((target>0&&d+travel>s->config.upper_delta)||(target<0&&d-travel<s->config.lower_delta))return ARM_OUT_OF_LIMIT;
 s->velocity_mode=velocity_mode;s->target_speed=velocity_mode?target:0;s->duration_ms=duration;s->max_travel=travel;s->start_rad=s->feedback.position_rad;s->target_position=s->start_rad+(velocity_mode?0:target);s->position_reference=s->start_rad;
 s->run_ms=s->last_step_ms=now;s->mode=CPT_RUNNING;s->desired_velocity=s->command_current=0;
 CascadePid_Reset(&s->position_pid);CascadePid_Reset(&s->velocity_pid);
 s->control_feedback_seq=s->feedback_seq;s->control_feedback_tick=0;s->last_current_tx=now; /* First new sample seeds actual RX time. */
 r=send_parameter(s,CG_PARAM_CURRENT,0);if(r!=ARM_OK)CurrentPidTrial_Stop(s,r,now);return r;
}
static CyberGearParameter parameter(unsigned stage){return stage==1?CG_PARAM_RUN_MODE:CG_PARAM_CURRENT;}
static float expected_value(const CurrentPidTrial*s){return s->setup_stage==1?3.0f:0.0f;}
bool CurrentPidTrial_CurrentFresh(const CurrentPidTrial*s,uint32_t now){return s&&s->iq_valid&&(uint32_t)(now-s->iq_rx_ms)<200U;}
static ArmResult request_iq(CurrentPidTrial*s,uint32_t now){
 if(s->iq_pending){if((uint32_t)(now-s->iq_request_ms)<200U)return ARM_OK;s->iq_pending=false;s->iq_valid=false;}
 if((uint32_t)(now-s->iq_request_ms)<100U)return ARM_OK;
 CanFrame f;memset(&f,0,sizeof(f));f.extended=true;f.dlc=8;f.ext_id=((uint32_t)CG_READ_PARAM<<24)|((uint32_t)s->config.host_id<<8)|s->config.motor_id;f.data[0]=0x1a;f.data[1]=0x70;
 ArmResult r=s->io.send(s->io.context,&f,1);if(r==ARM_OK){s->iq_pending=true;s->iq_request_ms=now;}return r;
}
ArmResult CurrentPidTrial_Receive(CurrentPidTrial*s,const CanFrame*f){
 if(!s||!f)return ARM_INVALID_ARGUMENT;
 if(s->mode==CPT_IDLE||s->mode==CPT_DONE||s->mode==CPT_TRIPPED)return ARM_NOT_READY;
 CyberGearFrameType type;uint16_t data;uint8_t dest;
 if(CyberGear_DecodeId(f->ext_id,&type,&data,&dest)!=ARM_OK)return ARM_INVALID_ARGUMENT;
 if(f->extended&&!f->remote&&f->dlc==8&&type==CG_FAULT_FEEDBACK&&(uint8_t)data==s->config.motor_id&&dest==s->config.host_id){s->fault_latched=true;return ARM_FAULT;}
 CyberGearState v;
 if(CyberGear_DecodeFeedback(f,s->config.motor_id,s->config.host_id,s->config.profile,&v)==ARM_OK){
  if((uint32_t)(f->tick-s->start_ms)>0x7fffffffU)return ARM_NOT_READY;
  if(s->feedback_seq&&(uint32_t)(v.last_rx_tick-s->feedback.last_rx_tick)>0x7fffffffU)return ARM_NOT_READY;
  ++s->feedback_seq;
  if(v.fault){s->fault_latched=true;}
  s->feedback=v;return ARM_OK;
 }
 if(s->iq_pending&&f->extended&&!f->remote&&f->dlc==8&&f->ext_id==(((uint32_t)CG_READ_PARAM<<24)|((uint32_t)s->config.motor_id<<8)|s->config.host_id)&&f->data[0]==0x1a&&f->data[1]==0x70&&!f->data[2]&&!f->data[3]&&(uint32_t)(f->tick-s->iq_request_ms)<200U){
  uint32_t bits=0;float value;for(unsigned i=0;i<4;++i)bits|=(uint32_t)f->data[i+4]<<(8U*i);memcpy(&value,&bits,4);
  if(!isfinite(value)||fabsf(value)>23.0f)return ARM_INVALID_ARGUMENT;
  s->measured_iq_a=value;s->iq_rx_ms=f->tick;s->iq_valid=true;s->iq_pending=false;return ARM_OK;
 }
 if((s->mode!=CPT_PREPARING&&s->mode!=CPT_VERIFYING)||!s->pending||s->setup_stage<1)return ARM_NOT_READY;
 uint32_t id=((uint32_t)CG_READ_PARAM<<24)|((uint32_t)s->config.motor_id<<8)|s->config.host_id;
 unsigned index=(unsigned)f->data[0]|((unsigned)f->data[1]<<8);
 if(!f->extended||f->remote||f->dlc!=8||f->ext_id!=id||index!=(unsigned)parameter(s->setup_stage)||f->data[2]||f->data[3]||(uint32_t)(f->tick-s->stage_ms)>=CPT_PARAM_MS)return ARM_INVALID_ARGUMENT;
 float got;
 if(s->setup_stage==1){/* run_mode is uint8: bytes5..7 are unspecified padding. */got=f->data[4];}
 else {uint32_t bits=0;for(unsigned i=0;i<4;++i)bits|=(uint32_t)f->data[i+4]<<(8U*i);memcpy(&got,&bits,sizeof(got));}
 if(!isfinite(got)||fabsf(got-expected_value(s))>0.00001f){CurrentPidTrial_Stop(s,ARM_NOT_CONFIGURED,f->tick);return ARM_NOT_CONFIGURED;}
 s->param_ok=true;return ARM_OK;
}
static ArmResult setup(CurrentPidTrial*s,uint32_t now){
 CanFrame f[2];CyberGearParameter p=parameter(s->setup_stage);ArmResult r=CyberGear_EncodeParameter(s->config.motor_id,s->config.host_id,p,expected_value(s),&f[0]);
 memset(&f[1],0,sizeof(f[1]));f[1].extended=true;f[1].dlc=8;f[1].ext_id=((uint32_t)CG_READ_PARAM<<24)|((uint32_t)s->config.host_id<<8)|s->config.motor_id;f[1].data[0]=(uint8_t)p;f[1].data[1]=(uint8_t)((unsigned)p>>8);
 s->stage_ms=now;s->pending=true;s->param_ok=false;if(r==ARM_OK)r=s->io.send(s->io.context,s->mode==CPT_VERIFYING?&f[1]:f,s->mode==CPT_VERIFYING?1:2);return r;
}
void CurrentPidTrial_Step(CurrentPidTrial*s,uint32_t now,bool exclusive){
 if(!s||s->mode==CPT_IDLE||s->mode==CPT_DONE||s->mode==CPT_TRIPPED)return;
 if(s->mode==CPT_STOPPING){
  if(s->fault_latched)s->result=ARM_FAULT;
  if(s->feedback_seq!=s->stop_feedback_seq&&fresh(s,now)&&(uint32_t)(s->feedback.last_rx_tick-s->stage_ms)<CPT_PARAM_MS&&!s->feedback.enabled&&fabsf(s->feedback.velocity_rad_s)<0.01f){s->stop_confirmed=true;s->mode=s->result==ARM_OK?CPT_DONE:CPT_TRIPPED;}
  else if((uint32_t)(now-s->stage_ms)>=CPT_PARAM_MS){s->result=ARM_TIMEOUT;s->mode=CPT_TRIPPED;}
  return;
 }
 if(!exclusive||s->fault_latched){CurrentPidTrial_Stop(s,s->fault_latched?ARM_FAULT:ARM_NOT_READY,now);return;}
 uint32_t dt=now-s->last_step_ms;s->last_step_ms=now;if(dt>50U){CurrentPidTrial_Stop(s,ARM_TIMEOUT,now);return;}
 if((s->mode==CPT_PREPARING||s->mode==CPT_READY)&&(uint32_t)(now-s->last_stop_poll)>=50U){
  CanFrame refresh;ArmResult rr=CyberGear_EncodeSimple(s->config.motor_id,s->config.host_id,CG_DISABLE,&refresh);
  if(rr==ARM_OK)rr=s->io.send(s->io.context,&refresh,1);
  s->last_stop_poll=now;if(rr!=ARM_OK){CurrentPidTrial_Stop(s,rr,now);return;}
 }
 if(s->mode==CPT_PREPARING||s->mode==CPT_VERIFYING){
  if(s->mode==CPT_PREPARING&&s->setup_stage>0){ArmResult hr=health(s,now);if(hr!=ARM_OK||s->feedback.enabled){CurrentPidTrial_Stop(s,hr==ARM_OK?ARM_NOT_READY:hr,now);return;}}
  if(s->mode==CPT_VERIFYING){ArmResult hr=health(s,now);if(hr!=ARM_OK||!s->feedback.enabled){CurrentPidTrial_Stop(s,hr==ARM_OK?ARM_NOT_READY:hr,now);return;}if(!s->config.persistent_enable&&(uint32_t)(now-s->power_ms)>=CPT_POWER_MS){CurrentPidTrial_Stop(s,ARM_TIMEOUT,now);return;}}
  if(s->mode==CPT_PREPARING&&(uint32_t)(now-s->start_ms)>=CPT_PREPARE_MS){CurrentPidTrial_Stop(s,ARM_TIMEOUT,now);return;}
  if(!s->setup_stage){if(fresh(s,now)&&!s->feedback.enabled&&!s->feedback.fault){s->setup_stage=1;ArmResult r=setup(s,now);if(r!=ARM_OK)CurrentPidTrial_Stop(s,r,now);}return;}
  if(s->pending&&!s->param_ok){if((uint32_t)(now-s->stage_ms)>=CPT_PARAM_MS)CurrentPidTrial_Stop(s,ARM_TIMEOUT,now);return;}
  if(s->param_ok){s->pending=false;s->param_ok=false;if(++s->setup_stage>2){s->mode=s->mode==CPT_VERIFYING?CPT_HOLDING:CPT_READY;return;}ArmResult r=setup(s,now);if(r!=ARM_OK)CurrentPidTrial_Stop(s,r,now);}return;
 }
 ArmResult r=health(s,now);if(r!=ARM_OK){CurrentPidTrial_Stop(s,r,now);return;}
 if(s->mode==CPT_READY){if(s->feedback.enabled||(uint32_t)(now-s->start_ms)>CPT_READY_MS)CurrentPidTrial_Stop(s,ARM_NOT_READY,now);return;}
 if(!s->config.persistent_enable&&powered(s)&&(uint32_t)(now-s->power_ms)>=CPT_POWER_MS){CurrentPidTrial_Stop(s,ARM_OK,now);return;}
 if(s->mode==CPT_ENABLING){
  if(s->feedback_seq!=s->arm_feedback_seq&&s->feedback.enabled&&(uint32_t)(s->feedback.last_rx_tick-s->power_ms)<CPT_PARAM_MS&&fabsf(s->feedback.velocity_rad_s)<0.01f){s->mode=CPT_VERIFYING;s->setup_stage=1;ArmResult sr=setup(s,now);if(sr!=ARM_OK)CurrentPidTrial_Stop(s,sr,now);return;}
  if((uint32_t)(now-s->power_ms)>=CPT_PARAM_MS){CurrentPidTrial_Stop(s,ARM_TIMEOUT,now);}
  return;
 }
 if(!s->feedback.enabled){CurrentPidTrial_Stop(s,ARM_NOT_READY,now);return;}
 if(s->mode==CPT_HOLDING||s->mode==CPT_RUNNING||s->mode==CPT_SETTLING){
  if(CurrentPidTrial_CurrentFresh(s,now)&&fabsf(s->measured_iq_a)>s->config.current_a+0.1f){CurrentPidTrial_Stop(s,ARM_OUT_OF_LIMIT,now);return;}
  r=request_iq(s,now);if(r!=ARM_OK){CurrentPidTrial_Stop(s,r,now);return;}
 }
 if(s->mode==CPT_SETTLING){
  /* Boundary supervision also applies while coasting at zero current. */
  float d=s->feedback.position_rad-s->reference_rad;
  float margin=fabsf(s->feedback.velocity_rad_s)*0.1f+0.002f;
  if(d-margin<=s->config.lower_delta||d+margin>=s->config.upper_delta){CurrentPidTrial_Stop(s,ARM_OUT_OF_LIMIT,now);return;}
  if((uint32_t)(now-s->stage_ms)>=CPT_PARAM_MS){CurrentPidTrial_Stop(s,ARM_TIMEOUT,now);return;}
  if(s->feedback_seq!=s->settle_feedback_seq&&fabsf(s->feedback.velocity_rad_s)<0.01f){s->mode=CPT_HOLDING;s->last_stop_poll=now;return;}
  if((uint32_t)(now-s->last_stop_poll)>=5U){s->last_stop_poll=now;r=send_parameter(s,CG_PARAM_CURRENT,0);if(r!=ARM_OK)CurrentPidTrial_Stop(s,r,now);}
  return;
 }
 if(s->mode==CPT_HOLDING){
  if(fabsf(s->feedback.velocity_rad_s)>0.01f){CurrentPidTrial_Stop(s,ARM_OUT_OF_LIMIT,now);return;}
  if((uint32_t)(now-s->last_stop_poll)>=50U){s->last_stop_poll=now;r=send_parameter(s,CG_PARAM_CURRENT,0);if(r!=ARM_OK)CurrentPidTrial_Stop(s,r,now);}
  return;
 }
 if(s->mode==CPT_RUNNING){
  if((uint32_t)(now-s->feedback.last_rx_tick)>=30U&&(uint32_t)(now-s->run_ms)>=30U){CurrentPidTrial_Stop(s,ARM_TIMEOUT,now);return;}
  float moved=fabsf(s->feedback.position_rad-s->start_rad);
  float margin=fabsf(s->feedback.velocity_rad_s)*0.1f+0.002f; /* Early stop allowance, NOT a stopping-distance guarantee. */
  float delta=s->feedback.position_rad-s->reference_rad;
  if(delta-margin<=s->config.lower_delta||delta+margin>=s->config.upper_delta){CurrentPidTrial_Stop(s,s->config.persistent_enable?ARM_OUT_OF_LIMIT:ARM_OK,now);return;}
  if((uint32_t)(now-s->run_ms)>=s->duration_ms||moved+margin>=s->max_travel){if(s->config.persistent_enable)settle(s,now);else CurrentPidTrial_Stop(s,ARM_OK,now);return;}
  if(s->feedback_seq==s->control_feedback_seq){refresh_current(s,now);return;}
  s->control_feedback_seq=s->feedback_seq;
  uint32_t tick=s->feedback.last_rx_tick;
  if(!s->control_feedback_tick){s->control_feedback_tick=tick;refresh_current(s,now);return;}
  uint32_t elapsed=tick-s->control_feedback_tick;s->control_feedback_tick=tick;
  if(!elapsed){refresh_current(s,now);return;} /* Same-tick RX does not integrate, but sampling continues. */
  if(elapsed>30U){CurrentPidTrial_Stop(s,ARM_TIMEOUT,now);return;}
  float sample_dt=(float)elapsed*0.001f,wanted=s->target_speed;
  if(!s->velocity_mode){
   s->position_reference+=RobotMath_Clamp(s->target_position-s->position_reference,-s->config.max_speed*sample_dt,s->config.max_speed*sample_dt);
   if(!CascadePid_Step(&s->position_pid,&s->config.position_gains,s->position_reference,s->feedback.position_rad,sample_dt,s->config.max_speed,s->config.max_speed,.02f,&wanted)){CurrentPidTrial_Stop(s,ARM_INVALID_ARGUMENT,now);return;}
  }
  s->desired_velocity+=RobotMath_Clamp(wanted-s->desired_velocity,-s->config.acceleration*sample_dt,s->config.acceleration*sample_dt);
  if(!s->velocity_mode&&s->config.position_gains.ki>0)s->position_pid.integral=RobotMath_Clamp(s->position_pid.integral+s->desired_velocity-wanted,-s->config.max_speed,s->config.max_speed);
  float current;
  if(!CascadePid_Step(&s->velocity_pid,&s->config.velocity_gains,s->desired_velocity,s->feedback.velocity_rad_s,sample_dt,s->config.current_a,s->config.current_a,.02f,&current)){CurrentPidTrial_Stop(s,ARM_INVALID_ARGUMENT,now);return;}
  s->command_current+=RobotMath_Clamp(current-s->command_current,-s->config.current_slew_a_s*sample_dt,s->config.current_slew_a_s*sample_dt);
  s->command_current=RobotMath_Clamp(s->command_current,-s->config.current_a,s->config.current_a);
  if(s->config.velocity_gains.ki>0)s->velocity_pid.integral=RobotMath_Clamp(s->velocity_pid.integral+s->command_current-current,-s->config.current_a,s->config.current_a);
  s->last_current_tx=now;r=send_parameter(s,CG_PARAM_CURRENT,s->command_current);if(r!=ARM_OK)CurrentPidTrial_Stop(s,r,now);
 }
}
