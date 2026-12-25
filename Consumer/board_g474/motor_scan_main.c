#include "flash_ota.h"
#include "motion_wire.h"
#include "stm32g4xx_hal.h"
#include "track_format.h"
#include "unitree_protocol.h"

#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Arm-R9F Stage-1 STRICTLY READ-ONLY dual-bus motor inspection application.
 * Linked at FLASH_OTA_APP_ADDR (0x08008000); supports wireless OTA restore.
 *
 * SAFETY GUARANTEE:
 *   - RS-485 (USART3, 4 Mbit/s 8N1, PB10/PB11/PB14): ONLY sends UNITREE_CMD_IDLE
 *     (mode = 0 STOP, tau=0, spd=0, pos=0, kp=0, kd=0). Zero actuation code exists.
 *   - CAN (FDCAN1, Classic CAN 2.0B Extended 1 Mbit/s, PA11/PA12): ONLY sends
 *     CyberGear Type 0 (Get Device ID) and Type 17 (0x11 Read RAM Parameter).
 *     Zero enable, zero parameter write, zero motion frames exist. */

#define SCAN_LINK_UART USART2
#define SCAN_LINK_BAUD 115200U
#define SCAN_RING_BYTES 1024U
#define SCAN_RING_MASK (SCAN_RING_BYTES - 1U)
#define SCAN_RNG_TIMEOUT_MS 10U
#define SCAN_TX_FLUSH_TIMEOUT_MS 120U
#define SCAN_PARTIAL_TIMEOUT_MS 100U
#define SCAN_FALLBACK_BOOT_ID 0x5CA10001UL
#define SCAN_SYSCLK_MHZ 120U

#define SCAN_LED_PORT GPIOB
#define SCAN_LED_PIN GPIO_PIN_5
#define SCAN_LED_BLINK_MS 300U
#define SCAN_LED_OTA_MS 50U

#define SCAN_RS485_UART USART3
#define SCAN_RS485_BAUD 4000000U
#define SCAN_RS485_DE_ASSERT 4U
#define SCAN_RS485_DE_DEASSERT 2U
#define SCAN_RS485_DMA_RX DMA1_Channel1
#define SCAN_RS485_DMA_TX DMA1_Channel2
#define SCAN_RS485_DMAMUX_RX DMAMUX1_Channel0
#define SCAN_RS485_DMAMUX_TX DMAMUX1_Channel1
#define SCAN_RS485_REQ_RX 28U
#define SCAN_RS485_REQ_TX 29U
#define SCAN_RS485_RX_CAP 32U
#define SCAN_RS485_REPLY_WAIT_US 2500U
#define SCAN_RS485_POLL_REPEAT 20U

#define SCAN_CG_TYPE_UID 0x00U
#define SCAN_CG_TYPE_READ 0x11U
#define SCAN_CG_HOST_MAIN 0x00U
#define SCAN_CG_HOST_ALT 0x7FU
#define SCAN_CG_REPLY_WAIT_MS 6U
#define SCAN_CG_POLL_REPEAT 10U

#define SCAN_REPORT_CAP 2048U
#define SCAN_TRIGGER_RESCAN_OFFSET 0xFFFF0000UL

static uint8_t rx_ring[SCAN_RING_BYTES];
static uint8_t tx_ring[SCAN_RING_BYTES];
static volatile unsigned rx_in, rx_out, tx_in, tx_out;
static uint8_t rx_frame[MOTION_WIRE_MAX_FRAME];
static size_t rx_len;
static uint32_t last_byte_ms;
static uint32_t boot_id;

static FDCAN_HandleTypeDef can_bus;
static bool can_ready;
static bool rs485_ready;
static uint8_t rs485_tx_buf[UNITREE_CMD_BYTES];
static uint8_t rs485_rx_buf[SCAN_RS485_RX_CAP];

static char report_buf[SCAN_REPORT_CAP];
static size_t report_len;
static bool scan_done;
static bool rescan_requested;

void SysTick_Handler(void)
{
    HAL_IncTick();
}

static void Scan_InitClock(void)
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

static uint32_t Scan_Micros(void)
{
    return DWT->CYCCNT / SCAN_SYSCLK_MHZ;
}

static uint32_t Scan_GenerateBootId(void)
{
    __HAL_RCC_RNG_CONFIG(RCC_RNGCLKSOURCE_HSI48);
    __HAL_RCC_RNG_CLK_ENABLE();
    RNG->CR = RNG_CR_RNGEN;
    uint32_t prev = 0U, res = 0U, start = HAL_GetTick();
    while (HAL_GetTick() - start < SCAN_RNG_TIMEOUT_MS)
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
    return res != 0U ? res : SCAN_FALLBACK_BOOT_ID;
}

static void Scan_Append(const char *fmt, ...)
{
    if (report_len + 1U >= SCAN_REPORT_CAP)
    {
        return;
    }
    va_list args;
    va_start(args, fmt);
    int n = vsnprintf(report_buf + report_len, SCAN_REPORT_CAP - report_len, fmt, args);
    va_end(args);
    if (n > 0)
    {
        size_t avail = SCAN_REPORT_CAP - 1U - report_len;
        report_len += ((size_t)n < avail) ? (size_t)n : avail;
    }
}

