#include "path_execution_cli.h"
#include "platform_lock.h"
#include "storage_service.h"
#include "track_buffer.h"
#include "text_format.h"
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <math.h>
static SixAxisPath run;static SixAxisPathConfig staged;static PathExecutionIo io;
static uint8_t mapped,limited;static uint32_t ticket;static bool cancelled,lease;static TrackResult load_result;
static bool session;static char selected_name[STORAGE_NAME_BYTES];static int selected_factory;
static const float md=ROBOT_DEG_TO_RAD/1000.0f;
static bool busy(void){return ticket||lease||SixAxisPath_Active(&run);}
bool PathExecution_Busy(void){Platform_EnterCritical();bool b=busy();Platform_ExitCritical();return b;}
void PathExecution_Init(PathExecutionIo i){io=i;memset(&staged,0,sizeof staged);mapped=limited=0;ticket=0;cancelled=lease=session=false;selected_name[0]=0;selected_factory=-1;load_result=TRACK_OK;SixAxisPath_Init(&run,i.motor);}
static void cleanup(void){if(lease&&!SixAxisPath_Active(&run)){if(io.end)io.end();lease=false;(void)TrackBuffer_Transfer(TRACK_OWNER_PLAYER,TRACK_OWNER_FREE);}}
void PathExecution_Stop(uint32_t now){Platform_EnterCritical();cancelled=true;if(lease)SixAxisPath_Stop(&run,ARM_OUTPUT_DISABLED,now);cleanup();Platform_ExitCritical();}
void PathExecution_Receive(const CanFrame*f){Platform_EnterCritical();(void)SixAxisPath_Receive(&run,f);Platform_ExitCritical();}
void PathExecution_Step(uint32_t now,bool exclusive){Platform_EnterCritical();
 if(ticket){StorageResponse s;if(StorageService_TakeResult(ticket,&s)==TRACK_OK){ticket=0;load_result=s.result;
  if(s.result==TRACK_OK){
   if(cancelled||!exclusive||!io.available||!io.available()){(void)TrackBuffer_Transfer(TRACK_OWNER_READY,TRACK_OWNER_FREE);run.result=ARM_NOT_READY;}
   else{uint8_t ids[6];for(unsigned j=0;j<6;j++)ids[j]=run.config.axis[j].motor_id;
    ArmResult r=io.begin?io.begin(ids,run.config.host_id):ARM_NOT_READY;
    if(r==ARM_OK){lease=true;if(TrackBuffer_Transfer(TRACK_OWNER_READY,TRACK_OWNER_PLAYER)!=TRACK_OK)r=ARM_NOT_READY;else {TrackHeader h=TrackBuffer_GetHeader();r=SixAxisPath_Start(&run,TrackBuffer_GetSamples(TRACK_OWNER_PLAYER),&h,now,true);}}
    if(r!=ARM_OK){run.result=r;if(!SixAxisPath_Active(&run)){if(lease&&io.end)io.end();lease=false;(void)TrackBuffer_Transfer(TRACK_OWNER_PLAYER,TRACK_OWNER_FREE);(void)TrackBuffer_Transfer(TRACK_OWNER_READY,TRACK_OWNER_FREE);}}
   }
  }else run.result=ARM_NOT_READY;
 }}
 if(lease){SixAxisPath_Step(&run,now,exclusive);}
 cleanup();Platform_ExitCritical();}
static ArmResult request(const char*name,int factory){
 if(busy())return ARM_NOT_READY;
 if(!run.configured)return ARM_NOT_CONFIGURED;
 if(!io.available||!io.available()||TrackBuffer_GetOwner()!=TRACK_OWNER_FREE)return ARM_NOT_READY;
 StorageRequest q={.type=STORAGE_LOAD_TRACK};
 if(factory>=0&&factory<3){q.factory=true;q.factory_index=(unsigned)factory;}
 else if(name&&Storage_IsSafeName(name)){strcpy(q.name,name);}else return ARM_INVALID_ARGUMENT;
 for(unsigned j=0;j<6;j++){q.limits.lower_rad.q[j]=run.config.axis[j].lower_rad;q.limits.upper_rad.q[j]=run.config.axis[j].upper_rad;q.motion.velocity_rad_s.q[j]=run.config.axis[j].max_speed_rad_s;q.motion.acceleration_rad_s2.q[j]=run.config.axis[j].max_accel_rad_s2;}
 load_result=StorageService_Request(&q,&ticket);if(load_result!=TRACK_OK)return ARM_NOT_READY;
 cancelled=false;session=true;selected_factory=factory;selected_name[0]=0;if(name)strcpy(selected_name,name);run.result=ARM_OK;run.mode=SAP_IDLE;run.stop_confirmed=false;run.run_ms=0;return ARM_OK;
}
void PathExecution_Snapshot(PathExecutionSnapshot*s){if(!s)return;Platform_EnterCritical();memset(s,0,sizeof(*s));s->configured=run.configured&&io.motor.permitted;s->active=busy();s->session=session;s->stop_confirmed=run.stop_confirmed;s->result=run.result;s->load_result=load_result;
 if(session){OperationSnapshot*o=&s->operation;o->factory_index=selected_factory;strcpy(o->name,selected_name);o->result=run.result;o->track_result=load_result;o->aborted=cancelled;o->elapsed_ms=run.run_ms?run.last_step_ms-run.run_ms:0;o->samples=run.header.count;
  o->state=ticket?OP_LOADING:run.mode==SAP_STOPPING?OP_SOFT_STOPPING:SixAxisPath_Active(&run)?OP_EXECUTING:run.mode==SAP_DONE&&run.stop_confirmed?OP_DONE:OP_ERROR;
 }
 Platform_ExitCritical();}
