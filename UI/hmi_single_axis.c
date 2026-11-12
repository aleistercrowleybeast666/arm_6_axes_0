#include "hmi_single_axis.h"
#include "robot_hw_config.h"
#include "can_transport.h"
#include "platform_lock.h"
#include <string.h>
#include <math.h>
static SingleAxis controller;
static uint32_t sample_nonce; /* Never reset on Close/Open or axis switch within this boot. */
/* Deliberately all uncommissioned. Each CyberGear axis needs verified ID, external
 * ratio, direction, zero, joint limits, speed/acceleration, gain, mode/torque/current
 * limits. CAD estimates are NOT confirmation. No stepper backend is implemented. */
static const SingleAxisConfig commissioned[AXIS_COUNT] = {{0}};
static struct { bool pending,seed,arm_requested; uint32_t nonce,sent_ms,next_ms,permit; uint16_t baseline; } poll;
static ArmResult arm_io(void *ctx) {(void)ctx;return CanTransport_ArmOutput();}
static ArmResult send_io(void *ctx,const CanFrame *f,size_t n) {(void)ctx;return CanTransport_Submit(f,n);}
static void revoke_io(void *ctx) {(void)ctx;CanTransport_RevokeOutput();}
void HmiSingle_Init(void) {
 SingleAxis_Init(&controller,(SingleAxisIo){arm_io,send_io,revoke_io,NULL,ARM_SINGLE_AXIS_MODE && ARM_ENABLE_MOTOR_OUTPUT && !ARM_NO_MOTOR_BRINGUP});
 memset(&poll,0,sizeof(poll));
 for(unsigned i=0;i<AXIS_COUNT;i++) (void)SingleAxis_Configure(&controller,i,&commissioned[i]);
}
ArmResult HmiSingle_Configure(unsigned axis,const SingleAxisConfig *c) {Platform_EnterCritical();ArmResult r=SingleAxis_Configure(&controller,axis,c);Platform_ExitCritical();return r;}
ArmResult HmiSingle_ConfirmReference(unsigned axis,float zero,uint32_t now) {Platform_EnterCritical();ArmResult r=SingleAxis_ConfirmReference(&controller,axis,zero,now);Platform_ExitCritical();return r;}
void HmiSingle_Get(SingleAxis *s) {if(s){Platform_EnterCritical();*s=controller;Platform_ExitCritical();}}
void HmiSingle_Close(void) {Platform_EnterCritical();SingleAxis_Close(&controller);memset(&poll,0,sizeof(poll));Platform_ExitCritical();}
void HmiSingle_Open(unsigned axis,const uint32_t session[4],uint32_t now) {
 Platform_EnterCritical();SingleAxis_Open(&controller,axis,session,now);memset(&poll,0,sizeof(poll));Platform_ExitCritical();
}
ArmResult HmiSingle_Arm(uint32_t permit,uint32_t now) {
 Platform_EnterCritical();
 ArmResult r=ARM_NOT_CONFIGURED;const SingleAxisConfig *c=&controller.config[controller.axis];const CyberGearState *f=&controller.feedback[controller.axis];
 if(controller.open && SingleAxis_ValidConfig(c) && controller.reference_confirmed[controller.axis]) {
  r=ARM_NOT_READY;
  if(controller.mode==SA_DISABLED && f->online && !f->enabled && !f->fault && (uint32_t)(now-f->last_rx_tick)<100U) {
   float q=(float)c->sign*(f->position_rad-c->zero_motor_rad)/c->motor_per_joint;
   float normalized=(q-c->lower_rad)/(c->upper_rad-c->lower_rad)*1000.0f;
   if(isfinite(normalized) && normalized>=0 && normalized<=1000 && permit>controller.last_permit) {
    poll.arm_requested=true;poll.pending=false;poll.seed=true;poll.permit=permit;poll.baseline=(uint16_t)lroundf(normalized);poll.next_ms=now;
    controller.last_touch_ms=now;r=ARM_OK;
   }
  }
 }
 controller.result=r;Platform_ExitCritical();return r;
}
void HmiSingle_Tick(uint32_t now,bool exclusive) {
 Platform_EnterCritical();
 if(CanTransport_HasFault() && controller.io.permitted) {SingleAxis_Stop(&controller,ARM_BUS_ERROR);poll.arm_requested=false;}
 SingleAxis_Step(&controller,now,exclusive);Platform_ExitCritical();
}
void HmiSingle_Feedback(const CanFrame *f) {Platform_EnterCritical();(void)SingleAxis_Feedback(&controller,f);Platform_ExitCritical();}
static void word(uint8_t *p,uint16_t v){p[0]=(uint8_t)(v>>8);p[1]=(uint8_t)v;}
static uint32_t dword(const uint8_t *p){return ((uint32_t)Dgus_GetWord(p)<<16)|Dgus_GetWord(p+2);}
bool HmiSingle_Receive(HmiDgus *h,const DgusFrame *f) {
 if(f->vp!=HMI_SINGLE_VP) return false;
 Platform_EnterCritical();
 /* Ignore ALL unsolicited/one-word slider uploads. Only nonce-tagged VP snapshots. */
 if(f->command!=0x83 || f->words!=12 || !poll.pending || !controller.open || !h->gui_connected ||
    (uint32_t)(h->parser.last_byte_ms-poll.sent_ms)>100U || Dgus_GetWord(f->data+2)!=HMI_SECURE_VERSION ||
    dword(f->data+20)!=poll.nonce) {Platform_ExitCritical();return true;}
 for(unsigned i=0;i<4;i++) if(dword(f->data+4+4*i)!=controller.session[i] || h->secure.session[i]!=controller.session[i]) {Platform_ExitCritical();return true;}
 uint16_t target=Dgus_GetWord(f->data);poll.pending=false;poll.next_ms=h->parser.last_byte_ms+50U;
 if(target>1000) {SingleAxis_Stop(&controller,ARM_OUT_OF_LIMIT);poll.arm_requested=false;}
 else if(poll.arm_requested) {
  const SingleAxisConfig *c=&controller.config[controller.axis];const CyberGearState *state=&controller.feedback[controller.axis];
  float q=(float)c->sign*(state->position_rad-c->zero_motor_rad)/c->motor_per_joint;
  float normalized=(q-c->lower_rad)/(c->upper_rad-c->lower_rad)*1000.0f;
  if(target!=poll.baseline || !isfinite(normalized) || fabsf(normalized-(float)target)>1.5f) {SingleAxis_Stop(&controller,ARM_NOT_READY);}
  else {SingleAxis_Touch(&controller,controller.session,h->parser.last_byte_ms);(void)SingleAxis_Arm(&controller,controller.session,poll.permit,h->parser.last_byte_ms,ARM_SINGLE_AXIS_MODE!=0);}
  poll.arm_requested=false;
 } else (void)SingleAxis_StreamTarget(&controller,controller.session,poll.nonce,target,h->parser.last_byte_ms);
 Platform_ExitCritical();return true;
}
void HmiSingle_Poll(HmiDgus *h,bool page,uint32_t now,HmiWrite write,void *ctx) {
 Platform_EnterCritical();
 if(!controller.open) {Platform_ExitCritical();return;}
 if(!page || !h->gui_connected || memcmp(controller.session,h->secure.session,16)) {SingleAxis_Close(&controller);memset(&poll,0,sizeof(poll));Platform_ExitCritical();return;}
 bool live=controller.mode==SA_ENABLING || controller.mode==SA_HOLDING || controller.mode==SA_MOVING;
 if(!live && !poll.arm_requested) {Platform_ExitCritical();return;}
 if(poll.pending) {if((uint32_t)(now-poll.sent_ms)>100U){SingleAxis_Stop(&controller,ARM_TIMEOUT);poll.pending=false;poll.arm_requested=false;}Platform_ExitCritical();return;}
 if((int32_t)(now-poll.next_ms)<0) {Platform_ExitCritical();return;}
 if(sample_nonce==UINT32_MAX) {SingleAxis_Stop(&controller,ARM_TIMEOUT);poll.arm_requested=false;Platform_ExitCritical();return;}
 uint8_t data[24],frame[DGUS_MAX_FRAME];word(data,poll.baseline);word(data+2,HMI_SECURE_VERSION);
 for(unsigned i=0;i<4;i++){word(data+4+4*i,(uint16_t)(controller.session[i]>>16));word(data+6+4*i,(uint16_t)controller.session[i]);}
 poll.nonce=++sample_nonce;word(data+20,(uint16_t)(poll.nonce>>16));word(data+22,(uint16_t)poll.nonce);
 size_t n=Dgus_Write(frame,sizeof(frame),h->parser.crc,poll.seed?HMI_SINGLE_VP:HMI_SINGLE_VP+1,data+(poll.seed?0:2),poll.seed?24:22);
 if(!n || !write(ctx,frame,n)){SingleAxis_Stop(&controller,ARM_QUEUE_FULL);poll.arm_requested=false;Platform_ExitCritical();return;}
 poll.seed=false;n=Dgus_Read(frame,sizeof(frame),h->parser.crc,HMI_SINGLE_VP,12);
 if(n && write(ctx,frame,n)){poll.pending=true;poll.sent_ms=now;}
 else {SingleAxis_Stop(&controller,ARM_QUEUE_FULL);poll.arm_requested=false;}
 Platform_ExitCritical();
}
