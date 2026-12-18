/* Read-only query plus an opt-in, separately signed single-motor bench test. */
#include "moteus_bus.h"
#include "stm32g4xx_hal.h"
#include <string.h>
static FDCAN_HandleTypeDef bus;
static bool up;
static uint32_t echo_count;
bool MoteusBus_CanExecute(void){return false;}
bool MoteusBus_CanTeach(void){return false;}
#ifdef R8_CYCLES
static void cycle_poll(void);
void MoteusBus_Poll(void){cycle_poll();}
#else
void MoteusBus_Poll(void){}
#endif
MotionProgramIo MoteusBus_GetIo(void){return (MotionProgramIo){.get_tick_ms=HAL_GetTick};}

static bool init_can(uint32_t mode){
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_FDCAN_CONFIG(RCC_FDCANCLKSOURCE_PCLK1);
    __HAL_RCC_FDCAN_CLK_ENABLE();
    GPIO_InitTypeDef pins={.Pin=GPIO_PIN_11|GPIO_PIN_12,.Mode=GPIO_MODE_AF_PP,
        .Speed=GPIO_SPEED_FREQ_VERY_HIGH,.Alternate=GPIO_AF9_FDCAN1};
    HAL_GPIO_Init(GPIOA,&pins);
    __HAL_RCC_FDCAN_FORCE_RESET();
    __HAL_RCC_FDCAN_RELEASE_RESET();
    memset(&bus,0,sizeof bus);
    bus.Instance=FDCAN1;
    // PCLK1 = 60 MHz, 1 Mbps classic CAN, sample point 80%.
    bus.Init=(FDCAN_InitTypeDef){.ClockDivider=FDCAN_CLOCK_DIV1,
        .FrameFormat=FDCAN_FRAME_CLASSIC,.Mode=mode,.AutoRetransmission=DISABLE,
        .ProtocolException=ENABLE,.NominalPrescaler=3,.NominalTimeSeg1=15,.NominalTimeSeg2=4,
        .NominalSyncJumpWidth=3,.DataPrescaler=3,.DataTimeSeg1=15,.DataTimeSeg2=4,.DataSyncJumpWidth=3,
        .TxFifoQueueMode=FDCAN_TX_FIFO_OPERATION};
    return HAL_FDCAN_Init(&bus)==HAL_OK &&
       HAL_FDCAN_ConfigGlobalFilter(&bus,FDCAN_REJECT,FDCAN_ACCEPT_IN_RX_FIFO0,FDCAN_REJECT_REMOTE,FDCAN_REJECT_REMOTE)==HAL_OK &&
       HAL_FDCAN_Start(&bus)==HAL_OK;

}