static void Scan_InitLinkUart(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_USART2_CONFIG(RCC_USART2CLKSOURCE_PCLK1);
    __HAL_RCC_USART2_CLK_ENABLE();

    GPIO_InitTypeDef led = {.Pin = SCAN_LED_PIN,
                            .Mode = GPIO_MODE_OUTPUT_PP,
                            .Pull = GPIO_NOPULL,
                            .Speed = GPIO_SPEED_FREQ_LOW};
    HAL_GPIO_Init(SCAN_LED_PORT, &led);
    HAL_GPIO_WritePin(SCAN_LED_PORT, SCAN_LED_PIN, GPIO_PIN_SET);

    GPIO_InitTypeDef pins = {.Pin = GPIO_PIN_2 | GPIO_PIN_3,
                             .Mode = GPIO_MODE_AF_PP,
                             .Pull = GPIO_PULLUP,
                             .Speed = GPIO_SPEED_FREQ_HIGH,
                             .Alternate = GPIO_AF7_USART2};
    HAL_GPIO_Init(GPIOA, &pins);
    SCAN_LINK_UART->CR1 = 0U;
    SCAN_LINK_UART->BRR = (HAL_RCC_GetPCLK1Freq() + SCAN_LINK_BAUD / 2U) / SCAN_LINK_BAUD;
    SCAN_LINK_UART->CR3 = USART_CR3_EIE;
    SCAN_LINK_UART->CR1 = USART_CR1_RXNEIE | USART_CR1_TE | USART_CR1_RE | USART_CR1_UE;
    HAL_NVIC_SetPriority(USART2_IRQn, 4, 0);
    HAL_NVIC_EnableIRQ(USART2_IRQn);
}

void USART2_IRQHandler(void)
{
    uint32_t status = SCAN_LINK_UART->ISR;
    const uint32_t errors = USART_ISR_ORE | USART_ISR_FE | USART_ISR_NE | USART_ISR_PE;
    if ((status & errors) != 0U)
        SCAN_LINK_UART->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF | USART_ICR_PECF;
    if ((status & USART_ISR_RXNE) != 0U)
    {
        uint8_t byte = (uint8_t)SCAN_LINK_UART->RDR;
        unsigned next = (rx_in + 1U) & SCAN_RING_MASK;
        if (next != rx_out && (status & errors) == 0U)
        {
            rx_ring[rx_in] = byte;
            __DMB();
            rx_in = next;
        }
    }
    if ((status & USART_ISR_TXE) != 0U && (SCAN_LINK_UART->CR1 & USART_CR1_TXEIE) != 0U)
    {
        if (tx_out != tx_in)
        {
            SCAN_LINK_UART->TDR = tx_ring[tx_out];
            tx_out = (tx_out + 1U) & SCAN_RING_MASK;
        }
        else
        {
            CLEAR_BIT(SCAN_LINK_UART->CR1, USART_CR1_TXEIE);
        }
    }
}

static bool Scan_ReadByte(uint8_t *byte)
{
    if (rx_in == rx_out)
        return false;
    __DMB();
    *byte = rx_ring[rx_out];
    rx_out = (rx_out + 1U) & SCAN_RING_MASK;
    return true;
}

static void Scan_Write(const uint8_t *data, size_t count)
{
    if (data == NULL || count == 0U || count >= SCAN_RING_BYTES)
        return;
    unsigned head = tx_in;
    if (count > ((tx_out - head - 1U) & SCAN_RING_MASK))
        return;
    for (size_t i = 0U; i < count; ++i)
    {
        tx_ring[head] = data[i];
        head = (head + 1U) & SCAN_RING_MASK;
    }
    __DMB();
    tx_in = head;
    SET_BIT(SCAN_LINK_UART->CR1, USART_CR1_TXEIE);
}

static void Scan_FlushTx(void)
{
    uint32_t start = HAL_GetTick();
    while ((tx_out != tx_in || (SCAN_LINK_UART->ISR & USART_ISR_TC) == 0U) &&
           HAL_GetTick() - start < SCAN_TX_FLUSH_TIMEOUT_MS)
    {
    }
}

/* ==================== RS-485 Passive Unitree GO-M8010-6 Scanner ==================== */

