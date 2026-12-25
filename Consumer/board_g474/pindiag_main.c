#include "flash_ota.h"
#include "motion_wire.h"
#include "stm32g4xx_hal.h"
#include "track_format.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* Arm-R9F STM32G474RET6 (LQFP64) safe pin-bridge diagnostic application.
 * Linked at FLASH_OTA_APP_ADDR (0x08008000) so it can be flashed wirelessly
 * via the resident bootloader / MotionWire OTA and replaced back with
 * production firmware wirelessly after inspection.
 *
 * Electrical safety: every tested GPIO only uses internal ~40 kOhm weak
 * pull-up / pull-down resistors (~82 uA max). Power, HSE crystal, NRST,
 * active USART2, and SWD pins are never reconfigured. */

#define DIAG_UART USART2
#define DIAG_BAUD 115200U
#define DIAG_RING_BYTES 1024U
#define DIAG_RING_MASK (DIAG_RING_BYTES - 1U)
#define DIAG_RNG_TIMEOUT_MS 10U
#define DIAG_TX_FLUSH_TIMEOUT_MS 120U
#define DIAG_PARTIAL_TIMEOUT_MS 100U
#define DIAG_FALLBACK_BOOT_ID 0xD1A60001UL

#define DIAG_LED_PORT GPIOB
#define DIAG_LED_PIN GPIO_PIN_5
#define DIAG_LED_BLINK_MS 400U
#define DIAG_LED_OTA_MS 50U

#define DIAG_REPORT_BYTES 256U
#define DIAG_MAX_BRIDGES 16U
#define DIAG_BRIDGE_OFFSET 192U
#define DIAG_SETTLE_US 200U
#define DIAG_DISCHARGE_US 120U
#define DIAG_SYSCLK_MHZ 120U

#define DIAG_READ_FULL_SCAN 0U
#define DIAG_READ_CROSS_CK 1U
#define DIAG_READ_CROSS_MISO 2U
#define DIAG_READ_CROSS_MOSI 3U
#define DIAG_READ_CROSS_HIZ 4U

typedef enum
{
    DIAG_PORT_A = 0,
    DIAG_PORT_B = 1,
    DIAG_PORT_C = 2,
    DIAG_PORT_D = 3
} DiagPortId;

typedef enum
{
    DIAG_EXPECT_FREE = 0,   /* NC / floating: pu=1, pd=0 */
    DIAG_EXPECT_EXT_PU = 1, /* External pull-up or recessive HIGH: pu=1, pd=1 */
    DIAG_EXPECT_EXT_PD = 2  /* External pull-down: pu=0, pd=0 */
} DiagPinExpect;

typedef struct
{
    uint8_t pad;
    uint8_t port;
    uint8_t pin;
    uint8_t expect;
} DiagPinDesc;

/* All 45 testable GPIOs on STM32G474RET6 LQFP64 in physical perimeter pin order.
 * Remaining 19 pins:
 *   Power/GND (12): 1(VBAT), 15/31/47/63(VSS), 16/32/48/64(VDD), 27(VSSA), 28(VREF+), 29(VDDA)
 *   Clock/Reset (3): 5(PF0 HSE_IN), 6(PF1 HSE_OUT), 7(NRST)
 *   Active UART2 (2): 14(PA2 TX), 17(PA3 RX)
 *   SWD (2): 49(PA13 SWDIO), 50(PA14 SWCLK) */
