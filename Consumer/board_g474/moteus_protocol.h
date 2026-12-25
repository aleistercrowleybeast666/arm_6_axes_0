#ifndef __MOTEUS_PROTOCOL_H
#define __MOTEUS_PROTOCOL_H

#include <stdint.h>
#include <stddef.h>

#define MOTEUS_QUERY_BYTES 16U
#define MOTEUS_REQUEST_BYTES 48U
#define MOTEUS_REPLY_BYTES 48U

typedef enum
{
    MOTEUS_QUERY,
    MOTEUS_POSITION,
    MOTEUS_HAND_GUIDANCE
} MoteusCommand;

typedef enum
{
    MOTEUS_REPLY_OK,
    MOTEUS_REPLY_INVALID,
    MOTEUS_REPLY_UNREFERENCED,
    MOTEUS_REPLY_FAULT,
    MOTEUS_REPLY_WRONG_DRIVER
} MoteusReplyResult;

typedef struct
{
    uint8_t mode;
    int16_t position_cdeg;
    int32_t velocity_1e5_tps;
} MoteusFeedback;

size_t Moteus_EncodeRequest(uint8_t data[MOTEUS_REQUEST_BYTES], MoteusCommand command, int16_t position_cdeg);
MoteusReplyResult Moteus_DecodeReply(const uint8_t *data, size_t length, MoteusCommand expected,
                                     MoteusFeedback *feedback);

#endif