static bool Scan_InitRs485(void)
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

    SCAN_RS485_DMA_RX->CCR = 0U;
    SCAN_RS485_DMA_TX->CCR = 0U;
    DMA1->IFCR = DMA_IFCR_CGIF1 | DMA_IFCR_CGIF2;

    SCAN_RS485_UART->CR1 = 0U;
    SCAN_RS485_UART->CR2 = 0U;
    SCAN_RS485_UART->CR3 = 0U;
    uint32_t brr = (HAL_RCC_GetSysClockFreq() + SCAN_RS485_BAUD / 2U) / SCAN_RS485_BAUD;
    if (brr < 16U)
        return false;
    SCAN_RS485_UART->BRR = brr;
    SCAN_RS485_UART->CR3 = USART_CR3_DEM;
    SCAN_RS485_UART->CR1 = ((SCAN_RS485_DE_ASSERT << USART_CR1_DEAT_Pos) & USART_CR1_DEAT_Msk) |
                           ((SCAN_RS485_DE_DEASSERT << USART_CR1_DEDT_Pos) & USART_CR1_DEDT_Msk);
    SCAN_RS485_UART->CR1 |= USART_CR1_TE | USART_CR1_RE | USART_CR1_UE;

    SCAN_RS485_DMAMUX_RX->CCR = SCAN_RS485_REQ_RX;
    SCAN_RS485_DMAMUX_TX->CCR = SCAN_RS485_REQ_TX;
    SCAN_RS485_DMA_RX->CPAR = (uint32_t)&SCAN_RS485_UART->RDR;
    SCAN_RS485_DMA_RX->CMAR = (uint32_t)rs485_rx_buf;
    SCAN_RS485_DMA_TX->CPAR = (uint32_t)&SCAN_RS485_UART->TDR;
    SCAN_RS485_DMA_TX->CMAR = (uint32_t)rs485_tx_buf;
    return true;
}

static size_t Scan_Rs485ExchangeIdle(uint8_t motor_id, uint8_t out_rx[SCAN_RS485_RX_CAP],
                                     uint32_t *latency_us, uint32_t *isr_err)
{
    SCAN_RS485_DMA_RX->CCR &= ~DMA_CCR_EN;
    SCAN_RS485_DMA_TX->CCR &= ~DMA_CCR_EN;
    SCAN_RS485_UART->CR3 &= ~(USART_CR3_DMAR | USART_CR3_DMAT);
    DMA1->IFCR = DMA_IFCR_CGIF1 | DMA_IFCR_CGIF2;
    SCAN_RS485_UART->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF | USART_ICR_PECF | USART_ICR_TCCF;
    while ((SCAN_RS485_UART->ISR & USART_ISR_RXNE) != 0U)
        (void)SCAN_RS485_UART->RDR;

    /* STRICTLY READ-ONLY: UNITREE_CMD_IDLE -> mode 0 (STOP), zero torque/kp/kd. */
    (void)Unitree_EncodeCommand(rs485_tx_buf, motor_id, UNITREE_CMD_IDLE, 0);
    memset(rs485_rx_buf, 0, sizeof(rs485_rx_buf));
    __DMB();

    SCAN_RS485_DMA_RX->CNDTR = SCAN_RS485_RX_CAP;
    SCAN_RS485_DMA_RX->CCR = DMA_CCR_MINC | DMA_CCR_PL_1 | DMA_CCR_EN;
    SCAN_RS485_UART->CR3 |= USART_CR3_DMAR;

    uint32_t t0 = Scan_Micros();
    SCAN_RS485_DMA_TX->CNDTR = UNITREE_CMD_BYTES;
    SCAN_RS485_DMA_TX->CCR = DMA_CCR_MINC | DMA_CCR_DIR | DMA_CCR_PL_0 | DMA_CCR_EN;
    SCAN_RS485_UART->CR3 |= USART_CR3_DMAT;

    size_t got = 0U;
    uint32_t err_seen = 0U;
    uint32_t done_us = 0U;
    while ((uint32_t)(Scan_Micros() - t0) < SCAN_RS485_REPLY_WAIT_US)
    {
        uint32_t isr = SCAN_RS485_UART->ISR;
        uint32_t err = isr & (USART_ISR_ORE | USART_ISR_FE | USART_ISR_NE | USART_ISR_PE);
        if (err != 0U)
        {
            err_seen |= err;
            SCAN_RS485_UART->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF | USART_ICR_PECF;
        }
        got = SCAN_RS485_RX_CAP - (size_t)SCAN_RS485_DMA_RX->CNDTR;
        if (got >= UNITREE_FBK_BYTES)
        {
            done_us = (uint32_t)(Scan_Micros() - t0);
            break;
        }
    }
    uint32_t tx_rem = SCAN_RS485_DMA_TX->CNDTR;
    uint32_t isr_end = SCAN_RS485_UART->ISR;
    SCAN_RS485_DMA_RX->CCR &= ~DMA_CCR_EN;
    SCAN_RS485_DMA_TX->CCR &= ~DMA_CCR_EN;
    SCAN_RS485_UART->CR3 &= ~(USART_CR3_DMAR | USART_CR3_DMAT);

    if (out_rx != NULL && got > 0U)
        memcpy(out_rx, rs485_rx_buf, got);
    if (latency_us != NULL)
        *latency_us = done_us;
    if (isr_err != NULL)
        *isr_err = err_seen | (tx_rem << 16) | ((isr_end & USART_ISR_TC) ? 0x80000000UL : 0UL);
    return got;
}

static int Scan_FindUnitreeHeader(const uint8_t *buf, size_t len)
{
    for (size_t i = 0U; i + UNITREE_FBK_BYTES <= len; ++i)
    {
        if (buf[i] == UNITREE_FBK_HEAD0 && buf[i + 1U] == UNITREE_FBK_HEAD1)
            return (int)i;
    }
    return -1;
}

