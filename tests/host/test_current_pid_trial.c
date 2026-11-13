#include "current_pid_trial.h"
#include <assert.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
static CanFrame sent[4096];static unsigned count,arms,revokes;static bool fail_zero,persistent;
static ArmResult arm(void*c){(void)c;++arms;return ARM_OK;}
static ArmResult send(void*c,const CanFrame*f,size_t n){(void)c;for(size_t i=0;i<n;++i){assert((uint8_t)f[i].ext_id==3);assert(count<4096);sent[count++]=f[i];if(fail_zero&&(f[i].ext_id>>24)==18&&f[i].data[0]==0x06)return ARM_BUS_ERROR;}return ARM_OK;}
static void revoke(void*c){(void)c;++revokes;}
static CurrentPidTrialConfig cfg(void){CurrentPidTrialConfig c={.motor_id=3,.host_id=127,.profile=CG_PROFILE_MANUAL_4PI,.current_a=.2f,.max_speed=.1f,.acceleration=.25f,.lower_delta=-.15f,.upper_delta=.15f,.max_temperature=45,.isolated_supported_confirmed=true,.persistent_enable=persistent,.current_slew_a_s=1.0f,.position_gains={5,.2f,.01f},.velocity_gains={2,.2f,.01f}};return c;}
static void init(CurrentPidTrial*s){count=arms=revokes=0;fail_zero=false;CurrentPidTrial_Init(s,(CurrentPidTrialIo){arm,send,revoke,NULL,true});}
static void word(uint8_t*p,float v,float lo,float hi){unsigned u=(unsigned)((v-lo)/(hi-lo)*65535.0f);p[0]=(uint8_t)(u>>8);p[1]=(uint8_t)u;}
static void feedback(CurrentPidTrial*s,uint32_t now,bool enabled,float pos,float speed,unsigned fault){CanFrame f={.extended=true,.dlc=8,.tick=now,.ext_id=(2U<<24)|((enabled?2U:0U)<<22)|(fault<<16)|(3U<<8)|127U};word(f.data,pos,-4*ROBOT_PI,4*ROBOT_PI);word(f.data+2,speed,-30,30);word(f.data+4,0,-12,12);f.data[6]=0;f.data[7]=250;assert(CurrentPidTrial_Receive(s,&f)==ARM_OK);}
static void reply(CurrentPidTrial*s,uint32_t now,float override,bool bad){CanFrame f=sent[count-1];assert((f.ext_id>>24)==17);f.ext_id=(17U<<24)|(3U<<8)|127U;f.tick=now;float v=s->setup_stage==1?3:0;if(bad)v=override;if(s->setup_stage==1){f.data[4]=(uint8_t)v;f.data[5]=0x33;f.data[6]=0x31;f.data[7]=0x04;}else{uint32_t u;memcpy(&u,&v,4);for(unsigned i=0;i<4;++i)f.data[i+4]=(uint8_t)(u>>(8*i));}ArmResult r=CurrentPidTrial_Receive(s,&f);assert(r==(bad?ARM_NOT_CONFIGURED:ARM_OK));}
static void ready(CurrentPidTrial*s){CurrentPidTrialConfig c=cfg();assert(CurrentPidTrial_Prepare(s,&c,11,1,0,true)==ARM_OK);assert(count==1&&(sent[0].ext_id>>24)==4);feedback(s,1,false,0,0,0);CurrentPidTrial_Step(s,5,true);for(unsigned i=0;i<2;++i){reply(s,6+i*5,0,false);feedback(s,6+i*5,false,0,0,0);CurrentPidTrial_Step(s,10+i*5,true);}assert(s->mode==CPT_READY);assert(!arms);assert(CurrentPidTrial_Arm(s,11,2,21,true)==ARM_NOT_READY);assert(CurrentPidTrial_ConfirmReference(s,11,3,22)==ARM_OK);}
static void holding(CurrentPidTrial*s){ready(s);assert(CurrentPidTrial_Arm(s,11,4,25,true)==ARM_OK);assert(arms==1);feedback(s,26,true,0,0,0);CurrentPidTrial_Step(s,30,true);assert(s->mode==CPT_VERIFYING);assert(CurrentPidTrial_Run(s,11,5,true,.05f,500,.05f,31,true)==ARM_NOT_READY);for(unsigned i=0;i<2;++i){reply(s,31+i*5,0,false);feedback(s,31+i*5,true,0,0,0);CurrentPidTrial_Step(s,35+i*5,true);}assert(s->mode==CPT_HOLDING);}
int main(void){CurrentPidTrial s;CurrentPidTrialConfig c=cfg();init(&s);c.current_a=NAN;assert(!CurrentPidTrial_ValidConfig(&c));c=cfg();c.isolated_supported_confirmed=false;assert(!CurrentPidTrial_ValidConfig(&c));c=cfg();c.current_a=.51f;assert(!CurrentPidTrial_ValidConfig(&c));init(&s);s.io.permitted=false;c=cfg();assert(CurrentPidTrial_Prepare(&s,&c,11,1,0,true)==ARM_OUTPUT_DISABLED);assert(!count);
init(&s);holding(&s);assert(CurrentPidTrial_Run(&s,11,5,true,.05f,500,.05f,46,true)==ARM_NOT_READY);assert(CurrentPidTrial_Run(&s,11,6,true,NAN,500,.05f,46,true)==ARM_INVALID_ARGUMENT);assert(CurrentPidTrial_Run(&s,11,7,true,.05f,500,.05f,50,true)==ARM_OK);float previous=0;for(unsigned t=55;t<=550;t+=5){feedback(&s,t,true,.01f,0,0);CurrentPidTrial_Step(&s,t,true);if(s.mode==CPT_RUNNING){assert(fabsf(s.command_current-previous)<=.005001f);previous=s.command_current;}}assert(s.mode==CPT_STOPPING&&revokes==2);assert((sent[count-1].ext_id>>24)==4);feedback(&s,551,false,.01f,0,0);CurrentPidTrial_Step(&s,555,true);assert(s.mode==CPT_DONE&&s.stop_confirmed&&!s.reference_confirmed);
init(&s);holding(&s);feedback(&s,46,true,0,0,1);feedback(&s,47,true,0,0,0);CurrentPidTrial_Step(&s,50,true);assert(s.mode==CPT_STOPPING&&s.result==ARM_FAULT);CurrentPidTrial_Step(&s,250,true);assert(s.mode==CPT_TRIPPED&&!s.stop_confirmed);c=cfg();assert(CurrentPidTrial_Prepare(&s,&c,12,1,251,true)==ARM_NOT_READY);
init(&s);holding(&s);fail_zero=true;CurrentPidTrial_Stop(&s,ARM_OK,50);assert((sent[count-1].ext_id>>24)==4&&s.result==ARM_BUS_ERROR);
init(&s);holding(&s);CurrentPidTrial_Step(&s,200,true);assert(s.mode==CPT_STOPPING&&s.result==ARM_TIMEOUT);
init(&s);ready(&s);assert(CurrentPidTrial_Arm(&s,11,4,25,true)==ARM_OK);feedback(&s,26,true,0,0,0);CurrentPidTrial_Step(&s,30,true);reply(&s,31,1,true);assert(s.mode==CPT_STOPPING&&!s.reference_confirmed);
init(&s);holding(&s);assert(CurrentPidTrial_Run(&s,11,6,true,-.1f,2001,.05f,50,true)==ARM_INVALID_ARGUMENT);assert(CurrentPidTrial_Run(&s,11,7,true,-.1f,1000,.1f,50,true)==ARM_OK);feedback(&s,55,true,-.11f,0,0);CurrentPidTrial_Step(&s,55,true);assert(s.mode==CPT_STOPPING);
init(&s);holding(&s);CurrentPidTrial_Step(&s,50,false);assert(s.mode==CPT_STOPPING&&!s.reference_confirmed);
/* Prepare must remain disabled throughout parameter writes. */
init(&s);c=cfg();assert(CurrentPidTrial_Prepare(&s,&c,11,1,0,true)==ARM_OK);feedback(&s,1,false,0,0,0);CurrentPidTrial_Step(&s,5,true);feedback(&s,6,true,0,0,0);CurrentPidTrial_Step(&s,10,true);assert(s.mode==CPT_STOPPING);
/* Cached same-tick disabled is not a new stop acknowledgement. */
init(&s);ready(&s);CurrentPidTrial_Stop(&s,ARM_OK,16);CurrentPidTrial_Step(&s,17,true);assert(s.mode==CPT_STOPPING&&!s.stop_confirmed);feedback(&s,18,false,0,0,0);CurrentPidTrial_Step(&s,19,true);assert(s.mode==CPT_DONE&&s.stop_confirmed);
/* Disabled ready is refreshed, so a human has up to 30 seconds, not 100 ms. */
init(&s);ready(&s);for(unsigned t=25;t<=6000;t+=5){feedback(&s,t,false,0,0,0);CurrentPidTrial_Step(&s,t,true);}assert(s.mode==CPT_READY);assert(CurrentPidTrial_Arm(&s,11,4,6001,true)==ARM_OK);assert(revokes==1);
/* HOLDING requests real Type2 via zero-speed Type18 every 50 ms. */
init(&s);holding(&s);unsigned old=count;for(unsigned t=50;t<=1045;t+=5){CurrentPidTrial_Step(&s,t,true);if(count>old){if((sent[count-1].ext_id>>24)==18){assert(sent[count-1].data[0]==0x06);feedback(&s,t,true,0,0,0);}old=count;}}assert(s.mode==CPT_HOLDING);assert(CurrentPidTrial_Run(&s,11,6,true,.05f,500,.05f,1046,true)==ARM_OK);
/* Full position outer PID and velocity inner PID emit actual 7006 current. */
init(&s);holding(&s);assert(CurrentPidTrial_Run(&s,11,6,false,.04f,1000,.05f,50,true)==ARM_OK);
float last_i=0;bool nonzero=false;
for(unsigned t=55;t<=200;t+=5){feedback(&s,t,true,0,0,0);CurrentPidTrial_Step(&s,t,true);assert(s.mode==CPT_RUNNING);assert(fabsf(s.command_current)<=s.config.current_a);assert(fabsf(s.command_current-last_i)<=.005001f);last_i=s.command_current;if(s.command_current>.00001f)nonzero=true;}
assert(nonzero&&s.position_pid.initialized&&s.velocity_pid.initialized&&s.desired_velocity>0);
CanFrame output=sent[count-1];assert((output.ext_id>>24)==18&&output.data[0]==6&&output.data[1]==0x70);uint32_t bits=0;for(unsigned i=0;i<4;++i)bits|=(uint32_t)output.data[i+4]<<(8*i);float amps;memcpy(&amps,&bits,4);assert(amps>0&&amps<=.2f);
float integral=s.velocity_pid.integral;CurrentPidTrial_Step(&s,205,true);assert(s.velocity_pid.integral==integral); /* no new sample, no integration */
/* Mode3 current observations are independent, requested, finite, and aged. */
assert(s.iq_pending);CanFrame iq={.extended=true,.dlc=8,.tick=206,.ext_id=(17U<<24)|(3U<<8)|127U,.data={0x1a,0x70}};float measured=.1f;memcpy(&bits,&measured,4);for(unsigned i=0;i<4;++i)iq.data[i+4]=(uint8_t)(bits>>(8*i));unsigned feedback_before=s.feedback_seq;assert(CurrentPidTrial_Receive(&s,&iq)==ARM_OK);assert(s.feedback_seq==feedback_before&&CurrentPidTrial_CurrentFresh(&s,206));assert(!CurrentPidTrial_CurrentFresh(&s,406));assert(fabsf(s.measured_iq_a-.1f)<.00001f);
/* Changing six gains while prepared invalidates reference; armed change rejected. */
init(&s);ready(&s);CascadePidGains pg={10,1,.1f},vg={2,1,.01f};assert(CurrentPidTrial_SetGains(&s,11,4,&pg,&vg,23)==ARM_OK);assert(!s.reference_confirmed&&!s.position_pid.initialized);assert(CurrentPidTrial_Arm(&s,11,5,24,true)==ARM_NOT_READY);assert(CurrentPidTrial_ConfirmReference(&s,11,6,24)==ARM_OK);assert(CurrentPidTrial_Arm(&s,11,7,25,true)==ARM_OK);assert(CurrentPidTrial_SetGains(&s,11,8,&pg,&vg,26)==ARM_NOT_READY);
/* Longer-than-30ms feedback gap stops actual PID updates, not extrapolated feedback. */
init(&s);holding(&s);assert(CurrentPidTrial_Run(&s,11,6,true,.05f,500,.05f,50,true)==ARM_OK);for(unsigned t=55;t<=80;t+=5)CurrentPidTrial_Step(&s,t,true);assert(s.mode==CPT_STOPPING&&s.result==ARM_TIMEOUT);
/* No autonomous feedback: each current write creates a same-tick Type2 only. */
init(&s);holding(&s);assert(CurrentPidTrial_Run(&s,11,6,false,.04f,1000,.05f,50,true)==ARM_OK);
feedback(&s,50,true,0,0,0);CurrentPidTrial_Step(&s,55,true);feedback(&s,50,true,0,0,0);unsigned before=count;float before_i=s.velocity_pid.integral;CurrentPidTrial_Step(&s,56,true);assert(s.velocity_pid.integral==before_i&&count==before);
CurrentPidTrial_Step(&s,60,true);assert(count>before);feedback(&s,60,true,0,0,0);
for(unsigned t=65;t<=250;t+=5){unsigned n=count;CurrentPidTrial_Step(&s,t,true);assert(s.mode==CPT_RUNNING);bool command=false;for(unsigned k=n;k<count;++k)if((sent[k].ext_id>>24)==18&&sent[k].data[0]==6)command=true;if(command)feedback(&s,t,true,0,0,0);}
assert(s.command_current>0&&s.position_pid.initialized&&s.velocity_pid.initialized);
CurrentPidTrial_Stop(&s,ARM_OK,251);unsigned stopped_count=count;for(unsigned t=255;t<=275;t+=5)CurrentPidTrial_Step(&s,t,true);assert(count==stopped_count&&s.mode==CPT_STOPPING); /* no old nonzero refresh after revoke */
/* Disabled human setup can wait 45s, while powered deadlines stay 3s. */
init(&s);ready(&s);for(unsigned t=25;t<=45000;t+=5){feedback(&s,t,false,0,0,0);CurrentPidTrial_Step(&s,t,true);}assert(s.mode==CPT_READY&&!s.ever_enabled);
assert(CurrentPidTrial_ConfirmReference(&s,11,4,45001)==ARM_OK);
assert(CurrentPidTrial_Arm(&s,11,5,45002,true)==ARM_OK);
/* Keep the initiating stop reason if stop acknowledgement later times out. */
init(&s);ready(&s);for(unsigned t=25;t<=CPT_READY_MS+5;t+=5){feedback(&s,t,false,0,0,0);CurrentPidTrial_Step(&s,t,true);}
assert(s.mode==CPT_STOPPING&&s.stop_from==CPT_READY&&s.stop_reason==ARM_NOT_READY);
CurrentPidTrial_Step(&s,CPT_READY_MS+205,true);
assert(s.mode==CPT_TRIPPED&&s.result==ARM_TIMEOUT&&s.stop_reason==ARM_NOT_READY&&s.stop_from==CPT_READY);
/* Feedback-loss stop is distinguishable from an expired human window. */
init(&s);ready(&s);CurrentPidTrial_Step(&s,200,true);
assert(s.mode==CPT_STOPPING&&s.stop_reason==ARM_TIMEOUT&&s.stop_from==CPT_READY);
/* Legacy enable lease still ends after 3s despite healthy feedback. */
init(&s);holding(&s);for(unsigned t=45;t<=3025;t+=5){feedback(&s,t,true,0,0,0);CurrentPidTrial_Step(&s,t,true);}assert(s.mode==CPT_STOPPING&&s.stop_from==CPT_HOLDING);
/* Persistent mode survives >3s only with continuing real feedback. */
persistent=true;init(&s);holding(&s);for(unsigned t=45;t<=4000;t+=5){feedback(&s,t,true,0,0,0);CurrentPidTrial_Step(&s,t,true);}assert(s.mode==CPT_HOLDING&&s.command_current==0);
assert(CurrentPidTrial_Run(&s,11,6,true,.05f,50,.05f,4001,true)==ARM_OK);
for(unsigned t=4005;t<=4055;t+=5){feedback(&s,t,true,0,.02f,0);CurrentPidTrial_Step(&s,t,true);}assert(s.mode==CPT_SETTLING&&s.command_current==0&&s.reference_confirmed);
unsigned marker=count;CurrentPidTrial_Step(&s,4060,true);assert(s.mode==CPT_SETTLING); /* cached feedback is not enough */
assert(CurrentPidTrial_Run(&s,11,7,true,.05f,50,.05f,4061,true)==ARM_NOT_READY);
feedback(&s,4065,true,0,0,0);CurrentPidTrial_Step(&s,4065,true);assert(s.mode==CPT_HOLDING);
for(unsigned k=marker;k<count;k++)if((sent[k].ext_id>>24)==18&&sent[k].data[0]==6){uint32_t u=0;for(unsigned j=0;j<4;j++)u|=(uint32_t)sent[k].data[j+4]<<(8*j);assert(u==0);}
assert(CurrentPidTrial_Run(&s,11,8,false,.02f,50,.05f,4066,true)==ARM_OK);CurrentPidTrial_Stop(&s,ARM_OK,4067);marker=count;
feedback(&s,4070,false,0,0,0);CurrentPidTrial_Step(&s,4070,true);assert(s.mode==CPT_DONE);CurrentPidTrial_Step(&s,5000,true);assert(count==marker); /* no retry after explicit STOP */
/* A motor that does not settle is disabled, not silently held enabled. */
init(&s);holding(&s);assert(CurrentPidTrial_Run(&s,11,6,true,.05f,10,.05f,50,true)==ARM_OK);
for(unsigned t=55;t<=260;t+=5){feedback(&s,t,true,0,.02f,0);CurrentPidTrial_Step(&s,t,true);}assert(s.mode==CPT_STOPPING&&s.stop_from==CPT_SETTLING&&s.stop_reason==ARM_TIMEOUT);
/* Boundary danger is not a successful completion, even at duration expiry. */
init(&s);holding(&s);assert(CurrentPidTrial_Run(&s,11,6,true,.05f,10,.05f,50,true)==ARM_OK);feedback(&s,60,true,.149f,0,0);CurrentPidTrial_Step(&s,60,true);assert(s.mode==CPT_STOPPING&&s.stop_reason==ARM_OUT_OF_LIMIT);
/* Travel completion uses zero-current settling; failed zero cannot leave output enabled. */
init(&s);holding(&s);assert(CurrentPidTrial_Run(&s,11,6,true,.05f,500,.05f,50,true)==ARM_OK);feedback(&s,55,true,.049f,0,0);CurrentPidTrial_Step(&s,55,true);assert(s.mode==CPT_SETTLING);feedback(&s,60,true,.049f,0,0);CurrentPidTrial_Step(&s,60,true);assert(s.mode==CPT_HOLDING);
init(&s);holding(&s);assert(CurrentPidTrial_Run(&s,11,6,true,.05f,10,.05f,50,true)==ARM_OK);fail_zero=true;feedback(&s,60,true,0,0,0);CurrentPidTrial_Step(&s,60,true);assert(s.mode==CPT_STOPPING&&s.result==ARM_BUS_ERROR&&(sent[count-1].ext_id>>24)==4);
/* Stale feedback and a latched fault remain fatal in persistent idle. */
init(&s);holding(&s);for(unsigned t=45;t<=140;t+=5)CurrentPidTrial_Step(&s,t,true);assert(s.mode==CPT_STOPPING&&s.stop_reason==ARM_TIMEOUT);
init(&s);holding(&s);feedback(&s,45,true,0,0,1);feedback(&s,46,true,0,0,0);CurrentPidTrial_Step(&s,50,true);assert(s.mode==CPT_STOPPING&&s.stop_reason==ARM_FAULT);
/* Regression: repeated feedback preserves I state and never re-enables per tick. */
init(&s);holding(&s);
s.config.velocity_gains=(CascadePidGains){0,1,0};
assert(CurrentPidTrial_Run(&s,11,6,true,.05f,1000,.05f,50,true)==ARM_OK);
unsigned enable_calls=arms;float old_integral=0;
for(unsigned t=55;t<=250;t+=5){
 feedback(&s,t,true,0,0,0);CurrentPidTrial_Step(&s,t,true);
 assert(s.mode==CPT_RUNNING&&arms==enable_calls);
 assert(s.velocity_pid.integral>=old_integral);old_integral=s.velocity_pid.integral;
}
assert(s.velocity_pid.integral>0.001f&&s.command_current>0.001f);
CurrentPidTrial_Stop(&s,ARM_OK,251);
assert(!s.velocity_pid.initialized&&s.velocity_pid.integral==0);
assert(!s.position_pid.initialized&&s.position_pid.integral==0);
/* A new enable/run does not reuse the previous move's I/D state. */
init(&s);holding(&s);s.config.velocity_gains=(CascadePidGains){.1f,0,0};
assert(CurrentPidTrial_Run(&s,11,6,true,.05f,1000,.05f,50,true)==ARM_OK);
for(unsigned t=55;t<=250;t+=5){feedback(&s,t,true,0,0,0);CurrentPidTrial_Step(&s,t,true);}
assert(s.velocity_pid.integral==0&&s.command_current>0);
persistent=false;
puts("current_pid_trial setup/readback/ARM verify/token/bounds/ramp/fault/stop-timeout/default-off PASS");return 0;}
