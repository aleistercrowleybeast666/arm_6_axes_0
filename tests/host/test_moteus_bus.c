#include "moteus_bus.h"
#include "rs485_bus.h"
#include "stm32g4xx_hal.h"
#include "unitree_protocol.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

FDCAN_TypeDef fake_fdcan;
static uint32_t calls;
static unsigned can_writes, rs485_writes, connected, drop_node;
static unsigned can_reads, rs485_reads, gpio_reads;
static bool permit, support, wrong_model, corrupt_mode, wrong_address;
static bool unitree_bad_crc, unitree_fault, unitree_reboot;
static uint8_t modes[AXIS_COUNT];
static int32_t moteus_positions[AXIS_COUNT];
static int32_t moteus_commanded[AXIS_COUNT];
static int32_t unitree_positions[AXIS_COUNT];
static int32_t unitree_commanded[AXIS_COUNT];
static bool can_rx_ready;
static FDCAN_RxHeaderTypeDef can_rx_header;
static uint8_t can_rx_payload[48];
static bool rs485_rx_ready;
static uint8_t rs485_rx_payload[UNITREE_FBK_BYTES];

static bool Test_IsUnitreeId(unsigned id)
{
    return id == UNITREE_MOTOR_ID_J2 || id == UNITREE_MOTOR_ID_J3;
}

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
    return can_rx_ready;
}

int HAL_FDCAN_GetRxMessage(FDCAN_HandleTypeDef *bus, unsigned fifo, FDCAN_RxHeaderTypeDef *header,
                           uint8_t *data)
{
    assert(bus->Instance == FDCAN1 && fifo == FDCAN_RX_FIFO0 && can_rx_ready);
    *header = can_rx_header;
    memcpy(data, can_rx_payload, sizeof(can_rx_payload));
    can_rx_ready = false;
    return HAL_OK;
}

int HAL_FDCAN_AddMessageToTxFifoQ(FDCAN_HandleTypeDef *bus, const FDCAN_TxHeaderTypeDef *header,
                                  const uint8_t *data)
{
    assert(bus->Instance == FDCAN1 && header->FDFormat == FDCAN_FD_CAN &&
           header->BitRateSwitch == FDCAN_BRS_ON);
    assert((header->Identifier & 0x8000U) && header->IdType == FDCAN_EXTENDED_ID && !can_rx_ready);
    unsigned id = header->Identifier & 127U;
    /* J2 and J3 must never be polled on CAN FD on Arm-R9F. */
    assert(id > 0 && id <= AXIS_COUNT && !Test_IsUnitreeId(id));
    bool command = data[0] == 0x01;
    if (command)
        can_writes++;
    else
    {
        static const uint8_t query[] = {0x11, 0, 0x1a, 1, 0x11, 0x0c, 0x11, 0x0f,
                                        0x1b, 0x80, 2, 0x13, 0x23, 0x11, 0x2b, 0x50};
        assert(header->DataLength == FDCAN_DLC_BYTES_16 && memcmp(data, query, sizeof(query)) == 0);
        ++can_reads;
    }
    if (id > connected || id == drop_node)
        return HAL_OK;
    if (command)
    {
        assert(header->DataLength == FDCAN_DLC_BYTES_48);
        modes[id - 1] = corrupt_mode && id == 6 ? 0 : 10;
        memcpy(&moteus_commanded[id - 1], data + 5, 4);
        if (data[15])
            moteus_positions[id - 1] = moteus_commanded[id - 1];
    }
    const uint8_t reply[] = {0x21, 0, 0,    0x2a, 1, 0,    0,    0,    0, 0, 0, 0,    0,    0x21,
                             0x0c, 2, 0x21, 0x0f, 0, 0x2b, 0x80, 2,    0, 0, 0, 0,    0,    1,
                             1,    0, 5,    0,    0, 0,    0x23, 0x23, 0, 0, 0, 0x21, 0x2b, 0};
    memset(can_rx_payload, 0x50, sizeof(can_rx_payload));
    memcpy(can_rx_payload, reply, sizeof(reply));
    can_rx_payload[2] = modes[id - 1];
    memcpy(can_rx_payload + 5, &moteus_positions[id - 1], 4);
    if (wrong_model && id == 6)
        can_rx_payload[22] = 1;
    if (command)
    {
        memcpy(can_rx_payload + 36, data + 15, 3);
        can_rx_payload[41] = data[23];
    }
    can_rx_header = (FDCAN_RxHeaderTypeDef){.Identifier = (id << 8) | ((header->Identifier >> 8) & 127),
                                            .DataLength = FDCAN_DLC_BYTES_48,
                                            .RxFrameType = FDCAN_DATA_FRAME,
                                            .FDFormat = FDCAN_FD_CAN,
                                            .BitRateSwitch = FDCAN_BRS_ON};
    if (wrong_address && id == 6)
        can_rx_header.Identifier ^= 1;
    can_rx_ready = true;
    return HAL_OK;
}

