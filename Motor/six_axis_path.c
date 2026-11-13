#include "six_axis_path.h"
#include <math.h>
#include <string.h>
static bool terminal(SixAxisPathMode m){return m==SAP_IDLE||m==SAP_DONE||m==SAP_FAULT;}
bool SixAxisPath_Active(const SixAxisPath*s){return s&&!terminal(s->mode);}
void SixAxisPath_Init(SixAxisPath*s,SixAxisPathIo io){if(s){memset(s,0,sizeof(*s));s->io=io;}}
bool SixAxisPath_ValidConfig(const SixAxisPathConfig*c){
 if(!c||!c->commissioned||c->host_id>127||!c->model_id)return false;
 if(!isfinite(c->start_tolerance_rad)||c->start_tolerance_rad<=0||c->start_tolerance_rad>0.05f||!isfinite(c->following_error_rad)||c->following_error_rad<=0||c->following_error_rad>0.2f||!isfinite(c->max_temperature_c)||c->max_temperature_c<=0||c->max_temperature_c>60)return false;
 for(unsigned i=0;i<AXIS_COUNT;i++){
  const SixAxisPathAxisConfig*a=&c->axis[i];float range=CyberGear_GetPositionRange(a->profile);
  if(!a->commissioned||!CyberGear_IsValidId(a->motor_id)||a->motor_id==c->host_id||(a->sign!=1&&a->sign!=-1)||!isfinite(range))return false;
  const float v[]={a->zero_rad,a->lower_rad,a->upper_rad,a->max_speed_rad_s,a->max_accel_rad_s2,a->current_limit_a};for(unsigned k=0;k<sizeof(v)/sizeof(v[0]);k++)if(!isfinite(v[k]))return false;
  if(a->lower_rad>=a->upper_rad||a->max_speed_rad_s<=0||a->max_speed_rad_s>0.5f||a->max_accel_rad_s2<=0||a->max_accel_rad_s2>5||a->current_limit_a<=0||a->current_limit_a>0.5f)return false;
  if(fabsf(a->zero_rad+a->sign*a->lower_rad)>=range||fabsf(a->zero_rad+a->sign*a->upper_rad)>=range)return false;
  for(unsigned j=0;j<i;j++)if(c->axis[j].motor_id==a->motor_id)return false;
 }
 return true;
}
ArmResult SixAxisPath_Configure(SixAxisPath*s,const SixAxisPathConfig*c){if(!s||!SixAxisPath_ValidConfig(c))return ARM_INVALID_ARGUMENT;if(SixAxisPath_Active(s))return ARM_NOT_READY;s->config=*c;s->configured=true;return ARM_OK;}
static ArmResult disables(SixAxisPath*s){CanFrame f[AXIS_COUNT];for(unsigned i=0;i<AXIS_COUNT;i++){ArmResult r=CyberGear_EncodeSimple(s->config.axis[i].motor_id,s->config.host_id,CG_DISABLE,&f[i]);if(r!=ARM_OK)return r;}return s->io.send(s->io.context,f,AXIS_COUNT);}
static float joint(const SixAxisPath*s,unsigned i){return s->config.axis[i].sign*(s->feedback[i].position_rad-s->config.axis[i].zero_rad);}
static ArmResult health(const SixAxisPath*s,uint32_t now,bool enabled){
 for(unsigned i=0;i<AXIS_COUNT;i++){const CyberGearState*f=&s->feedback[i];const SixAxisPathAxisConfig*a=&s->config.axis[i];
  if(!f->online||(uint32_t)(now-f->last_rx_tick)>=SAP_FEEDBACK_MS)return ARM_TIMEOUT;
  if(f->fault||s->fault_latched||!isfinite(f->position_rad)||!isfinite(f->velocity_rad_s)||!isfinite(f->temperature_c)||f->temperature_c>=s->config.max_temperature_c)return ARM_FAULT;
  if(f->enabled!=enabled)return ARM_NOT_READY;
  float q=joint(s,i);if(q<a->lower_rad||q>a->upper_rad||fabsf(f->velocity_rad_s)>a->max_speed_rad_s*1.5f+0.02f)return ARM_OUT_OF_LIMIT;
 }
 return ARM_OK;
}
void SixAxisPath_Stop(SixAxisPath*s,ArmResult reason,uint32_t now){
 if(!s||terminal(s->mode))return;
 if(s->mode==SAP_STOPPING)return;
 s->stop_from=s->mode;s->stop_reason=s->result=reason;s->mode=SAP_STOPPING;s->phase_ms=s->last_refresh_ms=now;s->pending=false;s->stop_confirmed=false;
 memcpy(s->boundary_seq,s->seq,sizeof(s->seq));
 if(!s->io.revoke||!s->io.send||!s->io.permitted){s->result=ARM_OUTPUT_DISABLED;s->mode=SAP_FAULT;return;}
 s->io.revoke(s->io.context);if(disables(s)!=ARM_OK)s->result=ARM_BUS_ERROR;
}
ArmResult SixAxisPath_Start(SixAxisPath*s,const TrackSample*samples,const TrackHeader*h,uint32_t now,bool exclusive){
 if(!s||!samples||!h)return ARM_INVALID_ARGUMENT;
 if(!exclusive||SixAxisPath_Active(s))return ARM_NOT_READY;
 if(!s->configured||!SixAxisPath_ValidConfig(&s->config))return ARM_NOT_CONFIGURED;
 if(!s->io.permitted||!s->io.arm||!s->io.revoke||!s->io.send)return ARM_OUTPUT_DISABLED;
 if(h->model_id!=s->config.model_id)return ARM_NOT_CONFIGURED;
 RobotLimits l;RobotMotionLimits m;for(unsigned i=0;i<AXIS_COUNT;i++){const SixAxisPathAxisConfig*a=&s->config.axis[i];l.lower_rad.q[i]=a->lower_rad;l.upper_rad.q[i]=a->upper_rad;m.velocity_rad_s.q[i]=a->max_speed_rad_s;m.acceleration_rad_s2.q[i]=a->max_accel_rad_s2;}
 if(TrackPlayer_Validate(samples,h,&l,&m)!=TRACK_OK)return ARM_OUT_OF_LIMIT;
 /* Re-verify canonical sample CRC even when storage already checked it. */
 uint32_t crc=UINT32_MAX;for(unsigned i=0;i<h->count;i++){uint8_t b[TRACK_SAMPLE_BYTES];TrackFormat_EncodeSample(&samples[i],b);crc=TrackCrc_Update(crc,b,sizeof b);}if((crc^UINT32_MAX)!=h->payload_crc)return ARM_INVALID_ARGUMENT;
 s->run_ms=s->last_tx_ms=0;
 s->samples=samples;s->header=*h;s->mode=SAP_PREPARING;s->result=ARM_OK;s->stop_reason=ARM_OK;s->stop_from=SAP_IDLE;
 s->start_ms=s->phase_ms=s->last_step_ms=s->last_refresh_ms=now;s->setup_axis=s->setup_param=0;s->pending=s->param_ok=s->stop_confirmed=s->fault_latched=false;
 memset(s->feedback,0,sizeof s->feedback);memset(s->seq,0,sizeof s->seq);memset(&s->target,0,sizeof s->target);
 s->io.revoke(s->io.context);ArmResult r=disables(s);if(r!=ARM_OK)SixAxisPath_Stop(s,r,now);return r;
}
static CyberGearParameter parameter(unsigned n){const CyberGearParameter p[]={CG_PARAM_RUN_MODE,CG_PARAM_VELOCITY_LIMIT,CG_PARAM_CURRENT_LIMIT,CG_PARAM_POSITION};return p[n];}
static float expected(const SixAxisPath*s){const SixAxisPathAxisConfig*a=&s->config.axis[s->setup_axis];switch(s->setup_param){case 0:return CG_MODE_POSITION;case 1:return a->max_speed_rad_s;case 2:return a->current_limit_a;default:return s->initial_motor_rad[s->setup_axis];}}
static ArmResult setup(SixAxisPath*s,uint32_t now){
 CanFrame f[2];const SixAxisPathAxisConfig*a=&s->config.axis[s->setup_axis];CyberGearParameter p=parameter(s->setup_param);
 ArmResult r=CyberGear_EncodeParameter(a->motor_id,s->config.host_id,p,expected(s),&f[0]);if(r!=ARM_OK)return r;
 memset(&f[1],0,sizeof f[1]);f[1].extended=true;f[1].dlc=8;f[1].ext_id=((uint32_t)CG_READ_PARAM<<24)|((uint32_t)s->config.host_id<<8)|a->motor_id;f[1].data[0]=(uint8_t)p;f[1].data[1]=(uint8_t)((unsigned)p>>8);
 s->param_ms=now;s->pending=true;s->param_ok=false;
 return s->io.send(s->io.context,s->mode==SAP_VERIFYING?&f[1]:f,s->mode==SAP_VERIFYING?1:2);
}
ArmResult SixAxisPath_Receive(SixAxisPath*s,const CanFrame*f){
 if(!s||!f)return ARM_INVALID_ARGUMENT;
 if(!SixAxisPath_Active(s))return ARM_NOT_READY;
 if(!f->extended||f->remote||f->dlc!=8||f->ext_id>0x1fffffffU)return ARM_INVALID_ARGUMENT;
 unsigned motor=(f->ext_id>>8)&255U;unsigned axis=AXIS_COUNT;for(unsigned i=0;i<AXIS_COUNT;i++)if(s->config.axis[i].motor_id==motor){axis=i;break;}
 if(axis==AXIS_COUNT||(uint8_t)f->ext_id!=s->config.host_id)return ARM_INVALID_ARGUMENT;
 if((f->ext_id>>24)==CG_FAULT_FEEDBACK){s->fault_latched=true;return ARM_FAULT;}
 CyberGearState v;if(CyberGear_DecodeFeedback(f,(uint8_t)motor,s->config.host_id,s->config.axis[axis].profile,&v)==ARM_OK){
  if((uint32_t)(f->tick-s->start_ms)>0x7fffffffU||(s->seq[axis]&&(uint32_t)(f->tick-s->feedback[axis].last_rx_tick)>0x7fffffffU))return ARM_NOT_READY;
  s->feedback[axis]=v;s->seq[axis]++;if(v.fault)s->fault_latched=true;return ARM_OK;
 }
 if((s->mode!=SAP_PREPARING&&s->mode!=SAP_VERIFYING)||!s->pending||axis!=s->setup_axis)return ARM_NOT_READY;
 unsigned index=f->data[0]|((unsigned)f->data[1]<<8);
 if((f->ext_id>>24)!=CG_READ_PARAM||index!=(unsigned)parameter(s->setup_param)||f->data[2]||f->data[3]||(uint32_t)(f->tick-s->param_ms)>=SAP_PARAM_MS)return ARM_INVALID_ARGUMENT;
 float got;if(s->setup_param==0)got=f->data[4];else {uint32_t bits=0;for(unsigned i=0;i<4;i++)bits|=(uint32_t)f->data[4+i]<<(8*i);memcpy(&got,&bits,4);}
 if(!isfinite(got)||fabsf(got-expected(s))>0.00001f){SixAxisPath_Stop(s,ARM_NOT_CONFIGURED,f->tick);return ARM_NOT_CONFIGURED;}
 s->param_ok=true;return ARM_OK;
}
static ArmResult positions(SixAxisPath*s){CanFrame f[AXIS_COUNT];for(unsigned i=0;i<AXIS_COUNT;i++){const SixAxisPathAxisConfig*a=&s->config.axis[i];float raw=a->zero_rad+a->sign*s->target.q.q[i];ArmResult r=CyberGear_EncodeParameter(a->motor_id,s->config.host_id,CG_PARAM_POSITION,raw,&f[i]);if(r!=ARM_OK)return r;}return s->io.send(s->io.context,f,AXIS_COUNT);}
static ArmResult enable(SixAxisPath*s,uint32_t now){
 s->io.revoke(s->io.context);ArmResult r=s->io.arm(s->io.context);if(r!=ARM_OK)return r;
 CanFrame f[AXIS_COUNT*2];for(unsigned i=0;i<AXIS_COUNT;i++){r=CyberGear_EncodeSimple(s->config.axis[i].motor_id,s->config.host_id,CG_ENABLE,&f[2*i]);if(r!=ARM_OK)return r;r=CyberGear_EncodeParameter(s->config.axis[i].motor_id,s->config.host_id,CG_PARAM_POSITION,s->initial_motor_rad[i],&f[2*i+1]);if(r!=ARM_OK)return r;}
 s->mode=SAP_ENABLING;s->phase_ms=s->last_refresh_ms=now;memcpy(s->boundary_seq,s->seq,sizeof s->seq);return s->io.send(s->io.context,f,AXIS_COUNT*2);
}
void SixAxisPath_Step(SixAxisPath*s,uint32_t now,bool exclusive){
 if(!s||!SixAxisPath_Active(s))return;
 if(s->mode==SAP_STOPPING){
  bool all=true;for(unsigned i=0;i<AXIS_COUNT;i++){const CyberGearState*f=&s->feedback[i];all&=s->seq[i]!=s->boundary_seq[i]&&(uint32_t)(f->last_rx_tick-s->phase_ms)>0U&&(uint32_t)(f->last_rx_tick-s->phase_ms)<0x80000000U&&f->online&&(uint32_t)(now-f->last_rx_tick)<SAP_FEEDBACK_MS&&!f->enabled&&fabsf(f->velocity_rad_s)<0.02f;}
  if(all){s->stop_confirmed=true;s->mode=s->result==ARM_OK?SAP_DONE:SAP_FAULT;return;}
  if((uint32_t)(now-s->phase_ms)>=SAP_STOP_MS){s->result=ARM_TIMEOUT;s->mode=SAP_FAULT;return;}
  if((uint32_t)(now-s->last_refresh_ms)>=50U){s->last_refresh_ms=now;if(disables(s)!=ARM_OK)s->result=ARM_BUS_ERROR;}return;
 }
 if(!exclusive||s->fault_latched){SixAxisPath_Stop(s,s->fault_latched?ARM_FAULT:ARM_NOT_READY,now);return;}
 uint32_t elapsed=now-s->last_step_ms;s->last_step_ms=now;if(elapsed>50U){SixAxisPath_Stop(s,ARM_TIMEOUT,now);return;}
 if(s->mode==SAP_PREPARING){
  if((uint32_t)(now-s->start_ms)>=SAP_PREPARE_MS){SixAxisPath_Stop(s,ARM_TIMEOUT,now);return;}
  if((uint32_t)(now-s->last_refresh_ms)>=50U){s->last_refresh_ms=now;ArmResult r=disables(s);if(r!=ARM_OK){SixAxisPath_Stop(s,r,now);return;}}
  ArmResult hr=health(s,now,false);if(hr!=ARM_OK){if(hr==ARM_TIMEOUT&&!s->pending&&!s->setup_axis&&!s->setup_param)return;SixAxisPath_Stop(s,hr,now);return;}
  for(unsigned i=0;i<AXIS_COUNT;i++)if(fabsf(s->feedback[i].velocity_rad_s)>0.02f){SixAxisPath_Stop(s,ARM_NOT_READY,now);return;}
  if(!s->pending&&!s->setup_axis&&!s->setup_param){
   TrackFormat_ToJoint(&s->samples[0],&s->target.q);
   for(unsigned i=0;i<AXIS_COUNT;i++){if(fabsf(joint(s,i)-s->target.q.q[i])>s->config.start_tolerance_rad){SixAxisPath_Stop(s,ARM_OUT_OF_LIMIT,now);return;}s->initial_motor_rad[i]=s->feedback[i].position_rad;s->target.q.q[i]=joint(s,i);}
   ArmResult r=setup(s,now);if(r!=ARM_OK)SixAxisPath_Stop(s,r,now);return;
  }
 }
 if(s->mode==SAP_PREPARING||s->mode==SAP_VERIFYING){
  for(unsigned i=0;i<AXIS_COUNT;i++)if(fabsf(s->feedback[i].position_rad-s->initial_motor_rad[i])>s->config.start_tolerance_rad){SixAxisPath_Stop(s,ARM_OUT_OF_LIMIT,now);return;}
  if(s->mode==SAP_VERIFYING){ArmResult hr=health(s,now,true);if(hr!=ARM_OK){SixAxisPath_Stop(s,hr,now);return;}if((uint32_t)(now-s->last_refresh_ms)>=20U){s->last_refresh_ms=now;ArmResult r=positions(s);if(r!=ARM_OK){SixAxisPath_Stop(s,r,now);return;}}}
  if(s->pending&&!s->param_ok){if((uint32_t)(now-s->param_ms)>=SAP_PARAM_MS)SixAxisPath_Stop(s,ARM_TIMEOUT,now);return;}
  if(s->param_ok){s->pending=s->param_ok=false;if(++s->setup_param>=4){s->setup_param=0;++s->setup_axis;}
   if(s->setup_axis>=AXIS_COUNT){if(s->mode==SAP_PREPARING){ArmResult r=enable(s,now);if(r!=ARM_OK)SixAxisPath_Stop(s,r,now);}else{s->mode=SAP_RUNNING;s->run_ms=s->last_tx_ms=now;}return;}
   ArmResult r=setup(s,now);if(r!=ARM_OK)SixAxisPath_Stop(s,r,now);
  }return;
 }
 if(s->mode==SAP_ENABLING){
  bool all=true;for(unsigned i=0;i<AXIS_COUNT;i++)all&=s->seq[i]!=s->boundary_seq[i]&&s->feedback[i].enabled;
  if(all){ArmResult hr=health(s,now,true);if(hr!=ARM_OK){SixAxisPath_Stop(s,hr,now);return;}s->mode=SAP_VERIFYING;s->setup_axis=s->setup_param=0;ArmResult r=setup(s,now);if(r!=ARM_OK)SixAxisPath_Stop(s,r,now);return;}
  if((uint32_t)(now-s->phase_ms)>=SAP_PARAM_MS){SixAxisPath_Stop(s,ARM_TIMEOUT,now);return;}return;
 }
 ArmResult hr=health(s,now,true);if(hr!=ARM_OK){SixAxisPath_Stop(s,hr,now);return;}
 for(unsigned i=0;i<AXIS_COUNT;i++)if(fabsf(joint(s,i)-s->target.q.q[i])>s->config.following_error_rad){SixAxisPath_Stop(s,ARM_OUT_OF_LIMIT,now);return;}
 if(s->mode==SAP_RUNNING){float t=(now-s->run_ms)*.001f;if(TrackPlayer_Sample(s->samples,&s->header,t,&s->target)!=TRACK_OK){SixAxisPath_Stop(s,ARM_INVALID_ARGUMENT,now);return;}
  if(t>=(s->header.count-1)*s->header.period_us*.000001f){s->mode=SAP_SETTLING;s->phase_ms=now;memcpy(s->boundary_seq,s->seq,sizeof s->seq);s->last_tx_ms=now;ArmResult r=positions(s);if(r!=ARM_OK)SixAxisPath_Stop(s,r,now);return;}
 }
 if(s->mode==SAP_SETTLING){bool done=true;for(unsigned i=0;i<AXIS_COUNT;i++)done&=s->seq[i]!=s->boundary_seq[i]&&fabsf(joint(s,i)-s->target.q.q[i])<=s->config.start_tolerance_rad&&fabsf(s->feedback[i].velocity_rad_s)<=0.02f;
  if(done){SixAxisPath_Stop(s,ARM_OK,now);return;}if((uint32_t)(now-s->phase_ms)>=SAP_SETTLE_MS){SixAxisPath_Stop(s,ARM_TIMEOUT,now);return;}}
 if((uint32_t)(now-s->last_tx_ms)>=5U){s->last_tx_ms=now;ArmResult r=positions(s);if(r!=ARM_OK)SixAxisPath_Stop(s,r,now);}
}
