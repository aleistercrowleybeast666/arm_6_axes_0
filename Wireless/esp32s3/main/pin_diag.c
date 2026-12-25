#include "pin_diag.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "board_link.h"
#include "driver/gpio.h"
#include "esp_rom_sys.h"
#include "sdkconfig.h"

#define PIN_DIAG_SETTLE_US 300U
#define PIN_DIAG_DISCHARGE_US 200U
#define PIN_DIAG_STM_REPORT_BYTES 256U
#define PIN_DIAG_CROSS_SETTLE_US 500U
#define PIN_DIAG_SHARED_RDY_GPIO 15U
#define PIN_DIAG_SHARED_MOSI_GPIO 16U
#define PIN_DIAG_SHARED_MISO_GPIO 21U
#define PIN_DIAG_SHARED_SCK_GPIO 47U
#define PIN_DIAG_SHARED_CS_GPIO 48U

typedef struct {
    uint8_t pad;
    uint8_t gpio;
    const char *net;
    /* Expected (pu, pd): 0 = free (1,0), 1 = ext pull-up (1,1), 2 = ext pull-down (0,0) */
    uint8_t expect;
} EspPinDesc;

/* Every testable GPIO on ESP32-S3-MINI-1-N8 in physical perimeter pad order (Arm-R9F).
 * Excluded to keep active buses / Flash / console intact:
 *   Pad 1,2,42,43,46..60 (GND), Pad 3 (3V3), Pad 21 (IO17 UART1 TX), Pad 22 (IO18 UART1 RX),
 *   Pad 26 (IO26 internal Flash SPICS1), Pad 39/40 (TXD0/RXD0), Pad 45 (EN). */
static const EspPinDesc esp_pins[] = {
    {4,  0,  "ESP_IO0 (R4 10k PU)", 1},
    {5,  1,  "NC", 0},
    {6,  2,  "NC", 0},
    {7,  3,  "NC", 0},
    {8,  4,  "PAIR_N (R5 10k PU)", 1},
    {9,  5,  "NC", 0},
    {10, 6,  "NC", 0},
    {11, 7,  "NC", 0},
    {12, 8,  "NC", 0},
    {13, 9,  "NC", 0},
    {14, 10, "NC", 0},
    {15, 11, "NC", 0},
    {16, 12, "NC", 0},
    {17, 13, "NC", 0},
    {18, 14, "NC", 0},
    {19, 15, "LINK_RDY (R13 10k PD)", 2},
    {20, 16, "LINK_MOSI", 0},
    {23, 19, "NC (USB_D-)", 0},
    {24, 20, "NC (USB_D+)", 0},
    {25, 21, "LINK_MISO", 0},
    {27, 47, "LINK_SCK (R11 33R)", 0},
    {28, 33, "NC", 0},
    {29, 34, "NC", 0},
    {30, 48, "LINK_CS (R12 10k PU)", 1},
    {31, 35, "NC", 0},
    {32, 36, "NC", 0},
    {33, 37, "NC", 0},
    {34, 38, "NC", 0},
    {35, 39, "NC", 0},
    {36, 40, "NC", 0},
    {37, 41, "NC", 0},
    {38, 42, "NC", 0},
    {41, 45, "NC", 0},
    {44, 46, "NC", 0},
};

#define ESP_PIN_COUNT (sizeof(esp_pins) / sizeof(esp_pins[0]))

static void PinDiag_ConfigInput(uint8_t gpio, bool pull_up, bool pull_down)
{
    gpio_pull_mode_t mode = GPIO_FLOATING;
    if (pull_up && !pull_down) {
        mode = GPIO_PULLUP_ONLY;
    } else if (!pull_up && pull_down) {
        mode = GPIO_PULLDOWN_ONLY;
    }
    (void)gpio_set_pull_mode((gpio_num_t)gpio, mode);
}

static void PinDiag_PrepareInput(uint8_t gpio)
{
    (void)gpio_reset_pin((gpio_num_t)gpio);
    (void)gpio_set_direction((gpio_num_t)gpio, GPIO_MODE_INPUT);
    (void)gpio_set_pull_mode((gpio_num_t)gpio, GPIO_FLOATING);
}

