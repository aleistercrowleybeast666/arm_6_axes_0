#include "flash_ota.h"
#include "motion_wire.h"
#include "stm32g4xx_hal.h"
#include "track_format.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* Arm-R9F resident STM32G474 bootloader (0x08000000..0x08007FFF, 32 KiB).
 * Speaks MotionWire v2 over USART2 (PA2/PA3, 115200 8N1) to ESP32-S3 so
 * application firmware at 0x08008000 can always be flashed offline/wirelessly
 * even on a blank app slot or after a mid-update power loss. */
#define BOOT_UART USART2
#define BOOT_BAUD 115200U
#define BOOT_RING_BYTES 1024U
#define BOOT_RING_MASK (BOOT_RING_BYTES - 1U)
#define BOOT_RNG_TIMEOUT_MS 10U
#define BOOT_TX_FLUSH_TIMEOUT_MS 120U
#define BOOT_PARTIAL_TIMEOUT_MS 100U
#define BOOT_WINDOW_MS 600U
#define BOOT_FALLBACK_ID 0xB0070001UL

#define BOOT_LED_PORT GPIOB
#define BOOT_LED_PIN GPIO_PIN_5
#define BOOT_LINK_CS_PORT GPIOA
#define BOOT_LINK_CS_PIN GPIO_PIN_15
#define BOOT_LINK_RDY_PORT GPIOD
#define BOOT_LINK_RDY_PIN GPIO_PIN_2
#define BOOT_LED_IDLE_MS 200U
#define BOOT_LED_OTA_MS 50U

static uint8_t rx_ring[BOOT_RING_BYTES], tx_ring[BOOT_RING_BYTES];
static volatile unsigned rx_in, rx_out, tx_in, tx_out;
static uint8_t rx_frame[MOTION_WIRE_MAX_FRAME];
static size_t rx_len;
static uint32_t last_byte_ms;
static uint32_t boot_id;
static bool stay_in_bootloader;

void SysTick_Handler(void)
{
    HAL_IncTick();
}

static void Boot_InitClock(void)
{
    __HAL_RCC_PWR_CLK_ENABLE();
    (void)HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1);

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
    if (HAL_RCC_OscConfig(&osc) == HAL_OK)
    {
        (void)HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_4);
    }
    /* If HSE crystal fails to start, stay on 16 MHz HSI so UART recovery still works. */
}

static uint32_t Boot_GenerateId(void)
{
    __HAL_RCC_RNG_CONFIG(RCC_RNGCLKSOURCE_HSI48);
    __HAL_RCC_RNG_CLK_ENABLE();
    RNG->CR = RNG_CR_RNGEN;
    uint32_t prev = 0U, res = 0U, start = HAL_GetTick();
    while (HAL_GetTick() - start < BOOT_RNG_TIMEOUT_MS)
    {
        uint32_t sr = RNG->SR;
        if ((sr & (RNG_SR_CECS | RNG_SR_SECS | RNG_SR_CEIS | RNG_SR_SEIS)) != 0U)
            break;
        if ((sr & RNG_SR_DRDY) != 0U)
        {
            uint32_t sample = RNG->DR;
            if (sample == 0U || sample == prev)
                break;
            if (prev != 0U)
            {
                res = sample;
                break;
            }
            prev = sample;
        }
    }
    RNG->CR = 0U;
    __HAL_RCC_RNG_CLK_DISABLE();
    return res != 0U ? res : BOOT_FALLBACK_ID;
}

static void Boot_InitGpio(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();

    HAL_GPIO_WritePin(BOOT_LED_PORT, BOOT_LED_PIN, GPIO_PIN_SET);
    GPIO_InitTypeDef led = {.Pin = BOOT_LED_PIN,
                            .Mode = GPIO_MODE_OUTPUT_PP,
                            .Pull = GPIO_NOPULL,
                            .Speed = GPIO_SPEED_FREQ_LOW};
    HAL_GPIO_Init(BOOT_LED_PORT, &led);

    HAL_GPIO_WritePin(BOOT_LINK_CS_PORT, BOOT_LINK_CS_PIN, GPIO_PIN_SET);
    GPIO_InitTypeDef cs = {.Pin = BOOT_LINK_CS_PIN,
                           .Mode = GPIO_MODE_OUTPUT_PP,
                           .Pull = GPIO_NOPULL,
                           .Speed = GPIO_SPEED_FREQ_LOW};
    HAL_GPIO_Init(BOOT_LINK_CS_PORT, &cs);

    GPIO_InitTypeDef rdy = {.Pin = BOOT_LINK_RDY_PIN, .Mode = GPIO_MODE_INPUT, .Pull = GPIO_PULLDOWN};
    HAL_GPIO_Init(BOOT_LINK_RDY_PORT, &rdy);
}

