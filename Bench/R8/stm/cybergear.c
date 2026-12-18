/* CyberGear read-only bench backend. No periodic CAN frames. */
#include "moteus_bus.h"
#include "stm32g4xx_hal.h"
#include <string.h>
static FDCAN_HandleTypeDef bus;
static bool up;
bool MoteusBus_CanExecute(void){return false;}
bool MoteusBus_CanTeach(void){return false;}
void MoteusBus_Poll(void){}
MotionProgramIo MoteusBus_GetIo(void){return (MotionProgramIo){.get_tick_ms=HAL_GetTick};}

MotionProgramResult MoteusBus_Init(void){
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_FDCAN_CONFIG(RCC_FDCANCLKSOURCE_PCLK1);
    __HAL_RCC_FDCAN_CLK_ENABLE();
    GPIO_InitTypeDef pins={.Pin=GPIO_PIN_11|GPIO_PIN_12,.Mode=GPIO_MODE_AF_PP,
        .Speed=GPIO_SPEED_FREQ_VERY_HIGH,.Alternate=GPIO_AF9_FDCAN1};
    HAL_GPIO_Init(GPIOA,&pins);
    bus.Instance=FDCAN1;
    // PCLK1 = 60 MHz, 1 Mbps classic CAN, sample point 80%.
    bus.Init=(FDCAN_InitTypeDef){.ClockDivider=FDCAN_CLOCK_DIV1,
        .FrameFormat=FDCAN_FRAME_CLASSIC,.Mode=FDCAN_MODE_NORMAL,.AutoRetransmission=DISABLE,
        .ProtocolException=ENABLE,.NominalPrescaler=3,.NominalTimeSeg1=15,.NominalTimeSeg2=4,
        .NominalSyncJumpWidth=3,.DataPrescaler=3,.DataTimeSeg1=15,.DataTimeSeg2=4,.DataSyncJumpWidth=3,
        .TxFifoQueueMode=FDCAN_TX_FIFO_OPERATION};
    up=HAL_FDCAN_Init(&bus)==HAL_OK &&
       HAL_FDCAN_ConfigGlobalFilter(&bus,FDCAN_REJECT,FDCAN_ACCEPT_IN_RX_FIFO0,FDCAN_REJECT_REMOTE,FDCAN_REJECT_REMOTE)==HAL_OK &&
       HAL_FDCAN_Start(&bus)==HAL_OK;
    return up?MOTION_PROGRAM_OK:MOTION_PROGRAM_BUS_ERROR;
}

// Only type 0 can be emitted. No enable, control, write, zeroing, or ID change.
MotionProgramResult CyberGear_Query(uint8_t *extra,size_t *extra_len){
    if(!up || HAL_RCC_GetPCLK1Freq()!=60000000U)return MOTION_PROGRAM_BUS_ERROR;
    FDCAN_RxHeaderTypeDef rx;
    uint8_t d[64]={0};
    for(unsigned i=0;i<4 && HAL_FDCAN_GetRxFifoFillLevel(&bus,FDCAN_RX_FIFO0);i++)
        (void)HAL_FDCAN_GetRxMessage(&bus,FDCAN_RX_FIFO0,&rx,d);
    uint32_t info[6]={0,0,0,0,0,0};
    FDCAN_TxHeaderTypeDef tx={.IdType=FDCAN_EXTENDED_ID,.TxFrameType=FDCAN_DATA_FRAME,.DataLength=FDCAN_DLC_BYTES_8,
        .ErrorStateIndicator=FDCAN_ESI_ACTIVE,.BitRateSwitch=FDCAN_BRS_OFF,.FDFormat=FDCAN_CLASSIC_CAN,
        .TxEventFifoControl=FDCAN_NO_TX_EVENTS};
    const uint8_t zeros[8]={0};
    for(unsigned k=0;k<255 && !info[0];k++){
        unsigned id=(k+1)%255;
        if(id==0xfd)continue;
        tx.Identifier=0xfd00u|id;
        if((bus.Instance->PSR&FDCAN_PSR_BO)||
           HAL_FDCAN_AddMessageToTxFifoQ(&bus,&tx,zeros)!=HAL_OK)break;
        info[3]++;
        uint32_t start=HAL_GetTick();
        while(HAL_GetTick()-start<5){
            if(!HAL_FDCAN_GetRxFifoFillLevel(&bus,FDCAN_RX_FIFO0))continue;
            if(HAL_FDCAN_GetRxMessage(&bus,FDCAN_RX_FIFO0,&rx,d)==HAL_OK &&
               rx.IdType==FDCAN_EXTENDED_ID && rx.RxFrameType==FDCAN_DATA_FRAME &&
               rx.DataLength==FDCAN_DLC_BYTES_8 && rx.FDFormat==FDCAN_CLASSIC_CAN &&
               rx.Identifier==((id<<8)|0xfeu)){
                info[0]=rx.Identifier;
                memcpy(info+1,d,8);
                break;
            }
        }
        if((bus.Instance->ECR&255u)>=32u)break; // no ACK or wiring problem
    }
    info[4]=bus.Instance->PSR;info[5]=bus.Instance->ECR;
    memcpy(extra,info,sizeof info);*extra_len=sizeof info;
    return MOTION_PROGRAM_OK;
}
