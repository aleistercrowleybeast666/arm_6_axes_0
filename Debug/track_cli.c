#include "track_cli.h"
#include "app_snapshot.h"
#include "motor_manager.h"
#include "text_format.h"
#include "track_buffer.h"
#include "path_execution_cli.h"
#include <string.h>
#include <stdint.h>
#define UPLOAD_IDLE_MS 30000U
static struct {bool active;uint32_t id,total,offset,expected_crc,crc,payload_crc,last_ms;char name[STORAGE_NAME_BYTES];uint8_t header_bytes[40],sample_bytes[12];TrackHeader header;} upload;
static uint32_t next_id,ticket;static StorageRequestType pending_type;static TrackResult last_result;static char completed_name[STORAGE_NAME_BYTES];
static bool idle(void){AppSnapshot a;App_GetSnapshot(&a);return !PathExecution_Busy()&&a.robot==ROBOT_DISABLED&&!MotorManager_IsArmed()&&(a.operation.state==OP_IDLE||a.operation.state==OP_DONE||a.operation.state==OP_ERROR)&&a.operation.file_state!=OP_FILE_PENDING;}
void TrackCli_Abort(void){if(upload.active){(void)TrackBuffer_Transfer(TRACK_OWNER_IMPORT,TRACK_OWNER_FREE);upload.active=false;last_result=TRACK_ABORTED;}}
void TrackCli_Init(void){TrackCli_Abort();memset(&upload,0,sizeof upload);ticket=0;next_id=0;last_result=TRACK_OK;completed_name[0]=0;}
static void expire(uint32_t now){if(upload.active&&((uint32_t)(now-upload.last_ms)>=UPLOAD_IDLE_MS||!idle()||TrackBuffer_GetOwner()!=TRACK_OWNER_IMPORT))TrackCli_Abort();}
static bool number(const char*s,uint32_t*out,unsigned base){if(!s||!*s)return false;uint32_t v=0;for(;*s;s++){unsigned x=*s>='0'&&*s<='9'?(unsigned)(*s-'0'):*s>='a'&&*s<='f'?(unsigned)(*s-'a'+10):*s>='A'&&*s<='F'?(unsigned)(*s-'A'+10):99;if(x>=base||v>(UINT32_MAX-x)/base)return false;v=v*base+x;}*out=v;return true;}
static unsigned split(char*s,char**v,unsigned max){unsigned n=0;while(*s){if(n==max)return max+1;v[n++]=s;while(*s&&*s!=' ')++s;if(*s){*s++=0;if(!*s||*s==' ')return max+1;}}return n;}
static void status(char*out,size_t n,TrackResult r){Text_Format(out,n,"PATHU result=%u active=%u id=%lu next=%lu total=%lu pending=%lu last=%u name=%s\r\n",r,upload.active,(unsigned long)upload.id,(unsigned long)upload.offset,(unsigned long)upload.total,(unsigned long)ticket,last_result,completed_name[0]?completed_name:"-");}
static TrackResult submit(StorageRequest*q){if(ticket)return TRACK_BUSY;TrackResult r=StorageService_Request(q,&ticket);if(r==TRACK_OK)pending_type=q->type;return r;}
bool TrackCli_Poll(uint32_t now,char*out,size_t n){expire(now);if(!ticket)return false;StorageResponse r;if(StorageService_TakeResult(ticket,&r)!=TRACK_OK)return false;uint32_t done=ticket;ticket=0;last_result=r.result;if(r.name[0])memcpy(completed_name,r.name,sizeof completed_name);
 Text_Format(out,n,"PATHDONE ticket=%lu op=%u result=%u name=%s count=%lu period_us=%lu model=%08lx payload_crc=%08lx motion_validated=0\r\n",(unsigned long)done,pending_type,r.result,r.name[0]?r.name:"-",(unsigned long)r.header.count,(unsigned long)r.header.period_us,(unsigned long)r.header.model_id,(unsigned long)r.header.payload_crc);return true;}
