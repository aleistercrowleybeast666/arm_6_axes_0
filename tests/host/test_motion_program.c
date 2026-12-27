#include "motion_program.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static TrackSample actual;
static unsigned writes, holds, teaches;
static MotionProgramResult feedback_result, hold_result, write_result;
static bool follow;

static MotionProgramResult Test_ReadJoints(int16_t q_cdeg[AXIS_COUNT])
{
    memcpy(q_cdeg, actual.q_cdeg, sizeof(actual.q_cdeg));
    return feedback_result;
}

static MotionProgramResult Test_WriteJoints(const int16_t q_cdeg[AXIS_COUNT])
{
    ++writes;
    if (follow)
        memcpy(actual.q_cdeg, q_cdeg, sizeof(actual.q_cdeg));
    return write_result;
}

static MotionProgramResult Test_StartTeach(void)
{
    ++teaches;
    return MOTION_PROGRAM_OK;
}

static MotionProgramResult Test_Hold(void)
{
    ++holds;
    return hold_result;
}

static void Test_Reset(void)
{
    writes = holds = teaches = 0;
    feedback_result = hold_result = write_result = MOTION_PROGRAM_OK;
    follow = true;
    actual = (TrackSample){0};
    MotionProgram_Init((MotionProgramIo){.read_joints = Test_ReadJoints, .start_teach = Test_StartTeach,
                                         .write_joints = Test_WriteJoints, .stop = Test_Hold});
}

#define TEST_COUNT 9U
#define TEST_BYTES (TRACK_HEADER_BYTES + TEST_COUNT * TRACK_SAMPLE_BYTES)

static void Test_CreateFile(uint8_t file[TEST_BYTES], int16_t step)
{
    uint8_t *payload = file + TRACK_HEADER_BYTES;
    for (uint32_t i = 0; i < TEST_COUNT; ++i)
    {
        TrackSample sample = {.q_cdeg = {(int16_t)((int)i * step), 0, 0, 0, 0, 0}};
        TrackFormat_EncodeSample(&sample, payload + i * TRACK_SAMPLE_BYTES);
    }
    TrackHeader metadata = {.count = TEST_COUNT, .period_us = 40000, .model_id = TrackFormat_GetModelId(),
                            .payload_crc = TrackCrc_Compute(payload, TEST_COUNT * TRACK_SAMPLE_BYTES)};
    TrackFormat_EncodeHeader(&metadata, file);
}

static MotionProgramResult Test_Upload(const uint8_t file[TEST_BYTES])
{
    assert(MotionProgram_BeginUpload(TEST_BYTES) == MOTION_PROGRAM_OK);
    assert(MotionProgram_WriteChunk(0, file, TEST_BYTES) == MOTION_PROGRAM_OK);
    return MotionProgram_CommitUpload();
}

