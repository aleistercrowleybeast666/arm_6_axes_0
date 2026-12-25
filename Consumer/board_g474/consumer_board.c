#include "consumer_board.h"
#include "consumer_link.h"
#include "moteus_bus.h"
#include "stm32g4xx_hal.h"

#define LINK_UART USART2
#define LINK_BAUD 115200U
#define UART_RING_BYTES 1024U
#define UART_RING_MASK (UART_RING_BYTES - 1U)
#define RNG_TIMEOUT_MS 10U
_Static_assert((UART_RING_BYTES & UART_RING_MASK) == 0U, "Ring size must be a power of two");
static uint8_t rx_ring[UART_RING_BYTES], tx_ring[UART_RING_BYTES];
static volatile unsigned rx_in, rx_out, tx_in, tx_out;
static uint32_t boot_id;

void SysTick_Handler(void)
{
    HAL_IncTick();
}

static HAL_StatusTypeDef ConsumerBoard_InitClock(void)
{
    __HAL_RCC_PWR_CLK_ENABLE();
    if (HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1) != HAL_OK)
        return HAL_ERROR;
    RCC_OscInitTypeDef osc = {.OscillatorType = RCC_OSCILLATORTYPE_HSE | RCC_OSCILLATORTYPE_HSI48,
                              .HSEState = RCC_HSE_ON,
                              .HSI48State = RCC_HSI48_ON,
                              .PLL = {.PLLState = RCC_PLL_ON,
                                      .PLLSource = RCC_PLLSOURCE_HSE,
                                      .PLLM = RCC_PLLM_DIV1,
                                      .PLLN = 30,
                                      .PLLP = RCC_PLLP_DIV2,
                                      .PLLQ = RCC_PLLQ_DIV2,
                                      .PLLR = RCC_PLLR_DIV2}};
    RCC_ClkInitTypeDef clk = {.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_PCLK1 |
                                           RCC_CLOCKTYPE_PCLK2,
                              .SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK,
                              .AHBCLKDivider = RCC_SYSCLK_DIV1,
                              .APB1CLKDivider = RCC_HCLK_DIV2,
                              .APB2CLKDivider = RCC_HCLK_DIV1};
    if (HAL_RCC_OscConfig(&osc) != HAL_OK)
        return HAL_ERROR;
    return HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_4);
}

static uint32_t ConsumerBoard_GenerateBootId(void)
{
    __HAL_RCC_RNG_CONFIG(RCC_RNGCLKSOURCE_HSI48);
    __HAL_RCC_RNG_CLK_ENABLE();
    RNG->CR = RNG_CR_RNGEN;
    uint32_t previous = 0, result = 0, start = HAL_GetTick();
    while (HAL_GetTick() - start < RNG_TIMEOUT_MS)
    {
        uint32_t status = RNG->SR;
        if (status & (RNG_SR_CECS | RNG_SR_SECS | RNG_SR_CEIS | RNG_SR_SEIS))
            break;
        if (status & RNG_SR_DRDY)
        {
            uint32_t sample = RNG->DR;
            if (sample == 0 || sample == previous)
                break;
            if (previous != 0U)
            {
                result = sample;
                break;
            }
            previous = sample;
        }
    }
    RNG->CR = 0;
    __HAL_RCC_RNG_CLK_DISABLE();
    return result;
}

static void ConsumerBoard_InitLink(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_USART2_CONFIG(RCC_USART2CLKSOURCE_PCLK1);
    __HAL_RCC_USART2_CLK_ENABLE();
    GPIO_InitTypeDef pins = {.Pin = GPIO_PIN_2 | GPIO_PIN_3,
                             .Mode = GPIO_MODE_AF_PP,
                             .Pull = GPIO_PULLUP,
                             .Speed = GPIO_SPEED_FREQ_HIGH,
                             .Alternate = GPIO_AF7_USART2};
    HAL_GPIO_Init(GPIOA, &pins);
    LINK_UART->BRR = (HAL_RCC_GetPCLK1Freq() + LINK_BAUD / 2U) / LINK_BAUD;
    LINK_UART->CR3 = USART_CR3_EIE;
    LINK_UART->CR1 = USART_CR1_RXNEIE | USART_CR1_TE | USART_CR1_RE | USART_CR1_UE;
    HAL_NVIC_SetPriority(USART2_IRQn, 4, 0);
    HAL_NVIC_EnableIRQ(USART2_IRQn);
}

void USART2_IRQHandler(void)
{
    uint32_t status = LINK_UART->ISR;
    const uint32_t errors = USART_ISR_ORE | USART_ISR_FE | USART_ISR_NE | USART_ISR_PE;
    if (status & errors)
        LINK_UART->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF | USART_ICR_PECF;
    if (status & USART_ISR_RXNE)
    {
        uint8_t byte = (uint8_t)LINK_UART->RDR;
        unsigned next = (rx_in + 1U) & UART_RING_MASK;
        if (next != rx_out && !(status & errors))
        {
            rx_ring[rx_in] = byte;
            __DMB();
            rx_in = next;
        }
    }
    if ((status & USART_ISR_TXE) && (LINK_UART->CR1 & USART_CR1_TXEIE))
    {
        if (tx_out != tx_in)
        {
            LINK_UART->TDR = tx_ring[tx_out];
            tx_out = (tx_out + 1U) & UART_RING_MASK;
        }
        else
        {
            CLEAR_BIT(LINK_UART->CR1, USART_CR1_TXEIE);
        }
    }
}

bool ConsumerBoard_ReadByte(uint8_t *byte)
{
    if (byte == NULL || rx_in == rx_out)
        return false;
    __DMB();
    *byte = rx_ring[rx_out];
    rx_out = (rx_out + 1U) & UART_RING_MASK;
    return true;
}

ConsumerBoardWriteResult ConsumerBoard_Write(const uint8_t *data, size_t count)
{
    if (!data || !count || count >= UART_RING_BYTES)
        return CONSUMER_BOARD_WRITE_INVALID;
    unsigned head = tx_in;
    if (count > ((tx_out - head - 1U) & UART_RING_MASK))
        return CONSUMER_BOARD_WRITE_BUSY;
    for (size_t i = 0; i < count; i++)
    {
        tx_ring[head] = data[i];
        head = (head + 1U) & UART_RING_MASK;
    }
    __DMB();
    tx_in = head;
    SET_BIT(LINK_UART->CR1, USART_CR1_TXEIE);
    return CONSUMER_BOARD_WRITE_OK;
}

uint32_t ConsumerBoard_GetTickMs(void)
{
    return HAL_GetTick();
}
uint32_t ConsumerBoard_GetBootId(void)
{
    return boot_id;
}
bool ConsumerBoard_CanExecute(void)
{
    return boot_id != 0U && MoteusBus_CanExecute();
}
bool ConsumerBoard_CanTeach(void)
{
    return boot_id != 0U && MoteusBus_CanTeach();
}

int main(void)
{
    if (HAL_Init() != HAL_OK || ConsumerBoard_InitClock() != HAL_OK)
    {
        for (;;)
            __WFI();
    }
    boot_id = ConsumerBoard_GenerateBootId();
    ConsumerBoard_InitLink();
    (void)MoteusBus_Init();
    MotionProgram_Init(MoteusBus_GetIo());
    for (;;)
    {
        MoteusBus_Poll();
        ConsumerLink_Poll();
        MotionProgram_Tick(HAL_GetTick());
        __WFI();
    }
}