static void Scan_RunRs485(void)
{
    Scan_Append("RS485 init=%u baud=%lu brr=%lu isr0=0x%lx pb11=%u\n", rs485_ready ? 1U : 0U,
                (unsigned long)SCAN_RS485_BAUD, (unsigned long)SCAN_RS485_UART->BRR,
                (unsigned long)SCAN_RS485_UART->ISR,
                (GPIOB->IDR & GPIO_PIN_11) ? 1U : 0U);
    if (!rs485_ready)
        return;

    unsigned found = 0U;
    size_t max_raw_any = 0U;
    uint8_t sample_raw[SCAN_RS485_RX_CAP];
    uint32_t sample_err = 0U;
    uint8_t sample_id = 0U;
    uint32_t id0_err = 0U;

    for (uint8_t id = 0U; id <= UNITREE_MAX_MOTOR_ID; ++id)
    {
        uint8_t rx[SCAN_RS485_RX_CAP];
        uint32_t lat = 0U, err = 0U;
        size_t got = 0U;
        for (unsigned attempt = 0U; attempt < 2U; ++attempt)
        {
            got = Scan_Rs485ExchangeIdle(id, rx, &lat, &err);
            if (got >= UNITREE_FBK_BYTES)
                break;
        }
        if (id == 0U)
            id0_err = err;
        if (got > max_raw_any)
        {
            max_raw_any = got;
            memcpy(sample_raw, rx, got);
            sample_err = err;
            sample_id = id;
        }
        if (got < UNITREE_FBK_BYTES)
            continue;

        int hdr = Scan_FindUnitreeHeader(rx, got);
        if (hdr < 0)
            continue;

        const uint8_t *f = rx + hdr;
        uint16_t calc_crc = Unitree_CrcCcitt(0U, f, UNITREE_FBK_BYTES - 2U);
        uint16_t wire_crc = (uint16_t)f[14] | ((uint16_t)f[15] << 8);
        bool crc_ok = (calc_crc == wire_crc);
        uint8_t reply_id = f[2] & 0x0FU;
        uint8_t reply_mode = (f[2] >> 4) & 0x07U;
        int16_t tau_raw = (int16_t)((uint16_t)f[3] | ((uint16_t)f[4] << 8));
        int16_t spd_raw = (int16_t)((uint16_t)f[5] | ((uint16_t)f[6] << 8));
        int32_t pos_raw = (int32_t)((uint32_t)f[7] | ((uint32_t)f[8] << 8) |
                                    ((uint32_t)f[9] << 16) | ((uint32_t)f[10] << 24));
        int8_t temp_c = (int8_t)f[11];
        uint16_t stw = (uint16_t)f[12] | ((uint16_t)f[13] << 8);
        uint8_t merr = stw & 0x07U;
        uint16_t fforce = (stw >> 3) & 0x0FFFU;

        /* Stability poll (20x read-only IDLE frames) to measure latency & static encoder noise. */
        unsigned ok_cnt = 0U, crc_bad = 0U;
        uint32_t lat_sum = 0U, lat_max = 0U;
        int32_t pos_min = pos_raw, pos_max = pos_raw;
        for (unsigned k = 0U; k < SCAN_RS485_POLL_REPEAT; ++k)
        {
            uint8_t prx[SCAN_RS485_RX_CAP];
            uint32_t plat = 0U, perr = 0U;
            size_t pgot = Scan_Rs485ExchangeIdle(id, prx, &plat, &perr);
            int phdr = Scan_FindUnitreeHeader(prx, pgot);
            if (phdr >= 0)
            {
                const uint8_t *pf = prx + phdr;
                uint16_t pc = Unitree_CrcCcitt(0U, pf, UNITREE_FBK_BYTES - 2U);
                uint16_t pw = (uint16_t)pf[14] | ((uint16_t)pf[15] << 8);
                if (pc == pw && (pf[2] & 0x0FU) == id)
                {
                    int32_t pp = (int32_t)((uint32_t)pf[7] | ((uint32_t)pf[8] << 8) |
                                           ((uint32_t)pf[9] << 16) | ((uint32_t)pf[10] << 24));
                    if (pp < pos_min) pos_min = pp;
                    if (pp > pos_max) pos_max = pp;
                    ok_cnt++;
                    lat_sum += plat;
                    if (plat > lat_max) lat_max = plat;
                }
                else
                {
                    crc_bad++;
                }
            }
        }

        found++;
        Scan_Append("UNITREE id=%u replyId=%u mode=%u crc=%u err=%u temp=%d tau=%d spd=%d pos=%ld "
                    "force=%u hdr=%d rx=%u isr=0x%lx poll=%u/%u crcBad=%u latAvgUs=%lu latMaxUs=%lu "
                    "posSpan=%ld raw=",
                    id, reply_id, reply_mode, crc_ok ? 1U : 0U, merr, (int)temp_c, (int)tau_raw,
                    (int)spd_raw, (long)pos_raw, (unsigned)fforce, hdr, (unsigned)got,
                    (unsigned long)err, ok_cnt, SCAN_RS485_POLL_REPEAT, crc_bad,
                    ok_cnt ? (unsigned long)(lat_sum / ok_cnt) : 0UL, (unsigned long)lat_max,
                    (long)(pos_max - pos_min));
        for (size_t b = 0U; b < UNITREE_FBK_BYTES; ++b)
            Scan_Append("%02x", f[b]);
        Scan_Append("\n");
    }

    if (found == 0U)
    {
        Scan_Append("UNITREE none maxRx=%u onId=%u id0Flag=0x%lx isr=0x%lx raw=",
                    (unsigned)max_raw_any, sample_id, (unsigned long)id0_err,
                    (unsigned long)sample_err);
        for (size_t b = 0U; b < max_raw_any && b < 20U; ++b)
            Scan_Append("%02x", sample_raw[b]);
        Scan_Append("\n");
    }
}

