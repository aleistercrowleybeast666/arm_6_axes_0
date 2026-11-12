#include "pid_cli.h"
#include "platform_lock.h"
#include "text_format.h"
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "commission_cli.h"
static CurrentPidTrial trial;static PidCliIo io;static bool owned,exclusive;static uint32_t next_session;
static uint32_t gains_u[6],last_emit,last_emit_seq;static bool streaming;
static PidCliOwner owner;static CurrentPidTrialConfig ram_config;static bool config_ready;
static uint32_t revision,lease_session[4],lease_generation;
static bool simple_selected,enable_pending;
static uint32_t seen_session,seen_nonce;static CurrentPidTrialMode seen_mode;static bool seen_reference,seen_fault;static PidCliOwner seen_owner;
static void bump(void){if(revision!=UINT32_MAX)++revision;}
static void refresh(void){if(seen_session!=trial.session||seen_nonce!=trial.last_nonce||seen_mode!=trial.mode||seen_reference!=trial.reference_confirmed||seen_fault!=trial.fault_latched||seen_owner!=owner){bump();seen_session=trial.session;seen_nonce=trial.last_nonce;seen_mode=trial.mode;seen_reference=trial.reference_confirmed;seen_fault=trial.fault_latched;seen_owner=owner;}}
static bool key_valid(const PidCliScreenKey*k){refresh();return k&&(k->gui_session[0]|k->gui_session[1]|k->gui_session[2]|k->gui_session[3])&&revision!=UINT32_MAX&&k->generation&&k->revision==revision&&k->session==trial.session&&trial.last_nonce!=UINT32_MAX&&k->nonce==trial.last_nonce+1U;}
static bool lease_valid(const PidCliScreenKey*k){return owner==PID_OWNER_SCREEN&&k->generation==lease_generation&&!memcmp(k->gui_session,lease_session,sizeof lease_session);}
static void update_gains(CurrentPidTrialConfig*c){c->position_gains=(CascadePidGains){gains_u[0]/1000000.0f,gains_u[1]/1000000.0f,gains_u[2]/1000000.0f};c->velocity_gains=(CascadePidGains){gains_u[3]/1000000.0f,gains_u[4]/1000000.0f,gains_u[5]/1000000.0f};}
static ArmResult prepare_config(CurrentPidTrialConfig*c,uint32_t now,PidCliOwner source){ArmResult r=ARM_NOT_READY;if(!owned&&exclusive&&next_session&&next_session!=UINT32_MAX&&!trial.fault_latched&&io.begin){r=io.begin(c->motor_id,c->host_id);if(r==ARM_OK){owned=true;r=CurrentPidTrial_Prepare(&trial,c,next_session++,1,now,true);if(r!=ARM_OK){if(io.end)io.end();owned=false;}else owner=source;}}return r;}

