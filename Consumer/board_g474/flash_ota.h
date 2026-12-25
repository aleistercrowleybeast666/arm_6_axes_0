#ifndef __FLASH_OTA_H
#define __FLASH_OTA_H

#include "motion_program.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* STM32G474RET6 (512 KiB Flash) layout:
 *   0x08000000 .. 0x08007FFF (32 KiB)  : Resident bootloader (never erased by OTA)
 *   0x08008000 .. 0x0803FFFF (224 KiB) : Active application (Bank 1)
 *   0x08040000 .. 0x08077FFF (224 KiB) : OTA staging image (Bank 2)
 *   0x0807E000 .. 0x0807EFFF (4 KiB)   : Committed app metadata (4 KiB aligned)
 *   0x0807F000 .. 0x0807FFFF (4 KiB)   : Pending OTA metadata (4 KiB aligned) */
#define FLASH_OTA_BOOT_ADDR 0x08000000UL
#define FLASH_OTA_APP_ADDR 0x08008000UL
#define FLASH_OTA_APP_END 0x08040000UL
#define FLASH_OTA_STAGE_ADDR 0x08040000UL
#define FLASH_OTA_APP_META_ADDR 0x0807E000UL
#define FLASH_OTA_PENDING_META_ADDR 0x0807F000UL
#define FLASH_OTA_MIN_BYTES 512U
#define FLASH_OTA_MAX_BYTES (224U * 1024U)

typedef struct
{
    uint32_t magic;
    uint32_t size;
    uint32_t crc32;
    uint32_t checksum;
} FlashOtaRecord;

MotionProgramResult FlashOta_Begin(uint32_t image_bytes, uint32_t expected_crc);
MotionProgramResult FlashOta_Write(uint32_t offset, const uint8_t *data, uint32_t length);
MotionProgramResult FlashOta_ValidateAndCommitPending(uint32_t image_bytes, uint32_t expected_crc);
void FlashOta_Reboot(void);
bool FlashOta_IsActive(void);

/* Bootloader helpers (resident in 0x08000000..0x08007FFF). */
bool FlashOta_HasValidPending(FlashOtaRecord *out);
bool FlashOta_InstallPending(void);
void FlashOta_ClearPending(void);
bool FlashOta_HasValidApp(void);

#endif
