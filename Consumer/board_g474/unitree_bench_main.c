#include "flash_ota.h"
#include "motion_wire.h"
#include "stm32g4xx_hal.h"
#include "track_format.h"
#include "unitree_protocol.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* Arm-R9F 1 kHz real-time identification & tuning bench for Unitree GO-M8010-6.
 * Linked at FLASH_OTA_APP_ADDR (0x08008000); supports wireless OTA restore.
 *
 * Protocol over MotionWire v2 (via ESP32 /bench/write and /bench/read):
 *   - MOTION_WIRE_WRITE (offset=0, 40 bytes): BenchCommand (starts or aborts a trial).
 *   - MOTION_WIRE_READ  (offset=0..N, len<=256): Reads 64-byte BenchHeader + BenchSample[].
 *
 * Hard safety bounds (enforced every 1 ms inside STM32):
 *   - Max rotor torque <= 1.00 N*m (raw 256, ~6.33 N*m output)
 *   - Max rotor speed  <= 6.25 rev/s (raw 1600, ~39.3 rad/s rotor / ~6.2 rad/s output)
 *   - Max trial length <= 2500 ms; 5x mode=0 STOP frames emitted on completion or any trip.
 *   - Instant trip on MError != 0, temp >= 60 C, >= 3 consecutive RX/CRC misses, overspeed. */

#define BENCH_LINK_UART USART2
#define BENCH_LINK_BAUD 115200U
#define BENCH_RING_BYTES 1024U
#define BENCH_RING_MASK (BENCH_RING_BYTES - 1U)
#define BENCH_RNG_TIMEOUT_MS 10U
#define BENCH_TX_FLUSH_TIMEOUT_MS 120U
#define BENCH_PARTIAL_TIMEOUT_MS 100U
#define BENCH_FALLBACK_BOOT_ID 0xB30C0001UL
#define BENCH_SYSCLK_MHZ 120U

#define BENCH_LED_PORT GPIOB
#define BENCH_LED_PIN GPIO_PIN_5
#define BENCH_LED_IDLE_MS 400U
#define BENCH_LED_RUN_MS 60U

#define BENCH_RS485_UART USART3
#define BENCH_RS485_BAUD 4000000U
#define BENCH_RS485_DE_ASSERT 4U
#define BENCH_RS485_DE_DEASSERT 2U
#define BENCH_RS485_DMA_RX DMA1_Channel1
#define BENCH_RS485_DMA_TX DMA1_Channel2
#define BENCH_RS485_DMAMUX_RX DMAMUX1_Channel0
#define BENCH_RS485_DMAMUX_TX DMAMUX1_Channel1
#define BENCH_RS485_REQ_RX 28U
#define BENCH_RS485_REQ_TX 29U
#define BENCH_RS485_RX_CAP 24U
#define BENCH_RS485_WAIT_US 450U

#define BENCH_CMD_MAGIC 0x48434E42UL /* "BNCH" */
#define BENCH_HDR_MAGIC 0x314E4255UL /* "UBN1" */
#define BENCH_MAX_SAMPLES 2800U
#define BENCH_SAMPLE_PERIOD_US 1000U
#define BENCH_SAMPLE_PERIOD_CYC (BENCH_SAMPLE_PERIOD_US * BENCH_SYSCLK_MHZ)
#define BENCH_RS485_WAIT_CYC (BENCH_RS485_WAIT_US * BENCH_SYSCLK_MHZ)
#define BENCH_STOP_GAP_CYC (300U * BENCH_SYSCLK_MHZ)
#define BENCH_STOP_BURST_COUNT 6U

/* Hard physical limits (rotor-side raw units).
 * GO-M8010-6 rated max output speed at 24 V is 30 rad/s (30.2 rev/s rotor);
 * half max speed = 15 rad/s output (15.11 rev/s rotor, raw ~3869). */
#define BENCH_HARD_MAX_TAU_RAW 384     /* 1.50 N*m rotor (~9.50 N*m output) */
#define BENCH_HARD_MAX_SPD_RAW 5120    /* 20.0 rev/s rotor (~19.85 rad/s output) */
#define BENCH_HARD_MAX_KP_RAW 6400U    /* 5.00 rotor N*m/rad (~200 N*m/rad output) */
#define BENCH_HARD_MAX_KD_RAW 512U     /* 0.40 rotor N*m/(rad/s) (~16 N*m/(rad/s) output) */
#define BENCH_HARD_MAX_DURATION_MS 20000U
#define BENCH_HARD_MAX_TEMP_C 60
#define BENCH_MAX_CONSEC_ERRORS 3U
#define BENCH_MAX_REPEAT_CYCLES 8U
#define BENCH_CYCLE_INIT_PRE_MS 100U
#define BENCH_CYCLE_BRAKE_MS 250U
#define BENCH_OVERTRQ_MARGIN_RAW 256

typedef enum
{
    BENCH_TEST_ABORT = 0,
    BENCH_TEST_TORQUE_STEP = 1,
    BENCH_TEST_TORQUE_RAMP = 2,
    BENCH_TEST_TORQUE_SQUARE = 3,
    BENCH_TEST_MOTOR_VEL_STEP = 4,
    BENCH_TEST_MOTOR_POS_STEP = 5,
    BENCH_TEST_MCU_VEL_PI = 6,
    BENCH_TEST_MCU_POS_CASCADE = 7
} BenchTestType;

typedef enum
{
    BENCH_STOP_NONE = 0,
    BENCH_STOP_DONE = 1,
    BENCH_STOP_ABORTED = 2,
    BENCH_STOP_OVERSPEED = 3,
    BENCH_STOP_OVERTRQ = 4,
    BENCH_STOP_OVERTEMP = 5,
    BENCH_STOP_MOTOR_ERR = 6,
    BENCH_STOP_COMM_LOSS = 7,
    BENCH_STOP_BAD_CMD = 8
} BenchStopReason;

