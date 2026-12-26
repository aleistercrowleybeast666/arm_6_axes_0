#ifndef __BLE_SERVICE_H
#define __BLE_SERVICE_H

#include "ble_remote.h"
#include "device_config.h"

typedef enum {
    BLE_SERVICE_OK = 0, BLE_SERVICE_UNAVAILABLE, BLE_SERVICE_BUSY, BLE_SERVICE_INVALID
} BleServiceResult;

BleServiceResult BleService_Init(void);
void BleService_Connect(uint16_t connection);
void BleService_Disconnect(void);
uint32_t BleService_GetConnectionEpoch(void);
void BleService_OpenWindow(uint32_t epoch, const DeviceConfig *config);
void BleService_CloseWindow(void);
bool BleService_IsCurrent(uint32_t generation);
BleServiceResult BleService_Read(uint16_t connection, bool challenge, uint8_t value[BLE_REMOTE_BYTES]);
BleServiceResult BleService_Submit(uint16_t connection, const uint8_t value[BLE_REMOTE_BYTES]);

#endif