static void PinDiag_FloatSharedEspPins(void)
{
    static const uint8_t shared[] = {
        PIN_DIAG_SHARED_RDY_GPIO, PIN_DIAG_SHARED_MOSI_GPIO, PIN_DIAG_SHARED_MISO_GPIO,
        PIN_DIAG_SHARED_SCK_GPIO, PIN_DIAG_SHARED_CS_GPIO
    };
    for (size_t i = 0; i < sizeof(shared) / sizeof(shared[0]); ++i) {
        PinDiag_PrepareInput(shared[i]);
    }
}

static void PinDiag_RestoreEspPins(void)
{
    for (size_t i = 0; i < ESP_PIN_COUNT; ++i) {
        PinDiag_ConfigInput(esp_pins[i].gpio, false, false);
    }
    if (GPIO_IS_VALID_GPIO(CONFIG_LINQIAO_PAIR_GPIO)) {
        (void)gpio_set_direction((gpio_num_t)CONFIG_LINQIAO_PAIR_GPIO, GPIO_MODE_INPUT);
        PinDiag_ConfigInput((uint8_t)CONFIG_LINQIAO_PAIR_GPIO, true, false);
    }
    if (GPIO_IS_VALID_OUTPUT_GPIO(CONFIG_LINQIAO_LINK_RDY_GPIO)) {
        (void)gpio_set_direction((gpio_num_t)CONFIG_LINQIAO_LINK_RDY_GPIO, GPIO_MODE_OUTPUT);
        (void)gpio_set_pull_mode((gpio_num_t)CONFIG_LINQIAO_LINK_RDY_GPIO, GPIO_FLOATING);
        gpio_set_level(CONFIG_LINQIAO_LINK_RDY_GPIO, 0);
    }
}

