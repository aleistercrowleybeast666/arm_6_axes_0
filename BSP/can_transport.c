#include "can_transport.h"
#include "bsp_can.h"
#include "board_config.h"
#include "robot_hw_config.h"
#include "cybergear_types.h"
#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"
#include <string.h>
#include <math.h>
#include "stm32f4xx_hal.h"
static StaticQueue_t tx_control;
static uint8_t tx_storage[CAN_TX_QUEUE_DEPTH * sizeof(CanFrame)];
static QueueHandle_t tx_queue;
static bool armed, failed,commission_owned;
static uint8_t commission_motor,commission_host,commission_mode;
static bool path_owned;static uint8_t path_ids[6],path_host;
static bool identity_owned;static uint8_t identity_old,identity_new,identity_host;
ArmResult CanTransport_Init(void)
{
    tx_queue = xQueueCreateStatic(CAN_TX_QUEUE_DEPTH, sizeof(CanFrame), tx_storage, &tx_control);
    armed = false;
    failed = false;
    commission_owned=false;identity_owned=false;path_owned=false;
    return tx_queue != NULL ? ARM_OK : ARM_NOT_READY;
}
bool CanTransport_IsArmed(void)
{
    taskENTER_CRITICAL();
    bool v = armed;
    taskEXIT_CRITICAL();
    return v;
}
bool CanTransport_HasFault(void)
{
    BspCanDiagnostics d;
    BspCan_GetDiagnostics(&d);
    taskENTER_CRITICAL();
    bool v = failed;
    taskEXIT_CRITICAL();
    return v || d.hal_errors != 0 || d.rx_overflow != 0;
}
ArmResult CanTransport_ArmOutput(void)
{
    taskENTER_CRITICAL();
    ArmResult r = ARM_OK;
    if (!ARM_ENABLE_MOTOR_OUTPUT)
        r = ARM_OUTPUT_DISABLED;
    else if (commission_owned || identity_owned || path_owned || CanTransport_HasFault() || tx_queue == NULL)
        r = ARM_NOT_READY;
    else
        armed = true;
    taskEXIT_CRITICAL();
    return r;
}
void CanTransport_RevokeOutput(void)
{
    taskENTER_CRITICAL();
    armed = false;
    if (tx_queue != NULL)
        (void)xQueueReset(tx_queue);
    BspCan_AbortTx();
    taskEXIT_CRITICAL();
}
/* Exact read-only whitelist; never grants motion authority. */
static bool readonly_query(const CanFrame *f) {
 return f && f->extended && !f->remote && f->dlc==8 && (f->ext_id>>24)==CG_READ_PARAM &&
  (f->ext_id & 0x00FF8000U)==0 && (uint8_t)f->ext_id<=127 &&
  f->data[0]==0x05 && f->data[1]==0x70 && !f->data[2] && !f->data[3] && !f->data[4] && !f->data[5] && !f->data[6] && !f->data[7];
}
ArmResult CanTransport_ReadMode(const CanFrame *f) {
 if(!readonly_query(f)) return ARM_INVALID_ARGUMENT;
 taskENTER_CRITICAL();ArmResult r=ARM_OK;
 if(!ARM_ENABLE_MOTOR_OUTPUT)r=ARM_OUTPUT_DISABLED;
 else if(armed || commission_owned || identity_owned || path_owned || CanTransport_HasFault() || !tx_queue)r=ARM_NOT_READY;
 else {CanFrame copy=*f;copy.tick=HAL_GetTick();if(xQueueSend(tx_queue,&copy,0)!=pdPASS)r=ARM_QUEUE_FULL;}
 taskEXIT_CRITICAL();return r;
}
/* Exclusive bounded setup/control lane for the single velocity experiment. */
static bool commission_frame(const CanFrame*f){
 if(!commission_owned||!f||!f->extended||f->remote||f->dlc!=8||f->ext_id>0x1fffffffU)return false;
 unsigned type=f->ext_id>>24;
 if((f->ext_id&0x00ffffffU)!=((uint32_t)commission_host<<8|commission_motor))return false;
 if(type==CG_DISABLE||type==CG_ENABLE){for(unsigned i=0;i<8;i++)if(f->data[i])return false;return type==CG_DISABLE||armed;}
 if(type!=CG_READ_PARAM&&type!=CG_WRITE_PARAM)return false;
 unsigned index=(unsigned)f->data[0]|((unsigned)f->data[1]<<8);
 if(f->data[2]||f->data[3])return false;
 if(commission_mode==3){if(index!=0x7005&&index!=0x7006&&!(type==CG_READ_PARAM&&index==0x701a))return false;}
 else if(index!=0x7005&&index!=0x700a&&index!=0x7018)return false;
 if(type==CG_READ_PARAM){for(unsigned i=4;i<8;i++)if(f->data[i])return false;return true;}
 if(index==0x7005)return f->data[4]==commission_mode&&!f->data[5]&&!f->data[6]&&!f->data[7];
 float value;memcpy(&value,f->data+4,4);if(!isfinite(value))return false;
 if(commission_mode==3)return index==0x7006&&fabsf(value)<=0.5f;
 return index==0x7018?(value>0&&value<=0.5f):(fabsf(value)<=0.1f);
}
bool CanTransport_CommissionOwned(void){taskENTER_CRITICAL();bool x=commission_owned;taskEXIT_CRITICAL();return x;}
ArmResult CanTransport_CommissionBegin(uint8_t motor,uint8_t host){
 if(motor>127||host>127||motor==host)return ARM_INVALID_ARGUMENT;
 taskENTER_CRITICAL();ArmResult r=ARM_OK;
 if(!ARM_ENABLE_MOTOR_OUTPUT)r=ARM_OUTPUT_DISABLED;
 else if(armed||commission_owned||identity_owned||path_owned||!tx_queue||CanTransport_HasFault())r=ARM_NOT_READY;
 else {CanTransport_RevokeOutput();commission_owned=true;commission_motor=motor;commission_host=host;commission_mode=2;}
 taskEXIT_CRITICAL();return r;
}
ArmResult CanTransport_PidBegin(uint8_t motor,uint8_t host){taskENTER_CRITICAL();ArmResult r=CanTransport_CommissionBegin(motor,host);if(r==ARM_OK)commission_mode=3;taskEXIT_CRITICAL();return r;}
ArmResult CanTransport_CommissionArm(void){taskENTER_CRITICAL();ArmResult r=ARM_NOT_READY;
 if(ARM_ENABLE_MOTOR_OUTPUT&&commission_owned&&!CanTransport_HasFault()){armed=true;r=ARM_OK;}
 taskEXIT_CRITICAL();return r;
}
ArmResult CanTransport_CommissionSubmit(const CanFrame*f){taskENTER_CRITICAL();ArmResult r=ARM_OK;
 if(!ARM_ENABLE_MOTOR_OUTPUT)r=ARM_OUTPUT_DISABLED;
 else if(!commission_frame(f))r=ARM_INVALID_ARGUMENT;
 else if(!tx_queue)r=ARM_NOT_READY;
 else if(CanTransport_HasFault()&&(f->ext_id>>24)!=CG_DISABLE)r=ARM_BUS_ERROR;
 else {CanFrame copy=*f;copy.tick=HAL_GetTick();if(xQueueSend(tx_queue,&copy,0)!=pdPASS)r=ARM_QUEUE_FULL;}
 taskEXIT_CRITICAL();return r;
}
void CanTransport_CommissionEnd(void){taskENTER_CRITICAL();CanTransport_RevokeOutput();commission_owned=false;taskEXIT_CRITICAL();}
static bool identity_frame(const CanFrame*f){
 if(!identity_owned||!f||!f->extended||f->remote||f->dlc!=8)return false;
 for(unsigned i=0;i<8;i++)if(f->data[i])return false;
 uint32_t q=(uint32_t)identity_host<<8;
 if(f->ext_id==(q|identity_old)||f->ext_id==(q|identity_new))return true;
 if(f->ext_id==((uint32_t)CG_DISABLE<<24|q|identity_old))return true;
 return f->ext_id==((uint32_t)CG_SET_ID<<24|(uint32_t)identity_new<<16|q|identity_old);
}
bool CanTransport_IdentityOwned(void){taskENTER_CRITICAL();bool x=identity_owned;taskEXIT_CRITICAL();return x;}
ArmResult CanTransport_IdentityBegin(uint8_t old,uint8_t new_id,uint8_t host){
 if(old>127||new_id>127||host>127||old==new_id||host==old||host==new_id)return ARM_INVALID_ARGUMENT;
 taskENTER_CRITICAL();ArmResult r=ARM_OK;
 if(!ARM_ENABLE_MOTOR_OUTPUT)r=ARM_OUTPUT_DISABLED;
 else if(armed||commission_owned||identity_owned||path_owned||!tx_queue||CanTransport_HasFault())r=ARM_NOT_READY;
 else{CanTransport_RevokeOutput();identity_owned=true;identity_old=old;identity_new=new_id;identity_host=host;}
 taskEXIT_CRITICAL();return r;
}
ArmResult CanTransport_IdentitySubmit(const CanFrame*f){taskENTER_CRITICAL();ArmResult r=ARM_OK;
 if(!ARM_ENABLE_MOTOR_OUTPUT)r=ARM_OUTPUT_DISABLED;
 else if(!identity_frame(f))r=ARM_INVALID_ARGUMENT;
 else if(!tx_queue||CanTransport_HasFault())r=ARM_NOT_READY;
 else{CanFrame copy=*f;copy.tick=HAL_GetTick();if(xQueueSend(tx_queue,&copy,0)!=pdPASS)r=ARM_QUEUE_FULL;}
 taskEXIT_CRITICAL();return r;
}
void CanTransport_IdentityEnd(void){taskENTER_CRITICAL();CanTransport_RevokeOutput();identity_owned=false;taskEXIT_CRITICAL();}
/* Six-axis mode1 lane. Mapping must be explicit; never shared with single-axis or ID tools. */
bool CanTransport_PathOwned(void){taskENTER_CRITICAL();bool x=path_owned;taskEXIT_CRITICAL();return x;}
ArmResult CanTransport_PathBegin(const uint8_t ids[6],uint8_t host){
 if(!ids||host>127)return ARM_INVALID_ARGUMENT;
 for(unsigned i=0;i<6;i++){if(ids[i]>127||ids[i]==host)return ARM_INVALID_ARGUMENT;for(unsigned j=0;j<i;j++)if(ids[i]==ids[j])return ARM_INVALID_ARGUMENT;}
 taskENTER_CRITICAL();ArmResult r=ARM_OK;
 if(!ARM_ENABLE_MOTOR_OUTPUT)r=ARM_OUTPUT_DISABLED;
 else if(armed||commission_owned||identity_owned||path_owned||!tx_queue||CanTransport_HasFault())r=ARM_NOT_READY;
 else{CanTransport_RevokeOutput();memcpy(path_ids,ids,6);path_host=host;path_owned=true;}
 taskEXIT_CRITICAL();return r;
}
ArmResult CanTransport_PathArm(void){taskENTER_CRITICAL();ArmResult r=ARM_NOT_READY;if(ARM_ENABLE_MOTOR_OUTPUT&&path_owned&&!CanTransport_HasFault()){armed=true;r=ARM_OK;}taskEXIT_CRITICAL();return r;}
static bool path_frame(const CanFrame*f){
 if(!path_owned||!f||!f->extended||f->remote||f->dlc!=8||f->ext_id>0x1fffffffU)return false;
 bool match=false;for(unsigned i=0;i<6;i++)if((f->ext_id&0xffffffU)==((uint32_t)path_host<<8|path_ids[i]))match=true;
 if(!match){return false;}
 unsigned type=f->ext_id>>24;
 if(type==CG_DISABLE||type==CG_ENABLE){for(unsigned i=0;i<8;i++)if(f->data[i])return false;return type==CG_DISABLE||armed;}
 if(type!=CG_READ_PARAM&&type!=CG_WRITE_PARAM)return false;
 unsigned ix=f->data[0]|((unsigned)f->data[1]<<8);if(f->data[2]||f->data[3]||(ix!=0x7005&&ix!=0x7016&&ix!=0x7017&&ix!=0x7018))return false;
 if(type==CG_READ_PARAM){for(unsigned i=4;i<8;i++)if(f->data[i])return false;return true;}
 if(ix==0x7005)return f->data[4]==1&&!f->data[5]&&!f->data[6]&&!f->data[7];
 float v;memcpy(&v,f->data+4,4);if(!isfinite(v))return false;
 return ix==0x7018?(v>0&&v<=0.5f):ix==0x7017?(v>0&&v<=0.5f):fabsf(v)<=12.566371f;
}
ArmResult CanTransport_PathSubmit(const CanFrame*f,size_t n){
 if(!f||!n||n>12){return ARM_INVALID_ARGUMENT;}
 taskENTER_CRITICAL();ArmResult r=ARM_OK;
 if(!ARM_ENABLE_MOTOR_OUTPUT)r=ARM_OUTPUT_DISABLED;else if(!tx_queue)r=ARM_NOT_READY;else if(uxQueueSpacesAvailable(tx_queue)<n)r=ARM_QUEUE_FULL;
 for(size_t i=0;i<n&&r==ARM_OK;i++){if(!path_frame(f+i))r=ARM_INVALID_ARGUMENT;else if(CanTransport_HasFault()&&(f[i].ext_id>>24)!=CG_DISABLE)r=ARM_BUS_ERROR;}
 if(r==ARM_OK)for(size_t i=0;i<n;i++){CanFrame c=f[i];c.tick=HAL_GetTick();if(xQueueSend(tx_queue,&c,0)!=pdPASS){failed=true;r=ARM_QUEUE_FULL;break;}}
 taskEXIT_CRITICAL();return r;
}
void CanTransport_PathEnd(void){taskENTER_CRITICAL();CanTransport_RevokeOutput();path_owned=false;taskEXIT_CRITICAL();}
ArmResult CanTransport_Submit(const CanFrame *frames, size_t n)
{
    if (frames == NULL || n == 0 || n > CAN_TX_QUEUE_DEPTH)
        return ARM_INVALID_ARGUMENT;
    taskENTER_CRITICAL();
    ArmResult r = ARM_OK;
    if (!ARM_ENABLE_MOTOR_OUTPUT)
        r = ARM_OUTPUT_DISABLED;
    else if (tx_queue == NULL)
        r = ARM_NOT_READY;
    else if (uxQueueSpacesAvailable(tx_queue) < n)
        r = ARM_QUEUE_FULL;
    for (size_t i = 0; i < n && r == ARM_OK; ++i)
    {
        const CanFrame *f = &frames[i];
        if (f->dlc != 8 || !f->extended || f->remote || f->ext_id > 0x1FFFFFFFU)
            r = ARM_INVALID_ARGUMENT;
        else if ((commission_owned || identity_owned || path_owned || !armed || failed) && (f->ext_id >> 24) != CG_DISABLE)
            r = ARM_OUTPUT_DISABLED;
    }
    if (r == ARM_OK)
        for (size_t i = 0; i < n; ++i)
        {
            CanFrame f = frames[i];
            f.tick = HAL_GetTick();
            if (xQueueSend(tx_queue, &f, 0) != pdPASS)
            {
                failed = true;
                r = ARM_QUEUE_FULL;
                break;
            }
        }
    taskEXIT_CRITICAL();
    return r;
}
void CanTransport_Pump(uint32_t now)
{
    taskENTER_CRITICAL();
    if (tx_queue == NULL)
    {
        taskEXIT_CRITICAL();
        return;
    }
    if (CanTransport_HasFault())
    {
        if(!failed)BspCan_AbortTx();
        failed = true;
        armed = false;
        /* Keep a best-effort selected disable; never transmit queued motion. */
    }
    for (unsigned n = 0; n < 3; ++n)
    {
        CanFrame f;
        if (xQueuePeek(tx_queue, &f, 0) != pdPASS)
            break;
        if(failed && (f.ext_id>>24)!=CG_DISABLE){(void)xQueueReceive(tx_queue,&f,0);continue;}
        if ((uint32_t)(now - f.tick) > CAN_TX_MAX_AGE_MS ||
            ((!armed || failed) && (f.ext_id >> 24) != CG_DISABLE && !(readonly_query(&f) && !failed) && !(commission_frame(&f) && !failed) && !(identity_frame(&f) && !failed) && !(path_frame(&f) && !failed)))
        {
            failed = true;
            armed = false;
            (void)xQueueReset(tx_queue);
            BspCan_AbortTx();
            break;
        }
        ArmResult r = BspCan_TrySend(&f);
        if (r == ARM_QUEUE_FULL)
            break;
        (void)xQueueReceive(tx_queue, &f, 0);
        if (r != ARM_OK)
        {
            failed = true;
            armed = false;
            (void)xQueueReset(tx_queue);
            BspCan_AbortTx();
            break;
        }
    }
    taskEXIT_CRITICAL();
}
