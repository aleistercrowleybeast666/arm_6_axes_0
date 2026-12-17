#include "consumer_board.h"
#include "consumer_link.h"
#include "consumer_wire_fixture.h"
#include <assert.h>
#include <stdio.h>

static uint8_t serial_rx[MOTION_WIRE_MAX_FRAME], reply[MOTION_WIRE_MAX_FRAME];
static size_t rx_length, rx_position, reply_length;
static uint32_t clock_ms, request_id, service_calls;
static const uint32_t boot = 0x35447543U;
static bool execute_permit, teach_permit;
static TrackSample actual;
static unsigned writes, holds, teach_entries;

uint32_t ConsumerBoard_GetBootId(void) { return boot; }
uint32_t ConsumerBoard_GetTickMs(void) { return clock_ms; }
bool ConsumerBoard_CanExecute(void) { return execute_permit; }
bool ConsumerBoard_CanTeach(void) { return execute_permit && teach_permit; }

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
    puts("G474 UART framing / permissions / upload / playback / teach readback / lease / replay passed");
    return 0;
}
