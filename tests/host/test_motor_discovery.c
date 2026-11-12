#include "motor_discovery.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned sends;static CanFrame last;static ArmResult send_result=ARM_OK;
static ArmResult send_read(void*ctx,const CanFrame*f){
 (void)ctx;++sends;last=*f;
 assert(f->extended&&!f->remote&&f->dlc==8);
 assert((f->ext_id>>24)==CG_READ_PARAM); /* Never ID write/zero/enable/motion */
 assert(f->data[0]==5&&f->data[1]==0x70);
 for(unsigned i=2;i<8;i++)assert(f->data[i]==0);
 return send_result;
}
static CanFrame reply(const MotorDiscovery*d,uint32_t now){
 CanFrame f={.extended=true,.dlc=8,.tick=now};
 f.ext_id=((uint32_t)CG_READ_PARAM<<24)|((uint32_t)d->candidate<<8)|d->host_id;
 f.data[0]=5;f.data[1]=0x70;f.data[4]=2;return f;
}
static void begin(MotorDiscovery*d,uint8_t host,uint32_t now){
 sends=0;send_result=ARM_OK;MotorDiscovery_Init(d,(MotorDiscoveryIo){send_read,NULL});
 assert(MotorDiscovery_Start(d,host,now)==ARM_OK);assert(sends==0);
 MotorDiscovery_Step(d,now);assert(sends==1&&d->pending);
}
static void scan(MotorDiscovery*d,uint8_t host,uint32_t start,unsigned a,unsigned b){
 begin(d,host,start);
 for(unsigned i=0;i<130&&d->status==MD_SCANNING;i++){
  uint32_t t=start+i*MOTOR_DISCOVERY_REPLY_MS;
  if(d->candidate==a||d->candidate==b){
   CanFrame f=reply(d,t+1);assert(MotorDiscovery_Receive(d,&f)==ARM_OK);
   assert(MotorDiscovery_Receive(d,&f)==ARM_OK); /* duplicate is not second ID */
  }
  MotorDiscovery_Step(d,t+MOTOR_DISCOVERY_REPLY_MS);
 }
 assert(d->status!=MD_SCANNING);
}
int main(void){
 MotorDiscovery d;scan(&d,0,100,3,3);assert(d.status==MD_UNIQUE&&d.unique_id==3&&d.response_ids==1&&sends==127);
 scan(&d,0,100,3,5);assert(d.status==MD_MULTIPLE&&d.unique_id==0&&d.response_ids==2);
 scan(&d,0,100,0,0);assert(d.status==MD_NONE&&d.unique_id==0);
 scan(&d,3,100,3,5);assert(d.status==MD_UNIQUE&&d.unique_id==5&&sends==127);
 scan(&d,0,UINT32_MAX-50,126,126);assert(d.status==MD_UNIQUE&&d.unique_id==126);
 begin(&d,0,100);CanFrame good=reply(&d,101),f;
 f=good;f.ext_id^=1;assert(MotorDiscovery_Receive(&d,&f)!=ARM_OK);
 f=good;f.ext_id^=1U<<8;assert(MotorDiscovery_Receive(&d,&f)!=ARM_OK);
 f=good;f.ext_id|=1U<<29;assert(MotorDiscovery_Receive(&d,&f)!=ARM_OK);
 f=good;f.extended=false;assert(MotorDiscovery_Receive(&d,&f)!=ARM_OK);
 f=good;f.remote=true;assert(MotorDiscovery_Receive(&d,&f)!=ARM_OK);
 f=good;f.dlc=7;assert(MotorDiscovery_Receive(&d,&f)!=ARM_OK);
 f=good;f.data[1]=0x71;assert(MotorDiscovery_Receive(&d,&f)!=ARM_OK);
 for(unsigned i=2;i<5;i++){f=good;f.data[i]=0xff;assert(MotorDiscovery_Receive(&d,&f)!=ARM_OK);}
 f=good;f.tick=99;assert(MotorDiscovery_Receive(&d,&f)!=ARM_OK);
 f=good;f.tick=120;assert(MotorDiscovery_Receive(&d,&f)!=ARM_OK);
 assert(d.response_ids==0);
 f=good;f.tick=100;assert(MotorDiscovery_Receive(&d,&f)==ARM_OK);assert(d.response_ids==1);
 assert(MotorDiscovery_Receive(&d,&good)==ARM_OK);
 MotorDiscovery_Step(&d,201);assert(d.status==MD_FAILED&&d.unique_id==0); /* stalled partial scan not unique */
 begin(&d,0,100);MotorDiscovery_Cancel(&d);assert(MotorDiscovery_Receive(&d,&good)!=ARM_OK);
 assert(MotorDiscovery_Start(&d,0,200)==ARM_OK);MotorDiscovery_Step(&d,200);
 assert(MotorDiscovery_Receive(&d,&good)!=ARM_OK&&d.response_ids==0); /* prior round */
 send_result=ARM_NOT_READY;MotorDiscovery_Step(&d,220);assert(d.status==MD_FAILED);
 assert(MotorDiscovery_Start(&d,255,300)==ARM_INVALID_ARGUMENT);
 /* Hardware-observed mode0 response: unused bytes must not hide ID7. */
 begin(&d,0,100);for(unsigned i=0;i<6;i++)MotorDiscovery_Step(&d,120+i*20);
 assert(d.candidate==7);f=(CanFrame){.extended=true,.dlc=8,.tick=221,.ext_id=0x11000700,.data={5,0x70,0,0,0,0x33,0x31,4}};
 assert(MotorDiscovery_Receive(&d,&f)==ARM_OK&&d.response_ids==1&&d.unique_id==7);
 for(uint32_t t=240;d.status==MD_SCANNING;t+=20)MotorDiscovery_Step(&d,t);
 assert(d.status==MD_UNIQUE&&d.unique_id==7);
 puts("motor_discovery: PASS (read-only mock CAN, no hardware)");
 return 0;
}
