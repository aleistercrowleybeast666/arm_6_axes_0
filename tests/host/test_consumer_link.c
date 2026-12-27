#include "consumer_board.h"
#include "consumer_link.h"
#include "consumer_wire_fixture.h"
#include <assert.h>
#include <stdio.h>

static uint8_t serial_rx[MOTION_WIRE_MAX_FRAME], reply[MOTION_WIRE_MAX_FRAME];
static size_t rx_length, rx_position, reply_length;
static uint32_t clock_ms, request_id, service_calls;
static const uint32_t boot = 0x35447543U;
static bool execute_permit, teach_permit, ota_enabled;
static uint8_t ota_buf[2048];
static uint32_t ota_total, ota_crc, ota_written;
static unsigned ota_applied;
static TrackSample actual;
static unsigned writes, holds, teach_entries;

uint32_t ConsumerBoard_GetBootId(void) { return boot; }
uint32_t ConsumerBoard_GetTickMs(void) { return clock_ms; }
bool ConsumerBoard_CanExecute(void) { return execute_permit; }
bool ConsumerBoard_CanTeach(void) { return execute_permit && teach_permit; }
bool ConsumerBoard_CanOta(void) { return ota_enabled; }

MotionProgramResult ConsumerBoard_OtaBegin(uint32_t image_bytes, uint32_t expected_crc)
{
    if (image_bytes < 64U || image_bytes > sizeof(ota_buf))
        return MOTION_PROGRAM_BAD_FORMAT;
    ota_total = image_bytes;
    ota_crc = expected_crc;
    ota_written = 0U;
    return MOTION_PROGRAM_OK;
}

MotionProgramResult ConsumerBoard_OtaWrite(uint32_t offset, const uint8_t *data, uint32_t length)
{
    if (!ota_total || offset > ota_written || length > ota_total - offset)
        return MOTION_PROGRAM_BAD_FORMAT;
    if (offset < ota_written)
        return memcmp(ota_buf + offset, data, length) == 0 ? MOTION_PROGRAM_OK : MOTION_PROGRAM_BAD_FORMAT;
    memcpy(ota_buf + offset, data, length);
    ota_written += length;
    return MOTION_PROGRAM_OK;
}

MotionProgramResult ConsumerBoard_OtaValidate(uint32_t image_bytes, uint32_t expected_crc)
{
    if (!ota_total || ota_written != ota_total || image_bytes != ota_total || expected_crc != ota_crc)
        return MOTION_PROGRAM_NOT_READY;
    return TrackCrc_Compute(ota_buf, ota_total) == expected_crc ? MOTION_PROGRAM_OK : MOTION_PROGRAM_BAD_CRC;
}

void ConsumerBoard_OtaApplyAndReboot(void)
{
    ++ota_applied;
}

bool ConsumerBoard_ReadByte(uint8_t *byte)
{
    if (rx_position == rx_length)
        return false;
    *byte = serial_rx[rx_position++];
    return true;
}

ConsumerBoardWriteResult ConsumerBoard_Write(const uint8_t *data, size_t length)
{
    assert(reply_length == 0 && length <= sizeof(reply));
    memcpy(reply, data, length);
    reply_length = length;
    return CONSUMER_BOARD_WRITE_OK;
}

static MotionProgramResult Test_ReadJoints(int16_t q_cdeg[AXIS_COUNT])
{
    memcpy(q_cdeg, actual.q_cdeg, sizeof(actual.q_cdeg));
    return execute_permit ? MOTION_PROGRAM_OK : MOTION_PROGRAM_NOT_READY;
}

static MotionProgramResult Test_StartTeach(void)
{
    ++teach_entries;
    clock_ms += 110U; /* Mode confirmation can take longer than one control cycle. */
    return ConsumerBoard_CanTeach() ? MOTION_PROGRAM_OK : MOTION_PROGRAM_NOT_READY;
}

static MotionProgramResult Test_WriteJoints(const int16_t q_cdeg[AXIS_COUNT])
{
    ++writes;
    memcpy(actual.q_cdeg, q_cdeg, sizeof(actual.q_cdeg));
    return MOTION_PROGRAM_OK;
}

static MotionProgramResult Test_Hold(void)
{
    ++holds;
    return MOTION_PROGRAM_OK;
}

