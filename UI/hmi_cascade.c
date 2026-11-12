/* UI adapter only. The sole motor loop and transport owner live in PidCli. */
#include "hmi_cascade.h"
#include "platform_lock.h"
#include <string.h>
#include <math.h>
static CascadeTrial view;
static PidCliScreenKey key;
static uint32_t generation, clock_ms;
static bool dirty;
static uint32_t travel_cap(const PidCliSnapshot*s){if(!s->config_ready)return 0;float room=fminf(-s->config.lower_delta,s->config.upper_delta);int cap=(int)lroundf(room*1000);if(cap<1)return 0;return cap>100?100U:(uint32_t)cap;}
static bool editable(const PidCliSnapshot*s){return s->owner==PID_OWNER_NONE && (s->trial.mode==CPT_IDLE||s->trial.mode==CPT_DONE);}
static void load_gains(const PidCliSnapshot*s){for(unsigned i=0;i<6;i++){CascadePidGains*g=&view.gains[view.axis][i/3];float v=(float)s->gains_u[i]/1000000.0f;if(i%3==0)g->kp=v;else if(i%3==1)g->ki=v;else g->kd=v;}dirty=false;}
void HmiCascade_Init(void){memset(&view,0,sizeof view);memset(&key,0,sizeof key);generation=clock_ms=0;dirty=false;view.duration_ms=500;}
void HmiCascade_Close(void){Platform_EnterCritical();if(view.open)PidCli_ScreenClose(view.session,generation,clock_ms);view.open=false;memset(&key,0,sizeof key);Platform_ExitCritical();}
void HmiCascade_Open(unsigned axis,const uint32_t session[4],uint32_t now){HmiCascade_Close();Platform_EnterCritical();clock_ms=now;if(generation!=UINT32_MAX){++generation;view.open=true;view.axis=axis<AXIS_COUNT?axis:0;view.target_tenths=0;view.duration_ms=500;view.field=0;view.velocity_mode=false;memcpy(view.session,session,16);static PidCliSnapshot s;PidCli_Snapshot(&s);load_gains(&s);}Platform_ExitCritical();}
void HmiCascade_Get(CascadeTrial*out){if(out){Platform_EnterCritical();*out=view;Platform_ExitCritical();}}
void HmiCascade_Snapshot(PidCliSnapshot*s){PidCli_Snapshot(s);}
/* Called only as part of the GUI immutable-context publication. Never refresh
 * this key in Handle: queued old events must retain their published revision. */
void HmiCascade_Bind(uint32_t c[24]){Platform_EnterCritical();static PidCliSnapshot s;PidCli_Snapshot(&s);memset(c,0,24*sizeof *c);key=(PidCliScreenKey){.revision=s.revision,.session=s.trial.session,.nonce=s.trial.last_nonce+1,.generation=generation};memcpy(key.gui_session,view.session,16);
 c[0]=s.revision;c[1]=key.session;c[2]=key.nonce;c[3]=s.owner;c[4]=generation;c[5]=view.open;c[6]=view.field;c[7]=view.velocity_mode;c[8]=(uint32_t)view.target_tenths;c[9]=view.duration_ms;c[10]=dirty;c[11]=view.result;
 for(unsigned i=0;i<6;i++){CascadePidGains*g=&view.gains[view.axis][i/3];c[12+i]=(uint32_t)lroundf((i%3==0?g->kp:i%3==1?g->ki:g->kd)*1000000.0f);}memcpy(c+18,view.session,16);c[22]=travel_cap(&s);Platform_ExitCritical();}
