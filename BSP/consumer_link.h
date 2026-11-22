#ifndef __CONSUMER_LINK_H
#define __CONSUMER_LINK_H

#include "consumer_device.h"
#include <stddef.h>

#define CONSUMER_LINK_MAGIC_FIRST 0xA6U
#define CONSUMER_LINK_MAGIC_SECOND 0x43U
#define CONSUMER_LINK_VERSION 1U
#define CONSUMER_LINK_HEADER_BYTES 18U
#define CONSUMER_LINK_CRC_BYTES 4U
#define CONSUMER_LINK_MIN_FRAME (CONSUMER_LINK_HEADER_BYTES + CONSUMER_LINK_CRC_BYTES)
#define CONSUMER_LINK_MAX_PAYLOAD 64U
#define CONSUMER_LINK_MAX_FRAME (CONSUMER_LINK_MIN_FRAME + CONSUMER_LINK_MAX_PAYLOAD)
#define CONSUMER_LINK_REPLY_PAYLOAD 24U
#define CONSUMER_LINK_REPLY_BYTES (CONSUMER_LINK_MIN_FRAME + CONSUMER_LINK_REPLY_PAYLOAD)
#define CONSUMER_LINK_REPLY_BIT 0x80U

typedef enum
{
    CONSUMER_LINK_STATUS = 1,
    CONSUMER_LINK_HEARTBEAT = 2,
    CONSUMER_LINK_ACTION_START = 3,
    CONSUMER_LINK_ACTION_CANCEL = 4,
    CONSUMER_LINK_UPDATE_PREPARE = 5
} ConsumerLinkCommand;

typedef enum
{
    CONSUMER_LINK_OK,
    CONSUMER_LINK_BAD_ARGUMENT,
    CONSUMER_LINK_BAD_FRAME,
    CONSUMER_LINK_BAD_CRC
} ConsumerLinkResult;

/* Call from the consumer control task with one complete frame from a trusted board link.
 * The reply describes command acceptance and current state; malformed frames have no reply. */
ConsumerLinkResult ConsumerLink_HandleFrame(ConsumerDevice *device, const uint8_t *request,
                                            size_t request_size, uint8_t *reply,
                                            size_t reply_capacity, size_t *reply_size,
                                            uint32_t now_ms);
#endif
