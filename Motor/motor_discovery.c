#include "motor_discovery.h"
#include <string.h>
void MotorDiscovery_Init(MotorDiscovery*d,MotorDiscoveryIo io)
{
 if(d){memset(d,0,sizeof(*d));d->io=io;d->status=MD_IDLE;}
}
ArmResult MotorDiscovery_Start(MotorDiscovery*d,uint8_t host,uint32_t now)
{
 if(!d||host>0x7f||!d->io.send)return ARM_INVALID_ARGUMENT;
 if(d->status==MD_SCANNING)return ARM_NOT_READY;
 MotorDiscoveryIo io=d->io;MotorDiscovery_Init(d,io);
 d->host_id=host;d->candidate=MOTOR_DISCOVERY_FIRST_ID;
 d->start_ms=d->last_step_ms=now;d->status=MD_SCANNING;d->result=ARM_OK;
 return ARM_OK;
}
void MotorDiscovery_Cancel(MotorDiscovery*d)
{
 if(d){d->pending=false;d->unique_id=0;d->status=MD_IDLE;d->result=ARM_NOT_READY;}
}
static void fail(MotorDiscovery*d,ArmResult result)
{
 d->pending=false;d->unique_id=0;d->status=MD_FAILED;d->result=result;
}
void MotorDiscovery_Step(MotorDiscovery*d,uint32_t now)
{
 if(!d||d->status!=MD_SCANNING)return;
 if((uint32_t)(now-d->last_step_ms)>MOTOR_DISCOVERY_MAX_GAP_MS
    ||(uint32_t)(now-d->start_ms)>=MOTOR_DISCOVERY_TOTAL_MS){fail(d,ARM_TIMEOUT);return;}
 d->last_step_ms=now;
 if(d->pending){
  if((uint32_t)(now-d->request_ms)<MOTOR_DISCOVERY_REPLY_MS)return;
  d->pending=false;++d->candidate;
 }
 if(d->candidate==d->host_id)++d->candidate;
 if(d->candidate>MOTOR_DISCOVERY_LAST_ID){
  if(d->response_ids==1)d->status=MD_UNIQUE;
  else {d->unique_id=0;d->status=d->response_ids?MD_MULTIPLE:MD_NONE;}
  return;
 }
 CanFrame f;memset(&f,0,sizeof(f));f.extended=true;f.dlc=8;
 f.ext_id=((uint32_t)CG_READ_PARAM<<24)|((uint32_t)d->host_id<<8)|d->candidate;
 f.data[0]=0x05;f.data[1]=0x70;
 /* Publish pending only after a successful queued read. No writes or enable. */
 ArmResult r=d->io.send(d->io.context,&f);
 if(r!=ARM_OK){fail(d,r);return;}
 d->request_ms=now;d->pending=true;
}
ArmResult MotorDiscovery_Receive(MotorDiscovery*d,const CanFrame*f)
{
 if(!d||!f)return ARM_INVALID_ARGUMENT;
 if(d->status!=MD_SCANNING||!d->pending)return ARM_NOT_READY;
 uint32_t expected=((uint32_t)CG_READ_PARAM<<24)|((uint32_t)d->candidate<<8)|d->host_id;
 uint32_t age=(uint32_t)(f->tick-d->request_ms);
 if(!f->extended||f->remote||f->dlc!=8||f->ext_id!=expected
    ||f->data[0]!=0x05||f->data[1]!=0x70||f->data[2]||f->data[3]
    ||f->data[4]>3)
    return ARM_INVALID_ARGUMENT;
 /* run_mode is uint8 in Byte4; Bytes5..7 are unspecified padding.
    Actual motor ID7 returned 05 70 00 00 00 33 31 04. */
 /* Millisecond RX timestamps permit legitimate sub-ms same-tick replies.
    This coarse window is NOT replay authentication or unique-device proof. */
 if(age>=MOTOR_DISCOVERY_REPLY_MS)return ARM_NOT_READY;
 unsigned byte=d->candidate/8U,bit=d->candidate%8U;
 if(!(d->seen[byte]&(1U<<bit))){
  d->seen[byte]|=(uint8_t)(1U<<bit);++d->response_ids;
  d->unique_id=d->response_ids==1?d->candidate:0;
 }
 return ARM_OK;
}
