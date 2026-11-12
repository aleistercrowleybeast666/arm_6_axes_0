#include "hmi_gui.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static void module(void) {
 HmiDeveloper d; HmiDeveloper_Init(&d);
 assert(!d.active && !d.ram[0].valid);
 assert(HmiDeveloper_Handle(&d,HMI_DEV_KP_UP,true,true)==ARM_NOT_READY);
 assert(HmiDeveloper_Handle(&d,HMI_DEV_ENTER,false,true)==ARM_NOT_READY);
 assert(HmiDeveloper_Handle(&d,HMI_DEV_ENTER,true,false)==ARM_NOT_READY);
 assert(HmiDeveloper_Handle(&d,HMI_DEV_ENTER,true,true)==ARM_OK);
 assert(HmiDeveloper_Handle(&d,HMI_DEV_KP_DOWN,true,true)==ARM_OUT_OF_LIMIT);
 for(unsigned i=0;i<500;i++) assert(HmiDeveloper_Handle(&d,HMI_DEV_KP_UP,true,true)==ARM_OK);
 assert(HmiDeveloper_Handle(&d,HMI_DEV_KP_UP,true,true)==ARM_OUT_OF_LIMIT);
 for(unsigned i=0;i<50;i++) assert(HmiDeveloper_Handle(&d,HMI_DEV_KD_UP,true,true)==ARM_OK);
 assert(HmiDeveloper_Handle(&d,HMI_DEV_KD_UP,true,true)==ARM_OUT_OF_LIMIT);
 assert(HmiDeveloper_Handle(&d,HMI_DEV_APPLY_RAM,true,true)==ARM_OK);
 assert(d.ram[0].kp==500 && d.ram[0].kd_tenths==50 && d.ram[0].valid && !d.dirty);
 assert(HmiDeveloper_Handle(&d,HMI_DEV_KP_DOWN,true,true)==ARM_OK);
 HmiDeveloper_Invalidate(&d); assert(!d.active && d.kp==500 && !d.dirty);
 assert(HmiDeveloper_Handle(&d,HMI_DEV_ENTER,true,true)==ARM_OK);
 assert(HmiDeveloper_Handle(&d,HMI_DEV_AXIS_NEXT,true,true)==ARM_OK); assert(d.axis==1 && d.kp==0);
 assert(HmiDeveloper_Handle(&d,HMI_DEV_KP_UP,true,true)==ARM_OK);
 assert(HmiDeveloper_Handle(&d,HMI_DEV_AXIS_PREV,true,true)==ARM_OK); assert(d.kp==500);
 assert(HmiDeveloper_Handle(&d,HMI_DEV_AXIS_NEXT,true,true)==ARM_OK); assert(d.kp==0);
 d.revision=UINT32_MAX; assert(HmiDeveloper_Handle(&d,HMI_DEV_APPLY_RAM,true,true)==ARM_NOT_READY);
 assert(!d.ram[1].valid);
 assert(HmiDeveloper_Handle(&d,HMI_DEV_KP_UP,false,true)==ARM_NOT_READY && !d.active);
 assert(!HmiDeveloper_ValidGains(NAN,0) && !HmiDeveloper_ValidGains(0,INFINITY));
 assert(!HmiDeveloper_ValidGains(-1,0) && !HmiDeveloper_ValidGains(501,0));
 assert(!HmiDeveloper_ValidGains(0,-1) && !HmiDeveloper_ValidGains(0,5.1f));
 assert(HmiDeveloper_ValidGains(500,5));
 HmiDeveloper_Init(&d); assert(!d.ram[0].valid && !d.active && d.revision==0);
}
static bool entropy(void *p, uint32_t words[4]) { (void)p; for(unsigned i=0;i<4;i++) words[i]=i+1; return true; }
static void integration(void) {
 HmiGui g; LocalUi u; HmiDgus h; AppCommand cmd;
 AppSnapshot a={.startup=STARTUP_WAIT_MOTORS,.robot=ROBOT_DISABLED,.operation={.state=OP_IDLE}};
 StorageSnapshot s={0}; HmiGui_Init(&g); LocalUi_Init(&u);
 assert(!HmiGui_Handle(&g,&u,HMI_DEV_ENTER,&a,&s,&cmd) && !g.developer.active);
 HmiDgus_InitSecure(&h,true,entropy,NULL);
 HmiGui_SecureSync(&g,&h,&u,&a,&s);
 assert(!HmiGui_Handle(&g,&u,HMI_DEV_ENTER,&a,&s,&cmd)); assert(g.developer.active && g.page==7);
 assert(!HmiGui_Handle(&g,&u,HMI_DEV_KP_UP,&a,&s,&cmd)); assert(g.developer.kp==1 && !g.waiting);
 HmiGui_SecureSync(&g,&h,&u,&a,&s); uint32_t old=h.secure.permit;
 assert(!HmiGui_Handle(&g,&u,HMI_DEV_APPLY_RAM,&a,&s,&cmd)); assert(g.developer.ram[0].valid);
 HmiGui_SecureSync(&g,&h,&u,&a,&s); assert(h.secure.permit!=old);
 assert(!HmiGui_Handle(&g,&u,HMI_DEV_KP_UP,&a,&s,&cmd));
 HmiGui_ResetLink(&g,&u); assert(!g.developer.active && g.developer.kp==1 && !g.developer.dirty);
 HmiGui_Handle(&g,&u,HMI_DEV_ENTER,&a,&s,&cmd);
 u.device.output_armed=true; HmiGui_Sync(&g,&u,&a,&s); assert(!g.developer.active);
 u.device.output_armed=false; HmiGui_Handle(&g,&u,HMI_DEV_ENTER,&a,&s,&cmd);
 a.robot=ROBOT_RUNNING; HmiGui_Sync(&g,&u,&a,&s); assert(!g.developer.active);
 a.robot=ROBOT_DISABLED; HmiGui_Handle(&g,&u,HMI_DEV_ENTER,&a,&s,&cmd);
 assert(HmiGui_Handle(&g,&u,HMI_KEY_SOFT_STOP,&a,&s,&cmd)); assert(!g.developer.active && cmd.type==CMD_SOFT_STOP);
}
static void legacy_rejected(void) {
 for (unsigned crc_mode=0; crc_mode<2; ++crc_mode) {
  HmiDgus h; HmiDgus_Init(&h,crc_mode!=0);
  h.have_view=true; h.exposed=true; h.gui_connected=true; h.touch_released=true;
  for (uint16_t action=HMI_DEV_ENTER; action<=HMI_DEV_DISCARD; ++action) {
   uint8_t b[13]={0x5a,0xa5,8,0x83,0x50,0x20,2,0,0,0,(uint8_t)action};
   b[7]=(uint8_t)(h.token>>8); b[8]=(uint8_t)h.token;
   unsigned n=11;
   if(crc_mode) { b[2]=10; uint16_t crc=Dgus_Crc16(b+3,8); b[11]=(uint8_t)crc; b[12]=(uint8_t)(crc>>8); n=13; }
   for(unsigned i=0;i<n;i++) HmiDgus_Push(&h,b[i],100U+action);
   uint16_t event=0; assert(!HmiDgus_TakeGuiEvent(&h,&event));
  }
 }
}
static void blocked_states(void) {
 for (unsigned blocker=0;blocker<6;blocker++) {
  HmiGui g; LocalUi u; HmiDgus h; AppCommand cmd;
  AppSnapshot a={.startup=STARTUP_WAIT_MOTORS,.robot=ROBOT_DISABLED,.operation={.state=OP_IDLE}};
  StorageSnapshot s={0}; HmiGui_Init(&g);LocalUi_Init(&u);HmiDgus_InitSecure(&h,true,entropy,NULL);
  HmiGui_SecureSync(&g,&h,&u,&a,&s);
  if(blocker==0) g.waiting=true;
  if(blocker==1) g.wait_ticket=1;
  if(blocker==2) u.pending_command=true;
  if(blocker==3) g.stop_pending=true;
  if(blocker==4) a.operation.file_state=OP_FILE_PENDING;
  if(blocker==5) a.operation.state=OP_RECORDING;
  assert(!HmiGui_Handle(&g,&u,HMI_DEV_ENTER,&a,&s,&cmd)); assert(!g.developer.active);
 }
}
int main(void) { module(); integration(); legacy_rejected(); blocked_states(); puts("developer module and GUI integration passed"); return 0; }

