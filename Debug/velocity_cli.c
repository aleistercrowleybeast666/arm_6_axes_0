#include "velocity_cli.h"
#include "platform_lock.h"
#include "text_format.h"
#include <string.h>
#include <stdint.h>
static VelocityTrial trial;static VelocityCliIo io;static bool owned,exclusive;static uint32_t next_session;
void VelocityCli_Init(VelocityCliIo x){io=x;VelocityTrial_Init(&trial,x.motor);owned=false;exclusive=false;next_session=x.seed;}
/* Strict decimal tokens, no exponent, NaN, trailing text or integer wrap. */
static bool values(const char*s,int64_t*v,unsigned n,const char*tail){for(unsigned i=0;i<n;i++){bool neg=false;if(*s=='-'){neg=true;s++;}uint64_t x=0;unsigned d=0;while(*s>='0'&&*s<='9'){if(++d>10)return false;x=x*10U+(unsigned)(*s++-'0');if(x>UINT32_MAX)return false;}if(!d)return false;v[i]=neg?-(int64_t)x:(int64_t)x;if(i+1<n||*tail){if(*s++!=' ')return false;}}return !strcmp(s,tail);}
static void result(char*out,size_t n,ArmResult r,uint32_t now){Text_Format(out,n,"VT1 session=%lu next_nonce=%lu state=%u result=%u reference=%u stop_confirmed=%u age_ms=%lu powered_ms=%lu fault=%u\r\n",(unsigned long)trial.session,(unsigned long)(trial.last_nonce+1U),trial.mode,r,trial.reference_confirmed,trial.stop_confirmed,(unsigned long)(trial.feedback.online?(uint32_t)(now-trial.feedback.last_rx_tick):UINT32_MAX),(unsigned long)(trial.ever_enabled?(uint32_t)(now-trial.power_ms):0),trial.fault_latched);}
void VelocityCli_Stop(uint32_t now){Platform_EnterCritical();if(owned)VelocityTrial_Stop(&trial,ARM_NOT_READY,now);Platform_ExitCritical();}
void VelocityCli_Step(uint32_t now,bool idle){Platform_EnterCritical();exclusive=idle;if(owned){VelocityTrial_Step(&trial,now,idle);if(trial.mode==VT_DONE||trial.mode==VT_TRIPPED){if(io.end)io.end();owned=false;}}Platform_ExitCritical();}
void VelocityCli_Receive(const CanFrame*f){Platform_EnterCritical();if(owned)(void)VelocityTrial_Receive(&trial,f);Platform_ExitCritical();}
bool VelocityCli_Execute(const char*s,uint32_t now,char*out,size_t n){if(strncmp(s,"motor test ",11))return false;Platform_EnterCritical();s+=11;ArmResult r=ARM_INVALID_ARGUMENT;int64_t v[6];
 if(!strcmp(s,"help")){Text_Format(out,n,"test prepare ID HOST PROFILE mA LOW_mrad HIGH_mrad isolated; status; confirm SESSION NONCE; arm SESSION NONCE; run SESSION NONCE mrad_s ms travel_mrad; stop. PREPARE unloads motor; first ARM requires isolated supported bench.\r\n");goto done;}
 if(!strcmp(s,"status")){result(out,n,trial.result,now);goto done;}
 if(!strcmp(s,"stop")){if(owned)VelocityTrial_Stop(&trial,ARM_OK,now);r=ARM_OK;}
 else if(!strncmp(s,"prepare ",8)&&values(s+8,v,6,"isolated")){
  if(v[0]>=0&&v[0]<=127&&v[1]>=0&&v[1]<=127&&v[0]!=v[1]&&v[2]>=0&&v[2]<=1&&v[3]>=100&&v[3]<=500&&v[4]<0&&v[4]>=-175&&v[5]>0&&v[5]<=175){
   VelocityTrialConfig c={.motor_id=(uint8_t)v[0],.host_id=(uint8_t)v[1],.profile=(CyberGearProfile)v[2],.current_a=(float)v[3]/1000.0f,.max_speed=VT_MAX_SPEED,.acceleration=VT_MAX_ACCEL,.lower_delta=(float)v[4]/1000.0f,.upper_delta=(float)v[5]/1000.0f,.max_temperature=50.0f,.isolated_supported_confirmed=true};
   r=ARM_NOT_READY;if(!owned&&exclusive&&next_session&&next_session!=UINT32_MAX&&!trial.fault_latched&&io.begin){r=io.begin(c.motor_id,c.host_id);if(r==ARM_OK){owned=true;r=VelocityTrial_Prepare(&trial,&c,next_session++,1,now,true);if(r!=ARM_OK){io.end();owned=false;}}}
  }
 }
 else if(!strncmp(s,"confirm ",8)&&values(s+8,v,2,"")&&v[0]>0&&v[1]>0)r=owned?VelocityTrial_ConfirmReference(&trial,(uint32_t)v[0],(uint32_t)v[1],now):ARM_NOT_READY;
 else if(!strncmp(s,"arm ",4)&&values(s+4,v,2,"")&&v[0]>0&&v[1]>0)r=owned?VelocityTrial_Arm(&trial,(uint32_t)v[0],(uint32_t)v[1],now,exclusive):ARM_NOT_READY;
 else if(!strncmp(s,"run ",4)&&values(s+4,v,5,"")&&v[0]>0&&v[1]>0&&v[2]>=-100&&v[2]<=100&&v[3]>0&&v[3]<=2000&&v[4]>0&&v[4]<=100)r=owned?VelocityTrial_Run(&trial,(uint32_t)v[0],(uint32_t)v[1],(float)v[2]/1000.0f,(uint32_t)v[3],(float)v[4]/1000.0f,now,exclusive):ARM_NOT_READY;
 result(out,n,r,now);
 done:Platform_ExitCritical();return true;}
