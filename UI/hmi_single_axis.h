#ifndef HMI_SINGLE_AXIS_H
#define HMI_SINGLE_AXIS_H
#include "hmi_dgus.h"
#include "single_axis.h"
#define HMI_SINGLE_PAGE 8U
#define HMI_SINGLE_ENTER 0x7AU
#define HMI_SINGLE_STOP 0x7BU
#define HMI_SINGLE_VP 0x5800U
void HmiSingle_Init(void);
ArmResult HmiSingle_Configure(unsigned,const SingleAxisConfig*); /* Only while closed; no HMI write route. */
ArmResult HmiSingle_ConfirmReference(unsigned,float,uint32_t); /* Explicit physical check only, never automatic. */
void HmiSingle_Get(SingleAxis*);
void HmiSingle_Open(unsigned,const uint32_t session[4],uint32_t now);
void HmiSingle_Close(void);
ArmResult HmiSingle_Arm(uint32_t permit,uint32_t now);
void HmiSingle_Tick(uint32_t now,bool exclusive);
void HmiSingle_Feedback(const CanFrame*);
bool HmiSingle_Receive(HmiDgus*,const DgusFrame*);
void HmiSingle_Poll(HmiDgus*,bool page_current,uint32_t now,HmiWrite,void*);
#endif