Rs485BusStatus Rs485Bus_Init(void)
{
    rs485_rx_ready = false;
    return RS485_BUS_OK;
}

void Rs485Bus_Deinit(void)
{
    rs485_rx_ready = false;
}

void Rs485Bus_Abort(void)
{
    rs485_rx_ready = false;
}

Rs485BusStatus Rs485Bus_StartExchange(const uint8_t *tx_data, size_t tx_len, size_t expected_rx_len)
{
    assert(tx_data != NULL && tx_len == UNITREE_CMD_BYTES && expected_rx_len == UNITREE_FBK_BYTES);
    assert(tx_data[0] == UNITREE_CMD_HEAD0 && tx_data[1] == UNITREE_CMD_HEAD1);
    uint16_t tx_crc = (uint16_t)((uint16_t)tx_data[15] | ((uint16_t)tx_data[16] << 8));
    assert(tx_crc == Unitree_CrcCcitt(0x0000U, tx_data, 15U));

    uint8_t id = (uint8_t)(tx_data[2] & 0x0FU);
    uint8_t cmd_mode = (uint8_t)((tx_data[2] >> 4) & 0x07U);
    assert(Test_IsUnitreeId(id));
    unsigned axis = (unsigned)(id - 1U);

    if (cmd_mode == UNITREE_MODE_FOC)
        ++rs485_writes;
    else
        ++rs485_reads;

    if (id > connected || id == drop_node)
    {
        rs485_rx_ready = false;
        return RS485_BUS_OK;
    }

    uint16_t kp = (uint16_t)((uint16_t)tx_data[11] | ((uint16_t)tx_data[12] << 8));
    if (cmd_mode == UNITREE_MODE_FOC)
    {
        modes[axis] = (unitree_reboot && id == UNITREE_MOTOR_ID_J2) ? UNITREE_MODE_STOP : UNITREE_MODE_FOC;
        int32_t pos_des;
        memcpy(&pos_des, tx_data + 7, sizeof(pos_des));
        unitree_commanded[axis] = pos_des;
        if (kp > 0U)
            unitree_positions[axis] = pos_des;
    }
    else
    {
        modes[axis] = UNITREE_MODE_STOP;
    }

    memset(rs485_rx_payload, 0, sizeof(rs485_rx_payload));
    rs485_rx_payload[0] = UNITREE_FBK_HEAD0;
    rs485_rx_payload[1] = UNITREE_FBK_HEAD1;
    rs485_rx_payload[2] = (uint8_t)((id & 0x0FU) | ((modes[axis] & 0x07U) << 4));
    memcpy(rs485_rx_payload + 7, &unitree_positions[axis], 4);
    rs485_rx_payload[11] = 32U;
    uint16_t status_word = (unitree_fault && id == UNITREE_MOTOR_ID_J3) ? 2U : 0U;
    rs485_rx_payload[12] = (uint8_t)(status_word & 0xFFU);
    rs485_rx_payload[13] = (uint8_t)((status_word >> 8) & 0xFFU);
    uint16_t crc = Unitree_CrcCcitt(0x0000U, rs485_rx_payload, 14U);
    if (unitree_bad_crc && id == UNITREE_MOTOR_ID_J2)
        crc ^= 0xFFFFU;
    rs485_rx_payload[14] = (uint8_t)(crc & 0xFFU);
    rs485_rx_payload[15] = (uint8_t)((crc >> 8) & 0xFFU);
    rs485_rx_ready = true;
    return RS485_BUS_OK;
}