static void Boot_InitUart(void)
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
    BOOT_UART->CR1 = 0U;
    BOOT_UART->BRR = (HAL_RCC_GetPCLK1Freq() + BOOT_BAUD / 2U) / BOOT_BAUD;
    BOOT_UART->CR3 = USART_CR3_EIE;
    BOOT_UART->CR1 = USART_CR1_RXNEIE | USART_CR1_TE | USART_CR1_RE | USART_CR1_UE;
    HAL_NVIC_SetPriority(USART2_IRQn, 4, 0);
    HAL_NVIC_EnableIRQ(USART2_IRQn);
}

void USART2_IRQHandler(void)
{
    uint32_t status = BOOT_UART->ISR;
    const uint32_t errors = USART_ISR_ORE | USART_ISR_FE | USART_ISR_NE | USART_ISR_PE;
    if ((status & errors) != 0U)
        BOOT_UART->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF | USART_ICR_PECF;
    if ((status & USART_ISR_RXNE) != 0U)
    {
        uint8_t byte = (uint8_t)BOOT_UART->RDR;
        unsigned next = (rx_in + 1U) & BOOT_RING_MASK;
        if (next != rx_out && (status & errors) == 0U)
        {
            rx_ring[rx_in] = byte;
            __DMB();
            rx_in = next;
        }
    }
    if ((status & USART_ISR_TXE) != 0U && (BOOT_UART->CR1 & USART_CR1_TXEIE) != 0U)
    {
        if (tx_out != tx_in)
        {
            BOOT_UART->TDR = tx_ring[tx_out];
            tx_out = (tx_out + 1U) & BOOT_RING_MASK;
        }
        else
        {
            CLEAR_BIT(BOOT_UART->CR1, USART_CR1_TXEIE);
        }
    }
}

static bool Boot_ReadByte(uint8_t *byte)
{
    if (rx_in == rx_out)
        return false;
    __DMB();
    *byte = rx_ring[rx_out];
    rx_out = (rx_out + 1U) & BOOT_RING_MASK;
    return true;
}

static void Boot_Write(const uint8_t *data, size_t count)
{
    if (data == NULL || count == 0U || count >= BOOT_RING_BYTES)
        return;
    unsigned head = tx_in;
    if (count > ((tx_out - head - 1U) & BOOT_RING_MASK))
        return;
    for (size_t i = 0U; i < count; ++i)
    {
        tx_ring[head] = data[i];
        head = (head + 1U) & BOOT_RING_MASK;
    }
    __DMB();
    tx_in = head;
    SET_BIT(BOOT_UART->CR1, USART_CR1_TXEIE);
}

static void Boot_FlushTx(void)
{
    uint32_t start = HAL_GetTick();
    while ((tx_out != tx_in || (BOOT_UART->ISR & USART_ISR_TC) == 0U) &&
           HAL_GetTick() - start < BOOT_TX_FLUSH_TIMEOUT_MS)
    {
    }
}

static void Boot_HandleFrame(void)
{
    uint8_t reply[MOTION_WIRE_HEADER + MOTION_WIRE_STATUS_BYTES + MOTION_WIRE_CRC];
    uint8_t *data = reply + MOTION_WIRE_HEADER;
    uint8_t cmd = rx_frame[3];
    size_t payload_len = MotionWire_GetLength(rx_frame);
    const uint8_t *payload = rx_frame + MOTION_WIRE_HEADER;
    uint32_t req_boot = MotionWire_ReadU32(rx_frame + 6);
    uint32_t req_id = MotionWire_ReadU32(rx_frame + 10);
    bool reboot_after = false;

    MotionProgramResult result = MOTION_PROGRAM_NOT_READY;
    if (cmd == MOTION_WIRE_STATUS && payload_len == 4U && (req_boot == 0U || req_boot == boot_id))
    {
        result = MOTION_PROGRAM_OK;
    }
    else if (req_boot == boot_id)
    {
        switch (cmd)
        {
        case MOTION_WIRE_OTA_BEGIN:
            if (payload_len == 8U)
            {
                stay_in_bootloader = true;
                result = FlashOta_Begin(MotionWire_ReadU32(payload), MotionWire_ReadU32(payload + 4));
            }
            else
            {
                result = MOTION_PROGRAM_BAD_FORMAT;
            }
            break;
        case MOTION_WIRE_OTA_WRITE:
            if (payload_len > 4U && payload_len <= 4U + MOTION_WIRE_CHUNK)
            {
                stay_in_bootloader = true;
                result = FlashOta_Write(MotionWire_ReadU32(payload), payload + 4, (uint32_t)(payload_len - 4U));
            }
            else
            {
                result = MOTION_PROGRAM_BAD_FORMAT;
            }
            break;
        case MOTION_WIRE_OTA_APPLY:
            if (payload_len == 8U)
            {
                result = FlashOta_ValidateAndCommitPending(MotionWire_ReadU32(payload),
                                                           MotionWire_ReadU32(payload + 4));
                if (result == MOTION_PROGRAM_OK)
                    reboot_after = true;
            }
            else
            {
                result = MOTION_PROGRAM_BAD_FORMAT;
            }
            break;
        default:
            result = MOTION_PROGRAM_NOT_READY;
            break;
        }
    }

    data[0] = (uint8_t)result;
    data[1] = (uint8_t)MOTION_PROGRAM_IDLE;
    data[2] = (uint8_t)MOTION_WIRE_OTA_STM;
    data[3] = (uint8_t)MOTION_PROGRAM_OK;
    MotionWire_WriteU32(data + 4, 0U);
    MotionWire_WriteU32(data + 8, 0U);
    MotionWire_WriteU32(data + 12, TrackFormat_GetModelId());
    MotionWire_WriteU32(data + 16, 0U);

    size_t size = MotionWire_Seal(reply, (uint8_t)(cmd | MOTION_WIRE_RESPONSE), boot_id, req_id,
                                  MOTION_WIRE_STATUS_BYTES);
    Boot_Write(reply, size);
    if (reboot_after)
    {
        Boot_FlushTx();
        HAL_NVIC_DisableIRQ(USART2_IRQn);
        FlashOta_Reboot();
    }
}