static const DiagPinDesc diag_pins[] = {
    {2U,  DIAG_PORT_C, 13U, DIAG_EXPECT_FREE},   /* PC13 NC */
    {3U,  DIAG_PORT_C, 14U, DIAG_EXPECT_FREE},   /* PC14 NC */
    {4U,  DIAG_PORT_C, 15U, DIAG_EXPECT_FREE},   /* PC15 NC */
    {8U,  DIAG_PORT_C, 0U,  DIAG_EXPECT_FREE},   /* PC0 NC */
    {9U,  DIAG_PORT_C, 1U,  DIAG_EXPECT_FREE},   /* PC1 NC */
    {10U, DIAG_PORT_C, 2U,  DIAG_EXPECT_FREE},   /* PC2 NC */
    {11U, DIAG_PORT_C, 3U,  DIAG_EXPECT_FREE},   /* PC3 NC */
    {12U, DIAG_PORT_A, 0U,  DIAG_EXPECT_FREE},   /* PA0 NC */
    {13U, DIAG_PORT_A, 1U,  DIAG_EXPECT_FREE},   /* PA1 NC */
    {18U, DIAG_PORT_A, 4U,  DIAG_EXPECT_FREE},   /* PA4 NC */
    {19U, DIAG_PORT_A, 5U,  DIAG_EXPECT_FREE},   /* PA5 NC */
    {20U, DIAG_PORT_A, 6U,  DIAG_EXPECT_FREE},   /* PA6 NC */
    {21U, DIAG_PORT_A, 7U,  DIAG_EXPECT_FREE},   /* PA7 NC */
    {22U, DIAG_PORT_C, 4U,  DIAG_EXPECT_FREE},   /* PC4 NC */
    {23U, DIAG_PORT_C, 5U,  DIAG_EXPECT_FREE},   /* PC5 NC */
    {24U, DIAG_PORT_B, 0U,  DIAG_EXPECT_FREE},   /* PB0 NC */
    {25U, DIAG_PORT_B, 1U,  DIAG_EXPECT_FREE},   /* PB1 NC */
    {26U, DIAG_PORT_B, 2U,  DIAG_EXPECT_FREE},   /* PB2 NC */
    {30U, DIAG_PORT_B, 10U, DIAG_EXPECT_EXT_PU}, /* PB10 RS_TX (R15 10k PU) */
    {33U, DIAG_PORT_B, 11U, DIAG_EXPECT_EXT_PU}, /* PB11 RS_RX (R16 10k PU + THVD2450 RO) */
    {34U, DIAG_PORT_B, 12U, DIAG_EXPECT_FREE},   /* PB12 NC */
    {35U, DIAG_PORT_B, 13U, DIAG_EXPECT_FREE},   /* PB13 NC */
    {36U, DIAG_PORT_B, 14U, DIAG_EXPECT_EXT_PD}, /* PB14 RS_DE (R14 10k PD) */
    {37U, DIAG_PORT_B, 15U, DIAG_EXPECT_FREE},   /* PB15 NC */
    {38U, DIAG_PORT_C, 6U,  DIAG_EXPECT_FREE},   /* PC6 NC */
    {39U, DIAG_PORT_C, 7U,  DIAG_EXPECT_FREE},   /* PC7 NC */
    {40U, DIAG_PORT_C, 8U,  DIAG_EXPECT_FREE},   /* PC8 NC */
    {41U, DIAG_PORT_C, 9U,  DIAG_EXPECT_FREE},   /* PC9 NC */
    {42U, DIAG_PORT_A, 8U,  DIAG_EXPECT_FREE},   /* PA8 NC */
    {43U, DIAG_PORT_A, 9U,  DIAG_EXPECT_FREE},   /* PA9 NC */
    {44U, DIAG_PORT_A, 10U, DIAG_EXPECT_FREE},   /* PA10 NC */
    {45U, DIAG_PORT_A, 11U, DIAG_EXPECT_EXT_PU}, /* PA11 FDCAN1_RX (TCAN3413 RXD HIGH) */
    {46U, DIAG_PORT_A, 12U, DIAG_EXPECT_EXT_PU}, /* PA12 FDCAN1_TX (TCAN3413 TXD internal ~33k PU) */
    {51U, DIAG_PORT_A, 15U, DIAG_EXPECT_EXT_PU}, /* PA15 LINK_CS (R12 10k PU) */
    {52U, DIAG_PORT_C, 10U, DIAG_EXPECT_FREE},   /* PC10 SPI3_CK -> R11 33R -> ESP IO47 */
    {53U, DIAG_PORT_C, 11U, DIAG_EXPECT_FREE},   /* PC11 LINK_MISO -> ESP IO21 */
    {54U, DIAG_PORT_C, 12U, DIAG_EXPECT_FREE},   /* PC12 LINK_MOSI -> ESP IO16 */
    {55U, DIAG_PORT_D, 2U,  DIAG_EXPECT_EXT_PD}, /* PD2 LINK_RDY (R13 10k PD) */
    {56U, DIAG_PORT_B, 3U,  DIAG_EXPECT_FREE},   /* PB3 NC */
    {57U, DIAG_PORT_B, 4U,  DIAG_EXPECT_FREE},   /* PB4 NC */
    {58U, DIAG_PORT_B, 5U,  DIAG_EXPECT_FREE},   /* PB5 LED_RUN (R10 330R + blue LED D4) */
    {59U, DIAG_PORT_B, 6U,  DIAG_EXPECT_FREE},   /* PB6 NC */
    {60U, DIAG_PORT_B, 7U,  DIAG_EXPECT_FREE},   /* PB7 NC */
    {61U, DIAG_PORT_B, 8U,  DIAG_EXPECT_EXT_PD}, /* PB8 STM_BOOT0 (R1 4.7k PD) */
    {62U, DIAG_PORT_B, 9U,  DIAG_EXPECT_FREE},   /* PB9 NC */
};