void PidCli_Init(PidCliIo x){io=x;CurrentPidTrial_Init(&trial,x.motor);owned=false;exclusive=false;next_session=x.seed;memset(gains_u,0,sizeof gains_u);last_emit=last_emit_seq=0;streaming=false;simple_selected=enable_pending=false;owner=PID_OWNER_NONE;config_ready=false;memset(&ram_config,0,sizeof ram_config);memset(lease_session,0,sizeof lease_session);lease_generation=0;revision=1;seen_session=seen_nonce=0;seen_mode=CPT_IDLE;seen_reference=seen_fault=false;seen_owner=PID_OWNER_NONE;}
/* Strict decimal tokens, no exponent, NaN, trailing text or integer wrap. */
static bool values(const char*s,int64_t*v,unsigned n,const char*tail){for(unsigned i=0;i<n;i++){bool neg=false;if(*s=='-'){neg=true;s++;}uint64_t x=0;unsigned d=0;while(*s>='0'&&*s<='9'){if(++d>10)return false;x=x*10U+(unsigned)(*s++-'0');if(x>UINT32_MAX)return false;}if(!d)return false;v[i]=neg?-(int64_t)x:(int64_t)x;if(i+1<n||*tail){if(*s++!=' ')return false;}}return !strcmp(s,tail);}
static bool run_values(const char*s,int64_t*v,bool*vel){char numbers[96];size_t n=0;unsigned spaces=0;const char*p=s;while(*p&&spaces<2){if(n+1>=sizeof numbers)return false;numbers[n++]=*p;if(*p++==' ')++spaces;}if(spaces!=2)return false;if(!strncmp(p,"pos ",4))*vel=false;else if(!strncmp(p,"vel ",4))*vel=true;else return false;p+=4;while(*p){if(n+1>=sizeof numbers)return false;numbers[n++]=*p++;}numbers[n]=0;return values(numbers,v,5,"");}
static bool gain_number(const char**p,uint32_t*out){uint32_t whole=0,frac=0;unsigned digits=0,fd=0;while(**p>='0'&&**p<='9'){if(++digits>3)return false;whole=whole*10U+(unsigned)(*(*p)++-'0');}if(**p=='.'){++*p;while(**p>='0'&&**p<='9'){if(++fd>6)return false;frac=frac*10U+(unsigned)(*(*p)++-'0');}}if(!digits||whole>200)return false;while(fd++<6)frac*=10;uint32_t x=whole*1000000U+frac;if(x>200000000U)return false;*out=x;return true;}
static void print_gains(char*out,size_t n){Text_Format(out,n,"PIDG pos=%lu.%06lu,%lu.%06lu,%lu.%06lu vel=%lu.%06lu,%lu.%06lu,%lu.%06lu pos_ready=%u vel_ready=%u current_cap_mA=%ld hard_cap_mA=500 slew_mA_s=1000\r\n",(unsigned long)(gains_u[0]/1000000),(unsigned long)(gains_u[0]%1000000),(unsigned long)(gains_u[1]/1000000),(unsigned long)(gains_u[1]%1000000),(unsigned long)(gains_u[2]/1000000),(unsigned long)(gains_u[2]%1000000),(unsigned long)(gains_u[3]/1000000),(unsigned long)(gains_u[3]%1000000),(unsigned long)(gains_u[4]/1000000),(unsigned long)(gains_u[4]%1000000),(unsigned long)(gains_u[5]/1000000),(unsigned long)(gains_u[5]%1000000),(gains_u[0]|gains_u[1]|gains_u[2])!=0,(gains_u[3]|gains_u[4]|gains_u[5])!=0,(long)lroundf((config_ready?ram_config.current_a:0.0f)*1000.0f));}
static void result(char*out,size_t n,ArmResult r,uint32_t now){Text_Format(out,n,"CP1 session=%lu next_nonce=%lu state=%u result=%u reference=%u stop_confirmed=%u age_ms=%lu powered_ms=%lu fault=%u stop_from=%u stop_reason=%u enabling=%u\r\n",(unsigned long)trial.session,(unsigned long)(trial.last_nonce+1U),trial.mode,r,trial.reference_confirmed,trial.stop_confirmed,(unsigned long)(trial.feedback.online?(uint32_t)(now-trial.feedback.last_rx_tick):UINT32_MAX),(unsigned long)(trial.ever_enabled?(uint32_t)(now-trial.power_ms):0),trial.fault_latched,trial.stop_from,trial.stop_reason,enable_pending);}
void PidCli_Stop(uint32_t now){Platform_EnterCritical();enable_pending=false;if(owned)CurrentPidTrial_Stop(&trial,ARM_NOT_READY,now);Platform_ExitCritical();}
void PidCli_Step(uint32_t now,bool idle){Platform_EnterCritical();exclusive=idle;if(owned){CurrentPidTrial_Step(&trial,now,idle);
if(enable_pending&&owner==PID_OWNER_CLI){
 ArmResult r=ARM_OK;
 if(trial.mode==CPT_READY){r=CurrentPidTrial_ConfirmReference(&trial,trial.session,trial.last_nonce+1U,now);if(r==ARM_OK)r=CurrentPidTrial_Arm(&trial,trial.session,trial.last_nonce+1U,now,idle);}
 if(r!=ARM_OK){enable_pending=false;CurrentPidTrial_Stop(&trial,r,now);}
 if(trial.mode==CPT_HOLDING||trial.mode==CPT_STOPPING||trial.mode==CPT_DONE||trial.mode==CPT_TRIPPED)enable_pending=false;
}
if(trial.mode==CPT_DONE||trial.mode==CPT_TRIPPED){if(io.end)io.end();owned=false;owner=PID_OWNER_NONE;}}refresh();Platform_ExitCritical();}
void PidCli_Receive(const CanFrame*f){Platform_EnterCritical();if(owned)(void)CurrentPidTrial_Receive(&trial,f);Platform_ExitCritical();}
bool PidCli_Execute(const char*s,uint32_t now,char*out,size_t n){if(strncmp(s,"motor pid ",10))return false;Platform_EnterCritical();s+=10;ArmResult r=ARM_INVALID_ARGUMENT;int64_t v[6];
 if(!strcmp(s,"help")){Text_Format(out,n,"pid select ID HOST PROFILE mA LOW_mrad HIGH_mrad isolated; gains pos|vel KP KI KD; selected; get; enable on|off; angle DEG ms (enable-relative); speed DEG_S ms; status; stop; stream on|off. IDLE=zero current, not position hold.\r\n");goto done;}
 if(!strcmp(s,"get")){print_gains(out,n);goto done;}
 if(!strcmp(s,"selected")){Text_Format(out,n,"PIDSEL selected=%u id=%u host=%u profile=%u cap_mA=%ld low_mrad=%ld high_mrad=%ld angle_origin=enable_reference idle=zero_current no_position_hold=1\r\n",simple_selected,ram_config.motor_id,ram_config.host_id,ram_config.profile,(long)lroundf(ram_config.current_a*1000),(long)lroundf(ram_config.lower_delta*1000),(long)lroundf(ram_config.upper_delta*1000));goto done;}

 if(!strcmp(s,"stream on")){streaming=true;CommissionCli_SetPidStream(true);Text_Format(out,n,"pid_stream=on no_motion=1\r\n");goto done;}
 if(!strcmp(s,"stream off")){streaming=false;CommissionCli_SetPidStream(false);Text_Format(out,n,"pid_stream=off no_motion=1\r\n");goto done;}
 if(owner==PID_OWNER_SCREEN&&strcmp(s,"status")&&strcmp(s,"stop")&&strcmp(s,"enable off")){result(out,n,ARM_NOT_READY,now);goto done;}
 if(!strncmp(s,"gains ",6)){const char*p=s+6;unsigned offset=0;if(!strncmp(p,"pos ",4))offset=0;else if(!strncmp(p,"vel ",4))offset=3;else {result(out,n,ARM_INVALID_ARGUMENT,now);goto done;}p+=4;uint32_t g[3];bool valid=true;for(unsigned i=0;i<3;i++){if(!gain_number(&p,&g[i])||(i<2&&*p++!=' ')){valid=false;break;}}if(*p)valid=false;if(!valid)r=ARM_INVALID_ARGUMENT;else if(owned||(trial.mode!=CPT_IDLE&&trial.mode!=CPT_DONE))r=ARM_NOT_READY;else{memcpy(gains_u+offset,g,sizeof g);CascadePid_Reset(&trial.position_pid);CascadePid_Reset(&trial.velocity_pid);trial.reference_confirmed=false;trial.session=0;bump();print_gains(out,n);goto done;}result(out,n,r,now);goto done;}
 if(!strcmp(s,"status")){result(out,n,trial.result,now);goto done;}
 if(enable_pending&&(!strncmp(s,"confirm ",8)||!strncmp(s,"arm ",4)||!strncmp(s,"run ",4))){result(out,n,ARM_NOT_READY,now);goto done;}
 if(!strcmp(s,"stop")||!strcmp(s,"enable off")){enable_pending=false;if(owned)CurrentPidTrial_Stop(&trial,ARM_OK,now);r=ARM_OK;}
 else if(!strcmp(s,"enable on")){
  r=ARM_NOT_READY;
  if(simple_selected&&config_ready&&!owned&&(trial.mode==CPT_IDLE||trial.mode==CPT_DONE)){
   CurrentPidTrialConfig c=ram_config;update_gains(&c);c.persistent_enable=true;
   r=prepare_config(&c,now,PID_OWNER_CLI);enable_pending=r==ARM_OK;
  }
 }
 else if(!strncmp(s,"angle ",6)||!strncmp(s,"speed ",6)){
  bool vel=!strncmp(s,"speed ",6),negative=false;const char*p=s+6;uint32_t fixed=0;int64_t duration[1];
  if(*p=='-'){negative=true;p++;}
  if(gain_number(&p,&fixed)&&*p++==' '&&values(p,duration,1,"")&&duration[0]>0&&duration[0]<=CPT_MAX_RUN_MS){
   r=ARM_NOT_READY;
   if(owned&&owner==PID_OWNER_CLI&&trial.config.persistent_enable&&trial.mode==CPT_HOLDING&&!enable_pending){
    float value=(negative?-1.0f:1.0f)*(float)fixed/1000000.0f*ROBOT_DEG_TO_RAD;
    float delta=trial.feedback.position_rad-trial.reference_rad;
    float target=vel?value:value-delta;
    float available=target>=0?trial.config.upper_delta-delta:delta-trial.config.lower_delta;
    float travel=fminf(CPT_MAX_TRAVEL,available);
    if(!vel&&(value<trial.config.lower_delta||value>trial.config.upper_delta))r=ARM_OUT_OF_LIMIT;
    else if(!vel&&fabsf(target)<0.001f)r=ARM_OK;
    else if(!(gains_u[3]|gains_u[4]|gains_u[5])||(!vel&&!(gains_u[0]|gains_u[1]|gains_u[2])))r=ARM_NOT_CONFIGURED;
    else if(travel<=0||(!vel&&fabsf(target)>travel))r=ARM_OUT_OF_LIMIT;
    else r=CurrentPidTrial_Run(&trial,trial.session,trial.last_nonce+1U,vel,target,(uint32_t)duration[0],travel,now,exclusive);
   }
  }
 }
 else if((!strncmp(s,"prepare ",8)&&values(s+8,v,6,"isolated"))||(!strncmp(s,"config ",7)&&values(s+7,v,6,"isolated"))||(!strncmp(s,"select ",7)&&values(s+7,v,6,"isolated"))){
  if(v[0]>=0&&v[0]<=127&&v[1]>=0&&v[1]<=127&&v[0]!=v[1]&&v[2]>=0&&v[2]<=1&&v[3]>=100&&v[3]<=500&&v[4]<0&&v[4]>=-175&&v[5]>0&&v[5]<=175){
   CurrentPidTrialConfig c={.motor_id=(uint8_t)v[0],.host_id=(uint8_t)v[1],.profile=(CyberGearProfile)v[2],.current_a=(float)v[3]/1000.0f,.max_speed=CPT_MAX_SPEED,.acceleration=CPT_MAX_ACCEL,.lower_delta=(float)v[4]/1000.0f,.upper_delta=(float)v[5]/1000.0f,.max_temperature=50.0f,.isolated_supported_confirmed=true,.current_slew_a_s=1.0f,.position_gains={(float)gains_u[0]/1000000.0f,(float)gains_u[1]/1000000.0f,(float)gains_u[2]/1000000.0f},.velocity_gains={(float)gains_u[3]/1000000.0f,(float)gains_u[4]/1000000.0f,(float)gains_u[5]/1000000.0f}};
   r=ARM_NOT_READY;if(!owned&&(trial.mode==CPT_IDLE||trial.mode==CPT_DONE)){ram_config=c;config_ready=true;simple_selected=!strncmp(s,"select ",7);bump();r=strncmp(s,"prepare ",8)?ARM_OK:prepare_config(&c,now,PID_OWNER_CLI);}
  }
 }
 else if(!strncmp(s,"confirm ",8)&&values(s+8,v,2,"")&&v[0]>0&&v[1]>0)r=owned?CurrentPidTrial_ConfirmReference(&trial,(uint32_t)v[0],(uint32_t)v[1],now):ARM_NOT_READY;
 else if(!strncmp(s,"arm ",4)&&values(s+4,v,2,"")&&v[0]>0&&v[1]>0)r=owned?CurrentPidTrial_Arm(&trial,(uint32_t)v[0],(uint32_t)v[1],now,exclusive):ARM_NOT_READY;
 else if(!strncmp(s,"run ",4)){bool vel=false;if(run_values(s+4,v,&vel)&&v[0]>0&&v[1]>0&&v[2]>=-100&&v[2]<=100&&v[3]>0&&v[3]<=2000&&v[4]>0&&v[4]<=100)r=!(gains_u[3]|gains_u[4]|gains_u[5])||(!vel&&!(gains_u[0]|gains_u[1]|gains_u[2]))?ARM_NOT_CONFIGURED:owned?CurrentPidTrial_Run(&trial,(uint32_t)v[0],(uint32_t)v[1],vel,(float)v[2]/1000.0f,(uint32_t)v[3],(float)v[4]/1000.0f,now,exclusive):ARM_NOT_READY;}
 result(out,n,r,now);
 done:refresh();Platform_ExitCritical();return true;}