/* 20 us hardware transceiver loopback probe on U4 (TCAN3413):
 * PA12 (TXD) = 1 -> PA11 (RXD) must be 1 (recessive);
 * PA12 (TXD) = 0 -> PA11 (RXD) must drop to 0 (dominant loopback via CAN_H/CAN_L). */
static void Scan_CheckCanTransceiver(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_12, GPIO_PIN_SET);
    GPIO_InitTypeDef rx_pin = {.Pin = GPIO_PIN_11, .Mode = GPIO_MODE_INPUT, .Pull = GPIO_NOPULL};
    GPIO_InitTypeDef tx_pin = {.Pin = GPIO_PIN_12,
                               .Mode = GPIO_MODE_OUTPUT_PP,
                               .Pull = GPIO_NOPULL,
                               .Speed = GPIO_SPEED_FREQ_HIGH};
    HAL_GPIO_Init(GPIOA, &rx_pin);
    HAL_GPIO_Init(GPIOA, &tx_pin);

    uint32_t t0 = Scan_Micros();
    while ((uint32_t)(Scan_Micros() - t0) < 20U) {}
    uint8_t rx_when_hi = (GPIOA->IDR & GPIO_PIN_11) ? 1U : 0U;

    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_12, GPIO_PIN_RESET);
    t0 = Scan_Micros();
    while ((uint32_t)(Scan_Micros() - t0) < 20U) {}
    uint8_t rx_when_lo = (GPIOA->IDR & GPIO_PIN_11) ? 1U : 0U;
    uint8_t tx_readback_lo = (GPIOA->IDR & GPIO_PIN_12) ? 1U : 0U;

    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_12, GPIO_PIN_SET);
    t0 = Scan_Micros();
    while ((uint32_t)(Scan_Micros() - t0) < 20U) {}
    uint8_t rx_after_hi = (GPIOA->IDR & GPIO_PIN_11) ? 1U : 0U;

    Scan_Append("CAN_XCVR rxWhenTx1=%u rxWhenTx0=%u txRd0=%u rxAfter=%u\n",
                rx_when_hi, rx_when_lo, tx_readback_lo, rx_after_hi);
}

/* ==================== CAN Classic 1Mbps Passive CyberGear Scanner ==================== */

static bool Scan_InitCan(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_FDCAN_CONFIG(RCC_FDCANCLKSOURCE_PCLK1);
    __HAL_RCC_FDCAN_CLK_ENABLE();

    GPIO_InitTypeDef pins = {.Pin = GPIO_PIN_11 | GPIO_PIN_12,
                             .Mode = GPIO_MODE_AF_PP,
                             .Pull = GPIO_NOPULL,
                             .Speed = GPIO_SPEED_FREQ_VERY_HIGH,
                             .Alternate = GPIO_AF9_FDCAN1};
    HAL_GPIO_Init(GPIOA, &pins);

    can_bus.Instance = FDCAN1;
    /* 60 MHz PCLK1 / 3 / (1 + 15 + 4) = 1.000 Mbit/s, 80% sample point (Classic CAN). */
    can_bus.Init = (FDCAN_InitTypeDef){.ClockDivider = FDCAN_CLOCK_DIV1,
                                       .FrameFormat = FDCAN_FRAME_CLASSIC,
                                       .Mode = FDCAN_MODE_NORMAL,
                                       .AutoRetransmission = DISABLE,
                                       .TransmitPause = DISABLE,
                                       .ProtocolException = DISABLE,
                                       .NominalPrescaler = 3,
                                       .NominalTimeSeg1 = 15,
                                       .NominalTimeSeg2 = 4,
                                       .NominalSyncJumpWidth = 4,
                                       .DataPrescaler = 3,
                                       .DataTimeSeg1 = 15,
                                       .DataTimeSeg2 = 4,
                                       .DataSyncJumpWidth = 4,
                                       .StdFiltersNbr = 0,
                                       .ExtFiltersNbr = 0,
                                       .TxFifoQueueMode = FDCAN_TX_FIFO_OPERATION};
    if (HAL_FDCAN_Init(&can_bus) != HAL_OK ||
        HAL_FDCAN_ConfigGlobalFilter(&can_bus, FDCAN_ACCEPT_IN_RX_FIFO0, FDCAN_ACCEPT_IN_RX_FIFO0,
                                     FDCAN_REJECT_REMOTE, FDCAN_REJECT_REMOTE) != HAL_OK ||
        HAL_FDCAN_Start(&can_bus) != HAL_OK)
    {
        return false;
    }
    return true;
}