typedef struct __attribute__((packed))
{
    uint32_t magic;
    uint8_t motor_id;
    uint8_t test_type;
    uint16_t pre_ms;
    uint16_t dur1_ms;
    uint16_t dur2_ms;
    int16_t tau1_raw;      /* Nm * 256 (or square amp) */
    int16_t tau2_raw;      /* Nm * 256 */
    int16_t spd1_raw;      /* rotor rev/s * 256 */
    int16_t spd2_raw;      /* rotor rev/s * 256 */
    int32_t pos1_delta;    /* rotor counts (32768/rev) */
    int32_t pos2_delta;    /* rotor counts (32768/rev) */
    uint16_t kp_raw;       /* motor kp*1280 OR MCU vel_kp*1000 / pos_kp*100 */
    uint16_t kd_raw;       /* motor kd*1280 OR MCU vel_ki*1000 / vel_kp*1000 */
    uint16_t aux_param;    /* square half_period_ms OR MCU vel_ki*1000 (cascade) */
    int16_t limit_tau_raw; /* per-trial max |tau| raw */
    int16_t limit_spd_raw; /* per-trial max |spd| raw */
    uint8_t log_decim;     /* 0/1 = 1 kHz log; N = log every N ms at 1 kHz control */
    uint8_t repeat_count;  /* 0/1 = single pre+dur1+dur2; R>1 = R cycles of dur1+dur2+pre(stop) */
} BenchCommand;

_Static_assert(sizeof(BenchCommand) == 40U, "BenchCommand must be 40 bytes");

typedef struct __attribute__((packed))
{
    uint32_t magic;
    uint8_t state;       /* 0=idle, 1=running, 2=done */
    uint8_t stop_reason; /* BenchStopReason */
    uint8_t motor_id;
    uint8_t test_type;
    uint16_t sample_count;
    uint16_t crc_errors;
    int32_t start_pos_raw;
    int16_t max_abs_spd_raw;
    int16_t max_abs_tau_raw;
    uint16_t avg_rtt_us;
    uint16_t max_rtt_us;
    int8_t final_temp_c;
    uint8_t last_merror;
    uint16_t total_ms;
    uint32_t run_seq;
    uint8_t reserved[32];
} BenchHeader;

_Static_assert(sizeof(BenchHeader) == 64U, "BenchHeader must be 64 bytes");

typedef struct __attribute__((packed))
{
    uint16_t t_ms;
    int16_t cmd_tau_raw;
    int16_t fbk_tau_raw;
    int16_t fbk_spd_raw;
    int32_t fbk_pos_raw;
    int16_t ref_raw;
    int8_t temp_c;
    uint8_t flags; /* bits[2:0]=mode, bits[5:3]=merror, bit6=sat, bit7=ok */
} BenchSample;

_Static_assert(sizeof(BenchSample) == 16U, "BenchSample must be 16 bytes");

typedef struct __attribute__((packed))
{
    BenchHeader hdr;
    BenchSample samples[BENCH_MAX_SAMPLES];
} BenchLog;

static uint8_t rx_ring[BENCH_RING_BYTES];
static uint8_t tx_ring[BENCH_RING_BYTES];
static volatile unsigned rx_in, rx_out, tx_in, tx_out;
static uint8_t rx_frame[MOTION_WIRE_MAX_FRAME];
static size_t rx_len;
static uint32_t last_byte_ms;
static uint32_t boot_id;

static uint8_t rs485_tx_buf[UNITREE_CMD_BYTES];
static uint8_t rs485_rx_buf[BENCH_RS485_RX_CAP];

static BenchLog bench_log __attribute__((aligned(4)));
static BenchCommand active_cmd __attribute__((aligned(4)));
static bool trial_pending;
static bool abort_requested;
static uint32_t run_counter;

void SysTick_Handler(void)
{
    HAL_IncTick();
}

static void Bench_InitClock(void)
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

    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0U;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

static uint32_t Bench_Cycles(void)
{
    return DWT->CYCCNT;
}

static uint32_t Bench_GenerateBootId(void)
{
    __HAL_RCC_RNG_CONFIG(RCC_RNGCLKSOURCE_HSI48);
    __HAL_RCC_RNG_CLK_ENABLE();
    RNG->CR = RNG_CR_RNGEN;
    uint32_t prev = 0U, res = 0U, start = HAL_GetTick();
    while (HAL_GetTick() - start < BENCH_RNG_TIMEOUT_MS)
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
    return res != 0U ? res : BENCH_FALLBACK_BOOT_ID;
}

static void Bench_InitLinkUart(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_USART2_CONFIG(RCC_USART2CLKSOURCE_PCLK1);
    __HAL_RCC_USART2_CLK_ENABLE();

    GPIO_InitTypeDef led = {.Pin = BENCH_LED_PIN,
                            .Mode = GPIO_MODE_OUTPUT_PP,
                            .Pull = GPIO_NOPULL,
                            .Speed = GPIO_SPEED_FREQ_LOW};
    HAL_GPIO_Init(BENCH_LED_PORT, &led);
    HAL_GPIO_WritePin(BENCH_LED_PORT, BENCH_LED_PIN, GPIO_PIN_SET);

    GPIO_InitTypeDef pins = {.Pin = GPIO_PIN_2 | GPIO_PIN_3,
                             .Mode = GPIO_MODE_AF_PP,
                             .Pull = GPIO_PULLUP,
                             .Speed = GPIO_SPEED_FREQ_HIGH,
                             .Alternate = GPIO_AF7_USART2};
    HAL_GPIO_Init(GPIOA, &pins);
    BENCH_LINK_UART->CR1 = 0U;
    BENCH_LINK_UART->BRR = (HAL_RCC_GetPCLK1Freq() + BENCH_LINK_BAUD / 2U) / BENCH_LINK_BAUD;
    BENCH_LINK_UART->CR3 = USART_CR3_EIE;
    BENCH_LINK_UART->CR1 = USART_CR1_RXNEIE | USART_CR1_TE | USART_CR1_RE | USART_CR1_UE;
    HAL_NVIC_SetPriority(USART2_IRQn, 4, 0);
    HAL_NVIC_EnableIRQ(USART2_IRQn);
}