static void Test_UploadAndPlay(void)
{
    uint8_t file[TEST_BYTES], copy[TEST_BYTES];
    Test_Reset();
    Test_CreateFile(file, 10);
    assert(MotionProgram_Start(0) == MOTION_PROGRAM_NOT_READY);
    assert(MotionProgram_BeginUpload(UINT32_MAX) == MOTION_PROGRAM_FULL);
    assert(MotionProgram_BeginUpload(63) == MOTION_PROGRAM_BAD_FORMAT);
    assert(MotionProgram_BeginUpload(TEST_BYTES) == MOTION_PROGRAM_OK);
    assert(MotionProgram_Start(0) == MOTION_PROGRAM_NOT_READY);
    assert(MotionProgram_WriteChunk(1, file, 1) == MOTION_PROGRAM_BAD_FORMAT);
    assert(MotionProgram_WriteChunk(0, file, 17) == MOTION_PROGRAM_OK);
    assert(MotionProgram_WriteChunk(0, file, 17) == MOTION_PROGRAM_OK);
    assert(MotionProgram_WriteChunk(0, file + 1, 17) == MOTION_PROGRAM_BAD_FORMAT);
    assert(MotionProgram_BeginUpload(TEST_BYTES) == MOTION_PROGRAM_OK);
    assert(MotionProgram_GetStatus().next_offset == 0);
    assert(MotionProgram_WriteChunk(0, file, 17) == MOTION_PROGRAM_OK);
    assert(MotionProgram_CommitUpload() == MOTION_PROGRAM_NOT_READY);
    assert(MotionProgram_WriteChunk(17, file + 17, UINT32_MAX) == MOTION_PROGRAM_BAD_FORMAT);
    assert(MotionProgram_WriteChunk(17, file + 17, TEST_BYTES - 17) == MOTION_PROGRAM_OK);
    assert(MotionProgram_CommitUpload() == MOTION_PROGRAM_OK);
    assert(writes == 0 && teaches == 0);
    assert(MotionProgram_ReadChunk(0, copy, TEST_BYTES) == MOTION_PROGRAM_OK);
    assert(MotionProgram_ReadChunk(UINT32_MAX, copy, 1) == MOTION_PROGRAM_BAD_FORMAT);
    assert(memcmp(file, copy, TEST_BYTES) == 0);
    actual.q_cdeg[0] = 200;
    assert(MotionProgram_Start(1) == MOTION_PROGRAM_START_POSE);
    feedback_result = MOTION_PROGRAM_NOT_READY;
    assert(MotionProgram_Start(2) == MOTION_PROGRAM_NOT_READY);
    assert(writes == 0);
    feedback_result = MOTION_PROGRAM_OK;
    actual.q_cdeg[0] = 0;
    uint32_t start = UINT32_MAX - 81U;
    assert(MotionProgram_Start(start) == MOTION_PROGRAM_OK);
    assert(MotionProgram_BeginUpload(TEST_BYTES) == MOTION_PROGRAM_BUSY);
    for (uint32_t t = 10; t <= 460; t += 10)
        MotionProgram_Tick(start + t);
    assert(MotionProgram_GetStatus().state == MOTION_PROGRAM_DONE);
    assert(MotionProgram_GetStatus().elapsed_ms == 320);
    assert(actual.q_cdeg[0] == 80 && holds == 1 && writes > 1);
}

static void Test_InvalidFiles(void)
{
    uint8_t file[TEST_BYTES];
    Test_Reset();
    Test_CreateFile(file, 1);
    file[36] ^= 1;
    assert(Test_Upload(file) == MOTION_PROGRAM_BAD_CRC);
    Test_CreateFile(file, 1);
    file[TEST_BYTES - 1] ^= 1;
    assert(Test_Upload(file) == MOTION_PROGRAM_BAD_CRC);
    Test_CreateFile(file, 1);
    TrackHeader metadata;
    assert(TrackFormat_DecodeHeader(file, &metadata) == TRACK_OK);
    metadata.model_id ^= 1;
    TrackFormat_EncodeHeader(&metadata, file);
    assert(Test_Upload(file) == MOTION_PROGRAM_WRONG_MODEL);
    Test_CreateFile(file, 500);
    assert(Test_Upload(file) == MOTION_PROGRAM_LIMIT);
    assert(MotionProgram_Start(0) == MOTION_PROGRAM_NOT_READY && writes == 0);
}

static void Test_RecordAndReplay(void)
{
    Test_Reset();
    actual.q_cdeg[0] = 200;
    assert(MotionProgram_StartTeach(0) == MOTION_PROGRAM_OK);
    for (uint32_t t = 10; t <= 150; t += 10)
    {
        actual.q_cdeg[0] = (int16_t)(200 + t / 10);
        MotionProgram_Tick(t);
    }
    assert(MotionProgram_BeginUpload(TEST_BYTES) == MOTION_PROGRAM_BUSY);
    assert(MotionProgram_FinishTeach(155) == MOTION_PROGRAM_OK);
    assert(MotionProgram_FinishTeach(157) == MOTION_PROGRAM_OK);
    MotionProgramStatus s = MotionProgram_GetStatus();
    assert(s.state == MOTION_PROGRAM_RECORDED && s.result == MOTION_PROGRAM_OK);
    assert(s.count == 4 && s.elapsed_ms == 120 && s.file_bytes == TRACK_HEADER_BYTES + 4 * TRACK_SAMPLE_BYTES);
    assert(writes == 0 && holds == 1 && teaches == 1);
    uint8_t file[TEST_BYTES];
    assert(MotionProgram_ReadChunk(0, file, s.file_bytes) == MOTION_PROGRAM_OK);
    TrackHeader metadata;
    assert(TrackFormat_DecodeHeader(file, &metadata) == TRACK_OK && metadata.count == 4);
    assert(metadata.payload_crc == TrackCrc_Compute(file + TRACK_HEADER_BYTES, 4 * TRACK_SAMPLE_BYTES));
    for (uint32_t i = 0; i < 4; ++i)
    {
        TrackSample sample;
        TrackFormat_DecodeSample(file + TRACK_HEADER_BYTES + i * TRACK_SAMPLE_BYTES, &sample);
        assert(sample.q_cdeg[0] == (int)(200 + i * 4));
    }
    assert(MotionProgram_Start(200) == MOTION_PROGRAM_OK);
    MotionProgram_Tick(210);
    assert(MotionProgram_Stop() == MOTION_PROGRAM_OK);
    unsigned stopped_writes = writes;
    MotionProgram_Tick(220);
    assert(MotionProgram_GetStatus().state == MOTION_PROGRAM_READY && writes == stopped_writes);
}