static bool Scan_CanSendExt(uint32_t ext_id, const uint8_t data[8])
{
    FDCAN_TxHeaderTypeDef hdr = {.Identifier = ext_id,
                                 .IdType = FDCAN_EXTENDED_ID,
                                 .TxFrameType = FDCAN_DATA_FRAME,
                                 .DataLength = FDCAN_DLC_BYTES_8,
                                 .ErrorStateIndicator = FDCAN_ESI_ACTIVE,
                                 .BitRateSwitch = FDCAN_BRS_OFF,
                                 .FDFormat = FDCAN_CLASSIC_CAN,
                                 .TxEventFifoControl = FDCAN_NO_TX_EVENTS,
                                 .MessageMarker = 0};
    return HAL_FDCAN_AddMessageToTxFifoQ(&can_bus, &hdr, (uint8_t *)data) == HAL_OK;
}

static void Scan_CanDrain(void)
{
    FDCAN_RxHeaderTypeDef rx_hdr;
    uint8_t rx_data[8];
    while (HAL_FDCAN_GetRxFifoFillLevel(&can_bus, FDCAN_RX_FIFO0) > 0U)
    {
        (void)HAL_FDCAN_GetRxMessage(&can_bus, FDCAN_RX_FIFO0, &rx_hdr, rx_data);
    }
}

static bool Scan_CgReadParam(uint8_t motor_id, uint8_t host_id, uint16_t index,
                             uint8_t out_val[4], uint32_t *latency_us)
{
    Scan_CanDrain();
    uint8_t req[8] = {(uint8_t)(index & 0xFFU), (uint8_t)(index >> 8), 0, 0, 0, 0, 0, 0};
    uint32_t tx_id = ((uint32_t)SCAN_CG_TYPE_READ << 24) | ((uint32_t)host_id << 8) | motor_id;
    uint32_t exp_rx_id = ((uint32_t)SCAN_CG_TYPE_READ << 24) | ((uint32_t)motor_id << 8) | host_id;
    uint32_t t0_us = Scan_Micros();
    uint32_t t0_ms = HAL_GetTick();
    if (!Scan_CanSendExt(tx_id, req))
        return false;

    while ((uint32_t)(HAL_GetTick() - t0_ms) < SCAN_CG_REPLY_WAIT_MS)
    {
        if (HAL_FDCAN_GetRxFifoFillLevel(&can_bus, FDCAN_RX_FIFO0) > 0U)
        {
            FDCAN_RxHeaderTypeDef rx_hdr;
            uint8_t rx_data[8];
            if (HAL_FDCAN_GetRxMessage(&can_bus, FDCAN_RX_FIFO0, &rx_hdr, rx_data) == HAL_OK)
            {
                if (rx_hdr.IdType == FDCAN_EXTENDED_ID && rx_hdr.Identifier == exp_rx_id &&
                    rx_data[0] == req[0] && rx_data[1] == req[1] &&
                    rx_data[2] == 0U && rx_data[3] == 0U)
                {
                    if (out_val != NULL)
                        memcpy(out_val, rx_data + 4, 4U);
                    if (latency_us != NULL)
                        *latency_us = (uint32_t)(Scan_Micros() - t0_us);
                    return true;
                }
            }
        }
    }
    return false;
}

static bool Scan_CgReadUid(uint8_t motor_id, uint8_t host_id, uint8_t out_uid[8])
{
    Scan_CanDrain();
    uint8_t req[8] = {0};
    uint32_t tx_id = ((uint32_t)SCAN_CG_TYPE_UID << 24) | ((uint32_t)host_id << 8) | motor_id;
    uint32_t t0_ms = HAL_GetTick();
    if (!Scan_CanSendExt(tx_id, req))
        return false;

    while ((uint32_t)(HAL_GetTick() - t0_ms) < SCAN_CG_REPLY_WAIT_MS)
    {
        if (HAL_FDCAN_GetRxFifoFillLevel(&can_bus, FDCAN_RX_FIFO0) > 0U)
        {
            FDCAN_RxHeaderTypeDef rx_hdr;
            uint8_t rx_data[8];
            if (HAL_FDCAN_GetRxMessage(&can_bus, FDCAN_RX_FIFO0, &rx_hdr, rx_data) == HAL_OK)
            {
                if (rx_hdr.IdType == FDCAN_EXTENDED_ID && (rx_hdr.Identifier >> 24) == SCAN_CG_TYPE_UID &&
                    ((rx_hdr.Identifier >> 8) & 0xFFU) == motor_id)
                {
                    memcpy(out_uid, rx_data, 8U);
                    return true;
                }
            }
        }
    }
    return false;
}