static uint8_t host(uint8_t id){return id==0xfd?0xfc:0xfd;}
static bool tx8(uint32_t identifier,const uint8_t data[8]){
    FDCAN_TxHeaderTypeDef tx={.Identifier=identifier,.IdType=FDCAN_EXTENDED_ID,.TxFrameType=FDCAN_DATA_FRAME,
        .DataLength=FDCAN_DLC_BYTES_8,.ErrorStateIndicator=FDCAN_ESI_ACTIVE,.BitRateSwitch=FDCAN_BRS_OFF,
        .FDFormat=FDCAN_CLASSIC_CAN,.TxEventFifoControl=FDCAN_NO_TX_EVENTS};
    return !(bus.Instance->PSR&FDCAN_PSR_BO) && HAL_FDCAN_AddMessageToTxFifoQ(&bus,&tx,data)==HAL_OK;
}
static bool rx8(uint32_t *identifier,uint8_t data[8]){
    FDCAN_RxHeaderTypeDef rx;
    uint8_t buf[64];
    if(!HAL_FDCAN_GetRxFifoFillLevel(&bus,FDCAN_RX_FIFO0) ||
       HAL_FDCAN_GetRxMessage(&bus,FDCAN_RX_FIFO0,&rx,buf)!=HAL_OK ||
       rx.IdType!=FDCAN_EXTENDED_ID || rx.RxFrameType!=FDCAN_DATA_FRAME ||
       rx.DataLength!=FDCAN_DLC_BYTES_8 || rx.FDFormat!=FDCAN_CLASSIC_CAN)return false;
    *identifier=rx.Identifier;
    memcpy(data,buf,8);
    return true;
}
MotionProgramResult MoteusBus_Init(void){
    // Internal loopback disconnects CAN TX from the external bus. No application command.
    echo_count=0;
    if(init_can(FDCAN_MODE_INTERNAL_LOOPBACK)){
        for(uint32_t i=0;i<16;i++){
            const uint8_t z[8]={0};
            uint8_t data[8];uint32_t ident;
            if(!tx8(0xfd01+i,z))break;
            uint32_t t=HAL_GetTick();
            while(HAL_GetTick()-t<4){
                if(rx8(&ident,data)){
                    if(ident==0xfd01+i && !memcmp(z,data,8))echo_count++;
                    break;
                }
            }
        }
        (void)HAL_FDCAN_Stop(&bus);
    }
    up=init_can(FDCAN_MODE_NORMAL);
    return up?MOTION_PROGRAM_OK:MOTION_PROGRAM_BUS_ERROR;
}
static void drain(void){
    uint32_t ident;
    uint8_t tmp[8];
    for(unsigned i=0;i<4 && HAL_FDCAN_GetRxFifoFillLevel(&bus,FDCAN_RX_FIFO0);i++)(void)rx8(&ident,tmp);
}
static bool read_reg(uint8_t id,uint16_t index,void *out){
    uint8_t req[8]={index&255,index>>8},d[8];
    uint32_t ident;
    drain();
    if(!tx8((17u<<24)|(host(id)<<8)|id,req))return false;
    uint32_t t=HAL_GetTick();
    while(HAL_GetTick()-t<15){
        if(rx8(&ident,d) && ident==((17u<<24)|(id<<8)|host(id)) &&
           !memcmp(d,req,4)){
            memcpy(out,d+4,4);
            return true;
        }
    }
    return false;
}
#ifdef R8_PAIR
#include "pair.inc"
#else
// GPIO IDR remains readable during alternate function operation. Passively
// sample both pins at the same instant for ~165 us. Samples are not a scope.
static void sample_io(uint32_t bins[6]){
    uint32_t last=(GPIOA->IDR>>11)&3u;
    uint32_t t=SysTick->VAL, period=SysTick->LOAD+1;
    for(unsigned i=0;i<2400;i++){
        uint32_t now=SysTick->VAL;
        uint32_t pins=(GPIOA->IDR>>11)&3u;
        bins[pins]++;
        bins[4]+=(pins^last)>>1;
        bins[5]+=(pins^last)&1u;
        last=pins;
        if((t>=now?t-now:period+t-now)>=19800)break;
    }
}
#ifdef R8_SINGLE_PULSE
#include "pulse.inc"
#endif
// Query emits only type 0 and 17. No set-ID, zeroing or enabling.
MotionProgramResult CyberGear_Query(uint8_t *extra,size_t *extra_len){
    if(!up || HAL_RCC_GetPCLK1Freq()!=60000000U)return MOTION_PROGRAM_BUS_ERROR;
#ifdef R8_CYCLES
    if(CyberGear_Busy()){
        memset(extra,0,120);*extra_len=120;
        append_report(extra,extra_len);
        return MOTION_PROGRAM_OK;
    }
#endif
    uint32_t info[30]={0},ident;
    const uint8_t zeros[8]={0};
    uint8_t d[8];
    drain();
    unsigned missed_ack=0;
    for(unsigned k=0;k<255 && !info[0];k++){
        unsigned id=(k+1)%255;
        if(!tx8((host(id)<<8)|id,zeros))break;
        info[3]++;
        if(k==0)sample_io(info+24);
        uint32_t t=HAL_GetTick();
        while(HAL_GetTick()-t<5){
            if(rx8(&ident,d) && ident==((id<<8)|0xfeu)){
                info[0]=ident;
                memcpy(info+1,d,8);
                break;
            }
        }
        info[4]=bus.Instance->PSR;
        info[5]=bus.Instance->ECR;
        // TXBTO records completion for the FIFO buffer that was just submitted.
        // Old errors may still be counted after the bus is reconnected.
        if((bus.Instance->TXBTO & bus.LatestTxFifoQRequest)!=0)missed_ack=0;
        else if(++missed_ack>=2 || (info[5]&255u)>=32u)break;
    }
    if(info[0]){
        const uint16_t regs[]={0x7005,0x701c,0x7019,0x701b,0x701a,0x7018,0x7017};
        for(unsigned i=0;i<7;i++)if(read_reg(info[0]>>8,regs[i],info+7+i))info[6]|=1u<<i;
    }
    info[14]=echo_count;
    info[15]=HAL_RCC_GetPCLK1Freq(); info[16]=RCC->CCIPR;
    info[17]=FDCAN_CONFIG->CKDIV; info[18]=bus.Instance->NBTP;
    info[19]=bus.Instance->CCCR; info[20]=GPIOA->MODER; info[21]=GPIOA->AFR[1];
    info[22]=GPIOA->IDR; info[23]=bus.Instance->TXBTO;
    memcpy(extra,info,sizeof info);*extra_len=sizeof info;
#ifdef R8_SINGLE_PULSE
    append_report(extra,extra_len);
#endif
    return MOTION_PROGRAM_OK;
}
#endif
