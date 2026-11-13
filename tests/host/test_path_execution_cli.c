#include "path_execution_cli.h"
#include "business_mock.h"
#include "track_buffer.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned begins,ends,sends;static bool avail=true;
static bool available(void){return avail;}
static ArmResult begin(const uint8_t id[6],uint8_t h){assert(h==0&&id[5]==6);begins++;return ARM_OK;}
static void end(void){ends++;}
static ArmResult arm(void*c){(void)c;return ARM_OK;}
static void revoke(void*c){(void)c;}
static ArmResult send(void*c,const CanFrame*f,size_t n){(void)c;(void)f;sends+=(unsigned)n;return ARM_OK;}
static char out[256];
static void cmd(const char*s){assert(PathExecution_Execute(s,100,out,sizeof out));}
static void file(void){uint8_t b[64];TrackSample s={{0}};TrackFormat_EncodeSample(&s,b+40);TrackFormat_EncodeSample(&s,b+52);TrackHeader h={.count=2,.period_us=10000,.model_id=TrackFormat_GetModelId(),.payload_crc=TrackCrc_Update(UINT32_MAX,b+40,24)^UINT32_MAX};TrackFormat_EncodeHeader(&h,b);assert(BusinessMock_PutFile("/tracks/custom/test.bin",b,sizeof b)==TRACK_OK);}
int main(void){BusinessMock_Reset();StorageService_Init();StorageRequest q={.type=STORAGE_MOUNT};uint32_t t;StorageResponse r;assert(StorageService_Request(&q,&t)==TRACK_OK);assert(StorageService_ProcessOne());assert(StorageService_TakeResult(t,&r)==TRACK_OK);assert(r.result==TRACK_OK);file();
 PathExecution_Init((PathExecutionIo){.motor={arm,send,revoke,0,true},.begin=begin,.end=end,.available=available});
 cmd("path execute test.bin");assert(strstr(out,"result=9"));assert(!PathExecution_Busy()&&!begins);
 cmd("path commit 0");assert(strstr(out,"configured=0"));
 for(unsigned j=1;j<=6;j++){char b[96];snprintf(b,sizeof b,"path axis %u %u 0 1 0",j,j);cmd(b);assert(strstr(out,"result=0"));snprintf(b,sizeof b,"path limits %u -10000 10000 10000 20000 100",j);cmd(b);assert(strstr(out,"result=0"));}
 cmd("path commit 0");assert(strstr(out,"configured=1"));assert(!sends&&!begins);
 cmd("path execute test.bin");assert(PathExecution_Busy());cmd("path axis 1 2 0 1 0");assert(strstr(out,"result=3"));
 cmd("path stop");assert(StorageService_ProcessOne());PathExecution_Step(105,true);assert(!PathExecution_Busy()&&!begins&&TrackBuffer_GetOwner()==TRACK_OWNER_FREE);
 cmd("path execute test.bin");assert(StorageService_ProcessOne());PathExecution_Step(110,true);assert(begins==1&&sends==6&&PathExecution_Busy());assert(TrackBuffer_GetOwner()==TRACK_OWNER_PLAYER);
 PathExecution_Stop(115);PathExecution_Step(700,true);assert(!PathExecution_Busy()&&ends==1&&TrackBuffer_GetOwner()==TRACK_OWNER_FREE);cmd("path runstatus");assert(strstr(out,"stop_confirmed=0"));
 AppCommand c={.type=CMD_ACKNOWLEDGE};ArmResult result;assert(PathExecution_Command(&c,700,&result)&&result==ARM_OK);PathExecutionSnapshot snap;PathExecution_Snapshot(&snap);assert(!snap.session);
 c=(AppCommand){.type=CMD_EXEC_CUSTOM};strcpy(c.name,"test.bin");assert(PathExecution_Command(&c,700,&result)&&result==ARM_OK);PathExecution_Snapshot(&snap);assert(snap.session&&snap.active&&snap.operation.state==OP_LOADING);PathExecution_Stop(705);assert(StorageService_ProcessOne());PathExecution_Step(710,true);PathExecution_Snapshot(&snap);assert(!snap.active&&snap.operation.state==OP_ERROR&&snap.operation.aborted);
 avail=false;cmd("path execute test.bin");assert(!PathExecution_Busy());assert(!PathExecution_Execute("path model",0,out,sizeof out));puts("path execution configuration/load/cancel/ownership tests PASS");return 0;}

