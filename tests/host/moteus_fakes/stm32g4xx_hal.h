#ifndef __STM32G4XX_HAL_H
#define __STM32G4XX_HAL_H

/* HAL boundary for running the actual G474 drive poller on a host clock. */
#include <stdint.h>
typedef struct
{
    uint32_t PSR;
} FDCAN_TypeDef;
#ifdef R9F_SIM_LOOP
FDCAN_TypeDef *Sim_GetCanController(void);
#define FDCAN1 Sim_GetCanController()
#else
extern FDCAN_TypeDef fake_fdcan;
#define FDCAN1 (&fake_fdcan)
#endif
typedef struct
{
    uint32_t ClockDivider, FrameFormat, Mode, AutoRetransmission, ProtocolException;
    uint32_t NominalPrescaler, NominalTimeSeg1, NominalTimeSeg2, NominalSyncJumpWidth;
    uint32_t DataPrescaler, DataTimeSeg1, DataTimeSeg2, DataSyncJumpWidth, StdFiltersNbr, ExtFiltersNbr,
        TxFifoQueueMode;
} FDCAN_InitTypeDef;
typedef struct
{
    FDCAN_TypeDef *Instance;
    FDCAN_InitTypeDef Init;
} FDCAN_HandleTypeDef;
typedef struct
{
    uint32_t Identifier, IdType, TxFrameType, DataLength, ErrorStateIndicator, BitRateSwitch, FDFormat,
        TxEventFifoControl;
} FDCAN_TxHeaderTypeDef;
typedef struct
{
    uint32_t Identifier, IdType, RxFrameType, DataLength, BitRateSwitch, FDFormat;
} FDCAN_RxHeaderTypeDef;
typedef struct
{
    uint32_t IdType, FilterIndex, FilterType, FilterConfig, FilterID1, FilterID2;
} FDCAN_FilterTypeDef;
typedef struct
{
    uint32_t Pin, Mode, Speed, Alternate, Pull;
} GPIO_InitTypeDef;
enum
{
    HAL_OK = 0,
    GPIOA,
    GPIOB,
    GPIO_PIN_SET,
    GPIO_MODE_AF_PP,
    GPIO_SPEED_FREQ_VERY_HIGH,
    GPIO_AF9_FDCAN1,
    GPIO_MODE_INPUT,
    GPIO_PULLDOWN,
    FDCAN_PSR_BO = 128,
    FDCAN_PSR_EP = 32,
    FDCAN_DATA_FRAME = 0,
    FDCAN_CLASSIC_CAN = 0,
    FDCAN_FD_CAN = 1,
    FDCAN_BRS_OFF = 0,
    FDCAN_BRS_ON = 1,
    FDCAN_DLC_BYTES_8 = 8,
    FDCAN_DLC_BYTES_16 = 10,
    FDCAN_DLC_BYTES_48 = 14,
    FDCAN_EXTENDED_ID = 1,
    FDCAN_STANDARD_ID = 0,
    FDCAN_ESI_ACTIVE = 0,
    FDCAN_NO_TX_EVENTS = 0,
    FDCAN_CLOCK_DIV1 = 0,
    FDCAN_FRAME_CLASSIC = 0,
    FDCAN_FRAME_FD_BRS = 2,
    FDCAN_MODE_NORMAL = 0,
    DISABLE = 0,
    ENABLE = 1,
    FDCAN_TX_FIFO_OPERATION = 0,
    FDCAN_FILTER_RANGE = 0,
    FDCAN_FILTER_MASK = 2,
    FDCAN_FILTER_TO_RXFIFO0 = 1,
    FDCAN_REJECT = 2,
    FDCAN_REJECT_REMOTE = 1,
    FDCAN_TX_BUFFER0 = 1,
    FDCAN_TX_BUFFER1 = 2,
    FDCAN_TX_BUFFER2 = 4,
    FDCAN_RX_FIFO0 = 0,
    GPIO_PIN_0 = 1,
    GPIO_PIN_1 = 2,
    GPIO_PIN_11 = 1 << 11,
    GPIO_PIN_12 = 1 << 12
};
#define __HAL_RCC_GPIOA_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOB_CLK_ENABLE() ((void)0)
#define __HAL_RCC_FDCAN_CLK_ENABLE() ((void)0)
#define __HAL_RCC_FDCAN_CONFIG(clock) ((void)0)
#define HAL_GPIO_Init(port, pins) ((void)(pins))
#define HAL_FDCAN_Init(bus) HAL_OK
#define HAL_FDCAN_ConfigFilter(bus, filter) ((void)(filter), HAL_OK)
#define HAL_FDCAN_ConfigGlobalFilter(...) HAL_OK
#define HAL_FDCAN_ConfigTxDelayCompensation(...) HAL_OK
#define HAL_FDCAN_EnableTxDelayCompensation(bus) HAL_OK
#define HAL_FDCAN_Start(bus) HAL_OK
#define HAL_FDCAN_Stop(bus) HAL_OK
#define HAL_FDCAN_AbortTxRequest(bus, buffers) HAL_OK
#define HAL_FDCAN_GetTxFifoFreeLevel(bus) 1U
uint32_t HAL_GetTick(void);
int HAL_GPIO_ReadPin(unsigned port, unsigned pin);
unsigned HAL_FDCAN_GetRxFifoFillLevel(FDCAN_HandleTypeDef *bus, unsigned fifo);
int HAL_FDCAN_GetRxMessage(FDCAN_HandleTypeDef *bus, unsigned fifo, FDCAN_RxHeaderTypeDef *header,
                           uint8_t *data);
int HAL_FDCAN_AddMessageToTxFifoQ(FDCAN_HandleTypeDef *bus, const FDCAN_TxHeaderTypeDef *header,
                                  const uint8_t *data);
#endif
