#include "cascade_trial.h"
#include <math.h>
#include <string.h>
static bool live(const CascadeTrial*s){return s->state==CT_CONFIGURING||s->state==CT_ENABLING||s->state==CT_RUNNING;}
static bool valid(const CascadeTrialConfig*c){return c&&SingleAxis_ValidConfig(&c->mechanics)&&isfinite(c->max_torque_nm)&&c->max_torque_nm>0&&c->max_torque_nm<=12&&isfinite(c->torque_slew_nm_s)&&c->torque_slew_nm_s>0&&c->torque_slew_nm_s<=120&&c->motor_watchdog_verified&&c->torque_mode_verified;}
static float qjoint(const SingleAxisConfig*c,float motor){return (float)c->sign*(motor-c->zero_motor_rad)/c->motor_per_joint;}
void CascadeTrial_Init(CascadeTrial*s,SingleAxisIo io){if(s){memset(s,0,sizeof(*s));s->io=io;s->duration_ms=1000;}}
ArmResult CascadeTrial_Configure(CascadeTrial*s,unsigned axis,const CascadeTrialConfig*c){if(!s||axis>=AXIS_COUNT||!valid(c))return ARM_NOT_CONFIGURED;if(s->open||live(s))return ARM_NOT_READY;for(unsigned i=0;i<AXIS_COUNT;i++)if(i!=axis&&valid(&s->config[i])&&s->config[i].mechanics.motor_id==c->mechanics.motor_id)return ARM_INVALID_ARGUMENT;s->config[axis]=*c;s->reference[axis]=false;return ARM_OK;}
ArmResult CascadeTrial_Reference(CascadeTrial*s,unsigned axis,float zero,uint32_t now){if(!s||axis>=AXIS_COUNT||live(s)||!isfinite(zero))return ARM_NOT_READY;CascadeTrialConfig c=s->config[axis];c.mechanics.zero_motor_rad=zero;const CyberGearState*f=&s->feedback[axis];if(!valid(&c))return ARM_NOT_CONFIGURED;if(!f->online||f->enabled||f->fault||(uint32_t)(now-f->last_rx_tick)>=30U)return ARM_NOT_READY;float q=qjoint(&c.mechanics,f->position_rad);if(!isfinite(q)||q<c.mechanics.lower_rad||q>c.mechanics.upper_rad)return ARM_OUT_OF_LIMIT;s->config[axis]=c;s->reference[axis]=true;return ARM_OK;}
void CascadeTrial_Stop(CascadeTrial*s,ArmResult reason){if(!s)return;bool active=live(s);s->mode_pending=false;s->mode_confirmed=false;s->state=reason==ARM_OK?CT_DONE:CT_TRIPPED;s->result=reason;s->torque_nm=0;s->desired_velocity=0;CascadePid_Reset(&s->position_pid);CascadePid_Reset(&s->velocity_pid);if(s->axis<AXIS_COUNT)s->reference[s->axis]=false;if(active){if(s->io.revoke)s->io.revoke(s->io.context);CanFrame f;if(s->io.permitted&&s->io.send&&CyberGear_EncodeSimple(s->config[s->axis].mechanics.motor_id,s->config[s->axis].mechanics.host_id,CG_DISABLE,&f)==ARM_OK)(void)s->io.send(s->io.context,&f,1);}}
void CascadeTrial_Close(CascadeTrial*s){if(!s)return;CascadeTrial_Stop(s,ARM_OK);if(s->axis<AXIS_COUNT)s->reference[s->axis]=false;s->open=false;s->state=CT_CLOSED;memset(s->session,0,16);}
void CascadeTrial_Open(CascadeTrial*s,unsigned axis,const uint32_t session[4],uint32_t now){if(!s||axis>=AXIS_COUNT||!session)return;CascadeTrial_Close(s);s->axis=axis;s->open=true;s->state=CT_DISABLED;s->last_link_ms=now;s->last_permit=0;s->target_tenths=0;memcpy(s->session,session,16);s->result=valid(&s->config[axis])?ARM_OK:ARM_NOT_CONFIGURED;}
static ArmResult health(CascadeTrial*s,uint32_t now,bool enabled){const CascadeTrialConfig*c=&s->config[s->axis];const CyberGearState*f=&s->feedback[s->axis];if(!valid(c)||!s->reference[s->axis])return ARM_NOT_CONFIGURED;if(!s->open||!f->online||(uint32_t)(now-f->last_rx_tick)>=30U||(uint32_t)(now-s->last_link_ms)>=500U)return ARM_TIMEOUT;if(f->fault||!isfinite(f->position_rad)||!isfinite(f->velocity_rad_s)||!isfinite(f->temperature_c)||f->temperature_c>=c->mechanics.max_temperature_c)return ARM_FAULT;float q=qjoint(&c->mechanics,f->position_rad);if(!isfinite(q)||q<c->mechanics.lower_rad||q>c->mechanics.upper_rad||fabsf(f->velocity_rad_s/c->mechanics.motor_per_joint)>c->mechanics.velocity_rad_s*1.5f)return ARM_OUT_OF_LIMIT;if(enabled&&!f->enabled)return ARM_NOT_READY;return ARM_OK;}
static ArmResult torque_frame(CascadeTrial*s,float torque,CanFrame*f){const SingleAxisConfig*c=&s->config[s->axis].mechanics;CyberGearCommand cmd={.position_rad=s->feedback[s->axis].position_rad,.torque_nm=(float)c->sign*torque,.kp=0,.kd=0};return CyberGear_EncodeMotion(c->motor_id,c->profile,&cmd,f);}
ArmResult CascadeTrial_Start(CascadeTrial*s,const uint32_t session[4],uint32_t permit,uint32_t now,bool exclusive){if(!s||s->axis>=AXIS_COUNT||!s->open||!session||memcmp(session,s->session,16)||!permit||permit<=s->last_permit)return ARM_NOT_READY;s->last_permit=permit;if(!exclusive||live(s))return s->result=ARM_NOT_READY;ArmResult r=health(s,now,false);if(r!=ARM_OK)return s->result=r;if(s->feedback[s->axis].enabled)return s->result=ARM_NOT_READY;if(!s->io.permitted||!s->io.arm||!s->io.send||!s->io.revoke)return s->result=ARM_OUTPUT_DISABLED;for(unsigned loop=0;loop<2;loop++){const CascadePidGains*g=&s->gains[s->axis][loop];if(g->kp>200||g->ki>200||g->kd>200)return s->result=ARM_OUT_OF_LIMIT;}
 if(s->target_tenths < (s->velocity_mode?-300:-1800) || s->target_tenths > (s->velocity_mode?300:1800))return s->result=ARM_OUT_OF_LIMIT;
 if(!CascadePid_ValidGains(&s->gains[s->axis][0])||!CascadePid_ValidGains(&s->gains[s->axis][1])||s->duration_ms<100||s->duration_ms>5000)return s->result=ARM_INVALID_ARGUMENT;
 const SingleAxisConfig*c=&s->config[s->axis].mechanics;float q=qjoint(c,s->feedback[s->axis].position_rad),v=(float)s->target_tenths*ROBOT_PI/1800.0f;float destination=q+(s->velocity_mode?v*(float)s->duration_ms*0.001f:v);if(!isfinite(q)||!isfinite(v)||!isfinite(destination)||(s->velocity_mode&&fabsf(v)>c->velocity_rad_s)||destination<c->lower_rad||destination>c->upper_rad)return s->result=ARM_OUT_OF_LIMIT;
 CascadePid_Reset(&s->position_pid);CascadePid_Reset(&s->velocity_pid);s->start_rad=q;s->target_rad=destination;s->reference_rad=q;s->desired_velocity=0;s->torque_nm=0;s->start_ms=now;s->last_service_ms=now;s->last_feedback_ms=s->feedback[s->axis].last_rx_tick;
 s->io.revoke(s->io.context);r=s->io.arm(s->io.context);if(r!=ARM_OK)return s->result=r;s->state=CT_CONFIGURING;s->mode_pending=true;s->mode_confirmed=false;s->mode_request_ms=now;s->mode_permit=permit;CanFrame f[2];r=CyberGear_EncodeParameter(c->motor_id,c->host_id,CG_PARAM_RUN_MODE,0,&f[0]);memset(&f[1],0,sizeof(f[1]));f[1].extended=true;f[1].dlc=8;f[1].data[0]=0x05;f[1].data[1]=0x70;if(r==ARM_OK)r=CyberGear_EncodeId(CG_READ_PARAM,(uint16_t)c->host_id<<8,c->motor_id,&f[1].ext_id);if(r==ARM_OK)r=s->io.send(s->io.context,f,2);if(r!=ARM_OK)CascadeTrial_Stop(s,r);return s->result=r;}