static void Test_Faults(void)
{
    uint8_t file[TEST_BYTES];
    Test_Reset();
    Test_CreateFile(file, 0);
    assert(Test_Upload(file) == MOTION_PROGRAM_OK);
    write_result = MOTION_PROGRAM_BUS_ERROR;
    assert(MotionProgram_Start(0) == MOTION_PROGRAM_BUS_ERROR);
    assert(holds == 1 && MotionProgram_GetStatus().state == MOTION_PROGRAM_FAULT);
    assert(MotionProgram_Stop() == MOTION_PROGRAM_OK);
    write_result = MOTION_PROGRAM_OK;
    assert(Test_Upload(file) == MOTION_PROGRAM_OK);
    assert(MotionProgram_Start(10) == MOTION_PROGRAM_OK);
    actual.q_cdeg[0] = 510;
    MotionProgram_Tick(20);
    assert(MotionProgram_GetStatus().result == MOTION_PROGRAM_FOLLOW_ERROR);
    hold_result = MOTION_PROGRAM_BUS_ERROR;
    assert(MotionProgram_Stop() == MOTION_PROGRAM_BUS_ERROR);
    assert(MotionProgram_Start(22) == MOTION_PROGRAM_NOT_READY);
    hold_result = MOTION_PROGRAM_OK;
    assert(MotionProgram_Stop() == MOTION_PROGRAM_OK);
    assert(MotionProgram_StartTeach(100) == MOTION_PROGRAM_OK);
    MotionProgram_Tick(190);
    assert(MotionProgram_GetStatus().result == MOTION_PROGRAM_TIMEOUT);
    assert(MotionProgram_Stop() == MOTION_PROGRAM_OK);
    assert(MotionProgram_StartTeach(200) == MOTION_PROGRAM_OK);
    MotionProgram_Tick(220);
    feedback_result = MOTION_PROGRAM_BUS_ERROR;
    MotionProgram_Tick(240);
    assert(MotionProgram_GetStatus().state == MOTION_PROGRAM_FAULT && MotionProgram_GetStatus().count == 1);
    assert(MotionProgram_Stop() == MOTION_PROGRAM_OK);
    feedback_result = MOTION_PROGRAM_OK;
    assert(MotionProgram_StartTeach(300) == MOTION_PROGRAM_OK);
    assert(MotionProgram_FinishTeach(310) == MOTION_PROGRAM_NOT_READY);
    assert(MotionProgram_GetStatus().state == MOTION_PROGRAM_IDLE);
}

static void Test_RecordCapacityAndFastCapture(void)
{
    Test_Reset();
    assert(MotionProgram_StartTeach(0) == MOTION_PROGRAM_OK);
    for (uint32_t t = 10; t <= MOTION_PROGRAM_MAX_SAMPLES * MOTION_PROGRAM_TEACH_PERIOD_MS; t += 10)
        MotionProgram_Tick(t);
    assert(MotionProgram_GetStatus().state == MOTION_PROGRAM_RECORDED);
    assert(MotionProgram_GetStatus().file_bytes == MOTION_PROGRAM_MAX_BYTES);
    assert(MotionProgram_FinishTeach(UINT32_MAX) == MOTION_PROGRAM_OK && holds == 1);
    assert(MotionProgram_StartTeach(1) == MOTION_PROGRAM_OK);
    MotionProgram_Tick(21);
    actual.q_cdeg[0] = 1000;
    assert(MotionProgram_FinishTeach(41) == MOTION_PROGRAM_OK && holds == 2);
    assert(MotionProgram_GetStatus().result == MOTION_PROGRAM_LIMIT);
    uint8_t file_header[TRACK_HEADER_BYTES];
    assert(MotionProgram_ReadChunk(0, file_header, sizeof(file_header)) == MOTION_PROGRAM_OK);
    assert(MotionProgram_Start(43) == MOTION_PROGRAM_LIMIT && writes == 0);
}

