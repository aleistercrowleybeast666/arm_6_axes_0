#include "velocity_cli.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned sent,claimed;
void Platform_EnterCritical(void){}void Platform_ExitCritical(void){}
static ArmResult arm(void*c){(void)c;return ARM_OK;}
static ArmResult send(void*c,const CanFrame*f,size_t n){(void)c;for(size_t i=0;i<n;i++){assert((f[i].ext_id>>24)!=3);++sent;}return ARM_OK;}
static void revoke(void*c){(void)c;}
static ArmResult begin(uint8_t m,uint8_t h){assert(m==3&&h==127);++claimed;return ARM_OK;}
static void end(void){}
int main(void){char b[256];VelocityCli_Init((VelocityCliIo){{arm,send,revoke,0,true},begin,end,1234});VelocityCli_Step(1,true);
const char*bad[]={"motor test prepare 3 127 0 100 -20 20","motor test prepare 3 127 0 100 -20 20 isolated junk","motor test prepare 3 127 0 99999999999999999 -20 20 isolated","motor test prepare 3 3 0 100 -20 20 isolated","motor test arm -1 2","motor test run 1 2 nan 100 10","motor test run 1 2 100 9999999999999 10"};
for(unsigned i=0;i<sizeof bad/sizeof*bad;i++){assert(VelocityCli_Execute(bad[i],2,b,sizeof b));assert(!sent&&!claimed);}
VelocityCli_Execute("motor test prepare 3 127 0 100 -20 20 isolated",3,b,sizeof b);assert(sent==1&&claimed==1);assert(strstr(b,"session=1234"));
VelocityCli_Execute("motor test arm 1234 2",4,b,sizeof b);assert(sent==1);VelocityCli_Execute("motor test run 1234 3 10 100 10",5,b,sizeof b);assert(sent==1);
puts("velocity CLI explicit prepare only, strict input/session gates PASS");return 0;}
