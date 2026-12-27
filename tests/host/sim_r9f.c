/* Offline adapter for tools/arm_sim/firmware_loop.py. HAL time advances by
 * one virtual millisecond per CAN + RS-485 command pair, even when the real
 * bus code synchronously confirms a transition. No hardware or wall clock. */
#include "cybergear_protocol.h"
#include "moteus_bus.h"
#include "rs485_bus.h"
#include "stm32g4xx_hal.h"
#include "unitree_protocol.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#define SIM_MAX_POSES 24U

typedef struct
{
    uint32_t tick_ms, reads, segment, can_id;
    bool can_sent, can_ready, uart_ready;
    uint8_t can_tx[8], can_rx[8], uart_rx[UNITREE_FBK_BYTES];
    FDCAN_RxHeaderTypeDef rx_header;
    MotionProgramIo drive;
    int16_t reference[AXIS_COUNT];
} SimPlant;

static SimPlant plant = {.tick_ms = 1U};

FDCAN_TypeDef *Sim_GetCanController(void)
{
    static FDCAN_TypeDef registers;
    return &registers;
}

uint32_t HAL_GetTick(void)
{
    /* A missing frame must not turn a mode confirmation into an infinite loop. */
    if (++plant.reads > 5000U || plant.tick_ms > 300000U)
    {
        fprintf(stderr, "Simulation clock fault at %u ms\n", (unsigned)plant.tick_ms);
        exit(EXIT_FAILURE);
    }
    return plant.tick_ms;
}

int HAL_GPIO_ReadPin(unsigned port, unsigned pin)
{
    (void)port;
    (void)pin;
    return GPIO_PIN_SET;
}

unsigned HAL_FDCAN_GetRxFifoFillLevel(FDCAN_HandleTypeDef *bus, unsigned fifo)
{
    assert(bus->Instance == FDCAN1 && fifo == FDCAN_RX_FIFO0);
    return plant.can_ready ? 1U : 0U;
}

int HAL_FDCAN_GetRxMessage(FDCAN_HandleTypeDef *bus, unsigned fifo, FDCAN_RxHeaderTypeDef *header,
                           uint8_t *data)
{
    assert(bus->Instance == FDCAN1 && fifo == FDCAN_RX_FIFO0 && plant.can_ready);
    *header = plant.rx_header;
    memcpy(data, plant.can_rx, sizeof(plant.can_rx));
    plant.can_ready = false;
    return HAL_OK;
}

int HAL_FDCAN_AddMessageToTxFifoQ(FDCAN_HandleTypeDef *bus, const FDCAN_TxHeaderTypeDef *header,
                                  const uint8_t *data)
{
    assert(bus->Instance == FDCAN1 && !plant.can_sent && header->DataLength == FDCAN_DLC_BYTES_8);
    plant.can_id = header->Identifier;
    memcpy(plant.can_tx, data, sizeof(plant.can_tx));
    plant.can_sent = true;
    return HAL_OK;
}

Rs485BusStatus Rs485Bus_Init(void)
{
    plant.uart_ready = false;
    return RS485_BUS_OK;
}

void Rs485Bus_Deinit(void) { plant.uart_ready = false; }
void Rs485Bus_Abort(void) { plant.uart_ready = false; }

static void Sim_ExchangeFrames(const uint8_t *tx)
{
    MotionProgramStatus status = MotionProgram_GetStatus();
    /* Native little endian, fields written separately to exclude struct padding. */
    uint32_t header[] = {plant.tick_ms, plant.segment, (uint32_t)status.state,
                         status.elapsed_ms, plant.can_id, ARM_BUS_VELOCITY_FF};
    if (fwrite(header, sizeof(header), 1, stdout) != 1 ||
        fwrite(plant.reference, sizeof(plant.reference), 1, stdout) != 1 ||
        fwrite(plant.can_tx, sizeof(plant.can_tx), 1, stdout) != 1 ||
        fwrite(tx, UNITREE_CMD_BYTES, 1, stdout) != 1 || fflush(stdout) != 0 ||
        fread(plant.can_rx, sizeof(plant.can_rx), 1, stdin) != 1 ||
        fread(plant.uart_rx + 3, 8, 1, stdin) != 1)
    {
        fprintf(stderr, "Plant stream ended at %u ms\n", (unsigned)plant.tick_ms);
        exit(EXIT_FAILURE);
    }
}

