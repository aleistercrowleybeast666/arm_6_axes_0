#include "motor_identity.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned writes,stops,reads;static uint32_t write_id;static bool fail_write;
static const uint32_t session[4]={1,2,3,4};static const uint8_t uid[8]={1,2,3,4,5,6,7,8};
static ArmResult send_frame(void*x,const CanFrame*f){
 (void)x;assert(f->extended&&!f->remote&&f->dlc==8);
 for(unsigned i=0;i<8;i++)assert(!f->data[i]);
 unsigned type=f->ext_id>>24;assert(type==CG_DISCOVER||type==CG_SET_ID||type==CG_DISABLE);
 if(type==CG_SET_ID){writes++;write_id=f->ext_id;if(fail_write)return ARM_TIMEOUT;}
 else if(type==CG_DISABLE)stops++;else reads++;
 return ARM_OK;
}
static CanFrame idreply(uint8_t id,uint32_t t){
 CanFrame f={.extended=true,.dlc=8,.ext_id=((uint32_t)id<<8)|0xfe,.tick=t};
 memcpy(f.data,uid,8);return f;
}
static CanFrame stopreply(const MotorIdentity*m,uint32_t t){
 CanFrame f={.extended=true,.dlc=8,.ext_id=((uint32_t)CG_FEEDBACK<<24)|((uint32_t)m->old_id<<8)|m->host_id,.tick=t};return f;
}
static void begin(MotorIdentity*m,uint32_t t){
 writes=stops=reads=0;fail_write=false;MotorIdentity_Init(m,(MotorIdentityIo){send_frame,NULL});
 assert(MotorIdentity_Prepare(m,0,127,1,session,1,true,t)==ARM_OK);
 assert(stops==1&&reads==0&&m->state==MI_STOP_OLD);
}
static void prepare(MotorIdentity*m,uint32_t t){
 begin(m,t);CanFrame f=stopreply(m,t+1);assert(MotorIdentity_Receive(m,&f)==ARM_OK);
 MotorIdentity_Step(m,t+1);assert(m->state==MI_READ_OLD);
 f=idreply(0,t+2);assert(MotorIdentity_Receive(m,&f)==ARM_OK);
 assert(MotorIdentity_Receive(m,&f)==ARM_OK); /* duplicate UID */
 MotorIdentity_Step(m,t+101);assert(m->state==MI_CHECK_NEW);
 MotorIdentity_Step(m,t+201);assert(m->state==MI_AWAIT_CONFIRM&&writes==0);
}
static void confirm(MotorIdentity*m,uint32_t t){
 assert(MotorIdentity_Confirm(m,uid,session,2,true,t)==ARM_OK);
 assert(m->state==MI_CONFIRM_STOP&&writes==0);
 CanFrame f=stopreply(m,t+1);assert(MotorIdentity_Receive(m,&f)==ARM_OK);
 MotorIdentity_Step(m,t+1);assert(writes==1&&m->state==MI_VERIFY_NEW);
 assert(write_id==(((uint32_t)CG_SET_ID<<24)|(127U<<16)|(1U<<8)));
}
int main(void){
 MotorIdentity m;prepare(&m,100);confirm(&m,302);
 assert(MotorIdentity_Confirm(&m,uid,session,2,true,304)!=ARM_OK&&writes==1);
 CanFrame f=idreply(127,304);assert(MotorIdentity_Receive(&m,&f)==ARM_OK);
 MotorIdentity_Step(&m,403);assert(m.state==MI_VERIFY_OLD);
 MotorIdentity_Step(&m,503);assert(m.state==MI_DONE&&writes==1);
 prepare(&m,UINT32_MAX-250);confirm(&m,UINT32_MAX-48);
 f=idreply(127,UINT32_MAX-46);assert(MotorIdentity_Receive(&m,&f)==ARM_OK);
 MotorIdentity_Step(&m,52);MotorIdentity_Step(&m,152);assert(m.state==MI_DONE);
 begin(&m,100);f=stopreply(&m,101);f.ext_id|=2U<<22;assert(MotorIdentity_Receive(&m,&f)!=ARM_OK&&m.state==MI_REJECTED&&writes==0);
 begin(&m,100);MotorIdentity_Step(&m,200);assert(m.state==MI_REJECTED&&writes==0);
 begin(&m,100);f=stopreply(&m,101);MotorIdentity_Receive(&m,&f);MotorIdentity_Step(&m,101);
 f=idreply(0,102);assert(MotorIdentity_Receive(&m,&f)==ARM_OK);f.data[0]^=1;assert(MotorIdentity_Receive(&m,&f)!=ARM_OK&&m.state==MI_REJECTED);
 begin(&m,100);f=stopreply(&m,101);MotorIdentity_Receive(&m,&f);MotorIdentity_Step(&m,101);
 f=idreply(0,102);MotorIdentity_Receive(&m,&f);MotorIdentity_Step(&m,201);
 f=idreply(127,202);assert(MotorIdentity_Receive(&m,&f)!=ARM_OK&&m.state==MI_REJECTED&&writes==0);
 prepare(&m,100);uint32_t other[4]={9,2,3,4};
 assert(MotorIdentity_Confirm(&m,uid,other,2,true,302)!=ARM_OK);
 assert(MotorIdentity_Confirm(&m,uid,session,3,true,302)!=ARM_OK);
 assert(MotorIdentity_Confirm(&m,uid,session,2,false,302)!=ARM_OK&&writes==0);
 assert(MotorIdentity_Confirm(&m,uid,session,2,true,301+MOTOR_IDENTITY_CONFIRM_MS)!=ARM_OK&&m.state==MI_REJECTED);
 prepare(&m,100);confirm(&m,302);MotorIdentity_Step(&m,403);assert(m.state==MI_UNKNOWN);
 assert(MotorIdentity_Prepare(&m,0,127,1,session,2,true,404)!=ARM_OK&&writes==1);
 prepare(&m,100);confirm(&m,302);f=idreply(127,304);MotorIdentity_Receive(&m,&f);MotorIdentity_Step(&m,403);
 f=idreply(0,404);assert(MotorIdentity_Receive(&m,&f)!=ARM_OK&&m.state==MI_UNKNOWN);
 prepare(&m,100);assert(MotorIdentity_Confirm(&m,uid,session,2,true,302)==ARM_OK);
 f=stopreply(&m,303);MotorIdentity_Receive(&m,&f);fail_write=true;MotorIdentity_Step(&m,303);assert(m.state==MI_UNKNOWN&&writes==1);
 prepare(&m,100);confirm(&m,302);MotorIdentity_Cancel(&m);assert(m.state==MI_UNKNOWN);
 begin(&m,100);f=stopreply(&m,99);assert(MotorIdentity_Receive(&m,&f)!=ARM_OK);
 f=stopreply(&m,101);f.ext_id^=1;assert(MotorIdentity_Receive(&m,&f)!=ARM_OK);
 f=stopreply(&m,101);f.dlc=7;assert(MotorIdentity_Receive(&m,&f)!=ARM_OK);
 assert(writes==0);
 /* Valid CAN round trips may complete within the same HAL millisecond. */
 begin(&m,100);f=stopreply(&m,100);assert(MotorIdentity_Receive(&m,&f)==ARM_OK);
 MotorIdentity_Step(&m,100);assert(m.state==MI_READ_OLD);
 f=idreply(0,99);assert(MotorIdentity_Receive(&m,&f)!=ARM_OK);
 f=idreply(0,100);assert(MotorIdentity_Receive(&m,&f)==ARM_OK);
 MotorIdentity_Step(&m,200);MotorIdentity_Step(&m,300);assert(m.state==MI_AWAIT_CONFIRM);
 assert(MotorIdentity_Confirm(&m,uid,session,2,true,300)==ARM_OK);
 f=stopreply(&m,300);assert(MotorIdentity_Receive(&m,&f)==ARM_OK);
 MotorIdentity_Step(&m,300);assert(m.state==MI_VERIFY_NEW&&writes==1);
 f=idreply(127,300);assert(MotorIdentity_Receive(&m,&f)==ARM_OK);
 MotorIdentity_Step(&m,400);MotorIdentity_Step(&m,500);assert(m.state==MI_DONE);
 /* Human relay can wait 30 seconds; vacancy silence is not a timeout. */
 prepare(&m,100);MotorIdentity_Step(&m,30301);
 assert(m.state==MI_AWAIT_CONFIRM&&m.uid_seen&&!m.write_attempted);
 assert(MotorIdentity_Confirm(&m,uid,session,2,true,30302)==ARM_OK);
 prepare(&m,100);MotorIdentity_Step(&m,301+MOTOR_IDENTITY_CONFIRM_MS);
 assert(m.state==MI_REJECTED&&m.result==ARM_TIMEOUT&&!m.write_attempted);
 assert(m.failure_phase==MI_AWAIT_CONFIRM&&m.failure_age_ms==MOTOR_IDENTITY_CONFIRM_MS);
 begin(&m,100);MotorIdentity_Step(&m,301);
 assert(m.failure_phase==MI_STOP_OLD&&m.failure_gap_ms==201&&m.result==ARM_TIMEOUT);
 puts("motor_identity: PASS (mock IO only; no physical ID changed)");return 0;
}