ArmResult CascadeTrial_Feedback(CascadeTrial*s,const CanFrame*f){if(!s||!f)return ARM_INVALID_ARGUMENT;
/* CAN parameter replies have no nonce. Pending state/permit and RX timestamp
   reject stale queued replies, but are NOT cryptographic replay protection. */
if(s->state==CT_CONFIGURING&&s->mode_pending&&s->axis<AXIS_COUNT){
 const SingleAxisConfig*c=&s->config[s->axis].mechanics;
 uint32_t expected=((uint32_t)CG_READ_PARAM<<24)|((uint32_t)c->motor_id<<8)|c->host_id;
 if(f->extended&&!f->remote&&f->ext_id==expected){
  uint32_t age=(uint32_t)(f->tick-s->mode_request_ms);
  if(!age||age>=100U||s->mode_permit!=s->last_permit)return ARM_NOT_READY;
  /* run_mode is uint8; only byte4 is its value, not padding bytes5..7. */
  if(f->dlc!=8||f->data[0]!=0x05||f->data[1]!=0x70||f->data[2]||f->data[3]||f->data[4]){
   CascadeTrial_Stop(s,ARM_NOT_READY);return ARM_NOT_READY;
  }
  s->mode_pending=false;s->mode_confirmed=true;return ARM_OK;
 }
}
for(unsigned i=0;i<AXIS_COUNT;i++)if(valid(&s->config[i])){const SingleAxisConfig*c=&s->config[i].mechanics;CyberGearState x=s->feedback[i];ArmResult r=CyberGear_DecodeFeedback(f,c->motor_id,c->host_id,c->profile,&x);if(r==ARM_OK){if(x.fault||(!s->feedback[i].online)||(uint32_t)(x.last_rx_tick-s->feedback[i].last_rx_tick)>=30U)s->reference[i]=false;s->feedback[i]=x;return r;}if(f->extended&&!f->remote&&f->dlc==8&&(f->ext_id>>24)==CG_FAULT_FEEDBACK&&(uint8_t)(f->ext_id>>8)==c->motor_id&&(uint8_t)f->ext_id==c->host_id){s->feedback[i].fault=0xff;s->reference[i]=false;return ARM_FAULT;}}
return ARM_INVALID_ARGUMENT;}
void CascadeTrial_Step(CascadeTrial*s,uint32_t now,bool exclusive){if(!s||!live(s))return;if(s->axis>=AXIS_COUNT){s->state=CT_TRIPPED;s->result=ARM_INVALID_ARGUMENT;if(s->io.revoke)s->io.revoke(s->io.context);return;}if(!s->io.permitted){CascadeTrial_Stop(s,ARM_OUTPUT_DISABLED);return;}/* Deadline is checked even without a new feedback sample. */if(s->state!=CT_CONFIGURING&&(uint32_t)(now-s->start_ms)>=s->duration_ms){CascadeTrial_Stop(s,ARM_OK);return;}ArmResult r=health(s,now,s->state==CT_RUNNING);if(!exclusive||r!=ARM_OK||(uint32_t)(now-s->last_service_ms)>20U){CascadeTrial_Stop(s,!exclusive?ARM_NOT_READY:r!=ARM_OK?r:ARM_TIMEOUT);return;}s->last_service_ms=now;const CyberGearState*f=&s->feedback[s->axis];
if(s->state==CT_CONFIGURING){
 if(s->mode_permit!=s->last_permit){CascadeTrial_Stop(s,ARM_NOT_READY);return;}
 if((uint32_t)(now-s->mode_request_ms)>=100U){CascadeTrial_Stop(s,ARM_TIMEOUT);return;}
 if(f->enabled){CascadeTrial_Stop(s,ARM_NOT_READY);return;}
 if(!s->mode_confirmed)return;
 CanFrame enable[2];const SingleAxisConfig*c=&s->config[s->axis].mechanics;
 r=CyberGear_EncodeSimple(c->motor_id,c->host_id,CG_ENABLE,&enable[0]);
 if(r==ARM_OK)r=torque_frame(s,0,&enable[1]);
 if(r==ARM_OK)r=s->io.send(s->io.context,enable,2);
 if(r!=ARM_OK){CascadeTrial_Stop(s,r);return;}
 /* User duration begins when enable is dispatched, not configuration time. */
 s->state=CT_ENABLING;s->start_ms=now;s->last_feedback_ms=f->last_rx_tick;return;
}
if(s->state==CT_ENABLING){if(!f->enabled){if((uint32_t)(now-s->start_ms)>=100U)CascadeTrial_Stop(s,ARM_TIMEOUT);return;}s->state=CT_RUNNING;}if(f->last_rx_tick==s->last_feedback_ms)return;float dt=(float)(uint32_t)(f->last_rx_tick-s->last_feedback_ms)*0.001f;s->last_feedback_ms=f->last_rx_tick;if(!(dt>0&&dt<=0.03f)){CascadeTrial_Stop(s,ARM_TIMEOUT);return;}
 const CascadeTrialConfig*c=&s->config[s->axis];const SingleAxisConfig*m=&c->mechanics;float q=qjoint(m,f->position_rad),v=(float)m->sign*f->velocity_rad_s/m->motor_per_joint;
 float wanted=0;if(s->velocity_mode)wanted=(float)s->target_tenths*ROBOT_PI/1800.0f;else{float advance=RobotMath_Clamp(s->target_rad-s->reference_rad,-m->velocity_rad_s*dt,m->velocity_rad_s*dt);s->reference_rad+=advance;if(fabsf(s->reference_rad-q)>m->max_tracking_rad){CascadeTrial_Stop(s,ARM_OUT_OF_LIMIT);return;}if(!CascadePid_Step(&s->position_pid,&s->gains[s->axis][0],s->reference_rad,q,dt,m->velocity_rad_s,m->velocity_rad_s,0.02f,&wanted)){CascadeTrial_Stop(s,ARM_INVALID_ARGUMENT);return;}}
 s->desired_velocity+=RobotMath_Clamp(wanted-s->desired_velocity,-m->acceleration_rad_s2*dt,m->acceleration_rad_s2*dt);
 if(!s->velocity_mode && s->gains[s->axis][0].ki>0)s->position_pid.integral=RobotMath_Clamp(s->position_pid.integral+s->desired_velocity-wanted,-m->velocity_rad_s,m->velocity_rad_s);
 /* Stop before the boundary using measured speed and an explicit braking margin. */
 float margin=v*v/(2*m->acceleration_rad_s2)+fabsf(v)*0.03f+0.002f;if(!isfinite(margin)||!isfinite(q)||!isfinite(v)||(s->desired_velocity>0&&m->upper_rad-q<=0.002f)||(s->desired_velocity<0&&q-m->lower_rad<=0.002f)||(v>0&&m->upper_rad-q<=margin)||(v<0&&q-m->lower_rad<=margin)){CascadeTrial_Stop(s,ARM_OUT_OF_LIMIT);return;}
 float torque;if(!CascadePid_Step(&s->velocity_pid,&s->gains[s->axis][1],s->desired_velocity,v,dt,c->max_torque_nm,c->max_torque_nm,0.02f,&torque)){CascadeTrial_Stop(s,ARM_INVALID_ARGUMENT);return;}s->torque_nm+=RobotMath_Clamp(torque-s->torque_nm,-c->torque_slew_nm_s*dt,c->torque_slew_nm_s*dt);if(s->gains[s->axis][1].ki>0)s->velocity_pid.integral=RobotMath_Clamp(s->velocity_pid.integral+s->torque_nm-torque,-c->max_torque_nm,c->max_torque_nm);CanFrame out;r=torque_frame(s,s->torque_nm,&out);if(r==ARM_OK)r=s->io.send(s->io.context,&out,1);if(r!=ARM_OK)CascadeTrial_Stop(s,r);
}
