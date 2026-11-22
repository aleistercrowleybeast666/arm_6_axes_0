#include "consumer_link.h"
#include "track_format.h"

#define LINK_COMMAND_OFFSET 3U
#define LINK_LENGTH_OFFSET 4U
#define LINK_SESSION_OFFSET 6U
#define LINK_REQUEST_ID_OFFSET 14U
#define LINK_START_BYTES 20U
#define LINK_CANCEL_BYTES 8U
#define LINK_UPDATE_BYTES 20U

static uint32_t ConsumerLink_Read32(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 |
           (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

static void ConsumerLink_Write32(uint8_t *bytes, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i)
        bytes[i] = (uint8_t)(value >> (8U * i));
}

static ConsumerDeviceResult ConsumerLink_Dispatch(ConsumerDevice *device, uint8_t command,
                                                   const uint8_t *payload, size_t length,
                                                   uint32_t request_id, uint32_t now_ms)
{
    switch (command)
    {
    case CONSUMER_LINK_STATUS:
        if (length != 0U)
            return CONSUMER_DEVICE_BAD_ARGUMENT;
        ConsumerDevice_Step(device, now_ms);
        return CONSUMER_DEVICE_OK;
    case CONSUMER_LINK_HEARTBEAT:
        return length == 0U ? ConsumerDevice_Heartbeat(device, now_ms) : CONSUMER_DEVICE_BAD_ARGUMENT;
    case CONSUMER_LINK_ACTION_START:
    {
        if (length != LINK_START_BYTES)
            return CONSUMER_DEVICE_BAD_ARGUMENT;
        ConsumerDeviceAction action = {
            .request_id = request_id,
            .action_key = ConsumerLink_Read32(payload + 4),
            .model_id = ConsumerLink_Read32(payload + 8),
            .calibration_revision = ConsumerLink_Read32(payload + 12),
            .action_crc32 = ConsumerLink_Read32(payload + 16)
        };
        return ConsumerDevice_StartAction(device, ConsumerLink_Read32(payload), &action, now_ms);
    }
    case CONSUMER_LINK_ACTION_CANCEL:
        if (length != LINK_CANCEL_BYTES)
            return CONSUMER_DEVICE_BAD_ARGUMENT;
        return ConsumerDevice_CancelAction(device, ConsumerLink_Read32(payload),
                                           ConsumerLink_Read32(payload + 4), now_ms);
    case CONSUMER_LINK_UPDATE_PREPARE:
    {
        if (length != LINK_UPDATE_BYTES)
            return CONSUMER_DEVICE_BAD_ARGUMENT;
        ConsumerDeviceUpdate update = {
            .request_id = request_id,
            .staging_id = ConsumerLink_Read32(payload + 4),
            .target_id = ConsumerLink_Read32(payload + 8),
            .image_bytes = ConsumerLink_Read32(payload + 12),
            .version = ConsumerLink_Read32(payload + 16)
        };
        return ConsumerDevice_PrepareUpdate(device, ConsumerLink_Read32(payload), &update, now_ms);
    }
    default:
        return CONSUMER_DEVICE_UNKNOWN_COMMAND;
    }
}

ConsumerLinkResult ConsumerLink_HandleFrame(ConsumerDevice *device, const uint8_t *request,
                                            size_t request_size, uint8_t *reply,
                                            size_t reply_capacity, size_t *reply_size,
                                            uint32_t now_ms)
{
    if (reply_size)
        *reply_size = 0;
    if (!device || !request || !reply || !reply_size || reply_capacity < CONSUMER_LINK_REPLY_BYTES)
        return CONSUMER_LINK_BAD_ARGUMENT;
    if (request_size < CONSUMER_LINK_MIN_FRAME || request_size > CONSUMER_LINK_MAX_FRAME ||
        request[0] != CONSUMER_LINK_MAGIC_FIRST || request[1] != CONSUMER_LINK_MAGIC_SECOND ||
        request[2] != CONSUMER_LINK_VERSION || (request[LINK_COMMAND_OFFSET] & CONSUMER_LINK_REPLY_BIT))
        return CONSUMER_LINK_BAD_FRAME;
    size_t length = (size_t)request[LINK_LENGTH_OFFSET] | (size_t)request[LINK_LENGTH_OFFSET + 1] << 8;
    if (length > CONSUMER_LINK_MAX_PAYLOAD || request_size != CONSUMER_LINK_MIN_FRAME + length)
        return CONSUMER_LINK_BAD_FRAME;
    size_t body_size = CONSUMER_LINK_HEADER_BYTES + length;
    if (ConsumerLink_Read32(request + body_size) != TrackCrc_Compute(request, body_size))
        return CONSUMER_LINK_BAD_CRC;

    uint8_t command = request[LINK_COMMAND_OFFSET];
    uint64_t session = ConsumerLink_Read32(request + LINK_SESSION_OFFSET) |
                       (uint64_t)ConsumerLink_Read32(request + LINK_SESSION_OFFSET + 4) << 32;
    uint32_t request_id = ConsumerLink_Read32(request + LINK_REQUEST_ID_OFFSET);
    ConsumerDeviceStatus status;
    ConsumerDevice_GetStatus(device, &status);
    ConsumerDeviceResult result = CONSUMER_DEVICE_BAD_SESSION;
    if ((command == CONSUMER_LINK_STATUS && session == 0U) || session == status.boot_session)
        result = ConsumerLink_Dispatch(device, command, request + CONSUMER_LINK_HEADER_BYTES,
                                       length, request_id, now_ms);
    ConsumerDevice_GetStatus(device, &status);

    reply[0] = CONSUMER_LINK_MAGIC_FIRST;
    reply[1] = CONSUMER_LINK_MAGIC_SECOND;
    reply[2] = CONSUMER_LINK_VERSION;
    reply[LINK_COMMAND_OFFSET] = command | CONSUMER_LINK_REPLY_BIT;
    reply[LINK_LENGTH_OFFSET] = CONSUMER_LINK_REPLY_PAYLOAD;
    reply[LINK_LENGTH_OFFSET + 1] = 0;
    ConsumerLink_Write32(reply + LINK_SESSION_OFFSET, (uint32_t)status.boot_session);
    ConsumerLink_Write32(reply + LINK_SESSION_OFFSET + 4, (uint32_t)(status.boot_session >> 32));
    ConsumerLink_Write32(reply + LINK_REQUEST_ID_OFFSET, request_id);
    uint8_t *payload = reply + CONSUMER_LINK_HEADER_BYTES;
    payload[0] = (uint8_t)result;
    payload[1] = (uint8_t)status.state;
    payload[2] = status.flags;
    payload[3] = 0;
    ConsumerLink_Write32(payload + 4, status.link_epoch);
    ConsumerLink_Write32(payload + 8, status.action_request_id);
    ConsumerLink_Write32(payload + 12, status.model_id);
    ConsumerLink_Write32(payload + 16, status.calibration_revision);
    ConsumerLink_Write32(payload + 20, status.update_request_id);
    const size_t reply_body = CONSUMER_LINK_HEADER_BYTES + CONSUMER_LINK_REPLY_PAYLOAD;
    ConsumerLink_Write32(reply + reply_body, TrackCrc_Compute(reply, reply_body));
    *reply_size = CONSUMER_LINK_REPLY_BYTES;
    return CONSUMER_LINK_OK;
}
