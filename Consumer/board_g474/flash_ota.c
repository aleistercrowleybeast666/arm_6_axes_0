#include "flash_ota.h"
#include "stm32g4xx_hal.h"
#include "track_format.h"

#include <string.h>

#define FLASH_OTA_SRAM_START 0x20000400UL
#define FLASH_OTA_SRAM_END 0x20020000UL
#define FLASH_OTA_RESET_MIN (FLASH_OTA_APP_ADDR + 0x100UL)
#define FLASH_OTA_RESET_MAX (FLASH_OTA_APP_END - 1UL)
#define FLASH_OTA_DUAL_PAGE_BYTES 0x800U
#define FLASH_OTA_SINGLE_PAGE_BYTES 0x1000U
#define FLASH_OTA_BANK_BYTES 0x40000UL
#define FLASH_OTA_MAGIC_APP 0x41505031UL
#define FLASH_OTA_MAGIC_PENDING 0x4F544131UL
#define FLASH_OTA_ERASED_WORD 0xFFFFFFFFUL
#define FLASH_OTA_ALL_SR_ERRORS                                                                              \
    (FLASH_SR_EOP | FLASH_SR_OPERR | FLASH_SR_PROGERR | FLASH_SR_WRPERR | FLASH_SR_PGAERR |                 \
     FLASH_SR_SIZERR | FLASH_SR_PGSERR | FLASH_SR_MISERR | FLASH_SR_FASTERR | FLASH_SR_RDERR |              \
     FLASH_SR_OPTVERR)

static uint32_t ota_total_bytes;
static uint32_t ota_expected_crc;
static uint32_t ota_next_offset;
static uint8_t ota_dw_buf[8];
static uint32_t ota_dw_base;
static uint8_t ota_dw_fill;
static bool ota_active;

static void FlashOta_Unlock(void)
{
    if ((FLASH->CR & FLASH_CR_LOCK) != 0U)
    {
        FLASH->KEYR = FLASH_KEY1;
        FLASH->KEYR = FLASH_KEY2;
    }
}

static void FlashOta_Lock(void)
{
    FLASH->CR |= FLASH_CR_LOCK;
}

static bool FlashOta_WaitReady(void)
{
    while ((FLASH->SR & FLASH_SR_BSY) != 0U)
    {
    }
    uint32_t err = FLASH->SR & (FLASH_OTA_ALL_SR_ERRORS & ~FLASH_SR_EOP);
    FLASH->SR = FLASH_OTA_ALL_SR_ERRORS;
    return err == 0U;
}

static void FlashOta_ResetCaches(void)
{
    uint32_t acr = FLASH->ACR;
    FLASH->ACR = acr & ~(FLASH_ACR_ICEN | FLASH_ACR_DCEN);
    FLASH->ACR |= FLASH_ACR_ICRST | FLASH_ACR_DCRST;
    FLASH->ACR &= ~(FLASH_ACR_ICRST | FLASH_ACR_DCRST);
    FLASH->ACR = acr;
    __DSB();
    __ISB();
}

static bool FlashOta_EraseAddressRange(uint32_t start_addr, uint32_t length)
{
    if (start_addr < FLASH_OTA_APP_ADDR || length == 0U)
        return false;
    bool dual_bank = (FLASH->OPTR & FLASH_OPTR_DBANK) != 0U;
    uint32_t page_size = dual_bank ? FLASH_OTA_DUAL_PAGE_BYTES : FLASH_OTA_SINGLE_PAGE_BYTES;
    if ((start_addr & (page_size - 1U)) != 0U)
        return false;

    uint32_t end_addr = start_addr + ((length + page_size - 1U) & ~(page_size - 1U));
    bool ok = true;
    for (uint32_t addr = start_addr; addr < end_addr && ok; addr += page_size)
    {
        uint32_t offset = addr - FLASH_OTA_BOOT_ADDR;
        bool bank2 = dual_bank && (offset >= FLASH_OTA_BANK_BYTES);
        uint32_t page = bank2 ? ((offset - FLASH_OTA_BANK_BYTES) / page_size) : (offset / page_size);
        if (!FlashOta_WaitReady())
        {
            ok = false;
            break;
        }
        uint32_t cr = FLASH->CR & ~(FLASH_CR_PNB | FLASH_CR_BKER | FLASH_CR_PG | FLASH_CR_PER);
        cr |= FLASH_CR_PER | ((page << FLASH_CR_PNB_Pos) & FLASH_CR_PNB);
        if (bank2)
            cr |= FLASH_CR_BKER;
        FLASH->CR = cr;
        FLASH->CR |= FLASH_CR_STRT;
        ok = FlashOta_WaitReady();
        FLASH->CR &= ~(FLASH_CR_PER | FLASH_CR_BKER | FLASH_CR_PNB);
    }
    return ok;
}

