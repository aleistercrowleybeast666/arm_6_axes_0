#include "commission_cli.h"
#include "platform_lock.h"
#include "text_format.h"
#include <string.h>
#include <math.h>
static MotorDiscovery discovery;
static bool available;
static bool watching,telemetry_pending,firewater,pid_stream;
static uint8_t watch_id,watch_host;
static CyberGearProfile watch_profile;
static CyberGearState telemetry;
static uint32_t telemetry_seq,last_print;
void CommissionCli_Init(MotorDiscoveryIo io){MotorDiscovery_Init(&discovery,io);available=false;watching=false;telemetry_pending=false;telemetry_seq=last_print=0;firewater=false;pid_stream=false;}
void CommissionCli_Cancel(void){Platform_EnterCritical();MotorDiscovery_Cancel(&discovery);available=false;Platform_ExitCritical();}
void CommissionCli_Step(uint32_t now,bool idle){Platform_EnterCritical();available=idle;if(!idle)MotorDiscovery_Cancel(&discovery);else MotorDiscovery_Step(&discovery,now);Platform_ExitCritical();}
void CommissionCli_Receive(const CanFrame*f){Platform_EnterCritical();(void)MotorDiscovery_Receive(&discovery,f);if(watching && CyberGear_DecodeFeedback(f,watch_id,watch_host,watch_profile,&telemetry)==ARM_OK){++telemetry_seq;telemetry_pending=true;}Platform_ExitCritical();}
static bool host_number(const char*s,uint8_t*out){unsigned v=0,n=0;if(!*s)return false;for(;*s;++s){if(*s<'0'||*s>'9'||++n>3)return false;v=v*10U+(unsigned)(*s-'0');}if(v>127)return false;*out=(uint8_t)v;return true;}
static bool triple(const char*s,unsigned*out){for(unsigned i=0;i<3;++i){unsigned v=0,d=0;while(*s>='0'&&*s<='9'){if(++d>3)return false;v=v*10U+(unsigned)(*s++-'0');}if(!d)return false;out[i]=v;if(i<2){if(*s++!=' ')return false;}else if(*s)return false;}return true;}
bool CommissionCli_Execute(const char*line,uint32_t now,char*out,size_t n){
 if(strncmp(line,"motor ",6))return false;
 Platform_EnterCritical();
 if(!strcmp(line,"motor help"))Text_Format(out,n,"motor scan <host 0..127> | motor status | motor cancel\r\nRead-only ID0..127 except host. motor watch ID HOST PROFILE; motor format arm1|firewater; motor test help.\r\n");
 else if(!strcmp(line,"motor format firewater")){firewater=true;Text_Format(out,n,"format=firewater no_motion=1\r\n");}
 else if(!strcmp(line,"motor format arm1")){firewater=false;Text_Format(out,n,"format=arm1 no_motion=1\r\n");}
 else if(!strcmp(line,"motor unwatch")){watching=false;telemetry_pending=false;Text_Format(out,n,"watch off\r\n");}
 else if(!strncmp(line,"motor watch ",12)){unsigned v[3];if(triple(line+12,v) && v[0]<=127 && v[1]<=127 && v[0]!=v[1] && v[2]<=1){watch_id=(uint8_t)v[0];watch_host=(uint8_t)v[1];watch_profile=(CyberGearProfile)v[2];watching=true;pid_stream=false;telemetry_pending=false;Text_Format(out,n,"watch passive; no CAN TX; raw motor coordinate, not joint zero\r\n");}else Text_Format(out,n,"watch invalid  id host profile(0=4pi,1=12.5)\r\n");}
 else if(!strcmp(line,"motor status"))Text_Format(out,n,"discovery=%u result=%u count=%u id=%u; one responding ID is NOT physical uniqueness; discovery_only=1\r\n",discovery.status,discovery.result,discovery.response_ids,discovery.unique_id);
 else if(!strcmp(line,"motor cancel")){MotorDiscovery_Cancel(&discovery);Text_Format(out,n,"discovery cancelled (NOT motor stop)\r\n");}
 else if(!strncmp(line,"motor scan ",11)){uint8_t host;ArmResult r=ARM_INVALID_ARGUMENT;if(host_number(line+11,&host))r=available?MotorDiscovery_Start(&discovery,host,now):ARM_NOT_READY;Text_Format(out,n,"scan result=%u; poll motor status; no ID/zero/enable writes\r\n",r);}
 else Text_Format(out,n,"unsupported; use motor help; discovery_only=1\r\n");
 Platform_ExitCritical();return true;
}

bool CommissionCli_Poll(uint32_t now,char*out,size_t n){Platform_EnterCritical();bool emit=watching&&telemetry_pending&&(uint32_t)(now-last_print)>=50U;if(emit){telemetry_pending=false;last_print=now;if(firewater)Text_Format(out,n,"ARMF:%lu,%ld,%ld,%ld,%ld,%u,%u,%lu\r\n",(unsigned long)telemetry.last_rx_tick,(long)lroundf(telemetry.position_rad*1000.0f),(long)lroundf(telemetry.velocity_rad_s*1000.0f),(long)lroundf(telemetry.torque_nm*1000.0f),(long)lroundf(telemetry.temperature_c*10.0f),telemetry.mode,telemetry.fault,(unsigned long)(now-telemetry.last_rx_tick));else Text_Format(out,n,"ARM1 seq=%lu t_ms=%lu age_ms=%lu id=%u profile=%u pos_mrad=%ld vel_mrad_s=%ld torque_mNm=%ld temp_c10=%ld state=%u fault=%u\r\n",(unsigned long)telemetry_seq,(unsigned long)telemetry.last_rx_tick,(unsigned long)(now-telemetry.last_rx_tick),watch_id,watch_profile,(long)lroundf(telemetry.position_rad*1000.0f),(long)lroundf(telemetry.velocity_rad_s*1000.0f),(long)lroundf(telemetry.torque_nm*1000.0f),(long)lroundf(telemetry.temperature_c*10.0f),telemetry.mode,telemetry.fault);}Platform_ExitCritical();return emit;}

bool CommissionCli_IsFireWater(void){return firewater;}
void CommissionCli_Unwatch(void){Platform_EnterCritical();watching=false;telemetry_pending=false;Platform_ExitCritical();}

void CommissionCli_SetPidStream(bool on){Platform_EnterCritical();pid_stream=on;if(on){watching=false;telemetry_pending=false;}Platform_ExitCritical();}
bool CommissionCli_PidStream(void){return pid_stream;}