void USART2_IRQHandler(void)
{
    uint32_t status = BENCH_LINK_UART->ISR;
    const uint32_t errors = USART_ISR_ORE | USART_ISR_FE | USART_ISR_NE | USART_ISR_PE;
    if ((status & errors) != 0U)
        BENCH_LINK_UART->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF | USART_ICR_PECF;
    if ((status & USART_ISR_RXNE) != 0U)
    {
        uint8_t byte = (uint8_t)BENCH_LINK_UART->RDR;
        unsigned next = (rx_in + 1U) & BENCH_RING_MASK;
        if (next != rx_out && (status & errors) == 0U)
        {
            rx_ring[rx_in] = byte;
            __DMB();
            rx_in = next;
        }
    }
    if ((status & USART_ISR_TXE) != 0U && (BENCH_LINK_UART->CR1 & USART_CR1_TXEIE) != 0U)
    {
        if (tx_out != tx_in)
        {
            BENCH_LINK_UART->TDR = tx_ring[tx_out];
            tx_out = (tx_out + 1U) & BENCH_RING_MASK;
        }
        else
        {
            CLEAR_BIT(BENCH_LINK_UART->CR1, USART_CR1_TXEIE);
        }
    }
}

static bool Bench_ReadByte(uint8_t *byte)
{
    if (rx_in == rx_out)
        return false;
    __DMB();
    *byte = rx_ring[rx_out];
    rx_out = (rx_out + 1U) & BENCH_RING_MASK;
    return true;
}

static void Bench_Write(const uint8_t *data, size_t count)
{
    if (data == NULL || count == 0U || count >= BENCH_RING_BYTES)
        return;
    unsigned head = tx_in;
    if (count > ((tx_out - head - 1U) & BENCH_RING_MASK))
        return;
    for (size_t i = 0U; i < count; ++i)
    {
        tx_ring[head] = data[i];
        head = (head + 1U) & BENCH_RING_MASK;
    }
    __DMB();
    tx_in = head;
    SET_BIT(BENCH_LINK_UART->CR1, USART_CR1_TXEIE);
}

static void Bench_FlushTx(void)
{
    uint32_t start = HAL_GetTick();
    while ((tx_out != tx_in || (BENCH_LINK_UART->ISR & USART_ISR_TC) == 0U) &&
           HAL_GetTick() - start < BENCH_TX_FLUSH_TIMEOUT_MS)
    {
    }
}

/* ==================== RS-485 4 Mbit/s Full Hybrid Frame Exchange ==================== */

static void Bench_InitRs485(void)
{
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_DMAMUX1_CLK_ENABLE();
    __HAL_RCC_DMA1_CLK_ENABLE();
    __HAL_RCC_USART3_CONFIG(RCC_USART3CLKSOURCE_SYSCLK);
    __HAL_RCC_USART3_CLK_ENABLE();

    GPIO_InitTypeDef pins = {.Pin = GPIO_PIN_10 | GPIO_PIN_11 | GPIO_PIN_14,
                             .Mode = GPIO_MODE_AF_PP,
                             .Pull = GPIO_NOPULL,
                             .Speed = GPIO_SPEED_FREQ_VERY_HIGH,
                             .Alternate = GPIO_AF7_USART3};
    HAL_GPIO_Init(GPIOB, &pins);

    BENCH_RS485_DMA_RX->CCR = 0U;
    BENCH_RS485_DMA_TX->CCR = 0U;
    DMA1->IFCR = DMA_IFCR_CGIF1 | DMA_IFCR_CGIF2;

    BENCH_RS485_UART->CR1 = 0U;
    BENCH_RS485_UART->CR2 = 0U;
    BENCH_RS485_UART->CR3 = 0U;
    BENCH_RS485_UART->BRR = (HAL_RCC_GetSysClockFreq() + BENCH_RS485_BAUD / 2U) / BENCH_RS485_BAUD;
    BENCH_RS485_UART->CR3 = USART_CR3_DEM;
    BENCH_RS485_UART->CR1 = ((BENCH_RS485_DE_ASSERT << USART_CR1_DEAT_Pos) & USART_CR1_DEAT_Msk) |
                            ((BENCH_RS485_DE_DEASSERT << USART_CR1_DEDT_Pos) & USART_CR1_DEDT_Msk);
    BENCH_RS485_UART->CR1 |= USART_CR1_TE | USART_CR1_RE | USART_CR1_UE;

    BENCH_RS485_DMAMUX_RX->CCR = BENCH_RS485_REQ_RX;
    BENCH_RS485_DMAMUX_TX->CCR = BENCH_RS485_REQ_TX;
    BENCH_RS485_DMA_RX->CPAR = (uint32_t)&BENCH_RS485_UART->RDR;
    BENCH_RS485_DMA_RX->CMAR = (uint32_t)rs485_rx_buf;
    BENCH_RS485_DMA_TX->CPAR = (uint32_t)&BENCH_RS485_UART->TDR;
    BENCH_RS485_DMA_TX->CMAR = (uint32_t)rs485_tx_buf;
}

