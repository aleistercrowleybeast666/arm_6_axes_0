#include "moteus_bus.h"
#include "stm32g4xx_hal.h"
#include <assert.h>
#include <string.h>

FDCAN_TypeDef fake_fdcan;
static uint32_t calls;
static unsigned writes, connected, drop_node;
static unsigned reads, gpio_reads;
static bool permit, support, wrong_model, corrupt_mode, wrong_address;
static uint8_t modes[AXIS_COUNT];
static int32_t positions[AXIS_COUNT];
static int32_t commanded[AXIS_COUNT];
static bool rx_ready;
static FDCAN_RxHeaderTypeDef rx_header;
static uint8_t rx_payload[48];

uint32_t HAL_GetTick(void)
{
    return ++calls / 100;
}
int HAL_GPIO_ReadPin(unsigned port, unsigned pin)
{
    ++gpio_reads;
    assert(port == GPIOB);
    return (pin == GPIO_PIN_0 ? permit : support) ? GPIO_PIN_SET : 0;
}
unsigned HAL_FDCAN_GetRxFifoFillLevel(FDCAN_HandleTypeDef *bus, unsigned fifo)
{
    assert(bus->Instance == FDCAN1 && fifo == FDCAN_RX_FIFO0);
    return rx_ready;
}
int HAL_FDCAN_GetRxMessage(FDCAN_HandleTypeDef *bus, unsigned fifo, FDCAN_RxHeaderTypeDef *header,
                           uint8_t *data)
{
    assert(bus->Instance == FDCAN1 && fifo == FDCAN_RX_FIFO0 && rx_ready);
    *header = rx_header;
    memcpy(data, rx_payload, sizeof(rx_payload));
    rx_ready = false;
    return HAL_OK;
}
int HAL_FDCAN_AddMessageToTxFifoQ(FDCAN_HandleTypeDef *bus, const FDCAN_TxHeaderTypeDef *header,
                                  const uint8_t *data)
{
    assert(bus->Instance == FDCAN1 && header->FDFormat == FDCAN_FD_CAN &&
           header->BitRateSwitch == FDCAN_BRS_ON);
    assert((header->Identifier & 0x8000U) && header->IdType == FDCAN_EXTENDED_ID && !rx_ready);
    unsigned id = header->Identifier & 127U;
    assert(id > 0 && id <= AXIS_COUNT);
    bool command = data[0] == 0x01;
    if (command)
        writes++;
    else
    {
        static const uint8_t query[] = {0x11, 0, 0x1a, 1, 0x11, 0x0c, 0x11, 0x0f,
                                        0x1b, 0x80, 2, 0x13, 0x23, 0x11, 0x2b, 0x50};
        assert(header->DataLength == FDCAN_DLC_BYTES_16 && memcmp(data, query, sizeof(query)) == 0);
        ++reads;
    }
    if (id > connected || id == drop_node)
        return HAL_OK;
    if (command)
    {
        assert(header->DataLength == FDCAN_DLC_BYTES_48);
        modes[id - 1] = corrupt_mode && id == 6 ? 0 : 10;
        memcpy(&commanded[id - 1], data + 5, 4);
        if (data[15])
            positions[id - 1] = commanded[id - 1];
    }
    const uint8_t reply[] = {0x21, 0, 0,    0x2a, 1, 0,    0,    0,    0, 0, 0, 0,    0,    0x21,
                             0x0c, 2, 0x21, 0x0f, 0, 0x2b, 0x80, 2,    0, 0, 0, 0,    0,    1,
                             1,    0, 5,    0,    0, 0,    0x23, 0x23, 0, 0, 0, 0x21, 0x2b, 0};
    memset(rx_payload, 0x50, sizeof(rx_payload));
    memcpy(rx_payload, reply, sizeof(reply));
    rx_payload[2] = modes[id - 1];
    memcpy(rx_payload + 5, &positions[id - 1], 4);
    if (wrong_model && id == 6)
        rx_payload[22] = 1;
    if (command)
    {
        memcpy(rx_payload + 36, data + 15, 3);
        rx_payload[41] = data[23];
    }
    rx_header = (FDCAN_RxHeaderTypeDef){.Identifier = (id << 8) | ((header->Identifier >> 8) & 127),
                                        .DataLength = FDCAN_DLC_BYTES_48,
                                        .RxFrameType = FDCAN_DATA_FRAME,
                                        .FDFormat = FDCAN_FD_CAN,
                                        .BitRateSwitch = FDCAN_BRS_ON};
    if (wrong_address && id == 6)
        rx_header.Identifier ^= 1;
    rx_ready = true;
    return HAL_OK;
}

static void PollFor(unsigned ms)
{
    uint32_t start = HAL_GetTick();
    while (HAL_GetTick() - start < ms)
        MoteusBus_Poll();
}

int main(int argc, char **argv)
{
    assert(argc == 2 && MoteusBus_Init() == MOTION_PROGRAM_OK);
    MotionProgramIo io = MoteusBus_GetIo();
    permit = true;
    if (strcmp(argv[1], "no-j3") == 0)
    {
        /* Stray highs on unconnected pads must not authorize an operation. */
        support = true;
        assert(!io.write_joints && !io.start_teach && !io.stop && !io.read_joints && io.service);
        PollFor(40);
        assert(!MoteusBus_CanExecute() && !MoteusBus_CanTeach());
        connected = AXIS_COUNT;
        PollFor(80);
        assert(!MoteusBus_CanExecute() && !MoteusBus_CanTeach());
        drop_node = AXIS_COUNT;
        PollFor(40);
        assert(!MoteusBus_CanExecute() && !MoteusBus_CanTeach());
        assert(reads > AXIS_COUNT && !writes && !gpio_reads);
        return 0;
    }
    PollFor(40);
    int16_t actual[AXIS_COUNT] = {0};
    assert(!MoteusBus_CanExecute() && io.write_joints(actual) != MOTION_PROGRAM_OK && writes == 0);
    connected = AXIS_COUNT;
    wrong_model = true;
    PollFor(30);
    assert(!MoteusBus_CanExecute() && writes == 0);
    wrong_model = false;
    PollFor(30);
    assert(MoteusBus_CanExecute() && !MoteusBus_CanTeach() && io.start_teach() != MOTION_PROGRAM_OK &&
           writes == 0);
    support = true;
    if (strcmp(argv[1], "partial") == 0)
    {
        drop_node = 6;
        assert(io.start_teach() != MOTION_PROGRAM_OK && writes >= 6);
    }
    else
    {
        assert(io.start_teach() == MOTION_PROGRAM_OK && writes >= AXIS_COUNT);
        positions[5] = 25000;
        PollFor(15);
        assert(io.read_joints(actual) == MOTION_PROGRAM_OK && actual[5] == 9000);
        assert(commanded[5] == positions[5]);
        assert(io.stop() == MOTION_PROGRAM_OK);
        support = false;
        assert(io.write_joints(actual) == MOTION_PROGRAM_OK);
        if (strcmp(argv[1], "stale") == 0)
            wrong_address = true;
        else if (strcmp(argv[1], "reboot") == 0)
            corrupt_mode = true;
        else
            permit = false;
        PollFor(30);
    }
    assert(io.stop() != MOTION_PROGRAM_OK);
    unsigned before = writes;
    corrupt_mode = wrong_address = false;
    drop_node = 0;
    permit = true;
    memset(modes, 0, sizeof(modes));
    PollFor(50);
    assert(!MoteusBus_CanExecute() && io.write_joints(actual) != MOTION_PROGRAM_OK && writes == before);
    return 0;
}