Rs485BusStatus Rs485Bus_PollRx(uint8_t *rx_data, size_t max_len, size_t *out_len)
{
    if (!rs485_rx_ready)
        return RS485_BUS_PENDING;
    assert(max_len >= UNITREE_FBK_BYTES);
    memcpy(rx_data, rs485_rx_payload, UNITREE_FBK_BYTES);
    *out_len = UNITREE_FBK_BYTES;
    rs485_rx_ready = false;
    return RS485_BUS_OK;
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
        assert(can_reads > 4U && rs485_reads > 2U && !can_writes && !rs485_writes && !gpio_reads);
        return 0;
    }

    PollFor(40);
    int16_t actual[AXIS_COUNT] = {0};
    assert(!MoteusBus_CanExecute() && io.write_joints(actual) != MOTION_PROGRAM_OK &&
           can_writes == 0 && rs485_writes == 0);

    connected = AXIS_COUNT;
    wrong_model = true;
    PollFor(30);
    assert(!MoteusBus_CanExecute() && can_writes == 0 && rs485_writes == 0);

    wrong_model = false;
    PollFor(30);
    if (ARM_BUS_PERMIT_MODE == ARM_BUS_PERMIT_GPIO_J3)
    {
        assert(MoteusBus_CanExecute() && !MoteusBus_CanTeach() && io.start_teach() != MOTION_PROGRAM_OK &&
               can_writes == 0 && rs485_writes == 0);
        support = true;
    }
    else
    {
        /* Arm-R9F external hardware safety mode: no PB0/PB1 GPIO reads required. */
        assert(MoteusBus_CanExecute() && MoteusBus_CanTeach() && gpio_reads == 0U);
    }

    if (strcmp(argv[1], "partial") == 0)
    {
        drop_node = 6;
        assert(io.start_teach() != MOTION_PROGRAM_OK && can_writes >= 3 && rs485_writes >= 2);
    }
    else
    {
        assert(io.start_teach() == MOTION_PROGRAM_OK && can_writes >= 4 && rs485_writes >= 2);
        /* Move both a CAN FD moteus joint (J6 = +90 deg) and RS-485 Unitree joints (J2 = +45 deg, J3 = -30 deg). */
        moteus_positions[5] = 25000;
        unitree_positions[1] = Unitree_JointCdegToRotorCounts(4500);
        unitree_positions[2] = Unitree_JointCdegToRotorCounts(-3000);
        PollFor(20);
        assert(io.read_joints(actual) == MOTION_PROGRAM_OK);
        assert(actual[5] == 9000 && actual[1] == 4500 && actual[2] == -3000);
        assert(moteus_commanded[5] == moteus_positions[5]);
        assert(io.stop() == MOTION_PROGRAM_OK);

        support = false;
        int16_t target[AXIS_COUNT] = {0, 3000, -1500, 0, 0, 9000};
        assert(io.write_joints(target) == MOTION_PROGRAM_OK);
        PollFor(20);
        assert(io.read_joints(actual) == MOTION_PROGRAM_OK);
        assert(actual[1] == 3000 && actual[2] == -1500 && actual[5] == 9000);

        if (strcmp(argv[1], "stale") == 0)
            wrong_address = true;
        else if (strcmp(argv[1], "reboot") == 0)
            corrupt_mode = true;
        else if (strcmp(argv[1], "unitree-crc") == 0)
            unitree_bad_crc = true;
        else if (strcmp(argv[1], "unitree-fault") == 0)
            unitree_fault = true;
        else if (strcmp(argv[1], "unitree-drop") == 0)
            drop_node = UNITREE_MOTOR_ID_J2;
        else if (strcmp(argv[1], "unitree-reboot") == 0)
            unitree_reboot = true;
        else
            permit = false;
        PollFor(35);
    }

    assert(io.stop() != MOTION_PROGRAM_OK);
    unsigned can_before = can_writes;
    unsigned rs_before = rs485_writes;
    corrupt_mode = wrong_address = unitree_bad_crc = unitree_fault = unitree_reboot = false;
    drop_node = 0;
    permit = true;
    memset(modes, 0, sizeof(modes));
    PollFor(50);
    assert(!MoteusBus_CanExecute() && io.write_joints(actual) != MOTION_PROGRAM_OK &&
           can_writes == can_before && rs485_writes == rs_before);
    printf("Mixed CAN FD + RS-485 GO-M8010-6 bus scenario '%s' passed\n", argv[1]);
    return 0;
}
