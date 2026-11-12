#include "identity_cli.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned sends,claims,writes;
void Platform_EnterCritical(void){}void Platform_ExitCritical(void){}
static ArmResult send(void*c,const CanFrame*f){(void)c;assert((f->ext_id>>24)==4||(f->ext_id>>24)==0||(f->ext_id>>24)==7);if((f->ext_id>>24)==7)++writes;++sends;return ARM_OK;}
static ArmResult begin(uint8_t a,uint8_t b,uint8_t c){assert((a==0&&b==127&&c==1)||(a==127&&b==1&&c==0));++claims;return ARM_OK;}
static void end(void){}
int main(void){char b[256];IdentityCli_Init((IdentityCliIo){{send,0},begin,end,{1234,2,3,4}});IdentityCli_Step(1,true);
const char*bad[]={"motor id prepare -1 2 3 isolated","motor id prepare 0 127 1","motor id prepare 0 127 1 isolated junk","motor id prepare 999999999999999 1 2 isolated","motor id prepare 0 127 0 isolated","motor id confirm 1234 2 0123456789abcdef isolated"};
for(unsigned i=0;i<sizeof bad/sizeof*bad;i++){assert(IdentityCli_Execute(bad[i],2,b,sizeof b));assert(!sends&&!claims);}
IdentityCli_Execute("motor id prepare 0 127 1 isolated",3,b,sizeof b);assert(sends==1&&claims==1);assert(strstr(b,"session=1234"));
IdentityCli_Execute("motor id confirm 1234 2 0123456789abcdef isolated",4,b,sizeof b);assert(sends==1);
CanFrame f={.extended=true,.dlc=8,.ext_id=0x02000001,.tick=4};IdentityCli_Receive(&f);IdentityCli_Step(4,true);
f.ext_id=0x000000fe;f.tick=5;const uint8_t uid[8]={1,0x23,0x45,0x67,0x89,0xab,0xcd,0xef};memcpy(f.data,uid,8);IdentityCli_Receive(&f);
IdentityCli_Step(104,true);IdentityCli_Step(204,true);IdentityCli_Execute("motor id status",204,b,sizeof b);assert(strstr(b,"state=4")&&strstr(b,"next_nonce=2"));
IdentityCli_Execute("motor id confirm 1234 2 0123456789abcdef isolated",205,b,sizeof b);assert(strstr(b,"state=5")&&strstr(b,"next_nonce=3"));
memset(f.data,0,8);f.ext_id=0x02000001;f.tick=206;IdentityCli_Receive(&f);IdentityCli_Step(206,true);assert(writes==1);
f.ext_id=0x00007ffe;f.tick=207;memcpy(f.data,uid,8);IdentityCli_Receive(&f);IdentityCli_Step(306,true);IdentityCli_Step(406,true);
IdentityCli_Execute("motor id status",406,b,sizeof b);assert(strstr(b,"state=8")&&writes==1);
IdentityCli_Execute("motor id confirm 1234 2 0123456789abcdef isolated",407,b,sizeof b);assert(writes==1);
IdentityCli_Execute("motor id prepare 127 1 0 isolated",408,b,sizeof b);assert(claims==2&&strstr(b,"state=1")&&strstr(b,"session=1235"));IdentityCli_Cancel();
/* One-command change internally confirms once, with the actual observed UID bytes. */
IdentityCli_Init((IdentityCliIo){{send,0},begin,end,{4321,2,3,4}});IdentityCli_Step(1000,true);writes=0;
IdentityCli_Execute("motor id change 0 127 1 isolated",1001,b,sizeof b);assert(strstr(b,"state=1")&&writes==0);
f=(CanFrame){.extended=true,.dlc=8,.ext_id=0x02000001,.tick=1002};IdentityCli_Receive(&f);IdentityCli_Step(1002,true);
const uint8_t actual_uid[8]={0x6f,0x3d,0x31,0x31,0x30,0x33,0x31,0x04};
f.ext_id=0xfe;f.tick=1003;memcpy(f.data,actual_uid,8);IdentityCli_Receive(&f);
IdentityCli_Step(1102,true);IdentityCli_Step(1202,true);
IdentityCli_Execute("motor id status",1202,b,sizeof b);assert(strstr(b,"state=5")&&strstr(b,"uid=6f3d313130333104")&&writes==0);
f=(CanFrame){.extended=true,.dlc=8,.ext_id=0x02000001,.tick=1203};IdentityCli_Receive(&f);IdentityCli_Step(1203,true);assert(writes==1);
f.ext_id=0x7ffe;f.tick=1204;memcpy(f.data,actual_uid,8);IdentityCli_Receive(&f);IdentityCli_Step(1303,true);IdentityCli_Step(1403,true);
IdentityCli_Execute("motor id status",1403,b,sizeof b);assert(strstr(b,"state=8")&&writes==1&&strstr(b,"fail_phase=0"));
assert(strlen(b)<sizeof b-1);IdentityCli_Step(1500,true);assert(writes==1);
/* Failed post-write verification stays UNKNOWN; no retry and no second write. */
IdentityCli_Init((IdentityCliIo){{send,0},begin,end,{4322,2,3,4}});IdentityCli_Step(2000,true);writes=0;
IdentityCli_Execute("motor id change 0 127 1 isolated",2001,b,sizeof b);
f=(CanFrame){.extended=true,.dlc=8,.ext_id=0x02000001,.tick=2002};IdentityCli_Receive(&f);IdentityCli_Step(2002,true);
f.ext_id=0xfe;f.tick=2003;memcpy(f.data,actual_uid,8);IdentityCli_Receive(&f);IdentityCli_Step(2102,true);IdentityCli_Step(2202,true);
f=(CanFrame){.extended=true,.dlc=8,.ext_id=0x02000001,.tick=2203};IdentityCli_Receive(&f);IdentityCli_Step(2203,true);assert(writes==1);
IdentityCli_Step(2303,true);IdentityCli_Execute("motor id status",2303,b,sizeof b);
assert(strstr(b,"state=10")&&strstr(b,"fail_phase=6")&&strstr(b,"fail_age_ms=100"));
IdentityCli_Execute("motor id change 0 127 1 isolated",2304,b,sizeof b);assert(writes==1);
/* Occupied destination rejects automatic change before any Type7. */
IdentityCli_Init((IdentityCliIo){{send,0},begin,end,{4323,2,3,4}});IdentityCli_Step(3000,true);writes=0;
IdentityCli_Execute("motor id change 0 127 1 isolated",3001,b,sizeof b);
f=(CanFrame){.extended=true,.dlc=8,.ext_id=0x02000001,.tick=3002};IdentityCli_Receive(&f);IdentityCli_Step(3002,true);
f.ext_id=0xfe;f.tick=3003;memcpy(f.data,actual_uid,8);IdentityCli_Receive(&f);IdentityCli_Step(3102,true);
f.ext_id=0x7ffe;f.tick=3103;IdentityCli_Receive(&f);IdentityCli_Step(3103,true);
IdentityCli_Execute("motor id status",3103,b,sizeof b);assert(strstr(b,"state=9")&&strstr(b,"fail_phase=3")&&writes==0);
puts("identity CLI explicit preparation + strict confirmation inputs PASS");return 0;}
