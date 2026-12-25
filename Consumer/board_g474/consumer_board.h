#ifndef __CONSUMER_BOARD_H
#define __CONSUMER_BOARD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum
{
    CONSUMER_BOARD_WRITE_OK,
    CONSUMER_BOARD_WRITE_BUSY,
    CONSUMER_BOARD_WRITE_INVALID
} ConsumerBoardWriteResult;

uint32_t ConsumerBoard_GetTickMs(void);
uint32_t ConsumerBoard_GetBootId(void);
bool ConsumerBoard_CanExecute(void);
bool ConsumerBoard_CanTeach(void);
bool ConsumerBoard_ReadByte(uint8_t *byte);
ConsumerBoardWriteResult ConsumerBoard_Write(const uint8_t *data, size_t count);

#endif