static void Boot_PollUart(uint32_t now)
{
    if (now - last_byte_ms >= BOOT_PARTIAL_TIMEOUT_MS)
        rx_len = 0U;
    uint8_t byte;
    for (size_t budget = 0U; budget < MOTION_WIRE_MAX_FRAME && Boot_ReadByte(&byte); ++budget)
    {
        last_byte_ms = now;
        rx_frame[rx_len++] = byte;
        if (rx_frame[0] != 0xa6U || (rx_len >= 2U && rx_frame[1] != 0x43U) ||
            (rx_len >= 3U && rx_frame[2] != 2U) ||
            (rx_len >= 6U && MotionWire_GetLength(rx_frame) > MOTION_WIRE_MAX_PAYLOAD))
        {
            rx_len = (byte == 0xa6U) ? 1U : 0U;
            rx_frame[0] = 0xa6U;
        }
        else if (rx_len >= MOTION_WIRE_HEADER &&
                 rx_len == MOTION_WIRE_HEADER + MotionWire_GetLength(rx_frame) + MOTION_WIRE_CRC)
        {
            if (MotionWire_IsValid(rx_frame, rx_len))
                Boot_HandleFrame();
            rx_len = 0U;
        }
    }
}

static void Boot_JumpToApp(void)
{
    uint32_t app_sp = *(const volatile uint32_t *)FLASH_OTA_APP_ADDR;
    uint32_t app_entry = *(const volatile uint32_t *)(FLASH_OTA_APP_ADDR + 4UL);
    void (*entry)(void) = (void (*)(void))app_entry;

    Boot_FlushTx();
    __disable_irq();
    HAL_NVIC_DisableIRQ(USART2_IRQn);
    BOOT_UART->CR1 = 0U;
    BOOT_UART->CR3 = 0U;
    SysTick->CTRL = 0U;
    SysTick->LOAD = 0U;
    SysTick->VAL = 0U;
    (void)HAL_RCC_DeInit();
    (void)HAL_DeInit();
    __HAL_RCC_USART2_CLK_DISABLE();

    SCB->VTOR = FLASH_OTA_APP_ADDR;
    __DSB();
    __ISB();
    __set_MSP(app_sp);
    __enable_irq();
    entry();
    for (;;)
    {
    }
}

int main(void)
{
    (void)HAL_Init();
    Boot_InitClock();
    Boot_InitGpio();

    /* Power-loss-safe pending OTA install from Bank 2 -> Bank 1 (0x08008000). */
    if (FlashOta_HasValidPending(NULL))
    {
        HAL_GPIO_WritePin(BOOT_LED_PORT, BOOT_LED_PIN, GPIO_PIN_SET);
        (void)FlashOta_InstallPending();
    }
    else
    {
        FlashOta_ClearPending();
    }

    boot_id = Boot_GenerateId();
    Boot_InitUart();

    bool app_valid = FlashOta_HasValidApp();
    uint32_t start_ms = HAL_GetTick();
    uint32_t last_led_ms = start_ms;

    for (;;)
    {
        uint32_t now = HAL_GetTick();
        Boot_PollUart(now);
        if (app_valid && !stay_in_bootloader && (now - start_ms >= BOOT_WINDOW_MS))
        {
            Boot_JumpToApp();
        }
        uint32_t period = FlashOta_IsActive() ? BOOT_LED_OTA_MS : BOOT_LED_IDLE_MS;
        if (now - last_led_ms >= period)
        {
            last_led_ms = now;
            HAL_GPIO_TogglePin(BOOT_LED_PORT, BOOT_LED_PIN);
        }
        __WFI();
    }
}