static bool FlashOta_ProgramDoubleWord(uint32_t address, const uint8_t bytes[8])
{
    if ((address & 7UL) != 0UL || address < FLASH_OTA_APP_ADDR)
        return false;
    uint32_t w0, w1;
    memcpy(&w0, bytes, 4U);
    memcpy(&w1, bytes + 4U, 4U);
    if (!FlashOta_WaitReady())
        return false;
    FLASH->CR |= FLASH_CR_PG;
    *(volatile uint32_t *)address = w0;
    *(volatile uint32_t *)(address + 4UL) = w1;
    __DSB();
    bool ok = FlashOta_WaitReady();
    FLASH->CR &= ~FLASH_CR_PG;
    return ok && *(const volatile uint32_t *)address == w0 &&
           *(const volatile uint32_t *)(address + 4UL) == w1;
}

static bool FlashOta_ValidAppVectorTable(uint32_t base_addr)
{
    uint32_t initial_sp = *(const volatile uint32_t *)base_addr;
    uint32_t reset_vec = *(const volatile uint32_t *)(base_addr + 4UL);
    if ((initial_sp & 7UL) != 0UL || initial_sp < FLASH_OTA_SRAM_START || initial_sp > FLASH_OTA_SRAM_END)
        return false;
    if ((reset_vec & 1UL) == 0UL)
        return false;
    uint32_t reset_addr = reset_vec & ~1UL;
    return reset_addr >= FLASH_OTA_RESET_MIN && reset_addr <= FLASH_OTA_RESET_MAX;
}

static uint32_t FlashOta_RecordChecksum(uint32_t magic, uint32_t size, uint32_t crc32)
{
    return ~(magic ^ size ^ crc32);
}

static bool FlashOta_ReadRecord(uint32_t addr, uint32_t expected_magic, FlashOtaRecord *out)
{
    FlashOtaRecord rec;
    memcpy(&rec, (const void *)addr, sizeof(rec));
    if (rec.magic != expected_magic || rec.size < FLASH_OTA_MIN_BYTES || rec.size > FLASH_OTA_MAX_BYTES ||
        rec.checksum != FlashOta_RecordChecksum(rec.magic, rec.size, rec.crc32))
    {
        return false;
    }
    if (out != NULL)
        *out = rec;
    return true;
}

static bool FlashOta_IsRecordErased(uint32_t addr)
{
    const volatile uint32_t *words = (const volatile uint32_t *)addr;
    return words[0] == FLASH_OTA_ERASED_WORD && words[1] == FLASH_OTA_ERASED_WORD &&
           words[2] == FLASH_OTA_ERASED_WORD && words[3] == FLASH_OTA_ERASED_WORD;
}

static bool FlashOta_WriteRecord(uint32_t addr, uint32_t magic, uint32_t size, uint32_t crc32)
{
    FlashOtaRecord rec = {.magic = magic,
                          .size = size,
                          .crc32 = crc32,
                          .checksum = FlashOta_RecordChecksum(magic, size, crc32)};
    uint8_t raw[16];
    memcpy(raw, &rec, sizeof(raw));

    FlashOta_Unlock();
    FLASH->SR = FLASH_OTA_ALL_SR_ERRORS;
    bool ok = FlashOta_EraseAddressRange(addr, FLASH_OTA_SINGLE_PAGE_BYTES) &&
              FlashOta_ProgramDoubleWord(addr, raw) &&
              FlashOta_ProgramDoubleWord(addr + 8UL, raw + 8U);
    FlashOta_ResetCaches();
    FlashOta_Lock();
    return ok;
}

