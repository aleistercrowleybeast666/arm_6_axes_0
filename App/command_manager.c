#include "command_manager.h"
#include "storage_service.h"
#include "platform_lock.h"
#include <limits.h>
static AppCommand queue[APP_BUSINESS_QUEUE_DEPTH];
static unsigned head,count;
static uint32_t next_ticket;
typedef struct { uint32_t ticket; ArmResult result; bool dispatched; } Completion;
static Completion completed[APP_BUSINESS_QUEUE_DEPTH];
static unsigned result_cursor;
void CommandManager_Init(void)
{
    head=count=result_cursor=0;next_ticket=0;
    for(unsigned i=0;i<APP_BUSINESS_QUEUE_DEPTH;i++)completed[i]=(Completion){0};
}
static void Complete(uint32_t ticket,ArmResult result,bool dispatched)
{
    if(!ticket)return;
    completed[result_cursor]=(Completion){ticket,result,dispatched};
    result_cursor=(result_cursor+1U)%APP_BUSINESS_QUEUE_DEPTH;
}
void CommandManager_Complete(uint32_t ticket,ArmResult result)
{Platform_EnterCritical();Complete(ticket,result,true);Platform_ExitCritical();}
bool CommandManager_TakeResultEx(uint32_t ticket,ArmResult *result,bool *dispatched)
{
    if(!ticket || !result)return false;
    Platform_EnterCritical();
    for(unsigned i=0;i<APP_BUSINESS_QUEUE_DEPTH;i++)if(completed[i].ticket==ticket)
    {*result=completed[i].result;if(dispatched)*dispatched=completed[i].dispatched;completed[i].ticket=0;Platform_ExitCritical();return true;}
    Platform_ExitCritical();return false;
}
bool CommandManager_TakeResult(uint32_t ticket,ArmResult *result)
{return CommandManager_TakeResultEx(ticket,result,0);}
void CommandManager_Clear(void)
{
    Platform_EnterCritical();
    for(unsigned i=0;i<count;i++)Complete(queue[(head+i)%APP_BUSINESS_QUEUE_DEPTH].request_ticket,ARM_NOT_READY,false);
    head=count=0;Platform_ExitCritical();
}
static ArmResult Submit(const AppCommand *c,uint32_t *ticket)
{
    if(ticket)*ticket=0;
    if(!c || (unsigned)c->type>CMD_ACKNOWLEDGE)return ARM_INVALID_ARGUMENT;
    if(c->source!=CONTROL_SOURCE_LOCAL)return ARM_OUTPUT_DISABLED;
    if((c->type==CMD_EXEC_CUSTOM || c->type==CMD_DELETE_CUSTOM) && !Storage_IsSafeName(c->name))return ARM_INVALID_ARGUMENT;
    Platform_EnterCritical();
    if(count==APP_BUSINESS_QUEUE_DEPTH){Platform_ExitCritical();return ARM_QUEUE_FULL;}
    if(ticket && next_ticket==UINT32_MAX){Platform_ExitCritical();return ARM_NOT_READY;}
    AppCommand copy=*c;copy.request_ticket=ticket?++next_ticket:0;
    queue[(head+count)%APP_BUSINESS_QUEUE_DEPTH]=copy;++count;
    if(ticket)*ticket=copy.request_ticket;
    Platform_ExitCritical();return ARM_OK;
}
ArmResult CommandManager_Submit(const AppCommand *c){return Submit(c,0);}
ArmResult CommandManager_SubmitTracked(const AppCommand *c,uint32_t *ticket)
{return ticket?Submit(c,ticket):ARM_INVALID_ARGUMENT;}
bool CommandManager_Take(AppCommand *c)
{
    if(!c)return false;
    Platform_EnterCritical();
    if(!count){Platform_ExitCritical();return false;}
    *c=queue[head];head=(head+1)%APP_BUSINESS_QUEUE_DEPTH;--count;
    Platform_ExitCritical();return true;
}