bool TrackCli_Execute(const char*line,uint32_t now,char*out,size_t n){if(strncmp(line,"path ",5))return false;expire(now);size_t len=strlen(line);if(len>=96){status(out,n,TRACK_BAD_FORMAT);return true;}char buf[96];memcpy(buf,line+5,len-4);char*v[8];unsigned argc=split(buf,v,8);TrackResult r=TRACK_BAD_FORMAT;uint32_t x=0,y=0,z=0;
 if(argc==1&&!strcmp(v[0],"help")){Text_Format(out,n,"path list OFFSET; info NAME|builtin N; refresh; model; import begin NAME BYTES CRC32hex; import data ID OFFSET HEX16bytes; import finish ID; import abort ID; status; execute NAME|builtin N; runstatus; stop\r\n");return true;}
 if(argc==1&&!strcmp(v[0],"model")){Text_Format(out,n,"PATHMODEL model=%08lx max_samples=4096 periods_us=10000,20000,40000 sample_bytes=12 geometry_confirmed=0 motion_requires_axis_commissioning=1\r\n",(unsigned long)TrackFormat_GetModelId());return true;}
 if(argc==1&&!strcmp(v[0],"status")){status(out,n,TRACK_OK);return true;}
 if(argc>=1&&!strcmp(v[0],"execute")){Text_Format(out,n,"PATHEXEC accepted=0 reason=six_axis_execution_unavailable motion_sent=0\r\n");return true;}
 if(argc==2&&!strcmp(v[0],"list")&&number(v[1],&x,10)){
  StorageSnapshot s;StorageService_GetSnapshot(&s);unsigned total=4+(s.mounted&&s.count<=MAX_CUSTOM_TRACKS?s.count:0);if(x>=total){status(out,n,TRACK_BAD_FORMAT);return true;}
  const char*names[3]={"-","-","-"};unsigned available[3]={0};const char*builtins[]={"home","small","medium","large"};
  for(unsigned i=0;i<3&&x+i<total;i++){unsigned k=x+i;if(k<4){names[i]=builtins[k];available[i]=k==0?1:s.factory_available[k-1];}else if(Storage_IsSafeName(s.names[k-4])){names[i]=s.names[k-4];available[i]=1;}}
  Text_Format(out,n,"PATHL rev=%lu total=%u mounted=%u offset=%lu next=%lu n0=%s a0=%u n1=%s a1=%u n2=%s a2=%u end=1\r\n",(unsigned long)s.revision,total,s.mounted,(unsigned long)x,(unsigned long)(x+3<total?x+3:total),names[0],available[0],names[1],available[1],names[2],available[2]);return true;
 }
 if(argc==1&&!strcmp(v[0],"refresh")){StorageRequest q={.type=STORAGE_SCAN_TRACKS};r=idle()?submit(&q):TRACK_BUSY;status(out,n,r);return true;}
 if(argc>=2&&!strcmp(v[0],"info")){
  StorageRequest q={.type=STORAGE_INFO_TRACK};if(argc==2&&Storage_IsSafeName(v[1])){strcpy(q.name,v[1]);r=idle()?submit(&q):TRACK_BUSY;}
  else if(argc==3&&!strcmp(v[1],"builtin")&&number(v[2],&x,10)&&x<4){if(x==0){Text_Format(out,n,"PATHINFO builtin=0 name=home file=0 motion_validated=0\r\n");return true;}q.factory=true;q.factory_index=x-1;strcpy(q.name,x==1?"small.bin":x==2?"medium.bin":"large.bin");r=idle()?submit(&q):TRACK_BUSY;}
  status(out,n,r);return true;
 }
 if(argc==5&&!strcmp(v[0],"import")&&!strcmp(v[1],"begin")&&Storage_IsSafeName(v[2])&&number(v[3],&x,10)&&number(v[4],&y,16)){
  if(x<64||x>TRACK_HEADER_BYTES+TRACK_MAX_SAMPLES*TRACK_SAMPLE_BYTES||(x-40)%12)r=TRACK_BAD_FORMAT;
  else if(upload.active||ticket||!idle()||next_id==UINT32_MAX)r=TRACK_BUSY;
  else {StorageSnapshot s;StorageService_GetSnapshot(&s);r=s.mounted?TrackBuffer_Transfer(TRACK_OWNER_FREE,TRACK_OWNER_IMPORT):TRACK_NOT_READY;if(r==TRACK_OK){memset(&upload,0,sizeof upload);upload.active=true;upload.id=++next_id;upload.total=x;upload.expected_crc=y;upload.crc=upload.payload_crc=UINT32_MAX;upload.last_ms=now;strcpy(upload.name,v[2]);completed_name[0]=0;}}
 }
 else if(argc==5&&!strcmp(v[0],"import")&&!strcmp(v[1],"data")&&number(v[2],&x,10)&&number(v[3],&y,10)){
  size_t chars=strlen(v[4]);uint8_t bytes[16];bool valid=chars&&chars<=32&&!(chars%2);for(size_t i=0;valid&&i<chars/2;i++){char two[3]={v[4][2*i],v[4][2*i+1],0};valid=number(two,&z,16);bytes[i]=(uint8_t)z;}
  if(!valid)r=TRACK_BAD_FORMAT;else if(!upload.active||x!=upload.id||y!=upload.offset)r=TRACK_NOT_READY;
  else if(chars/2>upload.total-upload.offset)r=TRACK_BAD_FORMAT;
  else {r=TRACK_OK;for(size_t i=0;i<chars/2&&r==TRACK_OK;i++){uint32_t at=upload.offset;uint8_t b=bytes[i];upload.crc=TrackCrc_Update(upload.crc,&b,1);
    if(at<40){upload.header_bytes[at]=b;if(at==39){r=TrackFormat_DecodeHeader(upload.header_bytes,&upload.header);if(r==TRACK_OK&&upload.total!=40+upload.header.count*12)r=TRACK_BAD_FORMAT;}}
    else {upload.payload_crc=TrackCrc_Update(upload.payload_crc,&b,1);upload.sample_bytes[(at-40)%12]=b;if((at-40)%12==11){TrackSample sample;TrackFormat_DecodeSample(upload.sample_bytes,&sample);r=TrackBuffer_Write(TRACK_OWNER_IMPORT,(at-40)/12,&sample);}}
    ++upload.offset;}upload.last_ms=now;if(r!=TRACK_OK){TrackCli_Abort();last_result=r;}}
 }
 else if(argc==3&&!strcmp(v[0],"import")&&!strcmp(v[1],"abort")&&number(v[2],&x,10)){r=upload.active&&upload.id==x?TRACK_OK:TRACK_NOT_READY;if(r==TRACK_OK)TrackCli_Abort();}
 else if(argc==3&&!strcmp(v[0],"import")&&!strcmp(v[1],"finish")&&number(v[2],&x,10)){
  if(!upload.active||x!=upload.id)r=TRACK_NOT_READY;
  else if(upload.offset!=upload.total)r=TRACK_BAD_FORMAT;
  else if((upload.crc^UINT32_MAX)!=upload.expected_crc||(upload.payload_crc^UINT32_MAX)!=upload.header.payload_crc){r=TRACK_BAD_CRC;TrackCli_Abort();last_result=r;}
  else {r=TrackBuffer_SetHeader(TRACK_OWNER_IMPORT,&upload.header);if(r==TRACK_OK){StorageRequest q={.type=STORAGE_IMPORT_TRACK};strcpy(q.name,upload.name);r=submit(&q);if(r==TRACK_OK)upload.active=false;}}
 }
 status(out,n,r);return true;
}