bool FlashOta_IsActive(void)
{
    return ota_active;
}

void FlashOta_ClearPending(void)
{
    if (FlashOta_IsRecordErased(FLASH_OTA_PENDING_META_ADDR))
        return;
    FlashOta_Unlock();
    FLASH->SR = FLASH_OTA_ALL_SR_ERRORS;
    (void)FlashOta_EraseAddressRange(FLASH_OTA_PENDING_META_ADDR, FLASH_OTA_SINGLE_PAGE_BYTES);
    FlashOta_ResetCaches();
    FlashOta_Lock();
}

MotionProgramResult FlashOta_Begin(uint32_t image_bytes, uint32_t expected_crc)
{
    if (image_bytes < FLASH_OTA_MIN_BYTES || image_bytes > FLASH_OTA_MAX_BYTES)
        return MOTION_PROGRAM_BAD_FORMAT;

    ota_active = false;
    ota_total_bytes = 0U;
    ota_expected_crc = 0U;
    ota_next_offset = 0U;
    ota_dw_base = 0U;
    ota_dw_fill = 0U;
    memset(ota_dw_buf, 0xFF, sizeof(ota_dw_buf));

    FlashOta_ClearPending();

    FlashOta_Unlock();
    FLASH->SR = FLASH_OTA_ALL_SR_ERRORS;
    bool ok = FlashOta_EraseAddressRange(FLASH_OTA_STAGE_ADDR, image_bytes);
    FlashOta_ResetCaches();
    FlashOta_Lock();
    if (!ok)
        return MOTION_PROGRAM_BUS_ERROR;

    ota_total_bytes = image_bytes;
    ota_expected_crc = expected_crc;
    ota_active = true;
    return MOTION_PROGRAM_OK;
}

MotionProgramResult FlashOta_Write(uint32_t offset, const uint8_t *data, uint32_t length)
{
    if (!ota_active)
        return MOTION_PROGRAM_NOT_READY;
    if (data == NULL || length == 0U || offset > ota_next_offset || length > ota_total_bytes - offset)
        return MOTION_PROGRAM_BAD_FORMAT;

    if (offset < ota_next_offset)
    {
        if (length > ota_next_offset - offset)
            return MOTION_PROGRAM_BAD_FORMAT;
        uint32_t flushed_end = ota_next_offset - ota_dw_fill;
        for (uint32_t i = 0; i < length; ++i)
        {
            uint32_t pos = offset + i;
            uint8_t existing = pos < flushed_end
                                   ? *(const volatile uint8_t *)(FLASH_OTA_STAGE_ADDR + pos)
                                   : ota_dw_buf[pos - flushed_end];
            if (existing != data[i])
                return MOTION_PROGRAM_BAD_FORMAT;
        }
        return MOTION_PROGRAM_OK;
    }

    FlashOta_Unlock();
    FLASH->SR = FLASH_OTA_ALL_SR_ERRORS;
    bool ok = true;
    uint32_t pos = 0U;
    while (pos < length && ok)
    {
        if (ota_dw_fill == 0U)
            ota_dw_base = ota_next_offset;
        uint32_t take = 8U - ota_dw_fill;
        if (take > length - pos)
            take = length - pos;
        memcpy(ota_dw_buf + ota_dw_fill, data + pos, take);
        ota_dw_fill = (uint8_t)(ota_dw_fill + take);
        ota_next_offset += take;
        pos += take;

        if (ota_dw_fill == 8U || ota_next_offset == ota_total_bytes)
        {
            if (ota_dw_fill < 8U)
                memset(ota_dw_buf + ota_dw_fill, 0xFF, 8U - ota_dw_fill);
            ok = FlashOta_ProgramDoubleWord(FLASH_OTA_STAGE_ADDR + ota_dw_base, ota_dw_buf);
            ota_dw_fill = 0U;
            memset(ota_dw_buf, 0xFF, sizeof(ota_dw_buf));
        }
    }
    FlashOta_ResetCaches();
    FlashOta_Lock();
    if (!ok)
    {
        ota_active = false;
        return MOTION_PROGRAM_BUS_ERROR;
    }
    return MOTION_PROGRAM_OK;
}