static int32_t Scan_FloatToMilli(const uint8_t raw[4])
{
    float v = 0.0f;
    memcpy(&v, raw, sizeof(v));
    if (v > 2000000.0f) v = 2000000.0f;
    if (v < -2000000.0f) v = -2000000.0f;
    return (int32_t)(v * 1000.0f + (v >= 0.0f ? 0.5f : -0.5f));
}

static void Scan_RunCan(void)
{
    Scan_Append("CAN init=%u psr0=0x%lx ecr0=0x%lx\n", can_ready ? 1U : 0U,
                (unsigned long)FDCAN1->PSR, (unsigned long)FDCAN1->ECR);
    if (!can_ready)
        return;

    /* 1. Passive listen 80 ms for any unsolicited traffic. */
    Scan_CanDrain();
    uint32_t t0 = HAL_GetTick();
    unsigned passive_rx = 0U;
    uint32_t passive_id = 0U;
    while ((uint32_t)(HAL_GetTick() - t0) < 80U)
    {
        if (HAL_FDCAN_GetRxFifoFillLevel(&can_bus, FDCAN_RX_FIFO0) > 0U)
        {
            FDCAN_RxHeaderTypeDef rx_hdr;
            uint8_t rx_data[8];
            if (HAL_FDCAN_GetRxMessage(&can_bus, FDCAN_RX_FIFO0, &rx_hdr, rx_data) == HAL_OK)
            {
                passive_rx++;
                passive_id = rx_hdr.Identifier;
            }
        }
    }
    Scan_Append("CAN passiveRx=%u lastId=0x%lx\n", passive_rx, (unsigned long)passive_id);

    /* 2. Read-only CyberGear scan IDs 0..127 using Type 17 read 0x7005 (run_mode). */
    unsigned found = 0U;
    for (uint8_t id = 0U; id <= 127U; ++id)
    {
        uint8_t host = (id == SCAN_CG_HOST_MAIN) ? SCAN_CG_HOST_ALT : SCAN_CG_HOST_MAIN;
        uint8_t val[4] = {0};
        uint32_t lat_us = 0U;
        if (!Scan_CgReadParam(id, host, 0x7005U, val, &lat_us))
            continue;

        found++;
        uint8_t run_mode = val[0];
        uint8_t uid[8] = {0};
        bool has_uid = Scan_CgReadUid(id, host, uid);

        uint8_t v_vbus[4] = {0}, v_pos[4] = {0}, v_vel[4] = {0}, v_iqf[4] = {0};
        uint8_t v_ckp[4] = {0}, v_cki[4] = {0}, v_cfg[4] = {0};
        uint8_t v_lkp[4] = {0}, v_skp[4] = {0}, v_ski[4] = {0};
        uint8_t v_ltq[4] = {0}, v_lspd[4] = {0}, v_lcur[4] = {0}, v_rot[4] = {0};

        bool ok_vbus = Scan_CgReadParam(id, host, 0x701CU, v_vbus, NULL);
        bool ok_pos = Scan_CgReadParam(id, host, 0x7019U, v_pos, NULL);
        bool ok_vel = Scan_CgReadParam(id, host, 0x701BU, v_vel, NULL);
        bool ok_iqf = Scan_CgReadParam(id, host, 0x701AU, v_iqf, NULL);
        (void)Scan_CgReadParam(id, host, 0x701DU, v_rot, NULL);
        (void)Scan_CgReadParam(id, host, 0x7010U, v_ckp, NULL);
        (void)Scan_CgReadParam(id, host, 0x7011U, v_cki, NULL);
        (void)Scan_CgReadParam(id, host, 0x7014U, v_cfg, NULL);
        (void)Scan_CgReadParam(id, host, 0x701EU, v_lkp, NULL);
        (void)Scan_CgReadParam(id, host, 0x701FU, v_skp, NULL);
        (void)Scan_CgReadParam(id, host, 0x7020U, v_ski, NULL);
        (void)Scan_CgReadParam(id, host, 0x700BU, v_ltq, NULL);
        (void)Scan_CgReadParam(id, host, 0x7017U, v_lspd, NULL);
        (void)Scan_CgReadParam(id, host, 0x7018U, v_lcur, NULL);

        int16_t rot = (int16_t)((uint16_t)v_rot[0] | ((uint16_t)v_rot[1] << 8));
        Scan_Append("CYBERGEAR id=%u host=%u mode=%u latUs=%lu uid=%u:", id, host, run_mode,
                    (unsigned long)lat_us, has_uid ? 1U : 0U);
        for (unsigned b = 0U; b < 8U; ++b)
            Scan_Append("%02x", uid[b]);
        Scan_Append(" vbus_mV=%ld(%u) pos_mrad=%ld(%u) vel_mrads=%ld(%u) iqf_mA=%ld(%u) rot=%d\n",
                    (long)Scan_FloatToMilli(v_vbus), ok_vbus ? 1U : 0U,
                    (long)Scan_FloatToMilli(v_pos), ok_pos ? 1U : 0U,
                    (long)Scan_FloatToMilli(v_vel), ok_vel ? 1U : 0U,
                    (long)Scan_FloatToMilli(v_iqf), ok_iqf ? 1U : 0U, (int)rot);
        Scan_Append("CG_GAINS id=%u curKp_m=%ld curKi_m=%ld curFilt_m=%ld locKp_m=%ld spdKp_m=%ld "
                    "spdKi_m=%ld limTq_m=%ld limSpd_m=%ld limCur_m=%ld\n",
                    id, (long)Scan_FloatToMilli(v_ckp), (long)Scan_FloatToMilli(v_cki),
                    (long)Scan_FloatToMilli(v_cfg), (long)Scan_FloatToMilli(v_lkp),
                    (long)Scan_FloatToMilli(v_skp), (long)Scan_FloatToMilli(v_ski),
                    (long)Scan_FloatToMilli(v_ltq), (long)Scan_FloatToMilli(v_lspd),
                    (long)Scan_FloatToMilli(v_lcur));
    }

    if (found == 0U)
    {
        Scan_Append("CYBERGEAR none\n");
    }
    Scan_Append("CAN psrEnd=0x%lx ecrEnd=0x%lx\n", (unsigned long)FDCAN1->PSR,
                (unsigned long)FDCAN1->ECR);
}

