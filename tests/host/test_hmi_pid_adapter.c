#include "hmi_cascade.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static CanFrame q[4096];static unsigned n,used,arms;static bool enabled;static uint32_t now;static const uint32_t session[4]={11,22,33,44};
static ArmResult arm(void*c){(void)c;++arms;return ARM_OK;}
static ArmResult send(void*c,const CanFrame*f,size_t count){(void)c;for(size_t i=0;i<count;i++){assert(n<4096);q[n++]=f[i];}return ARM_OK;}
static void revoke(void*c){(void)c;used=n;}
static ArmResult begin(uint8_t id,uint8_t host){assert(id==3&&host==127);return ARM_OK;}
static void end(void){}
static void feedback(void){CanFrame f={.extended=true,.dlc=8,.tick=now,.ext_id=(2U<<24)|((enabled?2U:0U)<<22)|(3U<<8)|127U,.data={0x7f,0xff,0x7f,0xff,0x7f,0xff,0,250}};PidCli_Receive(&f);}
static void step(void){now+=5;while(used<n){CanFrame f=q[used++];unsigned type=f.ext_id>>24;if(type==3)enabled=true;if(type==4)enabled=false;if(type==17){f.ext_id=(17U<<24)|(3U<<8)|127U;f.tick=now;memset(f.data+4,0,4);if(f.data[0]==5)f.data[4]=3;PidCli_Receive(&f);}else if(type==3||type==4||type==18)feedback();}feedback();PidCli_Step(now,true);HmiCascade_Tick(now,true);}
static PidCliSnapshot snapshot(void){PidCliSnapshot s;PidCli_Snapshot(&s);return s;}
static void until(CurrentPidTrialMode mode){for(unsigned i=0;i<200&&snapshot().trial.mode!=mode;i++)step();if(snapshot().trial.mode!=mode)fprintf(stderr,"wanted=%u actual=%u result=%u t=%u sent=%u used=%u enabled=%u\n",mode,snapshot().trial.mode,snapshot().trial.result,now,n,used,enabled);assert(snapshot().trial.mode==mode);}
static ArmResult press(uint16_t a){uint32_t context[24];HmiCascade_Bind(context);return HmiCascade_Handle(a,false,session,7,now,true);}
static void init(void){n=used=arms=now=0;enabled=false;PidCli_Init((PidCliIo){{arm,send,revoke,0,true},begin,end,100});PidCli_Step(0,true);HmiCascade_Init();char b[512];PidCli_Execute("motor pid config 3 127 0 100 -50 50 isolated",0,b,sizeof b);PidCli_Execute("motor pid gains pos 1 0 0",0,b,sizeof b);PidCli_Execute("motor pid gains vel 1 0 0",0,b,sizeof b);assert(!n);HmiCascade_Open(0,session,0);}
int main(void){
 init();assert(press(0x70)==ARM_OK);until(CPT_READY);assert(press(0x75)==ARM_OK); /* +1 degree */
 assert(press(0x7A)==ARM_OK);assert(press(0x7B)==ARM_OK);until(CPT_HOLDING);
 assert(HmiCascade_Controls(false)&(1UL<<25));assert(press(0x78)==ARM_OK);assert(snapshot().trial.mode==CPT_RUNNING&&snapshot().owner==PID_OWNER_SCREEN&&arms==1);assert(snapshot().trial.max_travel<=.05001f);
 HmiDgus h={0};h.gui_connected=true;memcpy(h.secure.session,session,16);HmiCascade_Link(&h,true);assert(snapshot().trial.mode==CPT_RUNNING); /* page proof publication is not a disconnect */
 h.gui_connected=false;HmiCascade_Link(&h,true);assert(snapshot().trial.mode==CPT_STOPPING);until(CPT_DONE);assert(snapshot().trial.stop_confirmed);
 init();assert(press(0x70)==ARM_OK);until(CPT_READY);for(unsigned i=0;i<5;i++)assert(press(0x75)==ARM_OK);assert(press(0x7A)==ARM_OK);assert(press(0x7B)==ARM_OK);until(CPT_HOLDING);assert(press(0x78)==ARM_OUT_OF_LIMIT);assert(snapshot().trial.mode==CPT_HOLDING);HmiCascade_Close();until(CPT_DONE);
 init();uint32_t context[24];HmiCascade_Bind(context);char b[512];PidCli_Execute("motor pid config 3 127 0 100 -40 40 isolated",now,b,sizeof b);assert(HmiCascade_Handle(0x70,false,session,7,now,true)==ARM_NOT_READY);assert(!n); /* old screen config key does not refresh on click */
 init();PidCli_Execute("motor pid prepare 3 127 0 100 -50 50 isolated",now,b,sizeof b);until(CPT_READY);HmiCascade_Close();assert(snapshot().trial.mode==CPT_READY&&snapshot().owner==PID_OWNER_CLI);assert(!arms);
 puts("HMI shared PID adapter four phases/50mrad window/old context/source isolation/disconnect PASS");return 0;}