MotionProgramResult FlashOta_ValidateAndCommitPending(uint32_t image_bytes, uint32_t expected_crc)
{
    if (!ota_active || ota_next_offset != ota_total_bytes || image_bytes != ota_total_bytes ||
        expected_crc != ota_expected_crc)
        return MOTION_PROGRAM_NOT_READY;
    if (!FlashOta_ValidAppVectorTable(FLASH_OTA_STAGE_ADDR))
        return MOTION_PROGRAM_BAD_FORMAT;
    uint32_t computed = TrackCrc_Compute((const uint8_t *)FLASH_OTA_STAGE_ADDR, ota_total_bytes);
    if (computed != expected_crc)
        return MOTION_PROGRAM_BAD_CRC;
    if (!FlashOta_WriteRecord(FLASH_OTA_PENDING_META_ADDR, FLASH_OTA_MAGIC_PENDING, ota_total_bytes,
                              expected_crc))
        return MOTION_PROGRAM_BUS_ERROR;
    return MOTION_PROGRAM_OK;
}

void FlashOta_Reboot(void)
{
    __disable_irq();
    __DSB();
    __ISB();
    NVIC_SystemReset();
    for (;;)
    {
    }
}

bool FlashOta_HasValidPending(FlashOtaRecord *out)
{
    FlashOtaRecord rec;
    if (!FlashOta_ReadRecord(FLASH_OTA_PENDING_META_ADDR, FLASH_OTA_MAGIC_PENDING, &rec))
        return false;
    if (!FlashOta_ValidAppVectorTable(FLASH_OTA_STAGE_ADDR))
        return false;
    if (TrackCrc_Compute((const uint8_t *)FLASH_OTA_STAGE_ADDR, rec.size) != rec.crc32)
        return false;
    if (out != NULL)
        *out = rec;
    return true;
}

bool FlashOta_InstallPending(void)
{
    FlashOtaRecord rec;
    if (!FlashOta_HasValidPending(&rec))
        return false;

    uint32_t aligned = (rec.size + 7U) & ~7U;
    FlashOta_Unlock();
    FLASH->SR = FLASH_OTA_ALL_SR_ERRORS;
    bool ok = FlashOta_EraseAddressRange(FLASH_OTA_APP_ADDR, aligned);
    for (uint32_t off = 0U; off < aligned && ok; off += 8U)
    {
        uint8_t dw[8];
        for (uint32_t i = 0U; i < 8U; ++i)
        {
            dw[i] = (off + i < rec.size) ? *(const volatile uint8_t *)(FLASH_OTA_STAGE_ADDR + off + i) : 0xFFU;
        }
        ok = FlashOta_ProgramDoubleWord(FLASH_OTA_APP_ADDR + off, dw);
    }
    FlashOta_ResetCaches();
    FlashOta_Lock();

    if (!ok || !FlashOta_ValidAppVectorTable(FLASH_OTA_APP_ADDR) ||
        TrackCrc_Compute((const uint8_t *)FLASH_OTA_APP_ADDR, rec.size) != rec.crc32)
    {
        return false;
    }
    if (!FlashOta_WriteRecord(FLASH_OTA_APP_META_ADDR, FLASH_OTA_MAGIC_APP, rec.size, rec.crc32))
    {
        return false;
    }
    FlashOta_ClearPending();
    return true;
}

bool FlashOta_HasValidApp(void)
{
    FlashOtaRecord rec;
    if (FlashOta_ReadRecord(FLASH_OTA_APP_META_ADDR, FLASH_OTA_MAGIC_APP, &rec))
    {
        return FlashOta_ValidAppVectorTable(FLASH_OTA_APP_ADDR) &&
               TrackCrc_Compute((const uint8_t *)FLASH_OTA_APP_ADDR, rec.size) == rec.crc32;
    }
    /* Allow direct SWD-flashed application at 0x08008000 when metadata page is blank. */
    if (FlashOta_IsRecordErased(FLASH_OTA_APP_META_ADDR))
    {
        return FlashOta_ValidAppVectorTable(FLASH_OTA_APP_ADDR);
    }
    return false;
}