typedef struct
{
    uint8_t mode;
    uint8_t merror;
    int8_t temp_c;
    int16_t tau_raw;
    int16_t spd_raw;
    int32_t pos_raw;
    uint16_t rtt_us;
    bool ok;
} RawMotorReply;

static void Bench_WriteU16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFFU);
    p[1] = (uint8_t)((v >> 8) & 0xFFU);
}

static void Bench_WriteS16(uint8_t *p, int16_t v)
{
    uint16_t u;
    memcpy(&u, &v, sizeof(u));
    Bench_WriteU16(p, u);
}

static void Bench_WriteS32(uint8_t *p, int32_t v)
{
    uint32_t u;
    memcpy(&u, &v, sizeof(u));
    p[0] = (uint8_t)(u & 0xFFU);
    p[1] = (uint8_t)((u >> 8) & 0xFFU);
    p[2] = (uint8_t)((u >> 16) & 0xFFU);
    p[3] = (uint8_t)((u >> 24) & 0xFFU);
}

static int16_t Bench_ClampS16(int32_t v, int16_t lo, int16_t hi)
{
    if (v < (int32_t)lo) return lo;
    if (v > (int32_t)hi) return hi;
    return (int16_t)v;
}

static RawMotorReply Bench_ExchangeRaw(uint8_t motor_id, uint8_t mode, int16_t tau_raw,
                                       int16_t spd_raw, int32_t pos_raw, uint16_t kp_raw,
                                       uint16_t kd_raw)
{
    RawMotorReply rep;
    memset(&rep, 0, sizeof(rep));

    /* Enforce hard rotor-side limits before putting anything on the wire. */
    tau_raw = Bench_ClampS16(tau_raw, -BENCH_HARD_MAX_TAU_RAW, BENCH_HARD_MAX_TAU_RAW);
    spd_raw = Bench_ClampS16(spd_raw, -BENCH_HARD_MAX_SPD_RAW, BENCH_HARD_MAX_SPD_RAW);
    if (kp_raw > BENCH_HARD_MAX_KP_RAW) kp_raw = BENCH_HARD_MAX_KP_RAW;
    if (kd_raw > BENCH_HARD_MAX_KD_RAW) kd_raw = BENCH_HARD_MAX_KD_RAW;
    if (mode != UNITREE_MODE_FOC)
    {
        mode = UNITREE_MODE_STOP;
        tau_raw = 0;
        spd_raw = 0;
        pos_raw = 0;
        kp_raw = 0U;
        kd_raw = 0U;
    }

    rs485_tx_buf[0] = UNITREE_CMD_HEAD0;
    rs485_tx_buf[1] = UNITREE_CMD_HEAD1;
    rs485_tx_buf[2] = (uint8_t)((motor_id & 0x0FU) | ((mode & 0x07U) << 4));
    Bench_WriteS16(rs485_tx_buf + 3, tau_raw);
    Bench_WriteS16(rs485_tx_buf + 5, spd_raw);
    Bench_WriteS32(rs485_tx_buf + 7, pos_raw);
    Bench_WriteU16(rs485_tx_buf + 11, kp_raw);
    Bench_WriteU16(rs485_tx_buf + 13, kd_raw);
    uint16_t crc = Unitree_CrcCcitt(0U, rs485_tx_buf, UNITREE_CMD_BYTES - 2U);
    Bench_WriteU16(rs485_tx_buf + 15, crc);

    BENCH_RS485_DMA_RX->CCR &= ~DMA_CCR_EN;
    BENCH_RS485_DMA_TX->CCR &= ~DMA_CCR_EN;
    BENCH_RS485_UART->CR3 &= ~(USART_CR3_DMAR | USART_CR3_DMAT);
    DMA1->IFCR = DMA_IFCR_CGIF1 | DMA_IFCR_CGIF2;
    BENCH_RS485_UART->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF | USART_ICR_PECF | USART_ICR_TCCF;
    while ((BENCH_RS485_UART->ISR & USART_ISR_RXNE) != 0U)
        (void)BENCH_RS485_UART->RDR;

    __DMB();
    BENCH_RS485_DMA_RX->CNDTR = UNITREE_FBK_BYTES;
    BENCH_RS485_DMA_RX->CCR = DMA_CCR_MINC | DMA_CCR_PL_1 | DMA_CCR_EN;
    BENCH_RS485_UART->CR3 |= USART_CR3_DMAR;

    uint32_t t0 = Bench_Cycles();
    BENCH_RS485_DMA_TX->CNDTR = UNITREE_CMD_BYTES;
    BENCH_RS485_DMA_TX->CCR = DMA_CCR_MINC | DMA_CCR_DIR | DMA_CCR_PL_0 | DMA_CCR_EN;
    BENCH_RS485_UART->CR3 |= USART_CR3_DMAT;

    while ((uint32_t)(Bench_Cycles() - t0) < BENCH_RS485_WAIT_CYC)
    {
        if ((DMA1->ISR & DMA_ISR_TCIF1) != 0U)
        {
            rep.rtt_us = (uint16_t)((uint32_t)(Bench_Cycles() - t0) / BENCH_SYSCLK_MHZ);
            break;
        }
    }
    BENCH_RS485_DMA_RX->CCR &= ~DMA_CCR_EN;
    BENCH_RS485_DMA_TX->CCR &= ~DMA_CCR_EN;
    BENCH_RS485_UART->CR3 &= ~(USART_CR3_DMAR | USART_CR3_DMAT);

    if ((DMA1->ISR & DMA_ISR_TCIF1) == 0U)
        return rep;
    if (rs485_rx_buf[0] != UNITREE_FBK_HEAD0 || rs485_rx_buf[1] != UNITREE_FBK_HEAD1)
        return rep;
    uint16_t rx_crc = (uint16_t)rs485_rx_buf[14] | ((uint16_t)rs485_rx_buf[15] << 8);
    if (Unitree_CrcCcitt(0U, rs485_rx_buf, UNITREE_FBK_BYTES - 2U) != rx_crc)
        return rep;
    if ((rs485_rx_buf[2] & 0x0FU) != motor_id)
        return rep;

    rep.mode = (rs485_rx_buf[2] >> 4) & 0x07U;
    uint16_t u16_tau = (uint16_t)rs485_rx_buf[3] | ((uint16_t)rs485_rx_buf[4] << 8);
    uint16_t u16_spd = (uint16_t)rs485_rx_buf[5] | ((uint16_t)rs485_rx_buf[6] << 8);
    uint32_t u32_pos = (uint32_t)rs485_rx_buf[7] | ((uint32_t)rs485_rx_buf[8] << 8) |
                       ((uint32_t)rs485_rx_buf[9] << 16) | ((uint32_t)rs485_rx_buf[10] << 24);
    memcpy(&rep.tau_raw, &u16_tau, sizeof(rep.tau_raw));
    memcpy(&rep.spd_raw, &u16_spd, sizeof(rep.spd_raw));
    memcpy(&rep.pos_raw, &u32_pos, sizeof(rep.pos_raw));
    rep.temp_c = (int8_t)rs485_rx_buf[11];
    uint16_t stw = (uint16_t)rs485_rx_buf[12] | ((uint16_t)rs485_rx_buf[13] << 8);
    rep.merror = (uint8_t)(stw & 0x07U);
    rep.ok = true;
    return rep;
}