#define DIAG_PIN_COUNT (sizeof(diag_pins) / sizeof(diag_pins[0]))

static uint8_t rx_ring[DIAG_RING_BYTES];
static uint8_t tx_ring[DIAG_RING_BYTES];
static volatile unsigned rx_in, rx_out, tx_in, tx_out;
static uint8_t rx_frame[MOTION_WIRE_MAX_FRAME];
static size_t rx_len;
static uint32_t last_byte_ms;
static uint32_t boot_id;
static uint8_t diag_report[DIAG_REPORT_BYTES];

void SysTick_Handler(void)
{
    HAL_IncTick();
}

static GPIO_TypeDef *Diag_PortBase(uint8_t port)
{
    switch (port)
    {
    case DIAG_PORT_A:
        return GPIOA;
    case DIAG_PORT_B:
        return GPIOB;
    case DIAG_PORT_C:
        return GPIOC;
    case DIAG_PORT_D:
        return GPIOD;
    default:
        return GPIOA;
    }
}

static void Diag_DelayUs(uint32_t us)
{
    uint32_t cycles = us * DIAG_SYSCLK_MHZ;
    uint32_t start = DWT->CYCCNT;
    uint32_t first = DWT->CYCCNT;
    if (first == start)
    {
        /* Fallback busy loop if DWT cycle counter is not ticking. */
        volatile uint32_t loops = cycles / 4U;
        while (loops-- > 0U)
        {
        }
        return;
    }
    while ((uint32_t)(DWT->CYCCNT - start) < cycles)
    {
    }
}

static void Diag_SetPinInput(uint8_t port, uint8_t pin, uint32_t pull)
{
    GPIO_TypeDef *gpio = Diag_PortBase(port);
    uint32_t shift = (uint32_t)pin * 2U;
    uint32_t mask = 3UL << shift;
    gpio->MODER &= ~mask;
    gpio->PUPDR = (gpio->PUPDR & ~mask) | (pull << shift);
}

static uint8_t Diag_ReadPin(uint8_t port, uint8_t pin)
{
    GPIO_TypeDef *gpio = Diag_PortBase(port);
    return (gpio->IDR & (1UL << pin)) != 0U ? 1U : 0U;
}

static void Diag_FloatSharedPins(void)
{
    Diag_SetPinInput(DIAG_PORT_A, 15U, GPIO_NOPULL);
    Diag_SetPinInput(DIAG_PORT_C, 10U, GPIO_NOPULL);
    Diag_SetPinInput(DIAG_PORT_C, 11U, GPIO_NOPULL);
    Diag_SetPinInput(DIAG_PORT_C, 12U, GPIO_NOPULL);
    Diag_SetPinInput(DIAG_PORT_D, 2U, GPIO_NOPULL);
}

