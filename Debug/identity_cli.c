#include "identity_cli.h"
#include "platform_lock.h"
#include "text_format.h"
#include <string.h>
static MotorIdentity m;static IdentityCliIo io;static bool owned,idle;static uint32_t serial;
void IdentityCli_Init(IdentityCliIo x){io=x;MotorIdentity_Init(&m,x.motor);owned=idle=false;serial=x.seed[0];}
void IdentityCli_Cancel(void){Platform_EnterCritical();if(owned){MotorIdentity_Cancel(&m);io.end();owned=false;}Platform_ExitCritical();}
void IdentityCli_Step(uint32_t now,bool exclusive){Platform_EnterCritical();idle=exclusive;if(owned){if(!exclusive)MotorIdentity_Cancel(&m);else MotorIdentity_Step(&m,now);if(m.state==MI_DONE||m.state==MI_REJECTED||m.state==MI_UNKNOWN||m.state==MI_IDLE){io.end();owned=false;}}Platform_ExitCritical();}
void IdentityCli_Receive(const CanFrame*f){Platform_EnterCritical();if(owned)(void)MotorIdentity_Receive(&m,f);Platform_ExitCritical();}
static bool number(const char**p,uint32_t*out){uint64_t v=0;unsigned d=0;while(**p>='0'&&**p<='9'){if(++d>10)return false;v=v*10U+(unsigned)(*(*p)++-'0');if(v>UINT32_MAX)return false;}if(!d)return false;*out=(uint32_t)v;return true;}
static int hex(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;}
static void status(char*out,size_t n,ArmResult r){char uid[17];const char*d="0123456789abcdef";for(unsigned i=0;i<8;i++){uid[2*i]=d[m.uid[i]>>4];uid[2*i+1]=d[m.uid[i]&15];}uid[16]=0;Text_Format(out,n,"MID1 state=%u result=%u old=%u new=%u host=%u uid=%s uid_seen=%u session=%lu next_nonce=%lu write_attempted=%u\r\n",m.state,r,m.old_id,m.new_id,m.host_id,uid,m.uid_seen,(unsigned long)m.session[0],(unsigned long)(m.last_nonce+1U),m.write_attempted);}
bool IdentityCli_Execute(const char*s,uint32_t now,char*out,size_t n){if(strncmp(s,"motor id ",9))return false;s+=9;Platform_EnterCritical();ArmResult r=ARM_INVALID_ARGUMENT;
 if(!strcmp(s,"help")){Text_Format(out,n,"motor id prepare OLD NEW HOST isolated; status; confirm SESSION NONCE UID16HEX isolated; cancel. PREPARE stops/unloads old motor. CONFIRM writes ID ONCE. Physical single motor required.\r\n");goto done;}
 if(!strcmp(s,"status")){status(out,n,m.result);goto done;}
 if(!strcmp(s,"cancel")){if(owned){MotorIdentity_Cancel(&m);io.end();owned=false;}status(out,n,m.result);goto done;}
 if(!strncmp(s,"prepare ",8)){s+=8;uint32_t a,b,c;if(number(&s,&a)&&*s++==' '&&number(&s,&b)&&*s++==' '&&number(&s,&c)&&!strcmp(s," isolated")&&a<=127&&b<=127&&c<=127&&a!=b&&a!=c&&b!=c){r=ARM_NOT_READY;if(!owned&&idle&&serial&&serial!=UINT32_MAX&&m.last_nonce!=UINT32_MAX&&m.state!=MI_UNKNOWN){r=io.begin((uint8_t)a,(uint8_t)b,(uint8_t)c);if(r==ARM_OK){uint32_t session[4];memcpy(session,io.seed,sizeof session);session[0]=serial++;owned=true;r=MotorIdentity_Prepare(&m,(uint8_t)a,(uint8_t)b,(uint8_t)c,session,m.last_nonce+1U,true,now);if(r!=ARM_OK){io.end();owned=false;}}}}}
 else if(!strncmp(s,"confirm ",8)){s+=8;uint32_t session,nonce;uint8_t uid[8];if(number(&s,&session)&&*s++==' '&&number(&s,&nonce)&&*s++==' '&&strlen(s)==25&&!strcmp(s+16," isolated")){bool good=true;for(unsigned i=0;i<8;i++){int a=hex(s[i*2]),b=hex(s[i*2+1]);if(a<0||b<0){good=false;break;}uid[i]=(uint8_t)((a<<4)|b);}if(good&&owned&&session==m.session[0])r=MotorIdentity_Confirm(&m,uid,m.session,nonce,true,now);}}
 status(out,n,r);
 done:Platform_ExitCritical();return true;}