uint32_t HmiCascade_Controls(bool settings){static PidCliSnapshot s;PidCli_Snapshot(&s);uint32_t b=(1UL<<26);if(!view.open)return b;if(settings)return b|(editable(&s)?((1UL<<19)|(1UL<<20)|(1UL<<21)|(1UL<<22)|(1UL<<25)):0);
 if(editable(&s))return b|(1UL<<17)|(0x3FUL<<19);
 if(s.owner!=PID_OWNER_SCREEN)return b;
 if(s.trial.mode==CPT_READY)return b|(s.trial.reference_confirmed?(1UL<<28):(1UL<<27))|(0x3FUL<<19);
 if(s.trial.mode==CPT_HOLDING)return b|(1UL<<25);
 return b;
}
ArmResult HmiCascade_Configure(unsigned axis,const CascadeTrialConfig*c){(void)axis;(void)c;return ARM_NOT_CONFIGURED;}
ArmResult HmiCascade_Reference(unsigned axis,float zero,uint32_t now){(void)axis;(void)zero;(void)now;return ARM_NOT_CONFIGURED;}
ArmResult HmiCascade_Handle(uint16_t action,bool settings,const uint32_t session[4],uint32_t permit,uint32_t now,bool exclusive){Platform_EnterCritical();clock_ms=now;ArmResult r=ARM_NOT_READY;static PidCliSnapshot s;PidCli_Snapshot(&s);
 if(!view.open||!permit||memcmp(view.session,session,16))goto done;
 if(action==0x79&&!settings){PidCli_ScreenClose(view.session,generation,now);r=ARM_OK;goto done;}
 if(!exclusive)goto done;
 if(settings){if(!editable(&s))goto done;r=ARM_OK;
  if(action==0x72)view.field=(view.field+5)%6;
  else if(action==0x73)view.field=(view.field+1)%6;
  else if(action==0x79){memset(view.gains[view.axis],0,sizeof view.gains[view.axis]);dirty=true;}
  else if(action==0x74||action==0x75){CascadePidGains*g=&view.gains[view.axis][view.field/3];float*p=view.field%3==0?&g->kp:view.field%3==1?&g->ki:&g->kd;*p=RobotMath_Clamp(*p+(action==0x75?1:-1)*(view.field%3==0?.1f:.001f),0,200);dirty=true;}
  else if(action==0x78){uint32_t gains[6];for(unsigned i=0;i<6;i++){CascadePidGains*g=&view.gains[view.axis][i/3];gains[i]=(uint32_t)lroundf((i%3==0?g->kp:i%3==1?g->ki:g->kd)*1000000.0f);}r=PidCli_ScreenSetGains(&key,gains,now);if(r==ARM_OK)dirty=false;}
  else r=ARM_INVALID_ARGUMENT;
 }else if(action==0x70||action==0x7A||action==0x7B||action==0x78){r=PidCli_ScreenRequest(action,&key,(int32_t)lroundf((float)view.target_tenths*1.745329252f),view.velocity_mode,view.duration_ms,travel_cap(&s),now);}
 else {if(!editable(&s)&&!(s.owner==PID_OWNER_SCREEN&&s.trial.mode==CPT_READY))goto done;r=ARM_OK;
  if(action==0x72||action==0x73){view.velocity_mode=action==0x73;view.target_tenths=0;}
  else if(action==0x74||action==0x75){view.target_tenths+=action==0x75?10:-10;if(view.target_tenths>50)view.target_tenths=50;if(view.target_tenths< -50)view.target_tenths=-50;}
  else if(action==0x76){if(view.duration_ms>100)view.duration_ms-=100;}
  else if(action==0x77){if(view.duration_ms<2000)view.duration_ms+=100;}
  else r=ARM_INVALID_ARGUMENT;
 }
 done:view.result=r;Platform_ExitCritical();return r;
}
/* Existing call sites remain harmless; no second feedback/control loop. */
void HmiCascade_Feedback(const CanFrame*f){(void)f;}
void HmiCascade_Tick(uint32_t now,bool exclusive){(void)exclusive;clock_ms=now;}
void HmiCascade_Link(HmiDgus*h,bool page){Platform_EnterCritical();if(view.open&&(!page||!h->gui_connected||memcmp(view.session,h->secure.session,16)))HmiCascade_Close();Platform_ExitCritical();}
