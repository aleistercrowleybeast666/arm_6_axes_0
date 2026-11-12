#include "single_axis.h"
#include "hmi_single_axis.h"
#include "hmi_gui.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static unsigned sent,revoke_count;static CanFrame frames[16];
static ArmResult arm(void *p){(void)p;return ARM_OK;}
static void revoke(void*p){(void)p;revoke_count++;sent=0;}
static ArmResult send(void*p,const CanFrame*f,size_t n){(void)p;assert(n<=16);for(size_t i=0;i<n;i++){assert((uint8_t)f[i].ext_id==3);frames[i]=f[i];}sent+=(unsigned)n;return ARM_OK;}
static const uint32_t session[4]={1,2,3,4};
static SingleAxisConfig config(void){return (SingleAxisConfig){.motor_id=3,.host_id=0,.backend=1,.profile=CG_PROFILE_MANUAL_4PI,.proofs=SINGLE_AXIS_CONFIG_PROOFS,.revision=1,.sign=-1,.zero_motor_rad=0.2f,.motor_per_joint=2,.lower_rad=-1,.upper_rad=1,.velocity_rad_s=0.2f,.acceleration_rad_s2=0.4f,.max_tracking_rad=0.1f,.kp=1,.kd=0.1f,.max_temperature_c=50};}
static void feedback(SingleAxis*s,uint32_t now){const SingleAxisConfig*c=&s->config[0];s->feedback[0]=(CyberGearState){.position_rad=c->zero_motor_rad+(float)c->sign*s->command_rad*c->motor_per_joint,.online=true,.enabled=s->mode>=SA_ENABLING && s->mode<=SA_MOVING,.last_rx_tick=now,.temperature_c=25};}
static void setup(SingleAxis*s){SingleAxis_Init(s,(SingleAxisIo){arm,send,revoke,NULL,true});SingleAxisConfig c=config();assert(SingleAxis_Configure(s,0,&c)==ARM_OK);assert(SingleAxis_Open(s,0,session,100)==ARM_OK);feedback(s,100);assert(SingleAxis_ConfirmReference(s,0,c.zero_motor_rad,100)==ARM_OK);sent=revoke_count=0;}
static void checks(void){
 SingleAxis s;setup(&s);
 s.reference_confirmed[0]=false;assert(SingleAxis_Arm(&s,session,1,100,true)==ARM_NOT_CONFIGURED);assert(sent==0);
 assert(SingleAxis_ConfirmReference(&s,0,0.2f,100)==ARM_OK);SingleAxis_Close(&s);assert(!s.reference_confirmed[0]);
 SingleAxisConfig persisted=s.config[0];SingleAxis_Init(&s,(SingleAxisIo){arm,send,revoke,NULL,true});assert(SingleAxis_Configure(&s,0,&persisted)==ARM_OK);assert(!s.reference_confirmed[0]);
 assert(SingleAxis_Open(&s,0,session,100)==ARM_OK);feedback(&s,100);assert(SingleAxis_Arm(&s,session,2,100,true)==ARM_NOT_CONFIGURED);
 setup(&s);SingleAxis_Step(&s,201,true);assert(!s.reference_confirmed[0]);
 setup(&s);
 assert(!s.feedback[1].online); /* Only configured J1's physical ID3 is present. */
 assert(SingleAxis_Arm(&s,session,1,100,true)==ARM_OK);assert(sent==2);assert(s.command_rad==0);
 feedback(&s,105);SingleAxis_Step(&s,105,true);assert(s.mode==SA_HOLDING);
 assert(SingleAxis_Arm(&s,session,1,105,true)==ARM_NOT_READY);
 assert(SingleAxis_Draft(&s,NAN)==ARM_INVALID_ARGUMENT);assert(SingleAxis_Draft(&s,1001)==ARM_INVALID_ARGUMENT);
 assert(SingleAxis_StreamTarget(&s,session,1,750,110)==ARM_OK);
 float prev_q=s.command_rad,prev_v=s.command_velocity;
 for(uint32_t t=110;t<1600;t+=5){feedback(&s,t);if(t%50==10) assert(SingleAxis_StreamTarget(&s,session,t, t<800?750:250,t)==ARM_OK);SingleAxis_Step(&s,t,true);assert(s.mode==SA_MOVING || s.mode==SA_HOLDING);assert(fabsf(s.command_velocity)<=0.20001f);assert(fabsf(s.command_velocity-prev_v)<=0.00201f);assert(fabsf(s.command_rad-prev_q)<=0.00101f);prev_v=s.command_velocity;prev_q=s.command_rad;}
 float actual=s.active_target_rad;assert(SingleAxis_Draft(&s,950)==ARM_OK);assert(s.active_target_rad==actual); /* Draft is never execution. */
 SingleAxis_Step(&s,1800,true);assert(s.mode==SA_TRIPPED && revoke_count==1);assert((frames[0].ext_id>>24)==CG_DISABLE);
 setup(&s);s.io.permitted=false;assert(SingleAxis_Arm(&s,session,1,100,true)==ARM_OUTPUT_DISABLED && sent==0);
 setup(&s);assert(SingleAxis_Arm(&s,session,1,100,false)==ARM_NOT_READY);assert(sent==0);assert(SingleAxis_Arm(&s,session,1,100,true)==ARM_NOT_READY);
 setup(&s);s.config[0].proofs=0;assert(SingleAxis_Arm(&s,session,1,100,true)==ARM_NOT_CONFIGURED && sent==0);
 setup(&s);assert(SingleAxis_Arm(&s,session,1,100,true)==ARM_OK);SingleAxis_Close(&s);assert(!s.open && revoke_count==1);
 setup(&s);assert(SingleAxis_Draft(&s,700)==ARM_OK);SingleAxis_Open(&s,1,session,110);assert(!s.draft_valid && !s.config[1].proofs);
 setup(&s);assert(SingleAxis_Arm(&s,session,1,100,true)==ARM_OK);feedback(&s,105);SingleAxis_Step(&s,105,false);assert(s.mode==SA_TRIPPED);
 setup(&s);assert(SingleAxis_Arm(&s,session,1,100,true)==ARM_OK);for(uint32_t t=105;t<=605;t+=5){feedback(&s,t);SingleAxis_Step(&s,t,true);}assert(s.mode==SA_TRIPPED); /* No fresh target/lease. */
 setup(&s);assert(SingleAxis_Arm(&s,session,1,100,true)==ARM_OK);for(uint32_t t=105;t<=10100;t+=5){feedback(&s,t);if(t%50==5)SingleAxis_StreamTarget(&s,session,t,500,t);SingleAxis_Step(&s,t,true);}assert(s.mode==SA_TRIPPED); /* bounded powered session */
 setup(&s);assert(SingleAxis_Arm(&s,session,1,100,true)==ARM_OK);
 CanFrame f={.extended=true,.dlc=8,.ext_id=((uint32_t)CG_FAULT_FEEDBACK<<24)|(3U<<8),.tick=105};assert(SingleAxis_Feedback(&s,&f)==ARM_FAULT);
 f.ext_id=((uint32_t)CG_FEEDBACK<<24)|(3U<<8);f.data[0]=0x80;f.data[2]=0x80;f.data[4]=0x80;
 assert(SingleAxis_Feedback(&s,&f)==ARM_OK);assert(s.feedback[0].fault);SingleAxis_Step(&s,105,true);assert(s.mode==SA_TRIPPED);
}
static bool entropy(void *p,uint32_t w[4]){(void)p;memcpy(w,session,16);return true;}
static void gui(void){HmiSingle_Init();HmiGui g;HmiDgus h;LocalUi u;AppCommand cmd;StorageSnapshot st={0};AppSnapshot a={.startup=STARTUP_UI_ONLY,.robot=ROBOT_DISABLED,.operation={.state=OP_IDLE}};
 HmiGui_Init(&g);LocalUi_Init(&u);HmiDgus_InitSecure(&h,true,entropy,NULL);HmiGui_SecureSync(&g,&h,&u,&a,&st);
 assert(HmiSecure_ActionIndex(HMI_SINGLE_STOP)==31);assert(!HmiGui_Handle(&g,&u,HMI_SINGLE_ENTER,&a,&st,&cmd));assert(g.page==8);
 HmiGui_Sync(&g,&u,&a,&st);HmiGui_SecureSync(&g,&h,&u,&a,&st);assert(h.secure.allowed&(1UL<<31));
 assert(!HmiGui_Handle(&g,&u,HMI_DEV_APPLY_RAM,&a,&st,&cmd));assert(!g.last_action_accepted);SingleAxis s;HmiSingle_Get(&s);assert(s.mode==SA_DISABLED);
 HmiGui_Handle(&g,&u,HMI_DEV_EXIT,&a,&st,&cmd);HmiSingle_Get(&s);assert(!s.open);
}
int main(void){checks();gui();puts("single-axis core and GUI tests passed");return 0;}