bool PidCli_Poll(uint32_t now,char*out,size_t n){Platform_EnterCritical();bool emit=streaming&&CommissionCli_PidStream()&&trial.mode==CPT_RUNNING&&trial.feedback.online&&trial.feedback_seq!=last_emit_seq&&(uint32_t)(now-last_emit)>=50U;if(emit){last_emit=now;last_emit_seq=trial.feedback_seq;bool iq=CurrentPidTrial_CurrentFresh(&trial,now);long actual=iq?(long)lroundf(trial.measured_iq_a*1000.0f):-2147483647L;long target=(long)lroundf(trial.target_position*1000.0f),position=(long)lroundf(trial.feedback.position_rad*1000.0f),velocity=(long)lroundf(trial.feedback.velocity_rad_s*1000.0f),vref=(long)lroundf(trial.desired_velocity*1000.0f),command=(long)lroundf(trial.command_current*1000.0f);unsigned long age=trial.iq_valid?(unsigned long)(now-trial.iq_rx_ms):UINT32_MAX;if(CommissionCli_IsFireWater())Text_Format(out,n,"PCF:%lu,%ld,%ld,%ld,%ld,%ld,%ld,%u,%lu,%u,%u\r\n",(unsigned long)trial.feedback.last_rx_tick,target,position,vref,velocity,command,actual,iq,age,trial.mode,trial.velocity_mode);else Text_Format(out,n,"PC1 t_ms=%lu target_mrad=%ld actual_mrad=%ld vref_mrad_s=%ld actual_mrad_s=%ld iq_cmd_mA=%ld iq_actual_mA=%ld iq_valid=%u iq_age_ms=%lu state=%u velocity_mode=%u\r\n",(unsigned long)trial.feedback.last_rx_tick,target,position,vref,velocity,command,actual,iq,age,trial.mode,trial.velocity_mode);}Platform_ExitCritical();return emit;}