static void Diag_InitLedOutput(void)
{
    GPIO_InitTypeDef led = {.Pin = DIAG_LED_PIN,
                            .Mode = GPIO_MODE_OUTPUT_PP,
                            .Pull = GPIO_NOPULL,
                            .Speed = GPIO_SPEED_FREQ_LOW};
    HAL_GPIO_Init(DIAG_LED_PORT, &led);
}

static void Diag_RunFullScan(void)
{
    uint8_t pu[DIAG_PIN_COUNT];
    uint8_t pd[DIAG_PIN_COUNT];
    uint8_t walk_hi[DIAG_PIN_COUNT][DIAG_PIN_COUNT];
    uint8_t walk_lo[DIAG_PIN_COUNT][DIAG_PIN_COUNT];

    memset(pu, 0, sizeof(pu));
    memset(pd, 0, sizeof(pd));
    memset(walk_hi, 0, sizeof(walk_hi));
    memset(walk_lo, 0, sizeof(walk_lo));
    memset(diag_report, 0, sizeof(diag_report));

    /* Put all 45 testable pins into high-Z floating input before probing. */
    for (size_t i = 0U; i < DIAG_PIN_COUNT; ++i)
    {
        Diag_SetPinInput(diag_pins[i].port, diag_pins[i].pin, GPIO_NOPULL);
    }
    Diag_DelayUs(DIAG_SETTLE_US);

    /* Step 1: Individual weak pull-up / pull-down check for stuck-LOW / stuck-HIGH. */
    for (size_t i = 0U; i < DIAG_PIN_COUNT; ++i)
    {
        Diag_SetPinInput(diag_pins[i].port, diag_pins[i].pin, GPIO_PULLUP);
        Diag_DelayUs(DIAG_SETTLE_US);
        pu[i] = Diag_ReadPin(diag_pins[i].port, diag_pins[i].pin);

        Diag_SetPinInput(diag_pins[i].port, diag_pins[i].pin, GPIO_PULLDOWN);
        Diag_DelayUs(DIAG_SETTLE_US);
        pd[i] = Diag_ReadPin(diag_pins[i].port, diag_pins[i].pin);

        Diag_SetPinInput(diag_pins[i].port, diag_pins[i].pin, GPIO_NOPULL);
    }

    /* Step 2A: Walk-High across all free pins (pu==1 && pd==0). */
    for (size_t i = 0U; i < DIAG_PIN_COUNT; ++i)
    {
        if (pu[i] == 1U && pd[i] == 0U)
        {
            for (size_t j = 0U; j < DIAG_PIN_COUNT; ++j)
            {
                if (pu[j] == 1U && pd[j] == 0U)
                {
                    Diag_SetPinInput(diag_pins[j].port, diag_pins[j].pin, GPIO_PULLDOWN);
                }
            }
            Diag_DelayUs(DIAG_DISCHARGE_US);
            for (size_t j = 0U; j < DIAG_PIN_COUNT; ++j)
            {
                if (pu[j] == 1U && pd[j] == 0U)
                {
                    Diag_SetPinInput(diag_pins[j].port, diag_pins[j].pin, GPIO_NOPULL);
                }
            }
            Diag_SetPinInput(diag_pins[i].port, diag_pins[i].pin, GPIO_PULLUP);
            Diag_DelayUs(DIAG_SETTLE_US);
            for (size_t j = 0U; j < DIAG_PIN_COUNT; ++j)
            {
                if (j != i && pu[j] == 1U && pd[j] == 0U &&
                    Diag_ReadPin(diag_pins[j].port, diag_pins[j].pin) != 0U)
                {
                    walk_hi[i][j] = 1U;
                }
            }
        }
    }

    /* Step 2B: Walk-Low (inverse polarity) to confirm true galvanic shorts. */
    for (size_t i = 0U; i < DIAG_PIN_COUNT; ++i)
    {
        if (pu[i] == 1U && pd[i] == 0U)
        {
            for (size_t j = 0U; j < DIAG_PIN_COUNT; ++j)
            {
                if (pu[j] == 1U && pd[j] == 0U)
                {
                    Diag_SetPinInput(diag_pins[j].port, diag_pins[j].pin, GPIO_PULLUP);
                }
            }
            Diag_DelayUs(DIAG_DISCHARGE_US);
            for (size_t j = 0U; j < DIAG_PIN_COUNT; ++j)
            {
                if (pu[j] == 1U && pd[j] == 0U)
                {
                    Diag_SetPinInput(diag_pins[j].port, diag_pins[j].pin, GPIO_NOPULL);
                }
            }
            Diag_SetPinInput(diag_pins[i].port, diag_pins[i].pin, GPIO_PULLDOWN);
            Diag_DelayUs(DIAG_SETTLE_US);
            for (size_t j = 0U; j < DIAG_PIN_COUNT; ++j)
            {
                if (j != i && pu[j] == 1U && pd[j] == 0U &&
                    Diag_ReadPin(diag_pins[j].port, diag_pins[j].pin) == 0U)
                {
                    walk_lo[i][j] = 1U;
                }
            }
        }
    }

    /* Leave all tested pins high-Z (including the 5 shared ESP32 lines), then restore LED. */
    for (size_t i = 0U; i < DIAG_PIN_COUNT; ++i)
    {
        Diag_SetPinInput(diag_pins[i].port, diag_pins[i].pin, GPIO_NOPULL);
    }
    Diag_InitLedOutput();

    /* Pack 256-byte "PND1" binary report expected by ESP32 PinDiag_ReadStm32(). */
    diag_report[0] = 'P';
    diag_report[1] = 'N';
    diag_report[2] = 'D';
    diag_report[3] = '1';
    diag_report[4] = (uint8_t)DIAG_PIN_COUNT;

    uint8_t anom_cnt = 0U;
    size_t off = 8U;
    for (size_t i = 0U; i < DIAG_PIN_COUNT; ++i)
    {
        uint8_t exp_pu = (diag_pins[i].expect == DIAG_EXPECT_EXT_PD) ? 0U : 1U;
        uint8_t exp_pd = (diag_pins[i].expect == DIAG_EXPECT_EXT_PU) ? 1U : 0U;
        uint8_t ok = (pu[i] == exp_pu && pd[i] == exp_pd) ? 1U : 0U;
        if (ok == 0U && anom_cnt < 255U)
        {
            anom_cnt++;
        }
        diag_report[off++] = diag_pins[i].pad;
        diag_report[off++] = (uint8_t)((diag_pins[i].port << 4U) | (diag_pins[i].pin & 0x0FU));
        diag_report[off++] = (uint8_t)((pu[i] & 1U) | ((pd[i] & 1U) << 1U) |
                                       ((exp_pu & 1U) << 2U) | ((exp_pd & 1U) << 3U) |
                                       ((ok & 1U) << 4U));
    }

    uint8_t bridge_cnt = 0U;
    for (size_t i = 0U; i < DIAG_PIN_COUNT; ++i)
    {
        for (size_t j = i + 1U; j < DIAG_PIN_COUNT; ++j)
        {
            uint8_t sym_hi = (walk_hi[i][j] != 0U && walk_hi[j][i] != 0U) ? 1U : 0U;
            uint8_t sym_lo = (walk_lo[i][j] != 0U && walk_lo[j][i] != 0U) ? 1U : 0U;
            if (sym_hi != 0U || sym_lo != 0U)
            {
                if (bridge_cnt < DIAG_MAX_BRIDGES)
                {
                    size_t boff = DIAG_BRIDGE_OFFSET + (size_t)bridge_cnt * 4U;
                    diag_report[boff] = diag_pins[i].pad;
                    diag_report[boff + 1U] = diag_pins[j].pad;
                    diag_report[boff + 2U] = sym_hi;
                    diag_report[boff + 3U] = sym_lo;
                }
                if (bridge_cnt < 255U)
                {
                    bridge_cnt++;
                }
            }
        }
    }

    /* Extra check for RS_TX (PB10) vs RS_DE (PB14) coupling:
     * Pull both PB10 and PB14 UP simultaneously; if bridged at U5 pin3-4 with
     * R15+R14 present (6.67k vs 10k -> 1.98V), both tend HIGH; if PB10 is
     * shorted directly to GND (U1 pin30-31), PB10 stays 0. */
    Diag_SetPinInput(DIAG_PORT_B, 10U, GPIO_PULLUP);
    Diag_SetPinInput(DIAG_PORT_B, 14U, GPIO_PULLUP);
    Diag_DelayUs(DIAG_SETTLE_US);
    uint8_t pb10_dual_pu = Diag_ReadPin(DIAG_PORT_B, 10U);
    uint8_t pb14_dual_pu = Diag_ReadPin(DIAG_PORT_B, 14U);
    Diag_SetPinInput(DIAG_PORT_B, 10U, GPIO_NOPULL);
    Diag_SetPinInput(DIAG_PORT_B, 14U, GPIO_NOPULL);

    diag_report[5] = anom_cnt;
    diag_report[6] = bridge_cnt;
    diag_report[7] = (uint8_t)(1U | ((pb10_dual_pu & 1U) << 1U) | ((pb14_dual_pu & 1U) << 2U));
}

