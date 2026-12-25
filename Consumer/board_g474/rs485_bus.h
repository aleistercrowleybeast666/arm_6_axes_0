#ifndef __RS485_BUS_H
#define __RS485_BUS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum
{
    RS485_BUS_OK = 0,
    RS485_BUS_PENDING,
    RS485_BUS_BUSY,
    RS485_BUS_ERROR
} Rs485BusStatus;

Rs485BusStatus Rs485Bus_Init(void);
void Rs485Bus_Deinit(void);
Rs485BusStatus Rs485Bus_StartExchange(const uint8_t *tx_data, size_t tx_len, size_t expected_rx_len);
Rs485BusStatus Rs485Bus_PollRx(uint8_t *rx_data, size_t max_len, size_t *out_len);
void Rs485Bus_Abort(void);

#endif
