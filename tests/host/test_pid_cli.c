#include "pid_cli.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
static unsigned sent,claims;static bool stream,allow_enable;
void Platform_EnterCritical(void){}void Platform_ExitCritical(void){}
void CommissionCli_Unwatch(void){}bool CommissionCli_IsFireWater(void){return true;}
void CommissionCli_SetPidStream(bool on){stream=on;}bool CommissionCli_PidStream(void){return stream;}
static ArmResult arm(void*c){(void)c;return ARM_OK;}
static ArmResult send(void*c,const CanFrame*f,size_t n){(void)c;for(size_t i=0;i<n;i++){assert(allow_enable||(f[i].ext_id>>24)!=3);++sent;}return ARM_OK;}
static void revoke(void*c){(void)c;}
static ArmResult begin(uint8_t m,uint8_t h){assert(m==3&&h==127);++claims;return ARM_OK;}
static void end(void){}
static void feedback(uint32_t tick,bool enabled,float position){
 CanFrame f={.extended=true,.dlc=8,.tick=tick,.ext_id=(2U<<24)|((enabled?2U:0U)<<22)|(3U<<8)|127U};
 unsigned pos=(unsigned)((position+4*ROBOT_PI)/(8*ROBOT_PI)*65535.0f);f.data[0]=(uint8_t)(pos>>8);f.data[1]=(uint8_t)pos;
 f.data[2]=0x7f;f.data[3]=0xff;f.data[4]=0x7f;f.data[5]=0xff;f.data[7]=250;PidCli_Receive(&f);
}
static void parameter(uint32_t tick,unsigned index){
 CanFrame f={.extended=true,.dlc=8,.tick=tick,.ext_id=(17U<<24)|(3U<<8)|127U};f.data[0]=(uint8_t)index;f.data[1]=(uint8_t)(index>>8);
 if(index==0x7005){f.data[4]=3;f.data[5]=0x33;f.data[6]=0x31;f.data[7]=4;}PidCli_Receive(&f);
}
int main(void){char b[256];PidCli_Init((PidCliIo){{arm,send,revoke,0,true},begin,end,1234});PidCli_Step(1,true);
assert(PidCli_Execute("motor pid get",1,b,sizeof b));assert(strstr(b,"pos_ready=0")&&strstr(b,"vel_ready=0"));
const char*bad[]={"motor pid gains pos NaN 0 0","motor pid gains vel Inf 0 0","motor pid gains vel 1e309 0 0","motor pid gains pos 200.000001 0 0","motor pid gains pos 1 0 0 junk","motor pid gains pos -1 0 0","motor pid gains pos 0.1234567 0 0","motor pid prepare 3 127 0 100 -20 20","motor pid run 1 2 pos 0 100 10"};
for(unsigned i=0;i<sizeof bad/sizeof*bad;i++){assert(PidCli_Execute(bad[i],2,b,sizeof b));assert(!sent&&!claims);}
PidCli_Execute("motor pid gains pos 1.25 0.000001 0.1",2,b,sizeof b);assert(strstr(b,"pos=1.250000,0.000001,0.100000"));
PidCli_Execute("motor pid gains vel 0.2 0.03 0",2,b,sizeof b);assert(strstr(b,"vel=0.200000,0.030000,0.000000"));
PidCli_Execute("motor pid prepare 3 127 0 100 -20 20 isolated",3,b,sizeof b);assert(sent==1&&claims==1&&strstr(b,"session=1234"));
PidCli_Execute("motor pid gains vel 5 5 5",4,b,sizeof b);assert(strstr(b,"result=3"));PidCli_Execute("motor pid get",4,b,sizeof b);assert(strstr(b,"vel=0.200000,0.030000,0.000000"));
PidCli_Execute("motor pid run 1234 2 pos 10 500 20",5,b,sizeof b);assert(sent==1);
PidCli_Execute("motor pid stream on",6,b,sizeof b);assert(stream&&!PidCli_Poll(100,b,sizeof b));PidCli_Execute("motor pid stream off",7,b,sizeof b);assert(!stream);
/* A RAM config never claims CAN. GUI prepare owns exactly one source. */
sent=claims=0;PidCli_Init((PidCliIo){{arm,send,revoke,0,true},begin,end,5678});PidCli_Step(1,true);
PidCli_Execute("motor pid config 3 127 0 100 -20 20 isolated",2,b,sizeof b);assert(!sent&&!claims);
PidCliSnapshot snap;PidCli_Snapshot(&snap);assert(snap.config_ready&&snap.config.motor_id==3&&snap.owner==PID_OWNER_NONE);
PidCliScreenKey key={.revision=snap.revision,.session=snap.trial.session,.nonce=snap.trial.last_nonce+1,.gui_session={1,2,3,4},.generation=1};
PidCliScreenKey zero_key=key;memset(zero_key.gui_session,0,sizeof zero_key.gui_session);assert(PidCli_ScreenRequest(0x70,&zero_key,0,false,100,10,3)!=ARM_OK);assert(!sent);
PidCli_Execute("motor pid get",2,b,sizeof b);assert(strstr(b,"current_cap_mA=100"));
uint32_t gains[6]={1000000,0,0,200000,0,0};assert(PidCli_ScreenSetGains(&key,gains,2)==ARM_OK);
assert(PidCli_ScreenRequest(0x70,&key,0,false,100,10,3)!=ARM_OK);assert(!sent);
PidCli_Snapshot(&snap);key.revision=snap.revision;key.session=snap.trial.session;key.nonce=snap.trial.last_nonce+1;
assert(PidCli_ScreenRequest(0x70,&key,0,false,100,10,3)==ARM_OK);assert(sent==1&&claims==1);
PidCli_Snapshot(&snap);assert(snap.owner==PID_OWNER_SCREEN);uint32_t stable=snap.revision;
PidCli_Snapshot(&snap);assert(stable==snap.revision);
PidCli_Execute("motor pid prepare 3 127 0 100 -20 20 isolated",4,b,sizeof b);assert(claims==1);
PidCli_Execute("motor pid gains vel 8 8 8",4,b,sizeof b);PidCli_Snapshot(&snap);assert(snap.gains_u[3]==200000);
PidCli_ScreenClose(key.gui_session,2,4);PidCli_Snapshot(&snap);assert(snap.trial.mode==CPT_PREPARING);
PidCli_ScreenClose(key.gui_session,1,5);PidCli_Snapshot(&snap);assert(snap.trial.mode==CPT_STOPPING&&snap.trial.result==ARM_OK);
assert(PidCli_ScreenRequest(0x70,&key,0,false,100,10,6)!=ARM_OK);
/* A GUI close cannot stop a CLI-owned trial. */
sent=claims=0;PidCli_Init((PidCliIo){{arm,send,revoke,0,true},begin,end,9012});PidCli_Step(1,true);
PidCli_Execute("motor pid prepare 3 127 0 100 -20 20 isolated",3,b,sizeof b);
PidCli_ScreenClose(key.gui_session,1,4);PidCli_Snapshot(&snap);assert(snap.owner==PID_OWNER_CLI&&snap.trial.mode==CPT_PREPARING);
key.revision=snap.revision;key.session=snap.trial.session;key.nonce=snap.trial.last_nonce+1;
assert(PidCli_ScreenRequest(0x79,&key,0,false,0,0,5)==ARM_OK);PidCli_Snapshot(&snap);assert(snap.trial.mode==CPT_STOPPING);
/* Human interface has no token copying or implicit enable at select time. */
sent=claims=0;allow_enable=true;PidCli_Init((PidCliIo){{arm,send,revoke,0,true},begin,end,10000});PidCli_Step(1,true);
PidCli_Execute("motor pid enable on",2,b,sizeof b);assert(!sent&&!claims);
PidCli_Execute("motor pid select 3 127 0 100 -50 50 isolated",2,b,sizeof b);assert(!sent&&!claims);
PidCli_Execute("motor pid selected",2,b,sizeof b);assert(strstr(b,"selected=1")&&strstr(b,"no_position_hold=1"));
PidCli_Execute("motor pid gains pos 1 0 0",2,b,sizeof b);PidCli_Execute("motor pid gains vel 0.1 0 0",2,b,sizeof b);
PidCli_Execute("motor pid enable on",3,b,sizeof b);assert(sent==1&&claims==1);
PidCli_Execute("motor pid arm 10000 2",3,b,sizeof b);assert(strstr(b,"result=3")&&sent==1);
feedback(4,false,0);PidCli_Step(5,true);parameter(6,0x7005);feedback(6,false,0);PidCli_Step(10,true);parameter(11,0x7006);feedback(11,false,0);PidCli_Step(15,true);
PidCli_Snapshot(&snap);assert(snap.trial.mode==CPT_ENABLING&&snap.trial.config.persistent_enable);
feedback(16,true,0);PidCli_Step(20,true);parameter(21,0x7005);feedback(21,true,0);PidCli_Step(25,true);parameter(26,0x7006);feedback(26,true,0);PidCli_Step(30,true);
PidCli_Snapshot(&snap);assert(snap.trial.mode==CPT_HOLDING);
for(unsigned t=35;t<=5030;t+=5){feedback(t,true,0);PidCli_Step(t,true);}PidCli_Snapshot(&snap);assert(snap.trial.mode==CPT_HOLDING);
PidCli_Execute("motor pid angle 200 500",5031,b,sizeof b);assert(strstr(b,"result=2"));
PidCli_Execute("motor pid speed NaN 500",5031,b,sizeof b);assert(strstr(b,"result=1"));
PidCli_Execute("motor pid angle 1 500",5031,b,sizeof b);PidCli_Snapshot(&snap);assert(snap.trial.mode==CPT_RUNNING);
assert(fabsf(snap.trial.target_position-(snap.trial.reference_rad+ROBOT_DEG_TO_RAD))<0.00001f);
PidCli_Execute("motor pid enable off",5032,b,sizeof b);PidCli_Snapshot(&snap);assert(snap.trial.mode==CPT_STOPPING);
feedback(5033,false,0);PidCli_Step(5035,true);PidCli_Snapshot(&snap);assert(snap.trial.mode==CPT_DONE);
/* Off during asynchronous enable cancels it permanently, with no hidden retry. */
PidCli_Execute("motor pid enable on",5040,b,sizeof b);PidCli_Execute("motor pid enable off",5041,b,sizeof b);
feedback(5042,false,0);PidCli_Step(5045,true);PidCli_Snapshot(&snap);assert(snap.trial.mode==CPT_DONE);
unsigned quiet=sent;PidCli_Step(5050,true);assert(sent==quiet);
puts("PID CLI strict gains/readback/inactive-only/no-autostart PASS");return 0;}