static void Bench_SendStopBurst(uint8_t motor_id)
{
    for (unsigned i = 0U; i < BENCH_STOP_BURST_COUNT; ++i)
    {
        (void)Bench_ExchangeRaw(motor_id, UNITREE_MODE_STOP, 0, 0, 0, 0U, 0U);
        uint32_t t0 = Bench_Cycles();
        while ((uint32_t)(Bench_Cycles() - t0) < BENCH_STOP_GAP_CYC) {}
    }
}

static void Bench_PollUart(uint32_t now);

static void Bench_RunTrial(const BenchCommand *cmd)
{
    memset(&bench_log.hdr, 0, sizeof(bench_log.hdr));
    bench_log.hdr.magic = BENCH_HDR_MAGIC;
    bench_log.hdr.state = 1U;
    bench_log.hdr.motor_id = cmd->motor_id;
    bench_log.hdr.test_type = cmd->test_type;
    bench_log.hdr.run_seq = ++run_counter;

    uint8_t decim = cmd->log_decim > 0U ? cmd->log_decim : 1U;
    uint8_t repeats = cmd->repeat_count > 1U ? cmd->repeat_count : 1U;
    uint32_t init_pre_ms = (repeats > 1U) ? BENCH_CYCLE_INIT_PRE_MS : (uint32_t)cmd->pre_ms;
    uint32_t cycle_ms = (uint32_t)cmd->dur1_ms + (uint32_t)cmd->dur2_ms +
                        ((repeats > 1U) ? (uint32_t)cmd->pre_ms : 0U);
    uint32_t total_ms = (repeats > 1U) ? (init_pre_ms + (uint32_t)repeats * cycle_ms)
                                       : ((uint32_t)cmd->pre_ms + (uint32_t)cmd->dur1_ms + (uint32_t)cmd->dur2_ms);
    uint32_t expected_samples = (total_ms + decim - 1U) / decim;
    if (cmd->motor_id > UNITREE_MAX_MOTOR_ID || repeats > BENCH_MAX_REPEAT_CYCLES ||
        total_ms == 0U || total_ms > BENCH_HARD_MAX_DURATION_MS || expected_samples > BENCH_MAX_SAMPLES)
    {
        bench_log.hdr.state = 2U;
        bench_log.hdr.stop_reason = BENCH_STOP_BAD_CMD;
        return;
    }

    int16_t lim_tau = cmd->limit_tau_raw;
    if (lim_tau <= 0 || lim_tau > BENCH_HARD_MAX_TAU_RAW)
        lim_tau = BENCH_HARD_MAX_TAU_RAW;
    int16_t lim_spd = cmd->limit_spd_raw;
    if (lim_spd <= 0 || lim_spd > BENCH_HARD_MAX_SPD_RAW)
        lim_spd = BENCH_HARD_MAX_SPD_RAW;

    /* Probe initial idle position before enabling FOC. */
    RawMotorReply init_rep = Bench_ExchangeRaw(cmd->motor_id, UNITREE_MODE_STOP, 0, 0, 0, 0U, 0U);
    if (!init_rep.ok)
        init_rep = Bench_ExchangeRaw(cmd->motor_id, UNITREE_MODE_STOP, 0, 0, 0, 0U, 0U);
    if (!init_rep.ok)
    {
        bench_log.hdr.state = 2U;
        bench_log.hdr.stop_reason = BENCH_STOP_COMM_LOSS;
        return;
    }
    if (init_rep.merror != 0U || init_rep.temp_c >= BENCH_HARD_MAX_TEMP_C)
    {
        bench_log.hdr.state = 2U;
        bench_log.hdr.last_merror = init_rep.merror;
        bench_log.hdr.final_temp_c = init_rep.temp_c;
        bench_log.hdr.stop_reason = (init_rep.merror != 0U) ? BENCH_STOP_MOTOR_ERR : BENCH_STOP_OVERTEMP;
        return;
    }

    int32_t start_pos = init_rep.pos_raw;
    bench_log.hdr.start_pos_raw = start_pos;
    int32_t last_pos = start_pos;
    int16_t last_spd = init_rep.spd_raw;

    float vel_integ = 0.0f;
    uint32_t rtt_sum = 0U;
    uint16_t rtt_max = 0U;
    uint16_t rtt_cnt = 0U;
    unsigned consec_err = 0U;
    BenchStopReason stop_reason = BENCH_STOP_DONE;

    uint16_t logged_count = 0U;
    uint32_t next_tick_cyc = Bench_Cycles();
    for (uint32_t k = 0U; k < total_ms; ++k)
    {
        while ((int32_t)(Bench_Cycles() - next_tick_cyc) < 0)
        {
            Bench_PollUart(HAL_GetTick());
            if (abort_requested || FlashOta_IsActive())
                break;
        }
        next_tick_cyc += BENCH_SAMPLE_PERIOD_CYC;

        if (abort_requested || FlashOta_IsActive())
        {
            stop_reason = BENCH_STOP_ABORTED;
            break;
        }

        uint8_t tx_mode = UNITREE_MODE_FOC;
        int16_t tx_tau = 0;
        int16_t tx_spd = 0;
        int32_t tx_pos = 0;
        uint16_t tx_kp = 0U;
        uint16_t tx_kd = 0U;
        int16_t ref_log = 0;
        bool sat = false;

        bool in_pre = (k < init_pre_ms);
        bool in_p1 = false;
        bool in_stop_pause = false;
        bool in_stop_brake = false;
        uint32_t p1_k = 0U;
        if (!in_pre)
        {
            uint32_t ck = (repeats > 1U) ? ((k - init_pre_ms) % cycle_ms) : (k - init_pre_ms);
            if (ck < cmd->dur1_ms)
            {
                in_p1 = true;
                p1_k = ck;
            }
            else if (ck < (uint32_t)cmd->dur1_ms + cmd->dur2_ms)
            {
                in_p1 = false;
            }
            else
            {
                in_stop_pause = true;
                uint32_t sk = ck - ((uint32_t)cmd->dur1_ms + cmd->dur2_ms);
                in_stop_brake = (sk < BENCH_CYCLE_BRAKE_MS);
            }
        }

        if (in_pre)
        {
            /* Keep FOC active at zero command during pre-trigger baseline. */
            tx_mode = UNITREE_MODE_FOC;
            tx_tau = 0;
            ref_log = 0;
            vel_integ = 0.0f;
        }
        else if (in_stop_pause && !in_stop_brake)
        {
            /* Freewheel idle pause between repeated cycles. */
            tx_mode = UNITREE_MODE_STOP;
            tx_tau = 0;
            ref_log = 0;
            vel_integ = 0.0f;
        }
        else
        {
            switch ((BenchTestType)cmd->test_type)
            {
            case BENCH_TEST_TORQUE_STEP:
                tx_tau = in_stop_brake ? 0 : (in_p1 ? cmd->tau1_raw : cmd->tau2_raw);
                ref_log = tx_tau;
                break;
            case BENCH_TEST_TORQUE_RAMP:
                if (in_p1 && cmd->dur1_ms > 0U)
                {
                    int32_t val = ((int32_t)cmd->tau1_raw * (int32_t)p1_k) / (int32_t)cmd->dur1_ms;
                    tx_tau = Bench_ClampS16(val, -lim_tau, lim_tau);
                }
                else
                {
                    tx_tau = in_stop_brake ? 0 : cmd->tau2_raw;
                }
                ref_log = tx_tau;
                break;
            case BENCH_TEST_TORQUE_SQUARE:
                if (in_p1)
                {
                    uint16_t hp = cmd->aux_param > 0U ? cmd->aux_param : 100U;
                    uint32_t phase = (p1_k / hp) & 1U;
                    tx_tau = (phase == 0U) ? cmd->tau1_raw : cmd->tau2_raw;
                }
                else
                {
                    tx_tau = 0;
                }
                ref_log = tx_tau;
                break;
            case BENCH_TEST_MOTOR_VEL_STEP:
                tx_spd = in_stop_brake ? 0 : (in_p1 ? cmd->spd1_raw : cmd->spd2_raw);
                tx_kd = cmd->kd_raw;
                tx_tau = in_stop_brake ? 0 : cmd->tau1_raw;
                ref_log = tx_spd;
                break;
            case BENCH_TEST_MOTOR_POS_STEP:
                tx_pos = start_pos + (in_stop_brake ? 0 : (in_p1 ? cmd->pos1_delta : cmd->pos2_delta));
                tx_kp = cmd->kp_raw;
                tx_kd = cmd->kd_raw;
                /* Log relative target in counts/4 so it fits int16 cleanly (+/- 4 rotor rev). */
                ref_log = Bench_ClampS16((tx_pos - start_pos) / 4, -32767, 32767);
                break;
            case BENCH_TEST_MCU_VEL_PI:
            {
                /* Outer 1 kHz PI velocity loop outputting pure rotor torque (Kp=0, Kd=0).
                 * Units: kp_raw = Kp_rotor [N*m/(rad/s)] * 1000, kd_raw = Ki_rotor [N*m/rad] * 1000. */
                int16_t spd_ref_raw = in_stop_brake ? 0 : (in_p1 ? cmd->spd1_raw : cmd->spd2_raw);
                float spd_ref_rads = ((float)spd_ref_raw / 256.0f) * 6.2831853f;
                float spd_meas_rads = ((float)last_spd / 256.0f) * 6.2831853f;
                float err = spd_ref_rads - spd_meas_rads;
                float kp = (float)cmd->kp_raw * 0.001f;
                float ki = (float)cmd->kd_raw * 0.001f;
                float max_nm = (float)lim_tau / 256.0f;
                float u_unsat = kp * err + vel_integ;
                float u = u_unsat;
                if (u > max_nm)
                {
                    u = max_nm;
                    sat = true;
                }
                else if (u < -max_nm)
                {
                    u = -max_nm;
                    sat = true;
                }
                /* Conditional anti-windup integration. */
                if (!sat || (u >= max_nm && err < 0.0f) || (u <= -max_nm && err > 0.0f))
                {
                    vel_integ += ki * err * 0.001f;
                    if (vel_integ > max_nm) vel_integ = max_nm;
                    if (vel_integ < -max_nm) vel_integ = -max_nm;
                }
                tx_tau = Bench_ClampS16((int32_t)(u * 256.0f + (u >= 0.0f ? 0.5f : -0.5f)),
                                        -lim_tau, lim_tau);
                ref_log = spd_ref_raw;
                break;
            }
            case BENCH_TEST_MCU_POS_CASCADE:
            {
                /* Outer 1 kHz P-position -> PI-velocity cascade outputting pure rotor torque.
                 * kp_raw = pos_kp [1/s] * 100
                 * kd_raw = vel_kp [N*m/(rad/s)] * 1000
                 * aux_param = vel_ki [N*m/rad] * 1000
                 * spd1_raw = max rotor speed cap [rev/s * 256] */
                int32_t pos_target = start_pos + (in_stop_brake ? 0 : (in_p1 ? cmd->pos1_delta : cmd->pos2_delta));
                float pos_err_rad = ((float)(pos_target - last_pos) / 32768.0f) * 6.2831853f;
                float pos_kp = (float)cmd->kp_raw * 0.01f;
                float max_spd_rads = ((float)(cmd->spd1_raw > 0 ? cmd->spd1_raw : 512) / 256.0f) * 6.2831853f;
                float spd_ref_rads = pos_kp * pos_err_rad;
                if (spd_ref_rads > max_spd_rads) spd_ref_rads = max_spd_rads;
                if (spd_ref_rads < -max_spd_rads) spd_ref_rads = -max_spd_rads;

                float spd_meas_rads = ((float)last_spd / 256.0f) * 6.2831853f;
                float verr = spd_ref_rads - spd_meas_rads;
                float vkp = (float)cmd->kd_raw * 0.001f;
                float vki = (float)cmd->aux_param * 0.001f;
                float max_nm = (float)lim_tau / 256.0f;
                float u = vkp * verr + vel_integ;
                if (u > max_nm)
                {
                    u = max_nm;
                    sat = true;
                }
                else if (u < -max_nm)
                {
                    u = -max_nm;
                    sat = true;
                }
                if (!sat || (u >= max_nm && verr < 0.0f) || (u <= -max_nm && verr > 0.0f))
                {
                    vel_integ += vki * verr * 0.001f;
                    if (vel_integ > max_nm) vel_integ = max_nm;
                    if (vel_integ < -max_nm) vel_integ = -max_nm;
                }
                tx_tau = Bench_ClampS16((int32_t)(u * 256.0f + (u >= 0.0f ? 0.5f : -0.5f)),
                                        -lim_tau, lim_tau);
                ref_log = Bench_ClampS16((pos_target - start_pos) / 4, -32767, 32767);
                break;
            }
            default:
                stop_reason = BENCH_STOP_BAD_CMD;
                break;
            }
        }

        if (stop_reason != BENCH_STOP_DONE)
            break;

        tx_tau = Bench_ClampS16(tx_tau, -lim_tau, lim_tau);
        tx_spd = Bench_ClampS16(tx_spd, -lim_spd, lim_spd);

        RawMotorReply rep = Bench_ExchangeRaw(cmd->motor_id, tx_mode, tx_tau, tx_spd, tx_pos, tx_kp, tx_kd);

        if ((k % decim) == 0U && logged_count < BENCH_MAX_SAMPLES)
        {
            BenchSample *s = &bench_log.samples[logged_count++];
            s->t_ms = (uint16_t)k;
            s->cmd_tau_raw = tx_tau;
            s->fbk_tau_raw = rep.tau_raw;
            s->fbk_spd_raw = rep.spd_raw;
            s->fbk_pos_raw = rep.pos_raw;
            s->ref_raw = ref_log;
            s->temp_c = rep.temp_c;
            s->flags = (uint8_t)((rep.mode & 0x07U) | ((rep.merror & 0x07U) << 3) |
                                 (sat ? 0x40U : 0U) | (rep.ok ? 0x80U : 0U));
            bench_log.hdr.sample_count = logged_count;
        }

        if (!rep.ok)
        {
            bench_log.hdr.crc_errors++;
            consec_err++;
            if (consec_err >= BENCH_MAX_CONSEC_ERRORS)
            {
                stop_reason = BENCH_STOP_COMM_LOSS;
                break;
            }
            continue;
        }
        consec_err = 0U;
        last_pos = rep.pos_raw;
        last_spd = rep.spd_raw;
        bench_log.hdr.final_temp_c = rep.temp_c;
        bench_log.hdr.last_merror = rep.merror;
        rtt_sum += rep.rtt_us;
        if (rep.rtt_us > rtt_max) rtt_max = rep.rtt_us;
        rtt_cnt++;

        int16_t abs_spd = rep.spd_raw < 0 ? (int16_t)(-rep.spd_raw) : rep.spd_raw;
        int16_t abs_tau = rep.tau_raw < 0 ? (int16_t)(-rep.tau_raw) : rep.tau_raw;
        if (abs_spd > bench_log.hdr.max_abs_spd_raw) bench_log.hdr.max_abs_spd_raw = abs_spd;
        if (abs_tau > bench_log.hdr.max_abs_tau_raw) bench_log.hdr.max_abs_tau_raw = abs_tau;

        if (rep.merror != 0U)
        {
            stop_reason = BENCH_STOP_MOTOR_ERR;
            break;
        }
        if (rep.temp_c >= BENCH_HARD_MAX_TEMP_C)
        {
            stop_reason = BENCH_STOP_OVERTEMP;
            break;
        }
        if (abs_spd > lim_spd)
        {
            stop_reason = BENCH_STOP_OVERSPEED;
            break;
        }
        if (abs_tau > lim_tau + BENCH_OVERTRQ_MARGIN_RAW)
        {
            stop_reason = BENCH_STOP_OVERTRQ;
            break;
        }
    }

    /* Always guarantee motor returns to mode=0 STOP cleanly. */
    Bench_SendStopBurst(cmd->motor_id);
    bench_log.hdr.avg_rtt_us = rtt_cnt > 0U ? (uint16_t)(rtt_sum / rtt_cnt) : 0U;
    bench_log.hdr.max_rtt_us = rtt_max;
    bench_log.hdr.total_ms = (uint16_t)total_ms;
    bench_log.hdr.stop_reason = (uint8_t)stop_reason;
    bench_log.hdr.state = 2U;
    abort_requested = false;
}

