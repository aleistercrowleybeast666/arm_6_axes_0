#ifndef __BOARD_LINK_H
#define __BOARD_LINK_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    BOARD_LINK_OK = 0,
    BOARD_LINK_UNCONFIGURED,
    BOARD_LINK_ERROR
} BoardLinkResult;

typedef struct {
    bool fresh;
    uint32_t model_id;
    uint32_t calibration_rev;
    uint8_t state;
    uint8_t flags;
} BoardLinkStatus;

BoardLinkResult BoardLink_Init(void);
BoardLinkStatus BoardLink_GetStatus(void);

#endif
