#ifndef __MOTION_WIRE_H
#define __MOTION_WIRE_H

#include "motion_program.h"
#include <string.h>

/* v2 is local to the two processors. Every multibyte field is little endian. */
#define MOTION_WIRE_HEADER 14U
#define MOTION_WIRE_CRC 4U
#define MOTION_WIRE_CHUNK 256U
#define MOTION_WIRE_STATUS_BYTES 20U
#define MOTION_WIRE_MOVE_JOINTS_BYTES 18U /* u32 owner + 6*s16 q_cdeg + u16 speed_pct */
#define MOTION_WIRE_TELEMETRY_BYTES 24U   /* 6*s16 q_cdeg + 6*s16 tau_grav_cnm */
#define MOTION_WIRE_MAX_PAYLOAD (MOTION_WIRE_STATUS_BYTES + MOTION_WIRE_CHUNK)
#define MOTION_WIRE_MAX_FRAME (MOTION_WIRE_HEADER + MOTION_WIRE_MAX_PAYLOAD + MOTION_WIRE_CRC)
#define MOTION_WIRE_RESPONSE 0x80U
#define MOTION_WIRE_EXECUTE 1U
#define MOTION_WIRE_TEACH 2U
#define MOTION_WIRE_OTA_STM 4U

typedef enum {
    MOTION_WIRE_STATUS = 1,
    MOTION_WIRE_BEGIN,
    MOTION_WIRE_WRITE,
    MOTION_WIRE_COMMIT,
    MOTION_WIRE_START,
    MOTION_WIRE_STOP,
    MOTION_WIRE_TEACH_START,
    MOTION_WIRE_TEACH_FINISH,
    MOTION_WIRE_READ,
    MOTION_WIRE_OTA_BEGIN,
    MOTION_WIRE_OTA_WRITE,
    MOTION_WIRE_OTA_APPLY,
    MOTION_WIRE_RETURN_INIT,
    MOTION_WIRE_MOVE_JOINTS,
    MOTION_WIRE_GET_JOINTS
} MotionWireCommand;

static inline uint32_t MotionWire_ReadU32(const uint8_t *data)
{
    return (uint32_t)data[0] | (uint32_t)data[1] << 8 | (uint32_t)data[2] << 16 | (uint32_t)data[3] << 24;
}

static inline void MotionWire_WriteU32(uint8_t *data, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) data[i] = (uint8_t)(value >> (i * 8));
}

static inline uint16_t MotionWire_ReadU16(const uint8_t *data)
{
    return (uint16_t)((uint16_t)data[0] | ((uint16_t)data[1] << 8));
}

static inline int16_t MotionWire_ReadS16(const uint8_t *data)
{
    uint16_t raw = MotionWire_ReadU16(data);
    int16_t value;
    memcpy(&value, &raw, sizeof(value));
    return value;
}

static inline void MotionWire_WriteU16(uint8_t *data, uint16_t value)
{
    data[0] = (uint8_t)(value & 0xFFU);
    data[1] = (uint8_t)((value >> 8) & 0xFFU);
}

static inline void MotionWire_WriteS16(uint8_t *data, int16_t value)
{
    uint16_t raw;
    memcpy(&raw, &value, sizeof(raw));
    MotionWire_WriteU16(data, raw);
}

static inline size_t MotionWire_GetLength(const uint8_t *packet)
{
    return (size_t)packet[4] | (size_t)packet[5] << 8;
}

static inline size_t MotionWire_Seal(uint8_t *packet, uint8_t command, uint32_t boot, uint32_t request, size_t length)
{
    packet[0] = 0xa6;
    packet[1] = 0x43;
    packet[2] = 2;
    packet[3] = command;
    packet[4] = (uint8_t)length;
    packet[5] = (uint8_t)(length >> 8);
    MotionWire_WriteU32(packet + 6, boot);
    MotionWire_WriteU32(packet + 10, request);
    size_t end = MOTION_WIRE_HEADER + length;
    MotionWire_WriteU32(packet + end, TrackCrc_Compute(packet, end));
    return end + MOTION_WIRE_CRC;
}

static inline bool MotionWire_IsValid(const uint8_t *packet, size_t size)
{
    if (size < MOTION_WIRE_HEADER + MOTION_WIRE_CRC || size > MOTION_WIRE_MAX_FRAME ||
        packet[0] != 0xa6 || packet[1] != 0x43 || packet[2] != 2 ||
        MotionWire_GetLength(packet) != size - MOTION_WIRE_HEADER - MOTION_WIRE_CRC) return false;
    return MotionWire_ReadU32(packet + size - MOTION_WIRE_CRC) == TrackCrc_Compute(packet, size - MOTION_WIRE_CRC);
}
#endif
