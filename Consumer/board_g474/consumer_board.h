#ifndef __CONSUMER_BOARD_H
#define __CONSUMER_BOARD_H

#include "motion_program.h"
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
bool ConsumerBoard_CanOta(void);
bool ConsumerBoard_ReadByte(uint8_t *byte);
ConsumerBoardWriteResult ConsumerBoard_Write(const uint8_t *data, size_t count);
MotionProgramResult ConsumerBoard_OtaBegin(uint32_t image_bytes, uint32_t expected_crc);
MotionProgramResult ConsumerBoard_OtaWrite(uint32_t offset, const uint8_t *data, uint32_t length);
MotionProgramResult ConsumerBoard_OtaValidate(uint32_t image_bytes, uint32_t expected_crc);
void ConsumerBoard_OtaApplyAndReboot(void);

#endif