static void Test_Service(void) { ++service_calls; }

static void Test_Feed(const uint8_t *bytes, size_t count)
{
    assert(count <= sizeof(serial_rx) && rx_position == rx_length);
    memcpy(serial_rx, bytes, count);
    rx_length = count;
    rx_position = 0;
    ConsumerLink_Poll();
    assert(rx_position == rx_length);
}

uint8_t *TestWire_Transact(MotionWireCommand command, uint32_t session, const uint8_t *payload, size_t length)
{
    uint8_t frame[MOTION_WIRE_MAX_FRAME];
    if (length)
        memcpy(frame + MOTION_WIRE_HEADER, payload, length);
    size_t size = MotionWire_Seal(frame, command, session, ++request_id, length);
    reply_length = 0;
    /* Fragment working frames at various boundaries, including inside CRC and payload. */
    size_t first = 1U + request_id % (size - 1U);
    Test_Feed(frame, first);
    assert(!reply_length);
    Test_Feed(frame + first, size - first);
    assert(MotionWire_IsValid(reply, reply_length) && reply[3] == (command | MOTION_WIRE_RESPONSE));
    assert(MotionWire_ReadU32(reply + 6) == boot && MotionWire_ReadU32(reply + 10) == request_id);
    return reply + MOTION_WIRE_HEADER;
}

static uint8_t *Test_Exchange(MotionWireCommand command, uint32_t session, const uint8_t *payload,
                              size_t length, MotionProgramResult expected)
{
    uint8_t *data = TestWire_Transact(command, session, payload, length);
    assert(data[0] == expected);
    return data;
}

static uint8_t *Test_Word(MotionWireCommand command, uint32_t session, uint32_t word, MotionProgramResult result)
{
    uint8_t data[4];
    MotionWire_WriteU32(data, word);
    return Test_Exchange(command, session, data, sizeof(data), result);
}

void TestWire_SetJoint1(int16_t position_cdeg) { actual.q_cdeg[0] = position_cdeg; }

