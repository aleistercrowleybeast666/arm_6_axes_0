#include "rs485_bus.h"
#include "stm32g4xx_hal.h"

#include <string.h>

/* Arm-R9F RS-485 bus: USART3 -> THVD2450DGKR non-isolated half-duplex transceiver.
 * PB10 = USART3_TX (AF7), PB11 = USART3_RX (AF7), PB14 = USART3_DE (AF7, drives DE & /RE).
 * Clocked from 120 MHz SYSCLK -> BRR = 30 -> exact 4,000,000 bps (16x oversampling). */
#define RS485_UART USART3
#define RS485_GPIO_PORT GPIOB
#define RS485_TX_PIN GPIO_PIN_10
#define RS485_RX_PIN GPIO_PIN_11
#define RS485_DE_PIN GPIO_PIN_14
#define RS485_BAUD_BPS 4000000U
#define RS485_DE_ASSERT_TICKS 2U
#define RS485_DE_DEASSERT_TICKS 2U
#define RS485_MAX_TX_BYTES 32U
#define RS485_MAX_RX_BYTES 32U

#define RS485_DMA_RX_CH DMA1_Channel1
#define RS485_DMA_TX_CH DMA1_Channel2
#define RS485_DMAMUX_RX_CH DMAMUX1_Channel0
#define RS485_DMAMUX_TX_CH DMAMUX1_Channel1
#define RS485_DMAMUX_REQ_USART3_RX 28U
#define RS485_DMAMUX_REQ_USART3_TX 29U
#define RS485_UART_ERROR_MASK (USART_ISR_ORE | USART_ISR_FE | USART_ISR_NE | USART_ISR_PE)

static uint8_t rs485_tx_buf[RS485_MAX_TX_BYTES];
static uint8_t rs485_rx_buf[RS485_MAX_RX_BYTES];
static size_t rs485_expected_rx;
static bool rs485_initialized;
static bool rs485_rx_armed;

static void Rs485Bus_StopChannels(void)
{
    RS485_DMA_RX_CH->CCR &= ~DMA_CCR_EN;
    RS485_DMA_TX_CH->CCR &= ~DMA_CCR_EN;
    RS485_UART->CR3 &= ~(USART_CR3_DMAR | USART_CR3_DMAT);
    DMA1->IFCR = DMA_IFCR_CGIF1 | DMA_IFCR_CGIF2;
    rs485_rx_armed = false;
    rs485_expected_rx = 0U;
}

static void Rs485Bus_DrainRx(void)
{
    RS485_UART->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF | USART_ICR_PECF | USART_ICR_TCCF;
    while ((RS485_UART->ISR & USART_ISR_RXNE) != 0U)
    {
        (void)RS485_UART->RDR;
    }
}

Rs485BusStatus Rs485Bus_Init(void)
{
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_DMAMUX1_CLK_ENABLE();
    __HAL_RCC_DMA1_CLK_ENABLE();
    __HAL_RCC_USART3_CONFIG(RCC_USART3CLKSOURCE_SYSCLK);
    __HAL_RCC_USART3_CLK_ENABLE();

    /* R14 keeps DE/RE low during reset; R16 keeps RX idle high during TX. */
    GPIO_InitTypeDef pins = {.Pin = RS485_TX_PIN | RS485_RX_PIN | RS485_DE_PIN,
                             .Mode = GPIO_MODE_AF_PP,
                             .Pull = GPIO_NOPULL,
                             .Speed = GPIO_SPEED_FREQ_VERY_HIGH,
                             .Alternate = GPIO_AF7_USART3};
    HAL_GPIO_Init(RS485_GPIO_PORT, &pins);

    Rs485Bus_StopChannels();
    RS485_UART->CR1 = 0U;
    RS485_UART->CR2 = 0U;
    RS485_UART->CR3 = 0U;

    uint32_t sysclk = HAL_RCC_GetSysClockFreq();
    uint32_t brr = (sysclk + RS485_BAUD_BPS / 2U) / RS485_BAUD_BPS;
    if (brr < 16U)
    {
        return RS485_BUS_ERROR;
    }
    RS485_UART->BRR = brr;
    /* Configure hardware DE polarity/timings while UE=0 per RM0440. */
    RS485_UART->CR3 = USART_CR3_DEM;
    RS485_UART->CR1 = ((RS485_DE_ASSERT_TICKS << USART_CR1_DEAT_Pos) & USART_CR1_DEAT_Msk) |
                      ((RS485_DE_DEASSERT_TICKS << USART_CR1_DEDT_Pos) & USART_CR1_DEDT_Msk);
    RS485_UART->CR1 |= USART_CR1_TE | USART_CR1_RE | USART_CR1_UE;

    RS485_DMAMUX_RX_CH->CCR = RS485_DMAMUX_REQ_USART3_RX;
    RS485_DMAMUX_TX_CH->CCR = RS485_DMAMUX_REQ_USART3_TX;

    RS485_DMA_RX_CH->CPAR = (uint32_t)&RS485_UART->RDR;
    RS485_DMA_RX_CH->CMAR = (uint32_t)rs485_rx_buf;
    RS485_DMA_TX_CH->CPAR = (uint32_t)&RS485_UART->TDR;
    RS485_DMA_TX_CH->CMAR = (uint32_t)rs485_tx_buf;

    Rs485Bus_DrainRx();
    rs485_initialized = true;
    return RS485_BUS_OK;
}

