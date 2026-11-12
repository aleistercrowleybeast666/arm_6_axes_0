#include "velocity_trial.h"
#include <math.h>
#include <string.h>
static bool powered(const VelocityTrial*s){return s->mode==VT_ENABLING||s->mode==VT_VERIFYING||s->mode==VT_HOLDING||s->mode==VT_RUNNING;}
static bool fresh(const VelocityTrial*s,uint32_t now){return s->feedback.online&&(uint32_t)(now-s->feedback.last_rx_tick)<VT_FEEDBACK_MS;}
static bool token(VelocityTrial*s,uint32_t session,uint32_t nonce){if(!s||!session||session!=s->session||!nonce||nonce<=s->last_nonce)return false;s->last_nonce=nonce;return true;}
void VelocityTrial_Init(VelocityTrial*s,VelocityTrialIo io){if(s){memset(s,0,sizeof(*s));s->io=io;s->mode=VT_IDLE;}}
bool VelocityTrial_ValidConfig(const VelocityTrialConfig*c){
 if(!c||!CyberGear_IsValidId(c->motor_id)||c->host_id>127||c->host_id==c->motor_id||!isfinite(CyberGear_GetPositionRange(c->profile))||!c->isolated_supported_confirmed)return false;
 const float v[]={c->current_a,c->max_speed,c->acceleration,c->lower_delta,c->upper_delta,c->max_temperature};
 for(unsigned i=0;i<sizeof(v)/sizeof(v[0]);++i)if(!isfinite(v[i]))return false;
 return c->current_a>0&&c->current_a<=VT_MAX_CURRENT&&c->max_speed>0&&c->max_speed<=VT_MAX_SPEED&&c->acceleration>0&&c->acceleration<=VT_MAX_ACCEL&&c->lower_delta<0&&c->lower_delta>=-VT_MAX_WINDOW&&c->upper_delta>0&&c->upper_delta<=VT_MAX_WINDOW&&c->max_temperature>0&&c->max_temperature<=50;
}
static ArmResult send_parameter(VelocityTrial*s,CyberGearParameter p,float value){CanFrame f;ArmResult r=CyberGear_EncodeParameter(s->config.motor_id,s->config.host_id,p,value,&f);return r==ARM_OK?s->io.send(s->io.context,&f,1):r;}
void VelocityTrial_Stop(VelocityTrial*s,ArmResult reason,uint32_t now){
 if(!s||s->mode==VT_IDLE||s->mode==VT_DONE||s->mode==VT_TRIPPED)return;
 if(s->mode==VT_STOPPING){if(reason!=ARM_OK)s->result=reason;return;}
 s->reference_confirmed=false;s->pending=false;s->command_speed=0;s->result=reason;s->mode=VT_STOPPING;s->stage_ms=now;s->stop_confirmed=false;s->stop_feedback_seq=s->feedback_seq;
 if(!s->io.permitted||!s->io.send||!s->io.revoke){s->mode=VT_TRIPPED;s->result=ARM_OUTPUT_DISABLED;return;}
 s->io.revoke(s->io.context); /* Abort queued prior motion before stop traffic. */
 ArmResult a=send_parameter(s,CG_PARAM_VELOCITY,0);CanFrame f;ArmResult b=CyberGear_EncodeSimple(s->config.motor_id,s->config.host_id,CG_DISABLE,&f);
 if(b==ARM_OK)b=s->io.send(s->io.context,&f,1); /* Attempt disable even if zero failed. */
 if(a!=ARM_OK||b!=ARM_OK)s->result=ARM_BUS_ERROR;
}
ArmResult VelocityTrial_Prepare(VelocityTrial*s,const VelocityTrialConfig*c,uint32_t session,uint32_t nonce,uint32_t now,bool exclusive){
 if(!s||!VelocityTrial_ValidConfig(c)||!session||!nonce)return ARM_INVALID_ARGUMENT;
 if(!exclusive||(s->mode!=VT_IDLE&&s->mode!=VT_DONE)||s->fault_latched)return ARM_NOT_READY;
 if(s->session==session&&nonce<=s->last_nonce)return ARM_NOT_READY;
 if(!s->io.permitted||!s->io.send||!s->io.revoke||!s->io.arm)return ARM_OUTPUT_DISABLED;
 s->config=*c;s->session=session;s->last_nonce=nonce;s->mode=VT_PREPARING;s->result=ARM_OK;s->setup_stage=0;s->pending=false;s->param_ok=false;s->reference_confirmed=false;s->ever_enabled=false;s->stop_confirmed=false;
 memset(&s->feedback,0,sizeof(s->feedback));s->start_ms=s->stage_ms=s->last_step_ms=s->last_stop_poll=now;s->feedback_seq=0;
 CanFrame f;ArmResult r=CyberGear_EncodeSimple(c->motor_id,c->host_id,CG_DISABLE,&f);if(r==ARM_OK)r=s->io.send(s->io.context,&f,1);
 if(r!=ARM_OK){VelocityTrial_Stop(s,r,now);}
 return r;
}
static ArmResult health(const VelocityTrial*s,uint32_t now){
 if(!fresh(s,now))return ARM_TIMEOUT;
 if(s->fault_latched||s->feedback.fault||!isfinite(s->feedback.position_rad)||!isfinite(s->feedback.velocity_rad_s)||!isfinite(s->feedback.temperature_c)||s->feedback.temperature_c>=s->config.max_temperature)return ARM_FAULT;
 if(fabsf(s->feedback.velocity_rad_s)>s->config.max_speed*1.5f+0.01f)return ARM_OUT_OF_LIMIT;
 if(s->reference_confirmed){float d=s->feedback.position_rad-s->reference_rad;if(d<s->config.lower_delta||d>s->config.upper_delta)return ARM_OUT_OF_LIMIT;}
 return ARM_OK;
}
ArmResult VelocityTrial_ConfirmReference(VelocityTrial*s,uint32_t session,uint32_t nonce,uint32_t now){
 if(!token(s,session,nonce)||s->mode!=VT_READY)return ARM_NOT_READY;
 ArmResult r=health(s,now);if(r!=ARM_OK)return r;
 if(s->feedback.enabled||fabsf(s->feedback.velocity_rad_s)>0.01f)return ARM_NOT_READY;
 float p=s->feedback.position_rad,range=CyberGear_GetPositionRange(s->config.profile);
 if(p+s->config.lower_delta<=-range||p+s->config.upper_delta>=range)return ARM_OUT_OF_LIMIT;
 s->reference_rad=p;s->reference_confirmed=true;return ARM_OK;
}
ArmResult VelocityTrial_Arm(VelocityTrial*s,uint32_t session,uint32_t nonce,uint32_t now,bool exclusive){
 if(!token(s,session,nonce)||!exclusive||s->mode!=VT_READY||!s->reference_confirmed)return ARM_NOT_READY;
 ArmResult r=health(s,now);if(r!=ARM_OK)return r;
 if(s->feedback.enabled||fabsf(s->feedback.position_rad-s->reference_rad)>0.01f||fabsf(s->feedback.velocity_rad_s)>0.01f)return ARM_NOT_READY;
 if((uint32_t)(now-s->start_ms)>30000U){s->reference_confirmed=false;return ARM_TIMEOUT;}
 s->io.revoke(s->io.context); /* Discard queued disabled-state refresh STOP before Enable. */
 r=s->io.arm(s->io.context);if(r!=ARM_OK)return r;
 s->mode=VT_ENABLING;s->power_ms=s->stage_ms=s->last_step_ms=now;s->ever_enabled=true;s->command_speed=0;s->last_stop_poll=now;s->arm_feedback_seq=s->feedback_seq;
 CanFrame f;r=CyberGear_EncodeSimple(s->config.motor_id,s->config.host_id,CG_ENABLE,&f);if(r==ARM_OK)r=s->io.send(s->io.context,&f,1);
 if(r==ARM_OK)r=send_parameter(s,CG_PARAM_VELOCITY,0);
 if(r!=ARM_OK){VelocityTrial_Stop(s,r,now);}
 return r;
}
ArmResult VelocityTrial_Run(VelocityTrial*s,uint32_t session,uint32_t nonce,float speed,uint32_t duration,float travel,uint32_t now,bool exclusive){
 if(!token(s,session,nonce)||!exclusive||s->mode!=VT_HOLDING)return ARM_NOT_READY;
 if(!isfinite(speed)||!isfinite(travel)||speed==0||fabsf(speed)>s->config.max_speed||!duration||duration>VT_MAX_RUN_MS||travel<=0||travel>VT_MAX_TRAVEL)return ARM_INVALID_ARGUMENT;
 ArmResult r=health(s,now);if(r!=ARM_OK){VelocityTrial_Stop(s,r,now);return r;}
 if(!s->feedback.enabled)return ARM_NOT_READY;
 float d=s->feedback.position_rad-s->reference_rad;
 if((speed>0&&d+travel>s->config.upper_delta)||(speed<0&&d-travel<s->config.lower_delta))return ARM_OUT_OF_LIMIT;
 s->target_speed=speed;s->duration_ms=duration;s->max_travel=travel;s->start_rad=s->feedback.position_rad;s->run_ms=s->last_step_ms=now;s->mode=VT_RUNNING;return ARM_OK;
}
static CyberGearParameter parameter(unsigned stage){return stage==1?CG_PARAM_RUN_MODE:stage==2?CG_PARAM_CURRENT_LIMIT:CG_PARAM_VELOCITY;}
static float expected_value(const VelocityTrial*s){return s->setup_stage==1?2.0f:s->setup_stage==2?s->config.current_a:0.0f;}
ArmResult VelocityTrial_Receive(VelocityTrial*s,const CanFrame*f){
 if(!s||!f)return ARM_INVALID_ARGUMENT;
 if(s->mode==VT_IDLE||s->mode==VT_DONE||s->mode==VT_TRIPPED)return ARM_NOT_READY;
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
 if((s->mode!=VT_PREPARING&&s->mode!=VT_VERIFYING)||!s->pending||s->setup_stage<1)return ARM_NOT_READY;
 uint32_t id=((uint32_t)CG_READ_PARAM<<24)|((uint32_t)s->config.motor_id<<8)|s->config.host_id;
 unsigned index=(unsigned)f->data[0]|((unsigned)f->data[1]<<8);
 if(!f->extended||f->remote||f->dlc!=8||f->ext_id!=id||index!=(unsigned)parameter(s->setup_stage)||f->data[2]||f->data[3]||(uint32_t)(f->tick-s->stage_ms)>=VT_PARAM_MS)return ARM_INVALID_ARGUMENT;
 float got;
 if(s->setup_stage==1){if(f->data[5]||f->data[6]||f->data[7])return ARM_INVALID_ARGUMENT;got=f->data[4];}
 else {uint32_t bits=0;for(unsigned i=0;i<4;++i)bits|=(uint32_t)f->data[i+4]<<(8U*i);memcpy(&got,&bits,sizeof(got));}
 if(!isfinite(got)||fabsf(got-expected_value(s))>0.00001f){VelocityTrial_Stop(s,ARM_NOT_CONFIGURED,f->tick);return ARM_NOT_CONFIGURED;}
 s->param_ok=true;return ARM_OK;
}
static ArmResult setup(VelocityTrial*s,uint32_t now){
 CanFrame f[2];CyberGearParameter p=parameter(s->setup_stage);ArmResult r=CyberGear_EncodeParameter(s->config.motor_id,s->config.host_id,p,expected_value(s),&f[0]);
 memset(&f[1],0,sizeof(f[1]));f[1].extended=true;f[1].dlc=8;f[1].ext_id=((uint32_t)CG_READ_PARAM<<24)|((uint32_t)s->config.host_id<<8)|s->config.motor_id;f[1].data[0]=(uint8_t)p;f[1].data[1]=(uint8_t)((unsigned)p>>8);
 s->stage_ms=now;s->pending=true;s->param_ok=false;if(r==ARM_OK)r=s->io.send(s->io.context,s->mode==VT_VERIFYING?&f[1]:f,s->mode==VT_VERIFYING?1:2);return r;
}
void VelocityTrial_Step(VelocityTrial*s,uint32_t now,bool exclusive){
 if(!s||s->mode==VT_IDLE||s->mode==VT_DONE||s->mode==VT_TRIPPED)return;
 if(s->mode==VT_STOPPING){
  if(s->fault_latched)s->result=ARM_FAULT;
  if(s->feedback_seq!=s->stop_feedback_seq&&fresh(s,now)&&(uint32_t)(s->feedback.last_rx_tick-s->stage_ms)<VT_PARAM_MS&&!s->feedback.enabled&&fabsf(s->feedback.velocity_rad_s)<0.01f){s->stop_confirmed=true;s->mode=s->result==ARM_OK?VT_DONE:VT_TRIPPED;}
  else if((uint32_t)(now-s->stage_ms)>=VT_PARAM_MS){s->result=ARM_TIMEOUT;s->mode=VT_TRIPPED;}
  return;
 }
 if(!exclusive||s->fault_latched){VelocityTrial_Stop(s,s->fault_latched?ARM_FAULT:ARM_NOT_READY,now);return;}
 uint32_t dt=now-s->last_step_ms;s->last_step_ms=now;if(dt>50U){VelocityTrial_Stop(s,ARM_TIMEOUT,now);return;}
 if((s->mode==VT_PREPARING||s->mode==VT_READY)&&(uint32_t)(now-s->last_stop_poll)>=50U){
  CanFrame refresh;ArmResult rr=CyberGear_EncodeSimple(s->config.motor_id,s->config.host_id,CG_DISABLE,&refresh);
  if(rr==ARM_OK)rr=s->io.send(s->io.context,&refresh,1);
  s->last_stop_poll=now;if(rr!=ARM_OK){VelocityTrial_Stop(s,rr,now);return;}
 }
 if(s->mode==VT_PREPARING||s->mode==VT_VERIFYING){
  if(s->mode==VT_PREPARING&&s->setup_stage>0){ArmResult hr=health(s,now);if(hr!=ARM_OK||s->feedback.enabled){VelocityTrial_Stop(s,hr==ARM_OK?ARM_NOT_READY:hr,now);return;}}
  if(s->mode==VT_VERIFYING){ArmResult hr=health(s,now);if(hr!=ARM_OK||!s->feedback.enabled){VelocityTrial_Stop(s,hr==ARM_OK?ARM_NOT_READY:hr,now);return;}if((uint32_t)(now-s->power_ms)>=VT_POWER_MS){VelocityTrial_Stop(s,ARM_TIMEOUT,now);return;}}
  if(s->mode==VT_PREPARING&&(uint32_t)(now-s->start_ms)>=VT_PREPARE_MS){VelocityTrial_Stop(s,ARM_TIMEOUT,now);return;}
  if(!s->setup_stage){if(fresh(s,now)&&!s->feedback.enabled&&!s->feedback.fault){s->setup_stage=1;ArmResult r=setup(s,now);if(r!=ARM_OK)VelocityTrial_Stop(s,r,now);}return;}
  if(s->pending&&!s->param_ok){if((uint32_t)(now-s->stage_ms)>=VT_PARAM_MS)VelocityTrial_Stop(s,ARM_TIMEOUT,now);return;}
  if(s->param_ok){s->pending=false;s->param_ok=false;if(++s->setup_stage>3){s->mode=s->mode==VT_VERIFYING?VT_HOLDING:VT_READY;return;}ArmResult r=setup(s,now);if(r!=ARM_OK)VelocityTrial_Stop(s,r,now);}return;
 }
 ArmResult r=health(s,now);if(r!=ARM_OK){VelocityTrial_Stop(s,r,now);return;}
 if(s->mode==VT_READY){if(s->feedback.enabled||(uint32_t)(now-s->start_ms)>30000U)VelocityTrial_Stop(s,ARM_NOT_READY,now);return;}
 if(powered(s)&&(uint32_t)(now-s->power_ms)>=VT_POWER_MS){VelocityTrial_Stop(s,ARM_OK,now);return;}
 if(s->mode==VT_ENABLING){
  if(s->feedback_seq!=s->arm_feedback_seq&&s->feedback.enabled&&(uint32_t)(s->feedback.last_rx_tick-s->power_ms)<VT_PARAM_MS&&fabsf(s->feedback.velocity_rad_s)<0.01f){s->mode=VT_VERIFYING;s->setup_stage=1;ArmResult sr=setup(s,now);if(sr!=ARM_OK)VelocityTrial_Stop(s,sr,now);return;}
  if((uint32_t)(now-s->power_ms)>=VT_PARAM_MS){VelocityTrial_Stop(s,ARM_TIMEOUT,now);}
  return;
 }
 if(!s->feedback.enabled){VelocityTrial_Stop(s,ARM_NOT_READY,now);return;}
 if(s->mode==VT_HOLDING){
  if(fabsf(s->feedback.velocity_rad_s)>0.01f){VelocityTrial_Stop(s,ARM_OUT_OF_LIMIT,now);return;}
  if((uint32_t)(now-s->last_stop_poll)>=50U){s->last_stop_poll=now;r=send_parameter(s,CG_PARAM_VELOCITY,0);if(r!=ARM_OK)VelocityTrial_Stop(s,r,now);}
  return;
 }
 if(s->mode==VT_RUNNING){
  float moved=fabsf(s->feedback.position_rad-s->start_rad);
  float margin=fabsf(s->feedback.velocity_rad_s)*0.1f+0.002f; /* Early stop allowance, NOT a stopping-distance guarantee. */
  float delta=s->feedback.position_rad-s->reference_rad;
  if((uint32_t)(now-s->run_ms)>=s->duration_ms||moved+margin>=s->max_travel||delta-margin<=s->config.lower_delta||delta+margin>=s->config.upper_delta){VelocityTrial_Stop(s,ARM_OK,now);return;}
  float step=s->config.acceleration*(float)dt/1000.0f,d=s->target_speed-s->command_speed;
  if(d>step)d=step;else if(d< -step)d=-step;s->command_speed+=d;
  r=send_parameter(s,CG_PARAM_VELOCITY,s->command_speed);if(r!=ARM_OK)VelocityTrial_Stop(s,r,now);
 }
}
