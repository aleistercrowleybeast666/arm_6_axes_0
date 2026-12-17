#ifndef __BOARD_LINK_H
#define __BOARD_LINK_H
#include "motion_wire.h"

typedef enum {
    BOARD_LINK_OK,
    BOARD_LINK_UNCONFIGURED,
    BOARD_LINK_ERROR,
    BOARD_LINK_REJECTED
} BoardLinkResult;

typedef struct {
    bool fresh;
    uint8_t state, flags, result, motion_result;
    uint32_t boot, count, file_bytes, model_id, owner;
} BoardLinkStatus;

BoardLinkResult BoardLink_Init(void);
BoardLinkStatus BoardLink_GetStatus(void);
BoardLinkResult BoardLink_Exchange(MotionWireCommand command, uint32_t boot, const uint8_t *payload,
                                   size_t length, uint8_t *extra, size_t extra_length, BoardLinkStatus *out);
#endif