void Rs485Bus_Deinit(void)
{
    if (!rs485_initialized)
    {
        return;
    }
    Rs485Bus_StopChannels();
    RS485_UART->CR1 = 0U;
    RS485_UART->CR3 = 0U;
    rs485_initialized = false;
}

void Rs485Bus_Abort(void)
{
    if (!rs485_initialized)
    {
        return;
    }
    Rs485Bus_StopChannels();
    Rs485Bus_DrainRx();
}

Rs485BusStatus Rs485Bus_StartExchange(const uint8_t *tx_data, size_t tx_len, size_t expected_rx_len)
{
    if (!rs485_initialized || tx_data == NULL || tx_len == 0U || tx_len > RS485_MAX_TX_BYTES ||
        expected_rx_len == 0U || expected_rx_len > RS485_MAX_RX_BYTES)
    {
        return RS485_BUS_ERROR;
    }
    Rs485Bus_StopChannels();
    Rs485Bus_DrainRx();

    memcpy(rs485_tx_buf, tx_data, tx_len);
    __DMB();
    rs485_expected_rx = expected_rx_len;

    /* Arm DMA receive BEFORE starting DMA transmit so zero reply bytes are missed at 4 Mbit/s. */
    RS485_DMA_RX_CH->CNDTR = (uint32_t)expected_rx_len;
    RS485_DMA_RX_CH->CCR = DMA_CCR_MINC | DMA_CCR_PL_1 | DMA_CCR_EN;
    RS485_UART->CR3 |= USART_CR3_DMAR;
    rs485_rx_armed = true;

    RS485_DMA_TX_CH->CNDTR = (uint32_t)tx_len;
    RS485_DMA_TX_CH->CCR = DMA_CCR_MINC | DMA_CCR_DIR | DMA_CCR_PL_0 | DMA_CCR_EN;
    RS485_UART->CR3 |= USART_CR3_DMAT;
    return RS485_BUS_OK;
}

Rs485BusStatus Rs485Bus_PollRx(uint8_t *rx_data, size_t max_len, size_t *out_len)
{
    if (!rs485_initialized || !rs485_rx_armed || rx_data == NULL || out_len == NULL)
    {
        return RS485_BUS_ERROR;
    }
    if ((DMA1->ISR & (DMA_ISR_TEIF1 | DMA_ISR_TEIF2)) != 0U ||
        (RS485_UART->ISR & RS485_UART_ERROR_MASK) != 0U)
    {
        Rs485Bus_Abort();
        return RS485_BUS_ERROR;
    }
    if ((DMA1->ISR & DMA_ISR_TCIF1) == 0U)
    {
        return RS485_BUS_PENDING;
    }
    size_t count = rs485_expected_rx;
    Rs485Bus_StopChannels();
    if (count > max_len)
    {
        return RS485_BUS_ERROR;
    }
    memcpy(rx_data, rs485_rx_buf, count);
    *out_len = count;
    return RS485_BUS_OK;
}
