#include "cascade_trial.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static unsigned sent,arms,revokes;static CanFrame frames[16];
static ArmResult arm(void*x){(void)x;arms++;return ARM_OK;}
static void revoke(void*x){(void)x;revokes++;}
static ArmResult send(void*x,const CanFrame*f,size_t n){(void)x;assert(n<=16);memcpy(frames,f,n*sizeof(*f));sent+=(unsigned)n;return ARM_OK;}
static const uint32_t session[4]={1,2,3,4};
static CascadeTrialConfig config(void){
 CascadeTrialConfig c={.mechanics={.motor_id=3,.host_id=0,.backend=1,.profile=CG_PROFILE_MANUAL_4PI,.proofs=SINGLE_AXIS_CONFIG_PROOFS,.revision=1,.sign=1,.zero_motor_rad=0,.motor_per_joint=1,.lower_rad=-1,.upper_rad=1,.velocity_rad_s=0.5f,.acceleration_rad_s2=1,.max_tracking_rad=0.1f,.kp=1,.kd=0.1f,.max_temperature_c=50},.max_torque_nm=1,.torque_slew_nm_s=10,.motor_watchdog_verified=true,.torque_mode_verified=true};return c;
}
static void setup(CascadeTrial*s,uint32_t now){
 CascadeTrial_Init(s,(SingleAxisIo){arm,send,revoke,NULL,true});assert(s->state==CT_CLOSED);
 CascadeTrialConfig c=config();assert(CascadeTrial_Configure(s,0,&c)==ARM_OK);
 CascadeTrial_Open(s,0,session,now);assert(s->state==CT_DISABLED);
 s->feedback[0]=(CyberGearState){.online=true,.position_rad=0.2f,.last_rx_tick=now,.temperature_c=25};
 assert(CascadeTrial_Reference(s,0,0,now)==ARM_OK);
 s->gains[0][0]=(CascadePidGains){2,0.1f,0.01f};
 s->gains[0][1]=(CascadePidGains){2,0.1f,0.01f};
 s->target_tenths=100;s->duration_ms=100;
 sent=arms=revokes=0;
}
static CanFrame reply(uint32_t now){CanFrame f={.extended=true,.dlc=8,.ext_id=((uint32_t)CG_READ_PARAM<<24)|(3U<<8),.tick=now};f.data[0]=5;f.data[1]=0x70;f.data[5]=0x33;f.data[6]=0x31;f.data[7]=0x04;return f;}
static void start(CascadeTrial*s,uint32_t now){
 assert(CascadeTrial_Start(s,session,1,now,true)==ARM_OK);
 assert(sent==2&&arms==1&&s->state==CT_CONFIGURING);
 assert((frames[0].ext_id>>24)==CG_WRITE_PARAM&&(frames[1].ext_id>>24)==CG_READ_PARAM);
 assert(frames[1].data[0]==5&&frames[1].data[1]==0x70);
 CanFrame f=reply(now+1);assert(CascadeTrial_Feedback(s,&f)==ARM_OK);
 assert(sent==2);CascadeTrial_Step(s,now+1,true);
 assert(sent==4&&s->state==CT_ENABLING);
 revokes=0; /* excludes initial queue clear */
}
static void sample(CascadeTrial*s,uint32_t now){s->feedback[0].last_rx_tick=now;s->feedback[0].enabled=true;s->last_link_ms=now;CascadeTrial_Step(s,now,true);}
int main(void){
 CascadeTrial s;setup(&s,100);assert(sent==0);
 s.io.permitted=false;assert(CascadeTrial_Start(&s,session,1,100,true)==ARM_OUTPUT_DISABLED);assert(sent==0&&arms==0);
 setup(&s,100);s.reference[0]=false;assert(CascadeTrial_Start(&s,session,1,100,true)==ARM_NOT_CONFIGURED&&sent==0);
 setup(&s,100);s.config[0].motor_watchdog_verified=false;assert(CascadeTrial_Start(&s,session,1,100,true)==ARM_NOT_CONFIGURED&&sent==0);
 setup(&s,100);s.config[0].torque_mode_verified=false;assert(CascadeTrial_Start(&s,session,1,100,true)==ARM_NOT_CONFIGURED&&sent==0);
 setup(&s,100);s.feedback[0].enabled=true;assert(CascadeTrial_Start(&s,session,1,100,true)==ARM_NOT_READY&&sent==0);
 setup(&s,100);start(&s,100);assert(fabsf(s.target_rad-(0.2f+ROBOT_PI/18))<0.00001f);
 assert((frames[1].ext_id>>24)==CG_MOTION);assert(frames[1].data[4]==0&&frames[1].data[5]==0&&frames[1].data[6]==0&&frames[1].data[7]==0); /* Kp/Kd zero */
 sample(&s,110);assert(s.state==CT_RUNNING);
 CascadeTrial_Stop(&s,ARM_OK);assert(revokes==1&&!s.reference[0]&&s.state==CT_DONE);assert((frames[0].ext_id>>24)==CG_DISABLE);
 setup(&s,UINT32_MAX-50);s.velocity_mode=true;start(&s,UINT32_MAX-50);
 /* Deadline beats stale feedback and works across uint32 tick wrap. */
 CascadeTrial_Step(&s,50,true);assert(s.state==CT_DONE&&revokes==1);
 setup(&s,100);start(&s,100);CascadeTrial_Step(&s,130,true);assert(s.state==CT_TRIPPED&&s.result==ARM_TIMEOUT&&revokes==1);
 setup(&s,100);start(&s,100);s.feedback[0].last_rx_tick=122;CascadeTrial_Step(&s,122,true);assert(s.state==CT_TRIPPED&&s.result==ARM_TIMEOUT);
 setup(&s,100);start(&s,100);s.feedback[0].fault=1;sample(&s,110);assert(s.state==CT_TRIPPED);
 setup(&s,100);start(&s,100);s.feedback[0].position_rad=2;sample(&s,110);assert(s.state==CT_TRIPPED&&s.result==ARM_OUT_OF_LIMIT);
 setup(&s,100);start(&s,100);s.feedback[0].temperature_c=NAN;sample(&s,110);assert(s.state==CT_TRIPPED);
 setup(&s,100);start(&s,100);s.io.permitted=false;sample(&s,110);assert(s.state==CT_TRIPPED&&revokes==1);
 setup(&s,100);s.feedback[0].position_rad=NAN;assert(CascadeTrial_Reference(&s,0,0,100)!=ARM_OK);
 setup(&s,100);start(&s,100);CascadeTrial_Close(&s);assert(!s.open&&revokes==1&&!s.reference[0]);
  setup(&s,100);assert(CascadeTrial_Start(&s,session,1,100,true)==ARM_OK);
 CanFrame f=reply(100);assert(CascadeTrial_Feedback(&s,&f)!=ARM_OK);assert(sent==2);
 f=reply(101);f.ext_id^=1;assert(CascadeTrial_Feedback(&s,&f)!=ARM_OK);assert(sent==2);
 f=reply(101);f.data[4]=2;assert(CascadeTrial_Feedback(&s,&f)!=ARM_OK);assert(s.state==CT_TRIPPED);
 setup(&s,100);assert(CascadeTrial_Start(&s,session,1,100,true)==ARM_OK);
 /* Ordinary feedback cannot confirm a parameter write. */
 f=reply(101);f.ext_id=((uint32_t)CG_FEEDBACK<<24)|(3U<<8);
 f.data[0]=0x80;f.data[1]=0;f.data[2]=0x80;f.data[3]=0;f.data[4]=0x80;
 (void)CascadeTrial_Feedback(&s,&f);assert(!s.mode_confirmed&&sent==2);
 /* Keep real feedback/lease fresh while only the mode read is missing. */
 for(uint32_t t=110;t<=200;t+=10){s.feedback[0]=(CyberGearState){.online=true,.position_rad=0.2f,.last_rx_tick=t,.temperature_c=25};s.reference[0]=true;s.last_link_ms=t;CascadeTrial_Step(&s,t,true);}
 assert(s.state==CT_TRIPPED&&s.result==ARM_TIMEOUT);assert(arms==1);
 setup(&s,100);assert(CascadeTrial_Start(&s,session,1,100,true)==ARM_OK);
 CascadeTrial_Close(&s);f=reply(101);(void)CascadeTrial_Feedback(&s,&f);assert(s.state==CT_CLOSED&&!s.mode_confirmed);
 puts("cascade_trial: PASS (mock IO only, no hardware)");
 return 0;
}
