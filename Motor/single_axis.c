#include "single_axis.h"
#include <math.h>
#include <string.h>
static bool active(const SingleAxis *s) { return s->mode==SA_ENABLING || s->mode==SA_HOLDING || s->mode==SA_MOVING; }
static bool same(const uint32_t a[4],const uint32_t b[4]) { return a && b && !memcmp(a,b,16); }
void SingleAxis_Init(SingleAxis *s,SingleAxisIo io) { if(s) { memset(s,0,sizeof(*s)); s->io=io; s->mode=SA_CLOSED; } }
bool SingleAxis_ValidConfig(const SingleAxisConfig *c) {
 if(!c || c->backend!=1 || c->proofs!=SINGLE_AXIS_CONFIG_PROOFS || !c->revision || !CyberGear_IsValidId(c->motor_id) ||
 c->host_id>0x7f || c->host_id==c->motor_id || (c->sign!=1 && c->sign!=-1)) return false;
 const float v[]={c->zero_motor_rad,c->motor_per_joint,c->lower_rad,c->upper_rad,c->velocity_rad_s,c->acceleration_rad_s2,c->max_tracking_rad,c->kp,c->kd,c->max_temperature_c};
 for(unsigned i=0;i<sizeof(v)/sizeof(v[0]);i++) if(!isfinite(v[i])) return false;
 float range=CyberGear_GetPositionRange(c->profile);
 return isfinite(range) && c->motor_per_joint>0 && c->lower_rad<c->upper_rad &&
 c->velocity_rad_s>0 && c->velocity_rad_s*c->motor_per_joint<=30 && c->acceleration_rad_s2>0 &&
 c->max_tracking_rad>0 && c->max_tracking_rad<=(c->upper_rad-c->lower_rad) &&
 c->kp>0 && c->kp<=500 && c->kd>=0 && c->kd<=5 && c->max_temperature_c>0 && c->max_temperature_c<=60 &&
 fabsf(c->zero_motor_rad+(float)c->sign*c->lower_rad*c->motor_per_joint)<=range &&
 fabsf(c->zero_motor_rad+(float)c->sign*c->upper_rad*c->motor_per_joint)<=range;
}
ArmResult SingleAxis_Configure(SingleAxis *s,unsigned axis,const SingleAxisConfig *c) {
 if(!s || axis>=AXIS_COUNT || !SingleAxis_ValidConfig(c)) return ARM_NOT_CONFIGURED;
 if(active(s) || s->open) return ARM_NOT_READY;
 for(unsigned i=0;i<AXIS_COUNT;i++) if(i!=axis && SingleAxis_ValidConfig(&s->config[i]) && s->config[i].motor_id==c->motor_id) return ARM_INVALID_ARGUMENT;
 s->reference_confirmed[axis]=false;s->config[axis]=*c; memset(&s->feedback[axis],0,sizeof(s->feedback[axis])); return ARM_OK;
}
ArmResult SingleAxis_ConfirmReference(SingleAxis *s,unsigned axis,float zero,uint32_t now) {
 if(!s || axis>=AXIS_COUNT || !isfinite(zero)) return ARM_INVALID_ARGUMENT;
 if(active(s) || (s->open && s->axis!=axis)) return ARM_NOT_READY;
 const CyberGearState *f=&s->feedback[axis];SingleAxisConfig candidate=s->config[axis];
 candidate.zero_motor_rad=zero;
 if(!SingleAxis_ValidConfig(&candidate)) return ARM_NOT_CONFIGURED;
 if(!f->online || f->enabled || f->fault || (uint32_t)(now-f->last_rx_tick)>=SINGLE_AXIS_TIMEOUT_MS) return ARM_NOT_READY;
 float q=(float)candidate.sign*(f->position_rad-zero)/candidate.motor_per_joint;
 if(!isfinite(q) || q<candidate.lower_rad || q>candidate.upper_rad) return ARM_OUT_OF_LIMIT;
 if(candidate.revision==UINT32_MAX) return ARM_NOT_READY;
 ++candidate.revision;s->config[axis]=candidate;s->reference_confirmed[axis]=true;
 return ARM_OK; /* Caller asserts a physical reference; feedback alone NEVER calls this. */
}
static float joint(const SingleAxisConfig *c,float q) { return (float)c->sign*(q-c->zero_motor_rad)/c->motor_per_joint; }
static ArmResult health(SingleAxis *s,uint32_t now,bool enabled) {
 const SingleAxisConfig *c=&s->config[s->axis]; const CyberGearState *f=&s->feedback[s->axis];
 if(!SingleAxis_ValidConfig(c) || !s->reference_confirmed[s->axis]) return ARM_NOT_CONFIGURED;
 if(!f->online || (uint32_t)(now-f->last_rx_tick)>=SINGLE_AXIS_TIMEOUT_MS) return ARM_TIMEOUT;
 if(f->fault || !isfinite(f->position_rad) || !isfinite(f->velocity_rad_s) || !isfinite(f->temperature_c) || f->temperature_c>=c->max_temperature_c) return ARM_FAULT;
 float q=joint(c,f->position_rad);
 if(q<c->lower_rad || q>c->upper_rad || fabsf(f->velocity_rad_s/c->motor_per_joint)>c->velocity_rad_s*1.5f) return ARM_OUT_OF_LIMIT;
 if(enabled && !f->enabled) return ARM_NOT_READY;
 if(!s->open || (uint32_t)(now-s->last_touch_ms)>=SINGLE_AXIS_TOUCH_TIMEOUT_MS) return ARM_TIMEOUT;
 return ARM_OK;
}
static ArmResult motion(SingleAxis *s,CanFrame *f) {
 const SingleAxisConfig *c=&s->config[s->axis];
 CyberGearCommand cmd={.position_rad=c->zero_motor_rad+(float)c->sign*s->command_rad*c->motor_per_joint,
 .velocity_rad_s=(float)c->sign*s->command_velocity*c->motor_per_joint,.kp=c->kp,.kd=c->kd};
 return CyberGear_EncodeMotion(c->motor_id,c->profile,&cmd,f);
}
void SingleAxis_Stop(SingleAxis *s,ArmResult reason) {
 if(!s) return;
 bool was_active=active(s);
 if(reason!=ARM_OK && s->axis<AXIS_COUNT) s->reference_confirmed[s->axis]=false;
 s->mode=reason==ARM_OK?SA_DISABLED:SA_TRIPPED;s->result=reason;s->draft_valid=false;s->command_velocity=0;
 if(was_active && s->io.permitted) {
  /* Drop queued motion BEFORE enqueueing the selected motor's disable. No all-axis writes. */
  if(s->io.revoke) s->io.revoke(s->io.context);
  CanFrame f; if(s->io.send && CyberGear_EncodeSimple(s->config[s->axis].motor_id,s->config[s->axis].host_id,CG_DISABLE,&f)==ARM_OK)
   (void)s->io.send(s->io.context,&f,1);
 }
}
void SingleAxis_Close(SingleAxis *s) { if(s) {if(s->open && s->axis<AXIS_COUNT)s->reference_confirmed[s->axis]=false;SingleAxis_Stop(s,ARM_OK);s->open=false;s->mode=SA_CLOSED; memset(s->session,0,16);} }
ArmResult SingleAxis_Open(SingleAxis *s,unsigned axis,const uint32_t session[4],uint32_t now) {
 if(!s || axis>=AXIS_COUNT || !session || !(session[0]|session[1]|session[2]|session[3])) return ARM_INVALID_ARGUMENT;
 SingleAxis_Close(s);s->axis=axis;memcpy(s->session,session,16);s->last_permit=0;s->last_sample_nonce=0;s->last_touch_ms=now;s->last_step_ms=now;s->open=true;s->mode=SA_DISABLED;
 s->result=SingleAxis_ValidConfig(&s->config[axis])?ARM_OK:ARM_NOT_CONFIGURED;return s->result;
}
void SingleAxis_Touch(SingleAxis *s,const uint32_t session[4],uint32_t now) { if(s && s->open && same(session,s->session)) s->last_touch_ms=now; }
ArmResult SingleAxis_Draft(SingleAxis *s,float v) {
 if(!s || !s->open || !isfinite(v) || v<0 || v>1000 || floorf(v)!=v) return ARM_INVALID_ARGUMENT;
 if(!SingleAxis_ValidConfig(&s->config[s->axis])) return ARM_NOT_CONFIGURED;
 s->draft=(uint16_t)v; const SingleAxisConfig *c=&s->config[s->axis];
 s->target_rad=c->lower_rad+(c->upper_rad-c->lower_rad)*(v/1000.0f);s->draft_valid=true;return ARM_OK;
}
static bool request(SingleAxis *s,const uint32_t session[4],uint32_t permit) {
 if(!s || !s->open || !same(s->session,session) || !permit || permit<=s->last_permit) return false;
 s->last_permit=permit;return true; /* Consume even a later rejected request. No auto retry. */
}
ArmResult SingleAxis_Arm(SingleAxis *s,const uint32_t session[4],uint32_t permit,uint32_t now,bool exclusive) {
 if(!request(s,session,permit)) return ARM_NOT_READY;
 if(!exclusive || s->mode!=SA_DISABLED) return ARM_NOT_READY;
 ArmResult r=health(s,now,false);if(r!=ARM_OK) return s->result=r;
 if(s->feedback[s->axis].enabled) return s->result=ARM_NOT_READY;
 if(!s->io.permitted || !s->io.arm || !s->io.send || !s->io.revoke) return s->result=ARM_OUTPUT_DISABLED;
 r=s->io.arm(s->io.context);if(r!=ARM_OK) return s->result=r;
 s->mode=SA_ENABLING; s->command_rad=joint(&s->config[s->axis],s->feedback[s->axis].position_rad);s->command_velocity=0;
 s->active_target_rad=s->command_rad;s->enable_ms=now;s->last_step_ms=now;
 CanFrame f[2]; r=CyberGear_EncodeSimple(s->config[s->axis].motor_id,s->config[s->axis].host_id,CG_ENABLE,&f[0]);
 if(r==ARM_OK) r=motion(s,&f[1]);
 if(r==ARM_OK) r=s->io.send(s->io.context,f,2);
 if(r!=ARM_OK) SingleAxis_Stop(s,r);
 return s->result=r;
}
ArmResult SingleAxis_Run(SingleAxis *s,const uint32_t session[4],uint32_t permit,uint32_t now,bool exclusive) {
 if(!request(s,session,permit)) return ARM_NOT_READY;
 if(!exclusive || s->mode!=SA_HOLDING || !s->draft_valid) return ARM_NOT_READY;
 ArmResult r=health(s,now,true);if(r!=ARM_OK) {SingleAxis_Stop(s,r);return r;}
 const SingleAxisConfig *c=&s->config[s->axis];
 if(!isfinite(s->target_rad) || s->target_rad<c->lower_rad || s->target_rad>c->upper_rad) {SingleAxis_Stop(s,ARM_OUT_OF_LIMIT);return ARM_OUT_OF_LIMIT;}
 s->active_target_rad=s->target_rad;s->start_rad=s->command_rad;float distance=fabsf(s->target_rad-s->start_rad);
 s->duration_s=fmaxf(1.875f*distance/c->velocity_rad_s,sqrtf(5.774f*distance/c->acceleration_rad_s2));
 s->duration_s=fmaxf(s->duration_s,0.05f);s->elapsed_s=0;s->last_step_ms=now;s->mode=SA_MOVING;s->draft_valid=false;return s->result=ARM_OK;
}
ArmResult SingleAxis_StreamTarget(SingleAxis *s,const uint32_t session[4],uint32_t nonce,uint16_t value,uint32_t now) {
 if(!s || !active(s) || !same(s->session,session) || !nonce || nonce<=s->last_sample_nonce || value>1000) return ARM_INVALID_ARGUMENT;
 s->last_sample_nonce=nonce;
 ArmResult r=SingleAxis_Draft(s,(float)value); if(r!=ARM_OK) {SingleAxis_Stop(s,r);return r;}
 s->active_target_rad=s->target_rad;s->last_touch_ms=now;
 if(s->mode==SA_HOLDING) s->mode=SA_MOVING;
 return ARM_OK;
}
ArmResult SingleAxis_Feedback(SingleAxis *s,const CanFrame *f) {
 if(!s || !f) return ARM_INVALID_ARGUMENT;
 for(unsigned i=0;i<AXIS_COUNT;i++) if(SingleAxis_ValidConfig(&s->config[i])) {
  const SingleAxisConfig *c=&s->config[i];
  if(f->extended && !f->remote && f->dlc==8 && (f->ext_id>>24)==CG_FAULT_FEEDBACK && (uint8_t)(f->ext_id>>8)==c->motor_id && (uint8_t)f->ext_id==c->host_id) {s->feedback[i].fault=0xff;s->reference_confirmed[i]=false;return ARM_FAULT;}
  CyberGearState state=s->feedback[i];ArmResult r=CyberGear_DecodeFeedback(f,c->motor_id,c->host_id,c->profile,&state);
  if(r==ARM_OK) {if(!s->feedback[i].online || (uint32_t)(state.last_rx_tick-s->feedback[i].last_rx_tick)>=SINGLE_AXIS_TIMEOUT_MS || state.fault) s->reference_confirmed[i]=false;state.fault |= s->feedback[i].fault;s->feedback[i]=state;return r;}
 }return ARM_INVALID_ARGUMENT;
}
void SingleAxis_Step(SingleAxis *s,uint32_t now,bool exclusive) {
 if(!s) return;
 for(unsigned i=0;i<AXIS_COUNT;i++) if(s->reference_confirmed[i] && (!s->feedback[i].online || (uint32_t)(now-s->feedback[i].last_rx_tick)>=SINGLE_AXIS_TIMEOUT_MS || s->feedback[i].fault)) s->reference_confirmed[i]=false;
 if(!active(s)) return;
 ArmResult r=health(s,now,s->mode!=SA_ENABLING);
 if(!exclusive || r!=ARM_OK || (uint32_t)(now-s->last_step_ms)>50U) {SingleAxis_Stop(s,!exclusive?ARM_NOT_READY:(r!=ARM_OK?r:ARM_TIMEOUT));return;}
 if(s->mode==SA_ENABLING) {
  if(s->feedback[s->axis].enabled) s->mode=SA_HOLDING;
  else if((uint32_t)(now-s->enable_ms)>=SINGLE_AXIS_TIMEOUT_MS) {SingleAxis_Stop(s,ARM_TIMEOUT);return;}
 }
 const SingleAxisConfig *c=&s->config[s->axis];
 if(fabsf(joint(c,s->feedback[s->axis].position_rad)-s->command_rad)>c->max_tracking_rad) {SingleAxis_Stop(s,ARM_OUT_OF_LIMIT);return;}
 if((uint32_t)(now-s->enable_ms)>=10000U) {SingleAxis_Stop(s,ARM_TIMEOUT);return;}
 if(s->mode==SA_MOVING || s->mode==SA_HOLDING) {
  float dt=(float)(uint32_t)(now-s->last_step_ms)*0.001f;
  float d=s->active_target_rad-s->command_rad, a=c->acceleration_rad_s2;
  float brake=fmaxf(0.0f,sqrtf(2.0f*a*fabsf(d)+0.25f*a*a*dt*dt)-0.5f*a*dt);
  float desired=copysignf(fminf(c->velocity_rad_s,brake),d);
  float dv=RobotMath_Clamp(desired-s->command_velocity,-a*dt,a*dt);
  s->command_velocity+=dv;
  float q=s->command_rad+s->command_velocity*dt;
  if(q<c->lower_rad || q>c->upper_rad) {SingleAxis_Stop(s,ARM_OUT_OF_LIMIT);return;}
  s->command_rad=q;
  if(fabsf(d)<0.0001f && fabsf(s->command_velocity)<0.0001f) s->mode=SA_HOLDING;
 }
 s->last_step_ms=now;CanFrame f;r=motion(s,&f);if(r==ARM_OK) r=s->io.send(s->io.context,&f,1);if(r!=ARM_OK) SingleAxis_Stop(s,r);
}