Rs485BusStatus Rs485Bus_StartExchange(const uint8_t *tx, size_t len, size_t reply_len)
{
    assert(plant.can_sent && !plant.can_ready && !plant.uart_ready);
    assert(len == UNITREE_CMD_BYTES && reply_len == UNITREE_FBK_BYTES);
    uint16_t tx_crc = Unitree_CrcCcitt(0, tx, 15);
    assert(tx[15] == (uint8_t)tx_crc && tx[16] == (uint8_t)(tx_crc >> 8));
    CyberGearFrameType type;
    uint16_t meta;
    uint8_t id;
    assert(CyberGear_DecodeId(plant.can_id, &type, &meta, &id) == ARM_OK);
    assert(type == CG_DISABLE || type == CG_ENABLE || type == CG_MOTION);
    uint16_t mode = type == CG_DISABLE ? 0U : 2U;
    plant.rx_header = (FDCAN_RxHeaderTypeDef){.IdType = FDCAN_EXTENDED_ID,
                                              .RxFrameType = FDCAN_DATA_FRAME,
                                              .DataLength = FDCAN_DLC_BYTES_8,
                                              .FDFormat = FDCAN_CLASSIC_CAN};
    assert(CyberGear_EncodeId(CG_FEEDBACK, (uint16_t)((mode << 14) | id), 0U,
                             &plant.rx_header.Identifier) == ARM_OK);
    Sim_ExchangeFrames(tx);
    plant.uart_rx[0] = UNITREE_FBK_HEAD0;
    plant.uart_rx[1] = UNITREE_FBK_HEAD1;
    plant.uart_rx[2] = tx[2];
    plant.uart_rx[11] = 30U;
    uint16_t crc = Unitree_CrcCcitt(0, plant.uart_rx, 14);
    plant.uart_rx[14] = (uint8_t)crc;
    plant.uart_rx[15] = (uint8_t)(crc >> 8);
    plant.can_sent = false;
    plant.can_ready = plant.uart_ready = true;
    ++plant.tick_ms;
    plant.reads = 0;
    return RS485_BUS_OK;
}

Rs485BusStatus Rs485Bus_PollRx(uint8_t *rx, size_t capacity, size_t *received)
{
    if (!plant.uart_ready)
        return RS485_BUS_PENDING;
    assert(capacity >= UNITREE_FBK_BYTES);
    *received = UNITREE_FBK_BYTES;
    memcpy(rx, plant.uart_rx, *received);
    plant.uart_ready = false;
    return RS485_BUS_OK;
}

/* Report the requested joint angles independently of bus quantization. During
 * HOLD the reference remains the requested waypoint, not the measured latch. */
static MotionProgramResult Sim_WriteJoints(const int16_t q[AXIS_COUNT])
{
    memcpy(plant.reference, q, sizeof(plant.reference));
    return plant.drive.write_joints(q);
}

#if ARM_BUS_VELOCITY_FF
static MotionProgramResult Sim_WriteMotion(const int16_t q[AXIS_COUNT], const float dq[AXIS_COUNT])
{
    memcpy(plant.reference, q, sizeof(plant.reference));
    return plant.drive.write_motion(q, dq);
}
#endif

static void Sim_RunDwell(uint32_t ms)
{
    uint32_t start = HAL_GetTick();
    while (HAL_GetTick() - start < ms)
        MoteusBus_Poll();
}