cJSON *PinDiag_RunEsp32(void)
{
    uint8_t pu[ESP_PIN_COUNT] = {0};
    uint8_t pd[ESP_PIN_COUNT] = {0};
    uint8_t walk_hi[ESP_PIN_COUNT][ESP_PIN_COUNT];
    uint8_t walk_lo[ESP_PIN_COUNT][ESP_PIN_COUNT];
    memset(walk_hi, 0, sizeof(walk_hi));
    memset(walk_lo, 0, sizeof(walk_lo));

    /* Step 1: Individual pull-up / pull-down check for stuck-LOW / stuck-HIGH.
     * Reset each tested pin once so USB-JTAG (IO19/20) and JTAG (IO39..42)
     * detach cleanly into plain GPIO input mode, then use silent pull-mode switches. */
    for (size_t i = 0; i < ESP_PIN_COUNT; ++i) {
        PinDiag_PrepareInput(esp_pins[i].gpio);
    }
    for (size_t i = 0; i < ESP_PIN_COUNT; ++i) {
        PinDiag_ConfigInput(esp_pins[i].gpio, true, false);
        esp_rom_delay_us(PIN_DIAG_SETTLE_US);
        pu[i] = (uint8_t)gpio_get_level(esp_pins[i].gpio);

        PinDiag_ConfigInput(esp_pins[i].gpio, false, true);
        esp_rom_delay_us(PIN_DIAG_SETTLE_US);
        pd[i] = (uint8_t)gpio_get_level(esp_pins[i].gpio);

        PinDiag_ConfigInput(esp_pins[i].gpio, false, false);
    }

    /* Step 2A: Walk-High on all free (non-stuck) pins. */
    for (size_t i = 0; i < ESP_PIN_COUNT; ++i) {
        if (pu[i] == 1 && pd[i] == 0) {
            /* Discharge all free pins LOW, then float them. */
            for (size_t j = 0; j < ESP_PIN_COUNT; ++j) {
                if (pu[j] == 1 && pd[j] == 0) {
                    PinDiag_ConfigInput(esp_pins[j].gpio, false, true);
                }
            }
            esp_rom_delay_us(PIN_DIAG_DISCHARGE_US);
            for (size_t j = 0; j < ESP_PIN_COUNT; ++j) {
                if (pu[j] == 1 && pd[j] == 0) {
                    PinDiag_ConfigInput(esp_pins[j].gpio, false, false);
                }
            }
            /* Weak pull-up ONLY pin i, then read every other free pin j. */
            PinDiag_ConfigInput(esp_pins[i].gpio, true, false);
            esp_rom_delay_us(PIN_DIAG_SETTLE_US);
            for (size_t j = 0; j < ESP_PIN_COUNT; ++j) {
                if (j != i && pu[j] == 1 && pd[j] == 0 && gpio_get_level(esp_pins[j].gpio) != 0) {
                    walk_hi[i][j] = 1;
                }
            }
        }
    }

    /* Step 2B: Walk-Low (inverse polarity) to confirm true galvanic bridges. */
    for (size_t i = 0; i < ESP_PIN_COUNT; ++i) {
        if (pu[i] == 1 && pd[i] == 0) {
            for (size_t j = 0; j < ESP_PIN_COUNT; ++j) {
                if (pu[j] == 1 && pd[j] == 0) {
                    PinDiag_ConfigInput(esp_pins[j].gpio, true, false);
                }
            }
            esp_rom_delay_us(PIN_DIAG_DISCHARGE_US);
            for (size_t j = 0; j < ESP_PIN_COUNT; ++j) {
                if (pu[j] == 1 && pd[j] == 0) {
                    PinDiag_ConfigInput(esp_pins[j].gpio, false, false);
                }
            }
            PinDiag_ConfigInput(esp_pins[i].gpio, false, true);
            esp_rom_delay_us(PIN_DIAG_SETTLE_US);
            for (size_t j = 0; j < ESP_PIN_COUNT; ++j) {
                if (j != i && pu[j] == 1 && pd[j] == 0 && gpio_get_level(esp_pins[j].gpio) == 0) {
                    walk_lo[i][j] = 1;
                }
            }
        }
    }

    PinDiag_RestoreEspPins();

    cJSON *doc = cJSON_CreateObject();
    if (!doc) return NULL;
    cJSON_AddStringToObject(doc, "chip", "ESP32-S3-MINI-1-N8");
    cJSON_AddNumberToObject(doc, "testedPins", (double)ESP_PIN_COUNT);
    cJSON *anomalies = cJSON_AddArrayToObject(doc, "anomalies");
    cJSON *bridges = cJSON_AddArrayToObject(doc, "bridges");
    cJSON *pins_arr = cJSON_AddArrayToObject(doc, "pins");

    for (size_t i = 0; i < ESP_PIN_COUNT; ++i) {
        uint8_t exp_pu = (esp_pins[i].expect == 2) ? 0 : 1;
        uint8_t exp_pd = (esp_pins[i].expect == 1) ? 1 : 0;
        bool ok = (pu[i] == exp_pu && pd[i] == exp_pd);
        cJSON *p = cJSON_CreateObject();
        cJSON_AddNumberToObject(p, "pad", esp_pins[i].pad);
        cJSON_AddNumberToObject(p, "gpio", esp_pins[i].gpio);
        cJSON_AddStringToObject(p, "net", esp_pins[i].net);
        cJSON_AddNumberToObject(p, "pu", pu[i]);
        cJSON_AddNumberToObject(p, "pd", pd[i]);
        cJSON_AddBoolToObject(p, "ok", ok);
        cJSON_AddItemToArray(pins_arr, p);

        if (!ok) {
            char msg[96];
            snprintf(msg, sizeof(msg), "pad%u/IO%u (%s): got pu=%u pd=%u expected pu=%u pd=%u",
                     esp_pins[i].pad, esp_pins[i].gpio, esp_pins[i].net, pu[i], pd[i], exp_pu, exp_pd);
            cJSON_AddItemToArray(anomalies, cJSON_CreateString(msg));
        }
    }

    for (size_t i = 0; i < ESP_PIN_COUNT; ++i) {
        for (size_t j = i + 1; j < ESP_PIN_COUNT; ++j) {
            bool sym_hi = walk_hi[i][j] && walk_hi[j][i];
            bool sym_lo = walk_lo[i][j] && walk_lo[j][i];
            if (sym_hi || sym_lo) {
                char msg[96];
                snprintf(msg, sizeof(msg), "pad%u/IO%u <-> pad%u/IO%u (hi=%d lo=%d)",
                         esp_pins[i].pad, esp_pins[i].gpio, esp_pins[j].pad, esp_pins[j].gpio,
                         sym_hi ? 1 : 0, sym_lo ? 1 : 0);
                cJSON_AddItemToArray(bridges, cJSON_CreateString(msg));
            }
        }
    }
    cJSON_AddBoolToObject(doc, "pass",
                          cJSON_GetArraySize(anomalies) == 0 && cJSON_GetArraySize(bridges) == 0);
    return doc;
}

