#include "moteus_protocol.h"
#include <limits.h>
#include <string.h>

/* moteus multiplex protocol. Integer positions use 1/100000 output turn,
 * int8 gains use 1/127, int8 torque uses 0.5 Nm, int8 time uses 10 ms. */
#define MOTEUS_POSITION_MODE 10U
#define MOTEUS_OUTPUT_REFERENCED 2U
#define MOTEUS_MAX_TORQUE_HALF_NM 2U
#define MOTEUS_WATCHDOG_10MS 5U
#define MOTEUS_FULL_GAIN 127U
#define MOTEUS_NOP 0x50U
#define MOTEUS_MODEL_NUMBER 0U
#define MOTEUS_REGISTER_MAP_VERSION 5U

static uint32_t Moteus_ReadU32(const uint8_t *data)
{
    uint32_t value;
    memcpy(&value, data, sizeof(value));
    return value;
}

size_t Moteus_EncodeRequest(uint8_t data[MOTEUS_REQUEST_BYTES], MoteusCommand command, int16_t position_cdeg)
{
    /* Read mode, output position/velocity, home, fault, identity (0x100..102),
     * Kp/Kd/torque limit (0x23..25) and integral clamp (0x2b). */
    static const uint8_t query[] = {0x11, 0x00, 0x1a, 0x01, 0x11, 0x0c, 0x11, 0x0f,
                                    0x1b, 0x80, 0x02, 0x13, 0x23, 0x11, 0x2b};
    memset(data, MOTEUS_NOP, MOTEUS_REQUEST_BYTES);
    if (command == MOTEUS_QUERY)
    {
        memcpy(data, query, sizeof(query));
        return MOTEUS_QUERY_BYTES;
    }
    uint32_t position_units = (uint32_t)((int32_t)position_cdeg * 25 / 9);
    const uint8_t setpoints[] = {
        0x01,
        0x00,
        MOTEUS_POSITION_MODE,
        0x0a,
        0x20,
        (uint8_t)position_units,
        (uint8_t)(position_units >> 8),
        (uint8_t)(position_units >> 16),
        (uint8_t)(position_units >> 24),
        0,
        0,
        0,
        0, /* zero velocity */
        0x03,
        0x23,
        command == MOTEUS_HAND_GUIDANCE ? 0 : MOTEUS_FULL_GAIN,
        command == MOTEUS_HAND_GUIDANCE ? 0 : MOTEUS_FULL_GAIN,
        command == MOTEUS_HAND_GUIDANCE ? 0 : MOTEUS_MAX_TORQUE_HALF_NM,
        0x01,
        0x27,
        MOTEUS_WATCHDOG_10MS,
        0x01,
        0x2b,
        command == MOTEUS_HAND_GUIDANCE ? 0 : MOTEUS_FULL_GAIN,
    };
    _Static_assert(sizeof(setpoints) + sizeof(query) <= MOTEUS_REQUEST_BYTES, "Request exceeds CAN DLC");
    memcpy(data, setpoints, sizeof(setpoints));
    memcpy(data + sizeof(setpoints), query, sizeof(query));
    return MOTEUS_REQUEST_BYTES;
}

MoteusReplyResult Moteus_DecodeReply(const uint8_t *data, size_t length, MoteusCommand expected,
                                     MoteusFeedback *feedback)
{
    if (data == NULL || feedback == NULL || length != MOTEUS_REPLY_BYTES || data[0] != 0x21 ||
        data[1] != 0x00 || data[3] != 0x2a || data[4] != 0x01 || data[13] != 0x21 || data[14] != 0x0c ||
        data[16] != 0x21 || data[17] != 0x0f || data[19] != 0x2b || data[20] != 0x80 || data[21] != 0x02 ||
        data[34] != 0x23 || data[35] != 0x23 || data[39] != 0x21 || data[40] != 0x2b)
    {
        return MOTEUS_REPLY_INVALID;
    }
    for (size_t i = 42; i < length; ++i)
        if (data[i] != MOTEUS_NOP)
            return MOTEUS_REPLY_INVALID;
    if (Moteus_ReadU32(data + 22) != MOTEUS_MODEL_NUMBER || !Moteus_ReadU32(data + 26) ||
        Moteus_ReadU32(data + 30) != MOTEUS_REGISTER_MAP_VERSION)
        return MOTEUS_REPLY_WRONG_DRIVER;
    if (expected != MOTEUS_QUERY)
    {
        uint8_t gain = expected == MOTEUS_HAND_GUIDANCE ? 0 : MOTEUS_FULL_GAIN;
        uint8_t torque = expected == MOTEUS_HAND_GUIDANCE ? 0 : MOTEUS_MAX_TORQUE_HALF_NM;
        if (data[36] != gain || data[37] != gain || data[38] != torque || data[41] != gain)
            return MOTEUS_REPLY_INVALID;
    }
    if (data[15] != MOTEUS_OUTPUT_REFERENCED)
    {
        return MOTEUS_REPLY_UNREFERENCED;
    }
    if (data[18] != 0 || data[2] == 1U || data[2] == 11U)
    {
        return MOTEUS_REPLY_FAULT;
    }
    int32_t units;
    /* Both supported targets use little-endian two's complement. */
    memcpy(&units, data + 5, sizeof(units));
    int64_t position_cdeg = ((int64_t)units * 9 + (units < 0 ? -12 : 12)) / 25;
    if (position_cdeg < INT16_MIN || position_cdeg > INT16_MAX)
    {
        return MOTEUS_REPLY_INVALID;
    }
    feedback->position_cdeg = (int16_t)position_cdeg;
    feedback->mode = data[2];
    memcpy(&feedback->velocity_1e5_tps, data + 9, sizeof(feedback->velocity_1e5_tps));
    if (feedback->velocity_1e5_tps == INT32_MIN)
    {
        return MOTEUS_REPLY_INVALID;
    }
    return MOTEUS_REPLY_OK;
}