static void Test_LimitGrid(void)
{
    Test_Reset();
    /* Soft limits with 3 deg margin: [-167,167], [-92,105], [-147,157], [-172,172], [-122,122], [-177,177]
     * Respecting coupled table guard (q2+q3 <= 115 when q2 > 70, q2+q3 >= -115 when q2 < -55). */
    actual = (TrackSample){.q_cdeg = {-16700, -9200, -2000, -17200, -12200, -17700}};
    assert(MotionProgram_StartTeach(0) == MOTION_PROGRAM_OK);
    assert(MotionProgram_Stop() == MOTION_PROGRAM_OK);
    actual = (TrackSample){.q_cdeg = {16700, 10500, 1000, 17200, 12200, 17700}};
    assert(MotionProgram_StartTeach(0) == MOTION_PROGRAM_OK);
    assert(MotionProgram_Stop() == MOTION_PROGRAM_OK);
    ++actual.q_cdeg[0];
    assert(MotionProgram_StartTeach(0) == MOTION_PROGRAM_LIMIT);
    /* Coupled table guard rejection (q2=100 deg, q3=20 deg -> sum=120 > 115 deg). */
    actual = (TrackSample){.q_cdeg = {0, 10000, 2000, 0, -3000, 0}};
    assert(MotionProgram_StartTeach(0) == MOTION_PROGRAM_LIMIT);
}

static void Test_CheckPointGuardCrossings(void)
{
    Test_Reset();
    actual = (TrackSample){.q_cdeg = {0, 500, 15500, 0, -7000, 0}};
    assert(MotionProgram_ReturnToInit(0) == MOTION_PROGRAM_LIMIT);
    /* At Q2=70, the segment has Q2+Q3=115.01. Its short forbidden interval
     * falls between preview samples 16 and 17 even though both ends pass. */
    const int16_t front[AXIS_COUNT] = {0, 7950, 3076, 0, 0, 0};
    const int16_t back[AXIS_COUNT] = {0, -6450, -4576, 0, 0, 0};
    actual = (TrackSample){.q_cdeg = {0, 5950, 6076, 0, 0, 0}};
    assert(MotionProgram_MoveToJoints(front, 10, 0) == MOTION_PROGRAM_LIMIT);
    actual = (TrackSample){.q_cdeg = {0, -4450, -7576, 0, 0, 0}};
    assert(MotionProgram_MoveToJoints(back, 10, 0) == MOTION_PROGRAM_LIMIT);
    assert(!writes && MotionProgram_GetStatus().state == MOTION_PROGRAM_IDLE);
    actual = (TrackSample){.q_cdeg = {0, 5950, 6070, 0, 0, 0}};
    assert(MotionProgram_MoveToJoints(front, 10, 0) == MOTION_PROGRAM_OK);
    assert(MotionProgram_Stop() == MOTION_PROGRAM_OK);
}

static void Test_ReturnToInitAndMoveJoints(void)
{
    Test_Reset();
    /* Start from HOME_READY [0, 35, 75, 0, -20, 0] deg and command smooth RETURN_INIT to forward prone. */
    actual = (TrackSample){.q_cdeg = {0, 3500, 7500, 0, -2000, 0}};
    assert(MotionProgram_ReturnToInit(100) == MOTION_PROGRAM_OK);
    assert(MotionProgram_GetStatus().state == MOTION_PROGRAM_PLAYING);
    for (uint32_t t = 110; t <= 5000 && MotionProgram_GetStatus().state == MOTION_PROGRAM_PLAYING; t += 10)
        MotionProgram_Tick(t);
    assert(MotionProgram_GetStatus().state == MOTION_PROGRAM_DONE);
    assert(actual.q_cdeg[0] == 0 && actual.q_cdeg[1] == 10050 && actual.q_cdeg[2] == 1200 &&
           actual.q_cdeg[3] == 0 && actual.q_cdeg[4] == -2250 && actual.q_cdeg[5] == 0);

    /* Direct smooth point-to-point joint move from INIT_PRONE -> WORK_FRONT. */
    const int16_t work_cdeg[AXIS_COUNT] = {0, 5500, 5000, 0, -1500, 0};
    assert(MotionProgram_MoveToJoints(work_cdeg, 50U, 6000) == MOTION_PROGRAM_OK);
    for (uint32_t t = 6010; t <= 12000 && MotionProgram_GetStatus().state == MOTION_PROGRAM_PLAYING; t += 10)
        MotionProgram_Tick(t);
    assert(MotionProgram_GetStatus().state == MOTION_PROGRAM_DONE);
    assert(actual.q_cdeg[1] == 5500 && actual.q_cdeg[2] == 5000 && actual.q_cdeg[4] == -1500);

    /* Reject direct move violating coupled table guard. */
    const int16_t bad_table[AXIS_COUNT] = {0, 10200, 1800, 0, -3000, 0};
    assert(MotionProgram_MoveToJoints(bad_table, 50U, 13000) == MOTION_PROGRAM_LIMIT);
}