static void Diag_InitClock(void)
{
    __HAL_RCC_PWR_CLK_ENABLE();
    (void)HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1);
    /* Disable STM32G474 internal 5.1 kOhm USB-C PD dead-battery pull-downs so
     * UCPD CC pins (PA9/PA10/PB4/PB6) test as true NC inputs. */
    HAL_PWREx_DisableUCPDDeadBattery();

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

    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0U;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

static uint32_t Diag_GenerateBootId(void)
{
    __HAL_RCC_RNG_CONFIG(RCC_RNGCLKSOURCE_HSI48);
    __HAL_RCC_RNG_CLK_ENABLE();
    RNG->CR = RNG_CR_RNGEN;
    uint32_t prev = 0U, res = 0U, start = HAL_GetTick();
    while (HAL_GetTick() - start < DIAG_RNG_TIMEOUT_MS)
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
    return res != 0U ? res : DIAG_FALLBACK_BOOT_ID;
}

static void Diag_InitUart(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();
    __HAL_RCC_GPIOD_CLK_ENABLE();
    __HAL_RCC_USART2_CONFIG(RCC_USART2CLKSOURCE_PCLK1);
    __HAL_RCC_USART2_CLK_ENABLE();

    GPIO_InitTypeDef pins = {.Pin = GPIO_PIN_2 | GPIO_PIN_3,
                             .Mode = GPIO_MODE_AF_PP,
                             .Pull = GPIO_PULLUP,
                             .Speed = GPIO_SPEED_FREQ_HIGH,
                             .Alternate = GPIO_AF7_USART2};
    HAL_GPIO_Init(GPIOA, &pins);
    DIAG_UART->CR1 = 0U;
    DIAG_UART->BRR = (HAL_RCC_GetPCLK1Freq() + DIAG_BAUD / 2U) / DIAG_BAUD;
    DIAG_UART->CR3 = USART_CR3_EIE;
    DIAG_UART->CR1 = USART_CR1_RXNEIE | USART_CR1_TE | USART_CR1_RE | USART_CR1_UE;
    HAL_NVIC_SetPriority(USART2_IRQn, 4, 0);
    HAL_NVIC_EnableIRQ(USART2_IRQn);
}

