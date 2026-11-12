#include "dgus_protocol.h"
#include <string.h>
uint16_t Dgus_GetWord(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] << 8 | p[1]);
}
uint16_t Dgus_Crc16(const uint8_t *p, size_t n)
{
    uint16_t crc = 0xFFFFU;
    for (size_t i = 0; i < n; ++i)
    {
        crc ^= p[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (uint16_t)((crc >> 1) ^ ((crc & 1U) ? 0xA001U : 0U));
    }
    return crc;
}
void DgusParser_Init(DgusParser *p, bool crc)
{
    if (p)
        *p = (DgusParser){.crc = crc};
}
void DgusParser_Reset(DgusParser *p)
{
    if (p)
        p->used = 0;
}
static void Dgus_Drop(DgusParser *p, size_t n)
{
    p->used -= n;
    memmove(p->bytes, p->bytes + n, p->used);
}
static void Dgus_Process(DgusParser *p, bool expired, DgusReceive receive, void *context)
{
    while (p->used)
    {
        if (p->bytes[0] != 0x5A || (p->used >= 2 && p->bytes[1] != 0xA5))
        {
            Dgus_Drop(p, 1);
            continue;
        }
        if (p->used < 3)
        {
            if (expired) p->used = 0;
            return;
        }
        size_t body = p->bytes[2], overhead = p->crc ? 2U : 0U;
        bool possible = body >= 3U + overhead && body <= DGUS_MAX_BODY;
        size_t payload = possible ? body - overhead : 0;
        if (possible && p->used >= 4)
        {
            uint8_t command = p->bytes[3];
            possible = command == 0x82 ? payload == 3U : command == 0x83 && payload >= 6U;
            if (possible && command == 0x82 && p->used >= 6)
                possible = p->bytes[4] == 'O' && p->bytes[5] == 'K';
            if (possible && command == 0x83 && p->used >= 7)
            {
                uint8_t words = p->bytes[6];
                possible = words && payload == 4U + 2U * words &&
                    (uint32_t)Dgus_GetWord(p->bytes + 4) + words <= 0x10000UL;
            }
        }
        if (!possible)
        {
            ++p->rejected;
            Dgus_Drop(p, 1); /* Proven impossible header: resume bounded framing search. */
            continue;
        }
        size_t total = body + 3U;
        if (p->used < total)
        {
            if (!expired) return; /* Never interpret a complete-looking header inside a viable payload. */
            ++p->rejected;
            Dgus_Drop(p, 1); /* The explicit gap invalidated this incomplete outer candidate. */
            continue;
        }
        const uint8_t *b = p->bytes + 3;
        bool valid = true;
        if (p->crc)
        {
            uint16_t crc = Dgus_Crc16(b, payload);
            valid = b[payload] == (uint8_t)crc && b[payload + 1] == (uint8_t)(crc >> 8);
        }
        DgusFrame frame = {.command = b[0], .recovered = expired};
        if (valid && b[0] == 0x83)
        {
            frame.vp = Dgus_GetWord(b + 1);
            frame.words = b[3];
            frame.data = b + 4;
        }
        if (valid)
        {
            ++p->accepted;
            if (receive) receive(context, &frame);
            Dgus_Drop(p, total); /* A complete valid outer frame owns all its payload bytes. */
        }
        else
        {
            ++p->rejected;
            Dgus_Drop(p, 1);
        }
    }
}
void DgusParser_EndGap(DgusParser *p, DgusReceive receive, void *context)
{
    if (!p) return;
    Dgus_Process(p, true, receive, context);
    p->used = 0; /* No partial frame is carried across a physical/error gap. */
}
bool DgusParser_PollTimeout(DgusParser *p, uint32_t now, DgusReceive receive, void *context)
{
    if (!p || !p->used || (uint32_t)(now - p->last_byte_ms) < DGUS_FRAME_TIMEOUT_MS)
        return false;
    ++p->timeouts;
    DgusParser_EndGap(p, receive, context); /* Same bounded, validated recovery as an inter-byte gap. */
    return true;
}
void DgusParser_Push(DgusParser *p, uint8_t byte, uint32_t now, DgusReceive receive, void *context)
{
    if (!p) return;
    (void)DgusParser_PollTimeout(p, now, receive, context);
    p->last_byte_ms = now;
    if (p->used == sizeof(p->bytes))
    {
        ++p->rejected;
        DgusParser_EndGap(p, receive, context);
    }
    p->bytes[p->used++] = byte;
    Dgus_Process(p, false, receive, context);
}
static size_t Dgus_Finish(uint8_t *out, size_t payload, bool crc)
{
    out[0] = 0x5A;
    out[1] = 0xA5;
    out[2] = (uint8_t)(payload + (crc ? 2U : 0U));
    if (crc)
    {
        uint16_t value = Dgus_Crc16(out + 3, payload);
        out[3 + payload] = (uint8_t)value;
        out[4 + payload] = (uint8_t)(value >> 8);
    }
    return 3U + out[2];
}
size_t Dgus_Write(uint8_t *out, size_t cap, bool crc, uint16_t vp, const uint8_t *data, size_t n)
{
    size_t overhead = crc ? 2U : 0U;
    if (!out || !data || !n || n % 2 || n > DGUS_MAX_BODY - 3U - overhead ||
        cap < n + 6U + overhead || (uint32_t)vp + n / 2U > 0x10000UL)
        return 0;
    out[3] = 0x82;
    out[4] = (uint8_t)(vp >> 8);
    out[5] = (uint8_t)vp;
    memcpy(out + 6, data, n);
    return Dgus_Finish(out, n + 3U, crc);
}
size_t Dgus_Read(uint8_t *out, size_t cap, bool crc, uint16_t vp, uint8_t words)
{
    if (!out || !words || words > (DGUS_MAX_BODY - 4U - (crc ? 2U : 0U)) / 2U ||
        cap < 7U + (crc ? 2U : 0U) || (uint32_t)vp + words > 0x10000UL)
        return 0;
    out[3] = 0x83;
    out[4] = (uint8_t)(vp >> 8);
    out[5] = (uint8_t)vp;
    out[6] = words;
    return Dgus_Finish(out, 4, crc);
}