void TestWire_Advance(uint32_t duration_ms)
{
    assert(duration_ms % 10U == 0);
    for (uint32_t elapsed = 0; elapsed < duration_ms; elapsed += 10)
    {
        clock_ms += 10;
        ConsumerLink_Poll();
        MotionProgram_Tick(clock_ms);
    }
}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "no-j3") == 0)
    {
        MotionProgram_Init((MotionProgramIo){0});
        Test_ExerciseNoJ3();
        Test_Word(MOTION_WIRE_START, boot, 1, MOTION_PROGRAM_NOT_READY);
        Test_Word(MOTION_WIRE_TEACH_START, boot, 2, MOTION_PROGRAM_NOT_READY);
        assert(MotionProgram_Start(clock_ms) == MOTION_PROGRAM_NOT_READY);
        assert(MotionProgram_StartTeach(clock_ms) == MOTION_PROGRAM_NOT_READY);
        assert(MotionProgram_GetStatus().state == MOTION_PROGRAM_READY);
        return 0;
    }
    MotionProgram_Init((MotionProgramIo){.read_joints = Test_ReadJoints, .start_teach = Test_StartTeach,
                                         .write_joints = Test_WriteJoints, .stop = Test_Hold,
                                         .service = Test_Service, .get_tick_ms = ConsumerBoard_GetTickMs});
    if (argc > 1 && strcmp(argv[1], "action-control") == 0)
    {
        execute_permit = teach_permit = true;
        Test_ExerciseActionControl();
        return 0;
    }
    if (argc > 1 && strcmp(argv[1], "ble-chain") == 0)
    {
        execute_permit = true;
        actual = (TrackSample){.q_cdeg = {0, 10050, 1200, 0, -2250, 0}};
        Test_ExerciseBleChain();
        assert(holds == 7 && writes > 3000);
        return 0;
    }
    if (argc > 1 && strcmp(argv[1], "ble-remote") == 0)
    {
        execute_permit = true;
        Test_ExerciseBleRemote();
        return 0;
    }
    uint8_t damaged[MOTION_WIRE_MAX_FRAME] = {0};
    MotionWire_WriteU32(damaged + MOTION_WIRE_HEADER, 1);
    size_t damaged_size = MotionWire_Seal(damaged, MOTION_WIRE_TEACH_START, boot, 30, 4);
    damaged[damaged_size - 1U] ^= 1;
    Test_Feed(damaged, damaged_size);
    assert(!reply_length && !teach_entries);
    Test_Feed(damaged, 7);
    clock_ms += 101;
    assert(Test_Word(MOTION_WIRE_STATUS, 0, 0, MOTION_PROGRAM_OK)[1] == MOTION_PROGRAM_IDLE);
    Test_Word(MOTION_WIRE_TEACH_START, 0, 1, MOTION_PROGRAM_NOT_READY);
    Test_Word(MOTION_WIRE_TEACH_START, boot + 1, 1, MOTION_PROGRAM_NOT_READY);
    assert(teach_entries == 0);
    uint8_t *data = Test_Word(MOTION_WIRE_TEACH_START, boot, 1, MOTION_PROGRAM_NOT_READY);
    assert(MotionWire_ReadU32(data + 16) == 1 && data[3] == MOTION_PROGRAM_NOT_READY);
    execute_permit = true;
    Test_Word(MOTION_WIRE_TEACH_START, boot, 2, MOTION_PROGRAM_NOT_READY);
    teach_permit = true;
    Test_Word(MOTION_WIRE_TEACH_START, boot, 2, MOTION_PROGRAM_NOT_READY);
    data = Test_Word(MOTION_WIRE_TEACH_START, boot, 3, MOTION_PROGRAM_OK);
    assert(data[1] == MOTION_PROGRAM_TEACHING && data[2] == (MOTION_WIRE_EXECUTE | MOTION_WIRE_TEACH));
    assert(teach_entries == 1 && !writes);
    Test_Word(MOTION_WIRE_START, boot, 4, MOTION_PROGRAM_BUSY);
    Test_Word(MOTION_WIRE_STOP, boot, 4, MOTION_PROGRAM_NOT_READY);
    TestWire_Advance(40);
    actual.q_cdeg[0] = 3;
    TestWire_Advance(40);
    data = Test_Word(MOTION_WIRE_TEACH_FINISH, boot, 3, MOTION_PROGRAM_OK);
    assert(data[1] == MOTION_PROGRAM_RECORDED && holds == 1 && service_calls > 0);
    enum { FILE_BYTES = TRACK_HEADER_BYTES + 3 * TRACK_SAMPLE_BYTES };
    assert(MotionWire_ReadU32(data + 8) == FILE_BYTES);
    uint8_t read[8], file[FILE_BYTES];
    MotionWire_WriteU32(read, 0);
    MotionWire_WriteU32(read + 4, FILE_BYTES);
    data = Test_Exchange(MOTION_WIRE_READ, boot, read, sizeof(read), MOTION_PROGRAM_OK);
    assert(MotionWire_GetLength(reply) == MOTION_WIRE_STATUS_BYTES + FILE_BYTES);
    memcpy(file, data + MOTION_WIRE_STATUS_BYTES, sizeof(file));
    TrackHeader metadata;
    assert(TrackFormat_DecodeHeader(file, &metadata) == TRACK_OK && metadata.count == 3);
    assert(metadata.payload_crc == TrackCrc_Compute(file + TRACK_HEADER_BYTES, FILE_BYTES - TRACK_HEADER_BYTES));
    Test_Word(MOTION_WIRE_BEGIN, boot, FILE_BYTES, MOTION_PROGRAM_OK);
    uint8_t write[FILE_BYTES + 4];
    MotionWire_WriteU32(write, 0);
    memcpy(write + 4, file, FILE_BYTES);
    Test_Exchange(MOTION_WIRE_WRITE, boot, write, 4 + 10, MOTION_PROGRAM_OK);
    Test_Word(MOTION_WIRE_BEGIN, boot, FILE_BYTES, MOTION_PROGRAM_OK); /* ESP reboot during upload */
    Test_Exchange(MOTION_WIRE_WRITE, boot, write, sizeof(write), MOTION_PROGRAM_OK);
    Test_Exchange(MOTION_WIRE_COMMIT, boot, NULL, 0, MOTION_PROGRAM_OK);
    assert(!writes);
    Test_Word(MOTION_WIRE_START, boot, 4, MOTION_PROGRAM_OK);
    TestWire_Advance(180);
    assert(MotionProgram_GetStatus().state == MOTION_PROGRAM_DONE && holds == 2);
    unsigned finished_writes = writes;
    Test_Word(MOTION_WIRE_START, boot, 4, MOTION_PROGRAM_NOT_READY);
    Test_Word(MOTION_WIRE_START, boot, 3, MOTION_PROGRAM_NOT_READY);
    assert(writes == finished_writes);
    Test_Word(MOTION_WIRE_TEACH_START, boot, 5, MOTION_PROGRAM_OK);
    TestWire_Advance(1000);
    Test_Word(MOTION_WIRE_STATUS, boot, 5, MOTION_PROGRAM_OK);
    TestWire_Advance(1000);
    Test_Word(MOTION_WIRE_STATUS, 0, 5, MOTION_PROGRAM_OK); /* Discovery cannot renew. */
    Test_Word(MOTION_WIRE_STATUS, boot, 4, MOTION_PROGRAM_OK);
    TestWire_Advance(200);
    assert(MotionProgram_GetStatus().state == MOTION_PROGRAM_IDLE && holds == 3);
    Test_Word(MOTION_WIRE_TEACH_START, boot, 5, MOTION_PROGRAM_NOT_READY);
    assert(teach_entries == 2);
    Test_Word(MOTION_WIRE_TEACH_START, boot, 6, MOTION_PROGRAM_OK);
    TestWire_Advance(80);
    Test_Word(MOTION_WIRE_TEACH_FINISH, boot, 6, MOTION_PROGRAM_OK);
    actual.q_cdeg[0] = 16900;
    data = Test_Word(MOTION_WIRE_TEACH_START, boot, 7, MOTION_PROGRAM_LIMIT);
    assert(data[1] == MOTION_PROGRAM_IDLE);
    Test_Word(MOTION_WIRE_TEACH_FINISH, boot, 7, MOTION_PROGRAM_NOT_READY);
    Test_Exchange(MOTION_WIRE_READ, boot, read, sizeof(read), MOTION_PROGRAM_BAD_FORMAT);
    Test_Word(MOTION_WIRE_STOP, boot, 7, MOTION_PROGRAM_OK);
    Test_Word(MOTION_WIRE_TEACH_FINISH, boot, 7, MOTION_PROGRAM_NOT_READY);
    Test_Word(MOTION_WIRE_BEGIN, boot, FILE_BYTES, MOTION_PROGRAM_OK);
    Test_Exchange(MOTION_WIRE_WRITE, boot, write, 4 + 10, MOTION_PROGRAM_OK);
    Test_Word(MOTION_WIRE_START, boot, 8, MOTION_PROGRAM_BUSY);
    /* Rebooted ESP starts a new teach directly after an abandoned transfer. */
    actual.q_cdeg[0] = 0;
    data = Test_Word(MOTION_WIRE_TEACH_START, boot, 8, MOTION_PROGRAM_OK);
    assert(data[1] == MOTION_PROGRAM_TEACHING && MotionWire_ReadU32(data + 8) == 0);
    Test_Exchange(MOTION_WIRE_WRITE, boot, write, 4 + 10, MOTION_PROGRAM_NOT_READY);
    TestWire_Advance(80);
    data = Test_Word(MOTION_WIRE_TEACH_FINISH, boot, 8, MOTION_PROGRAM_OK);
    assert(data[1] == MOTION_PROGRAM_RECORDED && MotionWire_ReadU32(data + 4) == 3);

    /* Verify MOTION_WIRE_GET_JOINTS, MOTION_WIRE_MOVE_JOINTS, and MOTION_WIRE_RETURN_INIT. */
    actual = (TrackSample){.q_cdeg = {0, 3500, 7500, 0, -2000, 0}};
    data = Test_Exchange(MOTION_WIRE_GET_JOINTS, boot, NULL, 0, MOTION_PROGRAM_OK);
    assert(MotionWire_GetLength(reply) == MOTION_WIRE_STATUS_BYTES + MOTION_WIRE_TELEMETRY_BYTES);
    assert(MotionWire_ReadS16(data + MOTION_WIRE_STATUS_BYTES + 2) == 3500);
    assert(MotionWire_ReadS16(data + MOTION_WIRE_STATUS_BYTES + 14) < -550); /* J2 gravity ~ -5.99 Nm */

    data = Test_Word(MOTION_WIRE_RETURN_INIT, boot, 9, MOTION_PROGRAM_OK);
    assert(data[1] == MOTION_PROGRAM_PLAYING);
    for (unsigned step = 0; step < 30 && MotionProgram_GetStatus().state == MOTION_PROGRAM_PLAYING; ++step)
    {
        Test_Word(MOTION_WIRE_STATUS, boot, 9, MOTION_PROGRAM_OK);
        TestWire_Advance(200);
    }
    assert(MotionProgram_GetStatus().state == MOTION_PROGRAM_DONE);
    assert(actual.q_cdeg[1] == 10050 && actual.q_cdeg[2] == 1200 && actual.q_cdeg[4] == -2250);

    uint8_t move_req[MOTION_WIRE_MOVE_JOINTS_BYTES];
    MotionWire_WriteU32(move_req, 10);
    const int16_t tgt[AXIS_COUNT] = {0, 5500, 5000, 0, -1500, 0};
    for (unsigned i = 0; i < AXIS_COUNT; ++i)
        MotionWire_WriteS16(move_req + 4U + i * 2U, tgt[i]);
    MotionWire_WriteU16(move_req + 16U, 60U);
    data = Test_Exchange(MOTION_WIRE_MOVE_JOINTS, boot, move_req, sizeof(move_req), MOTION_PROGRAM_OK);
    assert(data[1] == MOTION_PROGRAM_PLAYING);
    for (unsigned step = 0; step < 25 && MotionProgram_GetStatus().state == MOTION_PROGRAM_PLAYING; ++step)
    {
        Test_Word(MOTION_WIRE_STATUS, boot, 10, MOTION_PROGRAM_OK);
        TestWire_Advance(200);
    }
    assert(MotionProgram_GetStatus().state == MOTION_PROGRAM_DONE);
    assert(actual.q_cdeg[1] == 5500 && actual.q_cdeg[2] == 5000);

    /* Verify STM32 wireless IAP OTA wire commands and busy/CRC gates. */
    ota_enabled = true;
    uint8_t fw[600];
    for (size_t i = 0; i < sizeof(fw); ++i)
        fw[i] = (uint8_t)(i * 37U + 11U);
    uint32_t fw_crc = TrackCrc_Compute(fw, sizeof(fw));
    uint8_t meta[8];
    MotionWire_WriteU32(meta, sizeof(fw));
    MotionWire_WriteU32(meta + 4, fw_crc);
    data = Test_Exchange(MOTION_WIRE_OTA_BEGIN, boot, meta, sizeof(meta), MOTION_PROGRAM_OK);
    assert((data[2] & MOTION_WIRE_OTA_STM) != 0U);
    for (uint32_t off = 0; off < sizeof(fw); off += MOTION_WIRE_CHUNK)
    {
        uint32_t n = sizeof(fw) - off > MOTION_WIRE_CHUNK ? MOTION_WIRE_CHUNK : (uint32_t)(sizeof(fw) - off);
        uint8_t chunk[4 + MOTION_WIRE_CHUNK];
        MotionWire_WriteU32(chunk, off);
        memcpy(chunk + 4, fw + off, n);
        Test_Exchange(MOTION_WIRE_OTA_WRITE, boot, chunk, 4 + n, MOTION_PROGRAM_OK);
        /* Idempotent duplicate chunk retry must succeed. */
        Test_Exchange(MOTION_WIRE_OTA_WRITE, boot, chunk, 4 + n, MOTION_PROGRAM_OK);
    }
    uint8_t bad_meta[8];
    MotionWire_WriteU32(bad_meta, sizeof(fw));
    MotionWire_WriteU32(bad_meta + 4, fw_crc ^ 1U);
    Test_Exchange(MOTION_WIRE_OTA_APPLY, boot, bad_meta, sizeof(bad_meta), MOTION_PROGRAM_NOT_READY);
    assert(ota_applied == 0U);
    Test_Exchange(MOTION_WIRE_OTA_APPLY, boot, meta, sizeof(meta), MOTION_PROGRAM_OK);
    assert(ota_applied == 1U);

    puts("G474 UART framing / permissions / upload / playback / teach readback / lease / replay / OTA passed");
    return 0;
}