void USART2_IRQHandler(void)
{
    uint32_t status = DIAG_UART->ISR;
    const uint32_t errors = USART_ISR_ORE | USART_ISR_FE | USART_ISR_NE | USART_ISR_PE;
    if ((status & errors) != 0U)
        DIAG_UART->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF | USART_ICR_PECF;
    if ((status & USART_ISR_RXNE) != 0U)
    {
        uint8_t byte = (uint8_t)DIAG_UART->RDR;
        unsigned next = (rx_in + 1U) & DIAG_RING_MASK;
        if (next != rx_out && (status & errors) == 0U)
        {
            rx_ring[rx_in] = byte;
            __DMB();
            rx_in = next;
        }
    }
    if ((status & USART_ISR_TXE) != 0U && (DIAG_UART->CR1 & USART_CR1_TXEIE) != 0U)
    {
        if (tx_out != tx_in)
        {
            DIAG_UART->TDR = tx_ring[tx_out];
            tx_out = (tx_out + 1U) & DIAG_RING_MASK;
        }
        else
        {
            CLEAR_BIT(DIAG_UART->CR1, USART_CR1_TXEIE);
        }
    }
}

static bool Diag_ReadByte(uint8_t *byte)
{
    if (rx_in == rx_out)
        return false;
    __DMB();
    *byte = rx_ring[rx_out];
    rx_out = (rx_out + 1U) & DIAG_RING_MASK;
    return true;
}

