#include "six_axis_path.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static SixAxisPath s;
static CanFrame queue[8192];static unsigned head,tail,arms,revokes;
static uint32_t now;static bool enabled[6],drop,bad_mode,fail_send;static float params[6][4];
static TrackSample samples[2];static TrackHeader header;
static ArmResult arm(void*c){(void)c;arms++;return ARM_OK;}
static void revoke(void*c){(void)c;head=tail;revokes++;}
static ArmResult send(void*c,const CanFrame*f,size_t n){(void)c;if(fail_send)return ARM_BUS_ERROR;assert(n<=12);for(size_t i=0;i<n;i++){assert(tail<8192);queue[tail++]=f[i];}return ARM_OK;}
static void word(uint8_t*p,float v,float lo,float hi){unsigned u=(unsigned)((v-lo)/(hi-lo)*65535);p[0]=(uint8_t)(u>>8);p[1]=(uint8_t)u;}
static void feedback(unsigned i,unsigned fault){CanFrame f={.extended=true,.dlc=8,.tick=now,.ext_id=(2U<<24)|((enabled[i]?2U:0U)<<22)|(fault<<16)|((i+1U)<<8)};word(f.data,params[i][3],-4*ROBOT_PI,4*ROBOT_PI);word(f.data+2,0,-30,30);word(f.data+4,0,-12,12);f.data[7]=250;(void)SixAxisPath_Receive(&s,&f);}
static unsigned param(unsigned p){switch(p){case 0x7005:return 0;case 0x7017:return 1;case 0x7018:return 2;case 0x7016:return 3;default:assert(0);return 0;}}
static void drain(void){while(head<tail){CanFrame f=queue[head++];unsigned i=(uint8_t)f.ext_id-1;assert(i<6);unsigned type=f.ext_id>>24;if(type==4)enabled[i]=false;else if(type==3)enabled[i]=true;else if(type==18){unsigned p=param(f.data[0]|(f.data[1]<<8));if(!p)params[i][p]=f.data[4];else memcpy(&params[i][p],&f.data[4],4);}if(drop)continue;if(type==17){unsigned p=param(f.data[0]|(f.data[1]<<8));f.ext_id=(17U<<24)|((i+1U)<<8);f.tick=now;if(!p){f.data[4]=(uint8_t)(bad_mode?3:params[i][p]);f.data[5]=0x33;f.data[6]=0x31;f.data[7]=4;}else memcpy(&f.data[4],&params[i][p],4);(void)SixAxisPath_Receive(&s,&f);}else feedback(i,0);}}
static SixAxisPathConfig config(void){SixAxisPathConfig c={.host_id=0,.model_id=42,.commissioned=true,.start_tolerance_rad=.01f,.following_error_rad=.1f,.max_temperature_c=45};for(unsigned i=0;i<6;i++)c.axis[i]=(SixAxisPathAxisConfig){.motor_id=(uint8_t)(i+1),.profile=CG_PROFILE_MANUAL_4PI,.sign=1,.lower_rad=-.5f,.upper_rad=.5f,.max_speed_rad_s=.1f,.max_accel_rad_s2=1,.current_limit_a=.2f,.commissioned=true};return c;}
static void init(void){head=tail=arms=revokes=now=0;drop=bad_mode=fail_send=false;memset(enabled,0,sizeof enabled);memset(params,0,sizeof params);memset(samples,0,sizeof samples);for(unsigned i=0;i<6;i++)samples[1].q_cdeg[i]=1;header=(TrackHeader){40000,2,42,0};uint8_t bytes[24];TrackFormat_EncodeSample(&samples[0],bytes);TrackFormat_EncodeSample(&samples[1],bytes+12);header.payload_crc=TrackCrc_Compute(bytes,24);SixAxisPath_Init(&s,(SixAxisPathIo){arm,send,revoke,NULL,true});SixAxisPathConfig c=config();assert(SixAxisPath_Configure(&s,&c)==ARM_OK);}
static void tick(void){now+=5;drain();SixAxisPath_Step(&s,now,true);}
static void start(void){assert(SixAxisPath_Start(&s,samples,&header,now,true)==ARM_OK);}
static void running(void){start();for(unsigned i=0;i<150&&s.mode!=SAP_RUNNING;i++)tick();assert(s.mode==SAP_RUNNING);assert(arms==1);}
int main(void){
 init();assert(!SixAxisPath_Active(&s)&&tail==0);SixAxisPathConfig c=config();c.commissioned=false;assert(!SixAxisPath_ValidConfig(&c));c=config();c.axis[1].motor_id=1;assert(!SixAxisPath_ValidConfig(&c));c=config();c.axis[0].zero_rad=NAN;assert(!SixAxisPath_ValidConfig(&c));c=config();c.axis[0].current_limit_a=.51f;assert(!SixAxisPath_ValidConfig(&c));c=config();c.axis[0].sign=0;assert(!SixAxisPath_ValidConfig(&c));
 header.model_id++;assert(SixAxisPath_Start(&s,samples,&header,0,true)==ARM_NOT_CONFIGURED);header.model_id--;header.payload_crc++;assert(SixAxisPath_Start(&s,samples,&header,0,true)==ARM_INVALID_ARGUMENT);header.payload_crc--;assert(SixAxisPath_Start(&s,samples,&header,0,false)==ARM_NOT_READY);assert(tail==0);
 init();for(unsigned i=0;i<6;i++)params[i][3]=.004f;running();for(unsigned i=0;i<150&&SixAxisPath_Active(&s);i++)tick();assert(s.mode==SAP_DONE&&s.stop_confirmed&&s.result==ARM_OK);unsigned old=tail;tick();assert(tail==old);for(unsigned i=0;i<6;i++)assert(!enabled[i]);
 init();start();bad_mode=true;for(unsigned i=0;i<50&&SixAxisPath_Active(&s);i++)tick();assert(s.mode==SAP_FAULT&&s.stop_reason==ARM_NOT_CONFIGURED&&arms==0);
 init();running();drop=true;for(unsigned i=0;i<200&&SixAxisPath_Active(&s);i++)tick();assert(s.mode==SAP_FAULT&&!s.stop_confirmed&&s.result==ARM_TIMEOUT);
 init();running();feedback(3,1);SixAxisPath_Step(&s,now,true);assert(s.mode==SAP_STOPPING&&s.stop_reason==ARM_FAULT);tick();assert(s.mode==SAP_FAULT&&s.stop_confirmed);
 init();running();SixAxisPath_Step(&s,now,false);assert(s.mode==SAP_STOPPING);tick();assert(s.mode==SAP_FAULT&&s.stop_confirmed);
 init();running();SixAxisPath_Stop(&s,ARM_OK,now);assert(s.mode==SAP_STOPPING);tick();assert(s.mode==SAP_DONE&&s.stop_confirmed);
 init();params[4][3]=.2f;start();tick();assert(s.mode==SAP_STOPPING&&arms==0&&s.stop_reason==ARM_OUT_OF_LIMIT);
 init();running();fail_send=true;SixAxisPath_Stop(&s,ARM_OK,now);assert(s.result==ARM_BUS_ERROR);now+=SAP_STOP_MS;SixAxisPath_Step(&s,now,true);assert(s.mode==SAP_FAULT&&!s.stop_confirmed);
 /* Cached same-tick disabled feedback cannot confirm a later STOP. */
 init();running();SixAxisPath_Stop(&s,ARM_OK,now);drain();SixAxisPath_Step(&s,now,true);assert(s.mode==SAP_STOPPING&&!s.stop_confirmed);for(unsigned i=0;i<12&&SixAxisPath_Active(&s);i++)tick();assert(s.mode==SAP_DONE&&s.stop_confirmed);
 /* An endpoint is actually transmitted and acknowledged before completion. */
 init();running();while(s.mode==SAP_RUNNING)tick();assert(s.mode==SAP_SETTLING);drain();for(unsigned i=0;i<6;i++)assert(fabsf(params[i][3]-RobotMath_DegToRad(.01f))<.000001f);tick();tick();assert(s.mode==SAP_DONE);
 puts("six_axis_path: config/CRC/readback/mode/6-axis run/stop/fault/timeout tests passed");return 0;
}