cJSON *PinDiag_ReadStm32(void)
{
    BoardLinkStatus stm = BoardLink_GetStatus();
    if (!stm.fresh || stm.boot == 0) {
        return NULL;
    }

    /* Release ESP32 drive on all 5 shared lines so STM32 sees the pure passive board. */
    PinDiag_FloatSharedEspPins();
    esp_rom_delay_us(PIN_DIAG_CROSS_SETTLE_US);

    uint8_t req[8];
    MotionWire_WriteU32(req, 0U);
    MotionWire_WriteU32(req + 4, PIN_DIAG_STM_REPORT_BYTES);
    uint8_t raw[PIN_DIAG_STM_REPORT_BYTES];
    BoardLinkStatus reply = {0};
    if (BoardLink_Exchange(MOTION_WIRE_READ, stm.boot, req, sizeof(req), raw, sizeof(raw), &reply) !=
        BOARD_LINK_OK) {
        PinDiag_RestoreEspPins();
        return NULL;
    }
    /* Header: magic "PND1" (4B), count (1B), anomaly_count (1B), bridge_count (1B), flags (1B). */
    if (memcmp(raw, "PND1", 4) != 0) {
        PinDiag_RestoreEspPins();
        return NULL;
    }

    /* 3-wire cross-MCU SPI continuity test using STM32 weak pulls only (<85 uA):
     * mode 1: PC10(SCK)=PU, PC11/PC12=PD -> expect IO47=1, IO21=0, IO16=0
     * mode 2: PC11(MISO)=PU, PC10/PC12=PD -> expect IO47=0, IO21=1, IO16=0
     * mode 3: PC12(MOSI)=PU, PC10/PC11=PD -> expect IO47=0, IO21=0, IO16=1
     * mode 4: STM32 returns shared lines to floating Hi-Z. */
    uint8_t cross_obs[3][3] = {{0}};
    bool cross_ok = true;
    for (uint32_t mode = 1U; mode <= 3U; ++mode) {
        uint8_t ack[4] = {0};
        MotionWire_WriteU32(req, mode);
        MotionWire_WriteU32(req + 4, sizeof(ack));
        if (BoardLink_Exchange(MOTION_WIRE_READ, stm.boot, req, sizeof(req), ack, sizeof(ack), &reply) !=
            BOARD_LINK_OK) {
            cross_ok = false;
            break;
        }
        esp_rom_delay_us(PIN_DIAG_CROSS_SETTLE_US);
        cross_obs[mode - 1U][0] = (uint8_t)gpio_get_level((gpio_num_t)PIN_DIAG_SHARED_SCK_GPIO);
        cross_obs[mode - 1U][1] = (uint8_t)gpio_get_level((gpio_num_t)PIN_DIAG_SHARED_MISO_GPIO);
        cross_obs[mode - 1U][2] = (uint8_t)gpio_get_level((gpio_num_t)PIN_DIAG_SHARED_MOSI_GPIO);
    }
    {
        uint8_t ack[4] = {0};
        MotionWire_WriteU32(req, 4U);
        MotionWire_WriteU32(req + 4, sizeof(ack));
        (void)BoardLink_Exchange(MOTION_WIRE_READ, stm.boot, req, sizeof(req), ack, sizeof(ack), &reply);
    }
    PinDiag_RestoreEspPins();

    bool sck_ok = cross_ok && cross_obs[0][0] == 1U && cross_obs[0][1] == 0U && cross_obs[0][2] == 0U;
    bool miso_ok = cross_ok && cross_obs[1][0] == 0U && cross_obs[1][1] == 1U && cross_obs[1][2] == 0U;
    bool mosi_ok = cross_ok && cross_obs[2][0] == 0U && cross_obs[2][1] == 0U && cross_obs[2][2] == 1U;

    uint8_t count = raw[4];
    uint8_t anom_cnt = raw[5];
    uint8_t bridge_cnt = raw[6];
    uint8_t flags = raw[7];
    if (count > 56U) count = 56U;

    cJSON *doc = cJSON_CreateObject();
    if (!doc) return NULL;
    cJSON_AddStringToObject(doc, "chip", "STM32G474RET6");
    cJSON_AddNumberToObject(doc, "testedPins", count);
    cJSON_AddNumberToObject(doc, "anomalyCount", anom_cnt);
    cJSON_AddNumberToObject(doc, "bridgeCount", bridge_cnt);
    cJSON_AddNumberToObject(doc, "diagFlags", flags);
    cJSON *cross = cJSON_AddObjectToObject(doc, "crossMcuSpi");
    cJSON_AddBoolToObject(cross, "sck_PC10_IO47", sck_ok);
    cJSON_AddBoolToObject(cross, "miso_PC11_IO21", miso_ok);
    cJSON_AddBoolToObject(cross, "mosi_PC12_IO16", mosi_ok);
    cJSON *pins_arr = cJSON_AddArrayToObject(doc, "pins");
    cJSON *bridges = cJSON_AddArrayToObject(doc, "bridges");

    /* Bytes 8 .. 8 + count*3: [pad, port_pin, bits(pu:0, pd:1, exp_pu:2, exp_pd:3, ok:4)] */
    size_t off = 8U;
    for (uint8_t i = 0; i < count && off + 3U <= sizeof(raw); ++i, off += 3U) {
        uint8_t pad = raw[off];
        uint8_t pp = raw[off + 1];
        uint8_t st = raw[off + 2];
        static const char ports[] = "ABCD";
        char name[8];
        snprintf(name, sizeof(name), "P%c%u", ports[(pp >> 4) & 3U], (unsigned)(pp & 0x0FU));
        cJSON *p = cJSON_CreateObject();
        cJSON_AddNumberToObject(p, "pad", pad);
        cJSON_AddStringToObject(p, "pin", name);
        cJSON_AddNumberToObject(p, "pu", st & 1U);
        cJSON_AddNumberToObject(p, "pd", (st >> 1) & 1U);
        cJSON_AddNumberToObject(p, "expPu", (st >> 2) & 1U);
        cJSON_AddNumberToObject(p, "expPd", (st >> 3) & 1U);
        cJSON_AddBoolToObject(p, "ok", ((st >> 4) & 1U) != 0U);
        cJSON_AddItemToArray(pins_arr, p);
    }

    /* Bridge pairs stored at bytes 192..255: up to 16 entries of [padA, padB, hi, lo] */
    for (uint8_t b = 0; b < bridge_cnt && b < 16U; ++b) {
        size_t boff = 192U + (size_t)b * 4U;
        char msg[64];
        snprintf(msg, sizeof(msg), "pad%u <-> pad%u (hi=%u lo=%u)",
                 raw[boff], raw[boff + 1], raw[boff + 2], raw[boff + 3]);
        cJSON_AddItemToArray(bridges, cJSON_CreateString(msg));
    }
    cJSON_AddBoolToObject(doc, "pass",
                          anom_cnt == 0 && bridge_cnt == 0 && sck_ok && miso_ok && mosi_ok);
    return doc;
}