static void Diag_Write(const uint8_t *data, size_t count)
{
    if (data == NULL || count == 0U || count >= DIAG_RING_BYTES)
        return;
    unsigned head = tx_in;
    if (count > ((tx_out - head - 1U) & DIAG_RING_MASK))
        return;
    for (size_t i = 0U; i < count; ++i)
    {
        tx_ring[head] = data[i];
        head = (head + 1U) & DIAG_RING_MASK;
    }
    __DMB();
    tx_in = head;
    SET_BIT(DIAG_UART->CR1, USART_CR1_TXEIE);
}

static void Diag_FlushTx(void)
{
    uint32_t start = HAL_GetTick();
    while ((tx_out != tx_in || (DIAG_UART->ISR & USART_ISR_TC) == 0U) &&
           HAL_GetTick() - start < DIAG_TX_FLUSH_TIMEOUT_MS)
    {
    }
}

static void Diag_HandleFrame(void)
{
    uint8_t reply[MOTION_WIRE_MAX_FRAME];
    uint8_t *data = reply + MOTION_WIRE_HEADER;
    uint8_t cmd = rx_frame[3];
    size_t payload_len = MotionWire_GetLength(rx_frame);
    const uint8_t *payload = rx_frame + MOTION_WIRE_HEADER;
    uint32_t req_boot = MotionWire_ReadU32(rx_frame + 6);
    uint32_t req_id = MotionWire_ReadU32(rx_frame + 10);
    size_t extra_len = 0U;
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
        case MOTION_WIRE_READ:
            if (payload_len == 8U)
            {
                uint32_t mode = MotionWire_ReadU32(payload);
                uint32_t count = MotionWire_ReadU32(payload + 4);
                if (mode == DIAG_READ_FULL_SCAN && count == DIAG_REPORT_BYTES)
                {
                    Diag_RunFullScan();
                    memcpy(data + MOTION_WIRE_STATUS_BYTES, diag_report, DIAG_REPORT_BYTES);
                    extra_len = DIAG_REPORT_BYTES;
                    result = MOTION_PROGRAM_OK;
                }
                else if (mode == DIAG_READ_CROSS_CK && count == 4U)
                {
                    Diag_FloatSharedPins();
                    Diag_SetPinInput(DIAG_PORT_C, 10U, GPIO_PULLUP);
                    Diag_SetPinInput(DIAG_PORT_C, 11U, GPIO_PULLDOWN);
                    Diag_SetPinInput(DIAG_PORT_C, 12U, GPIO_PULLDOWN);
                    memcpy(data + MOTION_WIRE_STATUS_BYTES, "CK1\0", 4U);
                    extra_len = 4U;
                    result = MOTION_PROGRAM_OK;
                }
                else if (mode == DIAG_READ_CROSS_MISO && count == 4U)
                {
                    Diag_FloatSharedPins();
                    Diag_SetPinInput(DIAG_PORT_C, 10U, GPIO_PULLDOWN);
                    Diag_SetPinInput(DIAG_PORT_C, 11U, GPIO_PULLUP);
                    Diag_SetPinInput(DIAG_PORT_C, 12U, GPIO_PULLDOWN);
                    memcpy(data + MOTION_WIRE_STATUS_BYTES, "MI1\0", 4U);
                    extra_len = 4U;
                    result = MOTION_PROGRAM_OK;
                }
                else if (mode == DIAG_READ_CROSS_MOSI && count == 4U)
                {
                    Diag_FloatSharedPins();
                    Diag_SetPinInput(DIAG_PORT_C, 10U, GPIO_PULLDOWN);
                    Diag_SetPinInput(DIAG_PORT_C, 11U, GPIO_PULLDOWN);
                    Diag_SetPinInput(DIAG_PORT_C, 12U, GPIO_PULLUP);
                    memcpy(data + MOTION_WIRE_STATUS_BYTES, "MO1\0", 4U);
                    extra_len = 4U;
                    result = MOTION_PROGRAM_OK;
                }
                else if (mode == DIAG_READ_CROSS_HIZ && count == 4U)
                {
                    Diag_FloatSharedPins();
                    memcpy(data + MOTION_WIRE_STATUS_BYTES, "HIZ\0", 4U);
                    extra_len = 4U;
                    result = MOTION_PROGRAM_OK;
                }
                else
                {
                    result = MOTION_PROGRAM_BAD_FORMAT;
                }
            }
            else
            {
                result = MOTION_PROGRAM_BAD_FORMAT;
            }
            break;
        case MOTION_WIRE_OTA_BEGIN:
            if (payload_len == 8U)
                result = FlashOta_Begin(MotionWire_ReadU32(payload), MotionWire_ReadU32(payload + 4));
            else
                result = MOTION_PROGRAM_BAD_FORMAT;
            break;
        case MOTION_WIRE_OTA_WRITE:
            if (payload_len > 4U && payload_len <= 4U + MOTION_WIRE_CHUNK)
                result = FlashOta_Write(MotionWire_ReadU32(payload), payload + 4, (uint32_t)(payload_len - 4U));
            else
                result = MOTION_PROGRAM_BAD_FORMAT;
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
                                  MOTION_WIRE_STATUS_BYTES + extra_len);
    Diag_Write(reply, size);
    if (reboot_after)
    {
        Diag_FlushTx();
        HAL_NVIC_DisableIRQ(USART2_IRQn);
        FlashOta_Reboot();
    }
}

static void Diag_PollUart(uint32_t now)
{
    if (now - last_byte_ms >= DIAG_PARTIAL_TIMEOUT_MS)
        rx_len = 0U;
    uint8_t byte;
    for (size_t budget = 0U; budget < MOTION_WIRE_MAX_FRAME && Diag_ReadByte(&byte); ++budget)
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
                Diag_HandleFrame();
            rx_len = 0U;
        }
    }
}

int main(void)
{
    SCB->VTOR = FLASH_OTA_APP_ADDR;
    __DSB();
    __ISB();
    (void)HAL_Init();
    Diag_InitClock();
    Diag_InitUart();
    Diag_FloatSharedPins();
    Diag_InitLedOutput();
    boot_id = Diag_GenerateBootId();

    uint32_t last_led_ms = HAL_GetTick();
    for (;;)
    {
        uint32_t now = HAL_GetTick();
        Diag_PollUart(now);
        uint32_t period = FlashOta_IsActive() ? DIAG_LED_OTA_MS : DIAG_LED_BLINK_MS;
        if (now - last_led_ms >= period)
        {
            last_led_ms = now;
            HAL_GPIO_TogglePin(DIAG_LED_PORT, DIAG_LED_PIN);
        }
        __WFI();
    }
}