static void Scan_RunAll(void)
{
    memset(report_buf, 0, sizeof(report_buf));
    report_len = 0U;
    scan_done = false;
    Scan_Append("MSCN1 tick=%lu\n", (unsigned long)HAL_GetTick());
    Scan_RunRs485();
    Scan_CheckCanTransceiver();
    can_ready = Scan_InitCan();
    Scan_RunCan();
    Scan_Append("END bytes=%u\n", (unsigned)report_len);
    scan_done = true;
}

static void Scan_HandleFrame(void)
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
                uint32_t offset = MotionWire_ReadU32(payload);
                uint32_t count = MotionWire_ReadU32(payload + 4);
                if (offset == SCAN_TRIGGER_RESCAN_OFFSET && count >= 1U && count <= MOTION_WIRE_CHUNK)
                {
                    rescan_requested = true;
                    scan_done = false;
                    memset(data + MOTION_WIRE_STATUS_BYTES, 0, count);
                    memcpy(data + MOTION_WIRE_STATUS_BYTES, "RESCAN", count < 6U ? count : 6U);
                    extra_len = count;
                    result = MOTION_PROGRAM_OK;
                }
                else if (count >= 1U && count <= MOTION_WIRE_CHUNK && offset < SCAN_REPORT_CAP)
                {
                    memset(data + MOTION_WIRE_STATUS_BYTES, 0, count);
                    if (offset < report_len)
                    {
                        size_t avail = report_len - offset;
                        size_t copy = (count < avail) ? count : avail;
                        memcpy(data + MOTION_WIRE_STATUS_BYTES, report_buf + offset, copy);
                    }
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
    data[1] = scan_done ? (uint8_t)MOTION_PROGRAM_READY : (uint8_t)MOTION_PROGRAM_IDLE;
    data[2] = (uint8_t)MOTION_WIRE_OTA_STM;
    data[3] = (uint8_t)MOTION_PROGRAM_OK;
    MotionWire_WriteU32(data + 4, (uint32_t)report_len);
    MotionWire_WriteU32(data + 8, (uint32_t)report_len);
    MotionWire_WriteU32(data + 12, TrackFormat_GetModelId());
    MotionWire_WriteU32(data + 16, 0U);

    size_t size = MotionWire_Seal(reply, (uint8_t)(cmd | MOTION_WIRE_RESPONSE), boot_id, req_id,
                                  MOTION_WIRE_STATUS_BYTES + extra_len);
    Scan_Write(reply, size);
    if (reboot_after)
    {
        Scan_FlushTx();
        HAL_NVIC_DisableIRQ(USART2_IRQn);
        FlashOta_Reboot();
    }
}

static void Scan_PollUart(uint32_t now)
{
    if (now - last_byte_ms >= SCAN_PARTIAL_TIMEOUT_MS)
        rx_len = 0U;
    uint8_t byte;
    for (size_t budget = 0U; budget < MOTION_WIRE_MAX_FRAME && Scan_ReadByte(&byte); ++budget)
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
                Scan_HandleFrame();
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
    Scan_InitClock();
    Scan_InitLinkUart();
    boot_id = Scan_GenerateBootId();
    rs485_ready = Scan_InitRs485();

    /* Run initial read-only dual-bus scan right after boot. */
    Scan_RunAll();

    uint32_t last_led_ms = HAL_GetTick();
    for (;;)
    {
        uint32_t now = HAL_GetTick();
        Scan_PollUart(now);
        if (rescan_requested && !FlashOta_IsActive())
        {
            rescan_requested = false;
            Scan_RunAll();
        }
        uint32_t period = FlashOta_IsActive() ? SCAN_LED_OTA_MS : SCAN_LED_BLINK_MS;
        if (now - last_led_ms >= period)
        {
            last_led_ms = now;
            HAL_GPIO_TogglePin(SCAN_LED_PORT, SCAN_LED_PIN);
        }
        __WFI();
    }
}
