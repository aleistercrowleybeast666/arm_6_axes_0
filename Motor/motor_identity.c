#include "motor_identity.h"
#include <string.h>
static bool active(const MotorIdentity*m)
{
 return m->state>=MI_STOP_OLD&&m->state<=MI_VERIFY_OLD;
}
static void fail(MotorIdentity*m,ArmResult r,uint32_t now)
{
 m->failure_phase=m->state;m->failure_age_ms=(uint32_t)(now-m->phase_ms);
 m->failure_gap_ms=(uint32_t)(now-m->last_step_ms);
 m->state=m->write_attempted?MI_UNKNOWN:MI_REJECTED;m->result=r;
}
static ArmResult query(MotorIdentity*m,uint8_t id,uint32_t now)
{
 CanFrame f;memset(&f,0,sizeof(f));f.extended=true;f.dlc=8;
 f.ext_id=((uint32_t)m->host_id<<8)|id;
 m->phase_ms=m->last_step_ms=now;m->reply_seen=false;
 ArmResult r=m->io.send(m->io.context,&f);
 if(r!=ARM_OK)fail(m,r,now);
 return r;
}
static ArmResult stop_old(MotorIdentity*m,uint32_t now)
{
 CanFrame f;memset(&f,0,sizeof(f));f.extended=true;f.dlc=8;
 f.ext_id=((uint32_t)CG_DISABLE<<24)|((uint32_t)m->host_id<<8)|m->old_id;
 m->phase_ms=m->last_step_ms=now;m->stop_seen=false;
 ArmResult r=m->io.send(m->io.context,&f);if(r!=ARM_OK)fail(m,r,now);return r;
}
void MotorIdentity_Init(MotorIdentity*m,MotorIdentityIo io)
{
 if(m){memset(m,0,sizeof(*m));m->io=io;m->state=MI_IDLE;}
}
ArmResult MotorIdentity_Prepare(MotorIdentity*m,uint8_t old_id,uint8_t new_id,
 uint8_t host,const uint32_t session[4],uint32_t nonce,bool isolated,uint32_t now)
{
 if(!m||!session||!m->io.send||old_id>127||new_id>127||host>127
    ||old_id==new_id||host==old_id||host==new_id||!isolated||!nonce
    ||!(session[0]|session[1]|session[2]|session[3]))return ARM_INVALID_ARGUMENT;
 if(active(m)||m->state==MI_UNKNOWN||nonce<=m->last_nonce)return ARM_NOT_READY;
 m->old_id=old_id;m->new_id=new_id;m->host_id=host;
 memcpy(m->session,session,sizeof(m->session));m->nonce=m->last_nonce=nonce;
 memset(m->uid,0,sizeof(m->uid));m->uid_seen=false;m->write_attempted=false;
 m->failure_phase=MI_IDLE;m->failure_age_ms=m->failure_gap_ms=0;
 m->result=ARM_OK;m->state=MI_STOP_OLD;
 return stop_old(m,now);
}
ArmResult MotorIdentity_Confirm(MotorIdentity*m,const uint8_t uid[8],
 const uint32_t session[4],uint32_t nonce,bool isolated,uint32_t now)
{
 if(!m||!uid||!session)return ARM_INVALID_ARGUMENT;
 if(m->state!=MI_AWAIT_CONFIRM||!isolated||!m->uid_seen||m->last_nonce==UINT32_MAX||nonce!=m->last_nonce+1U
    ||memcmp(session,m->session,sizeof(m->session))||memcmp(uid,m->uid,8))
    return ARM_NOT_READY;
 if((uint32_t)(now-m->phase_ms)>=MOTOR_IDENTITY_CONFIRM_MS){fail(m,ARM_TIMEOUT,now);return ARM_TIMEOUT;}
 m->nonce=m->last_nonce=nonce; /* Consume the status-advertised next nonce once. */
 m->state=MI_CONFIRM_STOP;return stop_old(m,now);
}
static ArmResult change_once(MotorIdentity*m,uint32_t now)
{
 CanFrame f;memset(&f,0,sizeof(f));f.extended=true;f.dlc=8;
 f.ext_id=((uint32_t)CG_SET_ID<<24)|((uint32_t)m->new_id<<16)
          |((uint32_t)m->host_id<<8)|m->old_id;
 /* Attempt flag set before send: ambiguous send failure must never be retried. */
 m->write_attempted=true;m->state=MI_VERIFY_NEW;
 ArmResult r=m->io.send(m->io.context,&f);
 if(r!=ARM_OK){fail(m,r,now);return r;}
 return query(m,m->new_id,now);
}
ArmResult MotorIdentity_Receive(MotorIdentity*m,const CanFrame*f)
{
 if(!m||!f)return ARM_INVALID_ARGUMENT;
 if(!active(m))return ARM_NOT_READY;
 if(m->state==MI_STOP_OLD||m->state==MI_CONFIRM_STOP){
  uint32_t age=(uint32_t)(f->tick-m->phase_ms);
  if(!f->extended||f->remote||f->dlc!=8||(f->ext_id>>24)!=CG_FEEDBACK
     ||(uint8_t)(f->ext_id>>8)!=m->old_id||(uint8_t)f->ext_id!=m->host_id)
     return ARM_INVALID_ARGUMENT;
  if(age>=MOTOR_IDENTITY_WINDOW_MS)return ARM_NOT_READY;
  if((f->ext_id&0x00ff0000U)!=0){fail(m,ARM_NOT_READY,f->tick);return ARM_NOT_READY;}
  m->stop_seen=true;return ARM_OK; /* mode0/reset, no reported fault */
 }
 if(!f->extended||f->remote||f->dlc!=8||(f->ext_id>>24)!=CG_DISCOVER
    ||(f->ext_id&0xff)!=0xfe||(f->ext_id&0x00ff0000U)
    ||((f->ext_id>>8)&0xff)>127)return ARM_INVALID_ARGUMENT;
 uint8_t source=(uint8_t)(f->ext_id>>8);
 uint32_t age=(uint32_t)(f->tick-m->phase_ms);
 if(age>=0x80000000U)return ARM_NOT_READY;
 if(m->state==MI_AWAIT_CONFIRM){
  if(age>=MOTOR_IDENTITY_CONFIRM_MS)return ARM_NOT_READY;
  if(source==m->new_id||(source==m->old_id&&memcmp(f->data,m->uid,8))){
   fail(m,ARM_NOT_READY,f->tick);return ARM_NOT_READY;
  }
  return ARM_NOT_READY;
 }
 if(age>=MOTOR_IDENTITY_WINDOW_MS)return ARM_NOT_READY;
 uint8_t expected=(m->state==MI_READ_OLD||m->state==MI_VERIFY_OLD)?m->old_id:m->new_id;
 if(source!=expected)return ARM_INVALID_ARGUMENT;
 if(m->state==MI_CHECK_NEW||m->state==MI_VERIFY_OLD){
  fail(m,ARM_NOT_READY,f->tick);return ARM_NOT_READY;
 }
 if(m->state==MI_READ_OLD){
  if(m->uid_seen&&memcmp(m->uid,f->data,8)){fail(m,ARM_NOT_READY,f->tick);return ARM_NOT_READY;}
  memcpy(m->uid,f->data,8);m->uid_seen=true;m->reply_seen=true;return ARM_OK;
 }
 if(memcmp(m->uid,f->data,8)){fail(m,ARM_NOT_READY,f->tick);return ARM_NOT_READY;}
 m->reply_seen=true;return ARM_OK;
}
void MotorIdentity_Step(MotorIdentity*m,uint32_t now)
{
 if(!m||!active(m))return;
 if(m->state==MI_AWAIT_CONFIRM){
  if((uint32_t)(now-m->phase_ms)>=MOTOR_IDENTITY_CONFIRM_MS)fail(m,ARM_TIMEOUT,now);
  m->last_step_ms=now;
  return;
 }
 if((uint32_t)(now-m->last_step_ms)>200U){fail(m,ARM_TIMEOUT,now);return;}
 m->last_step_ms=now;
 if(m->state==MI_STOP_OLD||m->state==MI_CONFIRM_STOP){
  if((uint32_t)(now-m->phase_ms)>=MOTOR_IDENTITY_WINDOW_MS){fail(m,ARM_TIMEOUT,now);return;}
  if(!m->stop_seen)return;
  if(m->state==MI_STOP_OLD){m->state=MI_READ_OLD;(void)query(m,m->old_id,now);}
  else (void)change_once(m,now);
  return;
 }
 if((uint32_t)(now-m->phase_ms)<MOTOR_IDENTITY_WINDOW_MS)return;
 switch(m->state){
 case MI_READ_OLD:
  if(!m->uid_seen){fail(m,ARM_TIMEOUT,now);return;}
  m->state=MI_CHECK_NEW;(void)query(m,m->new_id,now);break;
 case MI_CHECK_NEW:
  m->state=MI_AWAIT_CONFIRM;m->phase_ms=now;break;
 case MI_VERIFY_NEW:
  if(!m->reply_seen){fail(m,ARM_TIMEOUT,now);return;}
  m->state=MI_VERIFY_OLD;(void)query(m,m->old_id,now);break;
 case MI_VERIFY_OLD:
  m->state=MI_DONE;m->result=ARM_OK;break;
 default:fail(m,ARM_NOT_READY,now);break;
 }
}
void MotorIdentity_Cancel(MotorIdentity*m)
{
 if(m&&active(m))fail(m,ARM_NOT_READY,m->last_step_ms);
}