#if ARM_BUS_POINT_HOLD
static unsigned finishes;
static MotionProgramResult finish_result;

static MotionProgramResult Test_FinishPoint(const int16_t goal[AXIS_COUNT])
{
    ++finishes;
    assert(memcmp(goal, actual.q_cdeg, sizeof(actual.q_cdeg)) == 0);
    return finish_result;
}

static void Test_PlayUntilStopped(uint32_t now)
{
    for (uint32_t i = 1; i <= 5000 && MotionProgram_GetStatus().state == MOTION_PROGRAM_PLAYING; ++i)
        MotionProgram_Tick(now + i);
    assert(MotionProgram_GetStatus().state != MOTION_PROGRAM_PLAYING);
}

static void Test_CheckPointCompletion(void)
{
    Test_Reset();
    finishes = 0;
    finish_result = MOTION_PROGRAM_OK;
    MotionProgram_Init((MotionProgramIo){.read_joints = Test_ReadJoints, .write_joints = Test_WriteJoints,
                                         .stop = Test_Hold, .finish_point = Test_FinishPoint});
    const int16_t shift[AXIS_COUNT] = {100, 0, 0, 0, 0, 0};
    const int16_t zero[AXIS_COUNT] = {0};
    assert(MotionProgram_MoveToJoints(shift, 10U, 0) == MOTION_PROGRAM_OK);
    Test_PlayUntilStopped(0);
    assert(MotionProgram_GetStatus().state == MOTION_PROGRAM_DONE && finishes == 1 && holds == 0);
    assert(MotionProgram_MoveToJoints(zero, 20U, 5000) == MOTION_PROGRAM_OK);
    Test_PlayUntilStopped(5000);
    assert(MotionProgram_GetStatus().state == MOTION_PROGRAM_DONE && finishes == 1 && holds == 1);
    assert(MotionProgram_MoveToJoints(shift, 10U, 10000) == MOTION_PROGRAM_OK);
    MotionProgram_Tick(10010);
    assert(MotionProgram_Stop() == MOTION_PROGRAM_OK && finishes == 1 && holds == 2);
    /* A failed confirmation must fault and request the measured-position hold. */
    finish_result = MOTION_PROGRAM_TIMEOUT;
    assert(MotionProgram_MoveToJoints(shift, 10U, 15000) == MOTION_PROGRAM_OK);
    Test_PlayUntilStopped(15000);
    assert(MotionProgram_GetStatus().state == MOTION_PROGRAM_FAULT && finishes == 2 && holds == 3);
    assert(MotionProgram_GetStatus().result == MOTION_PROGRAM_TIMEOUT);
    assert(MotionProgram_Stop() == MOTION_PROGRAM_OK);
    assert(MotionProgram_MoveToJoints(zero, 10U, 20000) == MOTION_PROGRAM_OK);
    MotionProgram_Tick(20031);
    assert(MotionProgram_GetStatus().state == MOTION_PROGRAM_FAULT && finishes == 2 && holds == 5);
}
#endif

int main(void)
{
    Test_UploadAndPlay();
    Test_InvalidFiles();
    Test_RecordAndReplay();
    Test_Faults();
    Test_RecordCapacityAndFastCapture();
    Test_LimitGrid();
    Test_CheckPointGuardCrossings();
    Test_ReturnToInitAndMoveJoints();
#if ARM_BUS_POINT_HOLD
    Test_CheckPointCompletion();
#endif
    puts("Consumer A6TR upload / arm / record / hold / replay / return-init / move-joints passed");
    return 0;
}
