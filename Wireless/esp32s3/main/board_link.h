#ifndef __BOARD_LINK_H
#define __BOARD_LINK_H

#include "motion_wire.h"
#include "esp_partition.h"

typedef enum {
    BOARD_LINK_OK = 0,
    BOARD_LINK_REJECTED,
    BOARD_LINK_UNCONFIGURED,
    BOARD_LINK_ERROR
} BoardLinkResult;

typedef struct {
    bool fresh;
    uint32_t boot, count, file_bytes, model_id, owner;
    uint8_t result, state, flags, motion_result;
} BoardLinkStatus;

BoardLinkResult BoardLink_Init(void);
BoardLinkStatus BoardLink_GetStatus(void);
/* Only the foreground BLE worker may renew this move, never the automatic heartbeat. */
BoardLinkResult BoardLink_MoveManual(uint32_t boot, const uint8_t payload[MOTION_WIRE_MOVE_JOINTS_BYTES],
                                    BoardLinkStatus *out);
BoardLinkResult BoardLink_Exchange(MotionWireCommand command, uint32_t boot, const uint8_t *payload,
                                   size_t length, uint8_t *extra, size_t extra_length, BoardLinkStatus *out);
BoardLinkResult BoardLink_FlashStm32(const esp_partition_t *partition, uint32_t image_bytes,
                                     uint32_t expected_crc);

#endif
