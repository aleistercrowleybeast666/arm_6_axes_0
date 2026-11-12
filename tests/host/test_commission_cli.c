#include "commission_cli.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
static unsigned sends;
void Platform_EnterCritical(void){} void Platform_ExitCritical(void){}
static ArmResult send(void*c,const CanFrame*f){(void)c;assert((f->ext_id>>24)==17);++sends;return ARM_OK;}
int main(void){char b[256];CommissionCli_Init((MotorDiscoveryIo){send,0});
const char*bad[]={"motor scan -1","motor scan 256","motor scan nan","motor scan 1 2","motor scan 99999999999999","motor scan ","motor arm","motor reference","motor watch -1 0 0","motor watch 1 0 999999999999999999","motor watch 1 0 nan"};
CommissionCli_Step(1,true);for(unsigned i=0;i<sizeof(bad)/sizeof(*bad);++i){assert(CommissionCli_Execute(bad[i],2,b,sizeof b));CommissionCli_Step(3,true);assert(!sends);}
assert(!CommissionCli_Execute("status",3,b,sizeof b));
assert(CommissionCli_Execute("motor scan 127",4,b,sizeof b));CommissionCli_Step(5,true);assert(sends==1);
CommissionCli_Cancel();CommissionCli_Step(6,false);CommissionCli_Execute("motor scan 127",7,b,sizeof b);CommissionCli_Step(8,false);assert(sends==1);
CommissionCli_Execute("motor watch 1 0 0",10,b,sizeof b);assert(!CommissionCli_Poll(100,b,sizeof b));
CanFrame f={.extended=true,.dlc=8,.ext_id=0x02000100,.tick=100,.data={0x80,0,0x80,0,0x80,0,1,0}};
CommissionCli_Receive(&f);assert(CommissionCli_Poll(100,b,sizeof b));assert(strstr(b,"ARM1 seq=1 t_ms=100 age_ms=0 id=1"));assert(!CommissionCli_Poll(200,b,sizeof b));assert(sends==1);
CommissionCli_Execute("motor format firewater",210,b,sizeof b);assert(!strchr(b,':'));f.tick=250;CommissionCli_Receive(&f);assert(CommissionCli_Poll(250,b,sizeof b));assert(!strncmp(b,"ARMF:250,",9));unsigned commas=0;for(char*p=b;*p;p++)if(*p==',')commas++;assert(commas==7&&sends==1);
CommissionCli_Execute("motor format arm1",260,b,sizeof b);f.tick=300;CommissionCli_Receive(&f);assert(CommissionCli_Poll(300,b,sizeof b));assert(!strncmp(b,"ARM1 ",5));
puts("commission CLI malformed/locked/no-auto-motion PASS");return 0;}
