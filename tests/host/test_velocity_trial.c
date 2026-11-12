#include "velocity_trial.h"
#include <assert.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
static CanFrame sent[4096];static unsigned count,arms,revokes;static bool fail_zero;
static ArmResult arm(void*c){(void)c;++arms;return ARM_OK;}
static ArmResult send(void*c,const CanFrame*f,size_t n){(void)c;for(size_t i=0;i<n;++i){assert((uint8_t)f[i].ext_id==3);assert(count<4096);sent[count++]=f[i];if(fail_zero&&(f[i].ext_id>>24)==18&&f[i].data[0]==0x0a)return ARM_BUS_ERROR;}return ARM_OK;}
static void revoke(void*c){(void)c;++revokes;}
static VelocityTrialConfig cfg(void){VelocityTrialConfig c={.motor_id=3,.host_id=127,.profile=CG_PROFILE_MANUAL_4PI,.current_a=.2f,.max_speed=.1f,.acceleration=.25f,.lower_delta=-.15f,.upper_delta=.15f,.max_temperature=45,.isolated_supported_confirmed=true};return c;}
static void init(VelocityTrial*s){count=arms=revokes=0;fail_zero=false;VelocityTrial_Init(s,(VelocityTrialIo){arm,send,revoke,NULL,true});}
static void word(uint8_t*p,float v,float lo,float hi){unsigned u=(unsigned)((v-lo)/(hi-lo)*65535.0f);p[0]=(uint8_t)(u>>8);p[1]=(uint8_t)u;}
static void feedback(VelocityTrial*s,uint32_t now,bool enabled,float pos,float speed,unsigned fault){CanFrame f={.extended=true,.dlc=8,.tick=now,.ext_id=(2U<<24)|((enabled?2U:0U)<<22)|(fault<<16)|(3U<<8)|127U};word(f.data,pos,-4*ROBOT_PI,4*ROBOT_PI);word(f.data+2,speed,-30,30);word(f.data+4,0,-12,12);f.data[6]=0;f.data[7]=250;assert(VelocityTrial_Receive(s,&f)==ARM_OK);}
static void reply(VelocityTrial*s,uint32_t now,float override,bool bad){CanFrame f=sent[count-1];assert((f.ext_id>>24)==17);f.ext_id=(17U<<24)|(3U<<8)|127U;f.tick=now;float v=s->setup_stage==1?2:s->setup_stage==2?s->config.current_a:0;if(bad)v=override;if(s->setup_stage==1){f.data[4]=(uint8_t)v;f.data[5]=0x33;f.data[6]=0x31;f.data[7]=0x04;}else{uint32_t u;memcpy(&u,&v,4);for(unsigned i=0;i<4;++i)f.data[i+4]=(uint8_t)(u>>(8*i));}ArmResult r=VelocityTrial_Receive(s,&f);assert(r==(bad?ARM_NOT_CONFIGURED:ARM_OK));}
static void ready(VelocityTrial*s){VelocityTrialConfig c=cfg();assert(VelocityTrial_Prepare(s,&c,11,1,0,true)==ARM_OK);assert(count==1&&(sent[0].ext_id>>24)==4);feedback(s,1,false,0,0,0);VelocityTrial_Step(s,5,true);for(unsigned i=0;i<3;++i){reply(s,6+i*5,0,false);feedback(s,6+i*5,false,0,0,0);VelocityTrial_Step(s,10+i*5,true);}assert(s->mode==VT_READY);assert(!arms);assert(VelocityTrial_Arm(s,11,2,21,true)==ARM_NOT_READY);assert(VelocityTrial_ConfirmReference(s,11,3,22)==ARM_OK);}
static void holding(VelocityTrial*s){ready(s);assert(VelocityTrial_Arm(s,11,4,25,true)==ARM_OK);assert(arms==1);feedback(s,26,true,0,0,0);VelocityTrial_Step(s,30,true);assert(s->mode==VT_VERIFYING);assert(VelocityTrial_Run(s,11,5,.05f,500,.05f,31,true)==ARM_NOT_READY);for(unsigned i=0;i<3;++i){reply(s,31+i*5,0,false);feedback(s,31+i*5,true,0,0,0);VelocityTrial_Step(s,35+i*5,true);}assert(s->mode==VT_HOLDING);}
int main(void){VelocityTrial s;VelocityTrialConfig c=cfg();init(&s);c.current_a=NAN;assert(!VelocityTrial_ValidConfig(&c));c=cfg();c.isolated_supported_confirmed=false;assert(!VelocityTrial_ValidConfig(&c));c=cfg();c.current_a=.51f;assert(!VelocityTrial_ValidConfig(&c));init(&s);s.io.permitted=false;c=cfg();assert(VelocityTrial_Prepare(&s,&c,11,1,0,true)==ARM_OUTPUT_DISABLED);assert(!count);
init(&s);holding(&s);assert(VelocityTrial_Run(&s,11,5,.05f,500,.05f,46,true)==ARM_NOT_READY);assert(VelocityTrial_Run(&s,11,6,NAN,500,.05f,46,true)==ARM_INVALID_ARGUMENT);assert(VelocityTrial_Run(&s,11,7,.05f,500,.05f,50,true)==ARM_OK);float previous=0;for(unsigned t=55;t<=550;t+=5){feedback(&s,t,true,.01f,0,0);VelocityTrial_Step(&s,t,true);if(s.mode==VT_RUNNING){assert(fabsf(s.command_speed-previous)<=.001251f);previous=s.command_speed;}}assert(s.mode==VT_STOPPING&&revokes==2);assert((sent[count-1].ext_id>>24)==4);feedback(&s,551,false,.01f,0,0);VelocityTrial_Step(&s,555,true);assert(s.mode==VT_DONE&&s.stop_confirmed&&!s.reference_confirmed);
init(&s);holding(&s);feedback(&s,46,true,0,0,1);feedback(&s,47,true,0,0,0);VelocityTrial_Step(&s,50,true);assert(s.mode==VT_STOPPING&&s.result==ARM_FAULT);VelocityTrial_Step(&s,250,true);assert(s.mode==VT_TRIPPED&&!s.stop_confirmed);c=cfg();assert(VelocityTrial_Prepare(&s,&c,12,1,251,true)==ARM_NOT_READY);
init(&s);holding(&s);fail_zero=true;VelocityTrial_Stop(&s,ARM_OK,50);assert((sent[count-1].ext_id>>24)==4&&s.result==ARM_BUS_ERROR);
init(&s);holding(&s);VelocityTrial_Step(&s,200,true);assert(s.mode==VT_STOPPING&&s.result==ARM_TIMEOUT);
init(&s);ready(&s);assert(VelocityTrial_Arm(&s,11,4,25,true)==ARM_OK);feedback(&s,26,true,0,0,0);VelocityTrial_Step(&s,30,true);reply(&s,31,1,true);assert(s.mode==VT_STOPPING&&!s.reference_confirmed);
init(&s);holding(&s);assert(VelocityTrial_Run(&s,11,6,-.1f,2001,.05f,50,true)==ARM_INVALID_ARGUMENT);assert(VelocityTrial_Run(&s,11,7,-.1f,1000,.1f,50,true)==ARM_OK);feedback(&s,55,true,-.11f,0,0);VelocityTrial_Step(&s,55,true);assert(s.mode==VT_STOPPING);
init(&s);holding(&s);VelocityTrial_Step(&s,50,false);assert(s.mode==VT_STOPPING&&!s.reference_confirmed);
/* Prepare must remain disabled throughout parameter writes. */
init(&s);c=cfg();assert(VelocityTrial_Prepare(&s,&c,11,1,0,true)==ARM_OK);feedback(&s,1,false,0,0,0);VelocityTrial_Step(&s,5,true);feedback(&s,6,true,0,0,0);VelocityTrial_Step(&s,10,true);assert(s.mode==VT_STOPPING);
/* Cached same-tick disabled is not a new stop acknowledgement. */
init(&s);ready(&s);VelocityTrial_Stop(&s,ARM_OK,16);VelocityTrial_Step(&s,17,true);assert(s.mode==VT_STOPPING&&!s.stop_confirmed);feedback(&s,18,false,0,0,0);VelocityTrial_Step(&s,19,true);assert(s.mode==VT_DONE&&s.stop_confirmed);
/* Disabled ready is refreshed, so a human has up to 30 seconds, not 100 ms. */
init(&s);ready(&s);for(unsigned t=25;t<=6000;t+=5){feedback(&s,t,false,0,0,0);VelocityTrial_Step(&s,t,true);}assert(s.mode==VT_READY);assert(VelocityTrial_Arm(&s,11,4,6001,true)==ARM_OK);assert(revokes==1);
/* HOLDING requests real Type2 via zero-speed Type18 every 50 ms. */
init(&s);holding(&s);unsigned old=count;for(unsigned t=50;t<=1045;t+=5){VelocityTrial_Step(&s,t,true);if(count>old){assert((sent[count-1].ext_id>>24)==18&&sent[count-1].data[0]==0x0a);feedback(&s,t,true,0,0,0);old=count;}}assert(s.mode==VT_HOLDING);assert(VelocityTrial_Run(&s,11,6,.05f,500,.05f,1046,true)==ARM_OK);
puts("velocity_trial setup/readback/ARM verify/token/bounds/ramp/fault/stop-timeout/default-off PASS");return 0;}