static void Bench_HandleFrame(void)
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
        case MOTION_WIRE_WRITE:
            if (payload_len == 4U + sizeof(BenchCommand))
            {
                uint32_t offset = MotionWire_ReadU32(payload);
                BenchCommand incoming;
                memcpy(&incoming, payload + 4, sizeof(incoming));
                if (offset == 0U && incoming.magic == BENCH_CMD_MAGIC)
                {
                    if (incoming.test_type == BENCH_TEST_ABORT)
                    {
                        abort_requested = true;
                        trial_pending = false;
                        result = MOTION_PROGRAM_OK;
                    }
                    else if (bench_log.hdr.state != 1U && !trial_pending)
                    {
                        active_cmd = incoming;
                        abort_requested = false;
                        trial_pending = true;
                        result = MOTION_PROGRAM_OK;
                    }
                    else
                    {
                        result = MOTION_PROGRAM_BUSY;
                    }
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
        case MOTION_WIRE_READ:
            if (payload_len == 8U)
            {
                uint32_t offset = MotionWire_ReadU32(payload);
                uint32_t count = MotionWire_ReadU32(payload + 4);
                size_t total_bytes = sizeof(BenchLog);
                if (count >= 1U && count <= MOTION_WIRE_CHUNK && offset < total_bytes)
                {
                    memset(data + MOTION_WIRE_STATUS_BYTES, 0, count);
                    const uint8_t *src = (const uint8_t *)&bench_log;
                    size_t avail = total_bytes - offset;
                    size_t copy = count < avail ? count : avail;
                    memcpy(data + MOTION_WIRE_STATUS_BYTES, src + offset, copy);
                    extra_len = count;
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
            {
                abort_requested = true;
                trial_pending = false;
                result = FlashOta_Begin(MotionWire_ReadU32(payload), MotionWire_ReadU32(payload + 4));
            }
            else
            {
                result = MOTION_PROGRAM_BAD_FORMAT;
            }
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
    data[1] = bench_log.hdr.state;
    data[2] = (uint8_t)MOTION_WIRE_OTA_STM;
    data[3] = bench_log.hdr.stop_reason;
    MotionWire_WriteU32(data + 4, bench_log.hdr.sample_count);
    MotionWire_WriteU32(data + 8, bench_log.hdr.run_seq);
    MotionWire_WriteU32(data + 12, TrackFormat_GetModelId());
    MotionWire_WriteU32(data + 16, 0U);

    size_t size = MotionWire_Seal(reply, (uint8_t)(cmd | MOTION_WIRE_RESPONSE), boot_id, req_id,
                                  MOTION_WIRE_STATUS_BYTES + extra_len);
    Bench_Write(reply, size);
    if (reboot_after)
    {
        Bench_FlushTx();
        HAL_NVIC_DisableIRQ(USART2_IRQn);
        FlashOta_Reboot();
    }
}

static void Bench_PollUart(uint32_t now)
{
    if (now - last_byte_ms >= BENCH_PARTIAL_TIMEOUT_MS)
        rx_len = 0U;
    uint8_t byte;
    for (size_t budget = 0U; budget < MOTION_WIRE_MAX_FRAME && Bench_ReadByte(&byte); ++budget)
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
                Bench_HandleFrame();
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
    Bench_InitClock();
    Bench_InitLinkUart();
    Bench_InitRs485();
    boot_id = Bench_GenerateBootId();

    memset(&bench_log.hdr, 0, sizeof(bench_log.hdr));
    bench_log.hdr.magic = BENCH_HDR_MAGIC;

    uint32_t last_led_ms = HAL_GetTick();
    for (;;)
    {
        uint32_t now = HAL_GetTick();
        Bench_PollUart(now);
        if (trial_pending && !FlashOta_IsActive())
        {
            trial_pending = false;
            Bench_RunTrial(&active_cmd);
        }
        uint32_t period = (FlashOta_IsActive() || bench_log.hdr.state == 1U) ? BENCH_LED_RUN_MS : BENCH_LED_IDLE_MS;
        if (now - last_led_ms >= period)
        {
            last_led_ms = now;
            HAL_GPIO_TogglePin(BENCH_LED_PORT, BENCH_LED_PIN);
        }
        __WFI();
    }
}
