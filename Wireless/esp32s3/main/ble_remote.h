#ifndef __BLE_REMOTE_H
#define __BLE_REMOTE_H

#include "board_link.h"

/* Fixed ATT values fit the minimum MTU (23). See docs/ARM_R9F_BLE.md. */
#define BLE_REMOTE_BYTES 20U
#define BLE_REMOTE_HEADER 8U
#define BLE_REMOTE_VERSION 1U
#define BLE_REMOTE_STOP 4U
#define BLE_REMOTE_POINT 5U
#define BLE_REMOTE_FROM 0x81U
#define BLE_REMOTE_TO 0x82U
#define BLE_REMOTE_VALID 4U
#define BLE_REMOTE_CLAIMED 16U
#define BLE_REMOTE_OWNED 32U

typedef enum {
    BLE_REMOTE_OK = 0, BLE_REMOTE_AUTH, BLE_REMOTE_PAIR, BLE_REMOTE_LOCKED, BLE_REMOTE_BUSY,
    BLE_REMOTE_LINK, BLE_REMOTE_LIMIT, BLE_REMOTE_BAD_FRAME, BLE_REMOTE_REPLAY,
    BLE_REMOTE_REJECTED, BLE_REMOTE_STOP_UNCONFIRMED, BLE_REMOTE_EXPIRED, BLE_REMOTE_START_POSE
} BleRemoteResult;

typedef struct {
    uint32_t generation, boot, owner;
    uint16_t last_seq, ack;
    BleRemoteResult result;
    bool claimed, stopping;
} BleRemote;

typedef struct {
    uint32_t generation, signed_boot;
    uint8_t seconds, command[BLE_REMOTE_HEADER];
    uint8_t from[BLE_REMOTE_BYTES], to[BLE_REMOTE_BYTES];
    bool live, received, verified;
} BleRemoteInput;

/* Called by one worker only. The GATT callbacks never access its state. */
void BleRemote_Poll(BleRemote *remote, const BleRemoteInput *input, uint8_t snapshot[BLE_REMOTE_BYTES]);

#endif
