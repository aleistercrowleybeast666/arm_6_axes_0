#include "hmi_single_axis.h"
#include "can_transport.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned calls,tx;static uint8_t memory[24];static uint32_t now;static HmiDgus h;
void Platform_EnterCritical(void){} void Platform_ExitCritical(void){}
ArmResult CanTransport_ArmOutput(void){return ARM_OK;}
void CanTransport_RevokeOutput(void){tx=0;}
bool CanTransport_HasFault(void){return false;}
ArmResult CanTransport_Submit(const CanFrame*f,size_t n){for(size_t i=0;i<n;i++)assert((uint8_t)f[i].ext_id==3);tx+=(unsigned)n;return ARM_OK;}
static bool write_frame(void*p,const uint8_t*b,size_t n){(void)p;(void)n;calls++;uint16_t vp=Dgus_GetWord(b+4);if(b[3]==0x82){assert(vp==0x5800 || vp==0x5801);memcpy(memory+(vp-0x5800)*2,b+6,vp==0x5800?24:22);}return true;}
static void answer(const uint8_t*b,unsigned words){DgusFrame f={.command=0x83,.vp=0x5800,.words=(uint8_t)words,.data=b};h.parser.last_byte_ms=now;assert(HmiSingle_Receive(&h,&f));}
static void feedback(bool enabled){CanFrame f={.extended=true,.dlc=8,.tick=now,.ext_id=((uint32_t)CG_FEEDBACK<<24)|(3U<<8)|(enabled?(2UL<<22):0)};f.data[0]=0x80;f.data[2]=0x80;f.data[4]=0x80;HmiSingle_Feedback(&f);}
int main(void){
 HmiSingle_Init();SingleAxis initial;HmiSingle_Get(&initial);
 assert(initial.io.permitted && !initial.open && initial.mode==SA_CLOSED && tx==0);
 uint32_t boot_session[4]={7,0,0,0};HmiSingle_Open(0,boot_session,0);
 assert(HmiSingle_Arm(1,0)==ARM_NOT_CONFIGURED && tx==0);
 HmiSingle_Tick(10,true);assert(tx==0);HmiSingle_Close();
 HmiSingle_Init();SingleAxisConfig c={.motor_id=3,.backend=1,.profile=CG_PROFILE_MANUAL_4PI,.proofs=SINGLE_AXIS_CONFIG_PROOFS,.revision=1,.sign=1,.motor_per_joint=1,.lower_rad=-1,.upper_rad=1,.velocity_rad_s=0.2f,.acceleration_rad_s2=0.4f,.max_tracking_rad=0.1f,.kp=1,.kd=0.1f,.max_temperature_c=50};
 assert(HmiSingle_Configure(0,&c)==ARM_OK);h.gui_connected=true;h.secure.enabled=true;h.secure.session[0]=1;now=100;feedback(false);
 HmiSingle_Open(0,h.secure.session,now);assert(HmiSingle_ConfirmReference(0,0,now)==ARM_OK);assert(HmiSingle_Arm(2,now)==ARM_OK);HmiSingle_Poll(&h,true,now,write_frame,NULL);assert(calls==2);uint8_t old[24];memcpy(old,memory,24);
 answer(memory,1);assert(tx==0);answer(memory,12);assert(tx==2);SingleAxis s;HmiSingle_Get(&s);assert(s.mode==SA_ENABLING);
 now=105;feedback(true);HmiSingle_Tick(now,true);HmiSingle_Get(&s);assert(s.mode==SA_HOLDING);
 h.secure.page_verified=false; /* Same logical page under immutable-context republication. */
 now=150;feedback(true);HmiSingle_Poll(&h,true,now,write_frame,NULL);HmiSingle_Get(&s);assert(s.open && s.mode==SA_HOLDING);
 memory[0]=0x02;memory[1]=0x58;answer(old,12);HmiSingle_Get(&s);assert(s.last_sample_nonce==0);answer(memory,12);HmiSingle_Get(&s);assert(s.last_sample_nonce>0 && s.mode==SA_MOVING);
 now=155;feedback(true);HmiSingle_Tick(now,true);assert(tx>2);
 HmiSingle_Poll(&h,false,now,write_frame,NULL);HmiSingle_Get(&s);assert(!s.open); /* actual page exit revokes */
 now=200;feedback(false);HmiSingle_Open(0,h.secure.session,now);assert(HmiSingle_ConfirmReference(0,0,now)==ARM_OK);assert(HmiSingle_Arm(4,now)==ARM_OK);HmiSingle_Poll(&h,true,now,write_frame,NULL);
 unsigned before=tx;answer(old,12);assert(tx==before);HmiSingle_Get(&s);assert(s.mode==SA_DISABLED);answer(memory,12);assert(tx>before);
 now=205;feedback(true);HmiSingle_Tick(now,true);h.gui_connected=false;HmiSingle_Poll(&h,true,now,write_frame,NULL);HmiSingle_Get(&s);assert(!s.open);
 now=300;feedback(false);h.gui_connected=true;HmiSingle_Open(0,h.secure.session,now);assert(HmiSingle_ConfirmReference(0,0,now)==ARM_OK);assert(HmiSingle_Arm(6,now)==ARM_OK);HmiSingle_Poll(&h,true,now,write_frame,NULL);
 unsigned before_timeout=tx;now=401;answer(memory,12);assert(tx==before_timeout);HmiSingle_Poll(&h,true,now,write_frame,NULL);HmiSingle_Get(&s);assert(s.mode==SA_TRIPPED);
 HmiSingle_Close();now=450;feedback(false);HmiSingle_Open(0,h.secure.session,now);assert(HmiSingle_ConfirmReference(0,0,now)==ARM_OK);assert(HmiSingle_Arm(8,now)==ARM_OK);HmiSingle_Poll(&h,true,now,write_frame,NULL);h.secure.session[0]=2;answer(memory,12);HmiSingle_Poll(&h,true,now,write_frame,NULL);HmiSingle_Get(&s);assert(!s.open);
 puts("single-axis nonce polling: stale/unsolicited rejected, same-page retained, exit/link revoke passed");return 0;
}