void PidCli_Snapshot(PidCliSnapshot*out){if(!out)return;Platform_EnterCritical();refresh();out->trial=trial;out->config=ram_config;update_gains(&out->config);memcpy(out->gains_u,gains_u,sizeof gains_u);out->config_ready=config_ready;out->revision=revision;out->owner=owner;Platform_ExitCritical();}
ArmResult PidCli_ScreenRequest(uint16_t action,const PidCliScreenKey*k,int32_t target,bool vel,uint32_t duration,uint32_t travel,uint32_t now){Platform_EnterCritical();ArmResult r=ARM_NOT_READY;
 if(!key_valid(k))goto finish;
 if(action==0x79){enable_pending=false;if(owned)CurrentPidTrial_Stop(&trial,ARM_OK,now);r=ARM_OK;goto finish;}
 if(action==0x70){if(owner!=PID_OWNER_NONE||owned||!config_ready||(trial.mode!=CPT_IDLE&&trial.mode!=CPT_DONE))goto finish;CurrentPidTrialConfig c=ram_config;update_gains(&c);r=prepare_config(&c,now,PID_OWNER_SCREEN);if(r==ARM_OK){memcpy(lease_session,k->gui_session,sizeof lease_session);lease_generation=k->generation;}goto finish;}
 if(!lease_valid(k))goto finish;
 if(action==0x7A)r=CurrentPidTrial_ConfirmReference(&trial,k->session,k->nonce,now);
 else if(action==0x7B)r=CurrentPidTrial_Arm(&trial,k->session,k->nonce,now,exclusive);
 else if(action==0x78){if(target < -100||target>100||!duration||duration>2000||!travel||travel>100)r=ARM_INVALID_ARGUMENT;else if(!(gains_u[3]|gains_u[4]|gains_u[5])||(!vel&&!(gains_u[0]|gains_u[1]|gains_u[2])))r=ARM_NOT_CONFIGURED;else r=CurrentPidTrial_Run(&trial,k->session,k->nonce,vel,target/1000.0f,duration,travel/1000.0f,now,exclusive);}
 else if(action==0x79){enable_pending=false;CurrentPidTrial_Stop(&trial,ARM_OK,now);r=ARM_OK;}
 finish:refresh();Platform_ExitCritical();return r;}
ArmResult PidCli_ScreenSetGains(const PidCliScreenKey*k,const uint32_t g[6],uint32_t now){(void)now;Platform_EnterCritical();ArmResult r=ARM_NOT_READY;if(key_valid(k)&&g&&!owned&&owner==PID_OWNER_NONE&&(trial.mode==CPT_IDLE||trial.mode==CPT_DONE)){r=ARM_OK;for(unsigned i=0;i<6;i++)if(g[i]>200000000U)r=ARM_INVALID_ARGUMENT;if(r==ARM_OK){memcpy(gains_u,g,sizeof gains_u);CascadePid_Reset(&trial.position_pid);CascadePid_Reset(&trial.velocity_pid);trial.reference_confirmed=false;trial.session=0;bump();}}refresh();Platform_ExitCritical();return r;}
void PidCli_ScreenClose(const uint32_t session[4],uint32_t generation,uint32_t now){Platform_EnterCritical();if(session&&owned&&owner==PID_OWNER_SCREEN&&generation==lease_generation&&!memcmp(session,lease_session,sizeof lease_session)){CurrentPidTrial_Stop(&trial,ARM_OK,now);refresh();}Platform_ExitCritical();}
