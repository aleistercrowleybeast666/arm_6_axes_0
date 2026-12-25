#include "moteus_protocol.h"
#include <assert.h>
#include <string.h>

int main(void)
{
    uint8_t data[MOTEUS_REQUEST_BYTES];
    static const uint8_t query[] = {0x11, 0x00, 0x1a, 0x01, 0x11, 0x0c, 0x11, 0x0f,
                                    0x1b, 0x80, 0x02, 0x13, 0x23, 0x11, 0x2b, 0x50};
    assert(Moteus_EncodeRequest(data, MOTEUS_QUERY, 0) == sizeof(query));
    assert(memcmp(query, data, sizeof(query)) == 0);
    /* -90 deg = -0.25 turns = -25000 int32 units. */
    static const uint8_t position[] = {0x01, 0x00, 0x0a, 0x0a, 0x20, 0x58, 0x9e, 0xff, 0xff, 0,    0,   0, 0,
                                       0x03, 0x23, 0x7f, 0x7f, 0x02, 0x01, 0x27, 0x05, 0x01, 0x2b, 0x7f};
    assert(Moteus_EncodeRequest(data, MOTEUS_POSITION, -9000) == MOTEUS_REQUEST_BYTES);
    assert(memcmp(position, data, sizeof(position)) == 0);
    assert(memcmp(query, data + sizeof(position), sizeof(query)) == 0);
    for (unsigned i = sizeof(position) + sizeof(query); i < sizeof(data); i++)
        assert(data[i] == 0x50);
    assert(Moteus_EncodeRequest(data, MOTEUS_HAND_GUIDANCE, 9000) == MOTEUS_REQUEST_BYTES);
    assert(data[15] == 0 && data[16] == 0 && data[17] == 0 && data[23] == 0);
    uint8_t reply[MOTEUS_REPLY_BYTES] = {
        0x21, 0x00, 0x0a, 0x2a, 0x01, 0x58, 0x9e, 0xff, 0xff, 0x0b, 0,    0,    0,    0x21, 0x0c, 2,
        0x21, 0x0f, 0,    0x2b, 0x80, 2,    0,    0,    0,    0,    0,    1,    1,    0,    5,    0,
        0,    0,    0x23, 0x23, 127,  127,  2,    0x21, 0x2b, 127,  0x50, 0x50, 0x50, 0x50, 0x50, 0x50};
    MoteusFeedback feedback;
    assert(Moteus_DecodeReply(reply, sizeof(reply), MOTEUS_POSITION, &feedback) == MOTEUS_REPLY_OK);
    assert(feedback.mode == 10 && feedback.position_cdeg == -9000 && feedback.velocity_1e5_tps == 11);
    assert(Moteus_DecodeReply(reply, sizeof(reply) - 1, MOTEUS_QUERY, &feedback) == MOTEUS_REPLY_INVALID);
    assert(Moteus_DecodeReply(reply, sizeof(reply), MOTEUS_HAND_GUIDANCE, &feedback) == MOTEUS_REPLY_INVALID);
    reply[30] = 4;
    assert(Moteus_DecodeReply(reply, sizeof(reply), MOTEUS_QUERY, &feedback) == MOTEUS_REPLY_WRONG_DRIVER);
    reply[30] = 5;
    reply[22] = 1;
    assert(Moteus_DecodeReply(reply, sizeof(reply), MOTEUS_QUERY, &feedback) == MOTEUS_REPLY_WRONG_DRIVER);
    reply[22] = 0;
    reply[15] = 1;
    assert(Moteus_DecodeReply(reply, sizeof(reply), MOTEUS_QUERY, &feedback) == MOTEUS_REPLY_UNREFERENCED);
    reply[15] = 2;
    reply[18] = 33;
    assert(Moteus_DecodeReply(reply, sizeof(reply), MOTEUS_QUERY, &feedback) == MOTEUS_REPLY_FAULT);
    reply[18] = 0;
    memset(reply + 5, 0x7f, 4);
    assert(Moteus_DecodeReply(reply, sizeof(reply), MOTEUS_QUERY, &feedback) == MOTEUS_REPLY_INVALID);
    return 0;
}