static MotionProgramResult Sim_CheckPose(const int16_t goal[AXIS_COUNT])
{
    int16_t measured[AXIS_COUNT];
    MotionProgramResult result = MotionProgram_ReadCurrentJoints(measured);
    if (result != MOTION_PROGRAM_OK)
        return result;
    for (unsigned axis = 0; axis < AXIS_COUNT; ++axis)
        if (abs((int)measured[axis] - goal[axis]) > 100)
        {
            fprintf(stderr, "J%u drift: measured %d, goal %d cdeg at %u ms\n",
                    axis + 1U, measured[axis], goal[axis], (unsigned)plant.tick_ms);
            return MOTION_PROGRAM_START_POSE;
        }
    return MOTION_PROGRAM_OK;
}

int main(int argc, char **argv)
{
    bool legacy = argc == 2 && strcmp(argv[1], "--legacy-hold") == 0;
    if (argc != 1 && !legacy)
        return EXIT_FAILURE;
#ifdef _WIN32
    if (_setmode(_fileno(stdin), _O_BINARY) == -1 || _setmode(_fileno(stdout), _O_BINARY) == -1)
        return EXIT_FAILURE;
#endif
    uint32_t count;
    int16_t poses[SIM_MAX_POSES][AXIS_COUNT];
    uint16_t dwell[SIM_MAX_POSES];
    const uint16_t endian = 1U;
    if (*(const unsigned char *)&endian != 1 || fread(&count, sizeof(count), 1, stdin) != 1 ||
        count < 2U || count > SIM_MAX_POSES || fread(poses, sizeof(poses[0]), count, stdin) != count ||
        fread(dwell, sizeof(dwell[0]), count, stdin) != count ||
        MoteusBus_Init() != MOTION_PROGRAM_OK)
        return EXIT_FAILURE;
    for (unsigned i = 0; i < count; ++i)
        if (dwell[i] > 10000U)
            return EXIT_FAILURE;
    plant.drive = MoteusBus_GetIo();
    MotionProgramIo observed = plant.drive;
    if (legacy)
        observed.finish_point = NULL;
    observed.write_joints = Sim_WriteJoints;
#if ARM_BUS_VELOCITY_FF
    observed.write_motion = Sim_WriteMotion;
#endif
    MotionProgram_Init(observed);
    memcpy(plant.reference, poses[0], sizeof(plant.reference));
    /* Allow two complete feedback rotations before the first pose check. */
    Sim_RunDwell(dwell[0] < 12U ? 12U : dwell[0]);
    for (plant.segment = 1; plant.segment < count; ++plant.segment)
    {
        MotionProgramResult result = Sim_CheckPose(poses[plant.segment - 1U]);
        if (result == MOTION_PROGRAM_OK)
            result = MotionProgram_MoveToJoints(poses[plant.segment], 10U, HAL_GetTick());
        while (result == MOTION_PROGRAM_OK && MotionProgram_GetStatus().state == MOTION_PROGRAM_PLAYING)
        {
            MoteusBus_Poll();
            MotionProgram_Tick(HAL_GetTick());
        }
        MotionProgramStatus status = MotionProgram_GetStatus();
        if (result == MOTION_PROGRAM_OK && status.state == MOTION_PROGRAM_DONE)
        {
            unsigned wait = dwell[plant.segment] ? dwell[plant.segment] : 1U;
            for (unsigned ms = 0; ms < wait && result == MOTION_PROGRAM_OK; ++ms)
            {
                Sim_RunDwell(1U);
                result = Sim_CheckPose(poses[plant.segment]);
            }
        }
        if (result != MOTION_PROGRAM_OK || status.state != MOTION_PROGRAM_DONE)
        {
            fprintf(stderr, "Segment %u at %u ms: result %d, status %d/%d\n",
                    (unsigned)plant.segment, (unsigned)plant.tick_ms, result, status.state, status.result);
            return EXIT_FAILURE;
        }
    }
    return EXIT_SUCCESS;
}