bool PathExecution_Command(const AppCommand*c,uint32_t now,ArmResult*r){if(!c||!r)return false;Platform_EnterCritical();bool handled=true;
 if(c->type==CMD_EXEC_CUSTOM)*r=request(c->name,-1);
 else if(c->type==CMD_ACKNOWLEDGE&&session&&!busy()){session=false;*r=ARM_OK;}
 else if(c->type==CMD_SOFT_STOP&&session){PathExecution_Stop(now);*r=ARM_OK;}
 else {handled=false;}
 Platform_ExitCritical();return handled;
}
static bool integer(const char*s,int32_t*out){if(!s||!*s)return false;errno=0;char*e;long v=strtol(s,&e,10);if(errno||*e||v<INT32_MIN||v>INT32_MAX)return false;*out=(int32_t)v;return true;}
static unsigned split(char*s,char**v){unsigned n=0;while(*s){if(n==10)return 11;v[n++]=s;while(*s&&*s!=' ')s++;if(*s)*s++=0;}return n;}
static void status(char*out,size_t n,ArmResult r){Text_Format(out,n,"PATHRUN result=%u state=%u configured=%u loading=%lu load_result=%u active=%u stop_confirmed=%u mapped=%u limited=%u elapsed_ms=%lu mode=1\r\n",r,run.mode,run.configured,(unsigned long)ticket,load_result,busy(),run.stop_confirmed,mapped,limited,(unsigned long)(run.run_ms?run.last_step_ms-run.run_ms:0));}
static bool execute_locked(const char*line,uint32_t now,char*out,size_t n){
 if(strncmp(line,"path ",5)){return false;}
 char b[96];size_t len=strlen(line+5);if(len>=sizeof b)return false;memcpy(b,line+5,len+1);char*v[10];unsigned c=split(b,v);if(!c)return false;
 if(strcmp(v[0],"axis")&&strcmp(v[0],"limits")&&strcmp(v[0],"commit")&&strcmp(v[0],"execute")&&strcmp(v[0],"stop")&&strcmp(v[0],"runstatus")&&strcmp(v[0],"feedback"))return false;
 ArmResult r=ARM_INVALID_ARGUMENT;int32_t x[9]={0};bool nums=true;for(unsigned i=1;i<c&&i<10;i++)if(!integer(v[i],x+i-1))nums=false;
 if(c==1&&!strcmp(v[0],"runstatus")){status(out,n,run.result);return true;}
 if(c==1&&!strcmp(v[0],"stop")){PathExecution_Stop(now);status(out,n,run.result);return true;}
 if(c==2&&!strcmp(v[0],"feedback")&&nums&&x[0]>=1&&x[0]<=6){unsigned j=(unsigned)x[0]-1;CyberGearState*f=&run.feedback[j];Text_Format(out,n,"PATHFB axis=%ld id=%u valid=%u motor_mdeg=%ld age_ms=%lu\r\n",(long)x[0],run.config.axis[j].motor_id,run.seq[j]!=0,(long)(f->position_rad/md),(unsigned long)(now-f->last_rx_tick));return true;}
 if(busy()){status(out,n,ARM_NOT_READY);return true;}
 if(c==6&&!strcmp(v[0],"axis")&&nums&&x[0]>=1&&x[0]<=6&&x[1]>=0&&x[1]<=127&&x[2]>=0&&x[2]<=1&&(x[3]==1||x[3]==-1)&&x[4]>=-720000&&x[4]<=720000){unsigned j=(unsigned)x[0]-1;SixAxisPathAxisConfig*a=staged.axis+j;a->motor_id=(uint8_t)x[1];a->profile=(CyberGearProfile)x[2];a->sign=(int8_t)x[3];a->zero_rad=x[4]*md;mapped|=1U<<j;run.configured=false;r=ARM_OK;}
 else if(c==7&&!strcmp(v[0],"limits")&&nums&&x[0]>=1&&x[0]<=6&&x[1]<x[2]&&x[1]>=-720000&&x[2]<=720000&&x[3]>0&&x[3]<=28000&&x[4]>0&&x[4]<=60000&&x[5]>0&&x[5]<=500){unsigned j=(unsigned)x[0]-1;SixAxisPathAxisConfig*a=staged.axis+j;a->lower_rad=x[1]*md;a->upper_rad=x[2]*md;a->max_speed_rad_s=x[3]*md;a->max_accel_rad_s2=x[4]*md;a->current_limit_a=x[5]/1000.0f;limited|=1U<<j;run.configured=false;r=ARM_OK;}
 else if(c==2&&!strcmp(v[0],"commit")&&nums&&x[0]>=0&&x[0]<=127&&mapped==63&&limited==63){staged.host_id=(uint8_t)x[0];staged.model_id=TrackFormat_GetModelId();staged.start_tolerance_rad=0.04f;staged.following_error_rad=0.15f;staged.max_temperature_c=60;staged.commissioned=true;for(unsigned j=0;j<6;j++)staged.axis[j].commissioned=true;r=SixAxisPath_Configure(&run,&staged);}
 else if(!strcmp(v[0],"execute")){
  if(c==2&&Storage_IsSafeName(v[1]))r=request(v[1],-1);
  else if(c==3&&!strcmp(v[1],"builtin")&&integer(v[2],x)&&x[0]>=1&&x[0]<=3)r=request(NULL,x[0]-1);

 }
 status(out,n,r);return true;
}
bool PathExecution_Execute(const char*l,uint32_t now,char*out,size_t n){Platform_EnterCritical();bool r=execute_locked(l,now,out,n);Platform_ExitCritical();return r;}
