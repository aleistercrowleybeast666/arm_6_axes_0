#include "motion_program.h"
#include "track_player.h"
#include <stdlib.h>
#include <string.h>

/* Bench envelope for the existing mechanical model. Drive-side configuration
 * may impose narrower limits and must map encoder coordinates to joint angles. */
#define MOTION_MAX_SPEED_DEG_S 60.0f
#define MOTION_MAX_ACCEL_DEG_S2 600.0f
#define MOTION_START_TOLERANCE_CDEG 100
#define MOTION_FOLLOW_TOLERANCE_CDEG 500
#define MOTION_MAX_TICK_GAP_MS 30U
#define MOTION_TEACH_JITTER_MS 10U
#define MOTION_SETTLE_MS 80U
#define MOTION_SETTLE_TIMEOUT_MS 1000U

static MotionProgramIo program_io;
static MotionProgramStatus status;
static RobotLimits soft_limits;
static RobotMotionLimits motion_limits;
static TrackHeader header;
static uint8_t file_data[MOTION_PROGRAM_MAX_BYTES];
static TrackSample samples[MOTION_PROGRAM_MAX_SAMPLES];
static TrackSample last_target;
static MotionProgramResult playback_validation;
static uint32_t start_ms, last_tick_ms, settled_ms;
static bool settling;

static bool Program_CanReplace(void)
{
    return status.state == MOTION_PROGRAM_IDLE || status.state == MOTION_PROGRAM_READY ||
           status.state == MOTION_PROGRAM_DONE || status.state == MOTION_PROGRAM_RECORDED;
}

static bool Program_HasFile(void)
{
    return status.state == MOTION_PROGRAM_READY || status.state == MOTION_PROGRAM_DONE ||
           status.state == MOTION_PROGRAM_RECORDED;
}

static MotionProgramResult Program_RequestHold(void)
{
    return program_io.stop ? program_io.stop() : MOTION_PROGRAM_NOT_READY;
}

static MotionProgramResult Program_Fault(MotionProgramResult reason)
{
    MotionProgramResult held = Program_RequestHold();
    status.state = MOTION_PROGRAM_FAULT;
    status.result = held == MOTION_PROGRAM_OK ? reason : held;
    return status.result;
}

static MotionProgramResult Program_ReadJoints(TrackSample *actual)
{
    if (!program_io.read_joints)
        return MOTION_PROGRAM_NOT_READY;
    MotionProgramResult result = program_io.read_joints(actual->q_cdeg);
    if (result != MOTION_PROGRAM_OK)
        return result;
    JointVec6f joint;
    TrackFormat_ToJoint(actual, &joint);
    return RobotLimits_Check(&soft_limits, &joint) == ARM_OK ? MOTION_PROGRAM_OK : MOTION_PROGRAM_LIMIT;
}

static bool Program_IsNear(const TrackSample *actual, const TrackSample *target, int tolerance_cdeg)
{
    for (unsigned i = 0; i < AXIS_COUNT; ++i)
        if (abs((int)actual->q_cdeg[i] - target->q_cdeg[i]) > tolerance_cdeg)
            return false;
    return true;
}

static MotionProgramResult Program_ValidateMotion(void)
{
    return TrackPlayer_ValidateWithService(samples, &header, &soft_limits, &motion_limits, program_io.service) == TRACK_OK
               ? MOTION_PROGRAM_OK
               : MOTION_PROGRAM_LIMIT;
}

static uint32_t Program_PayloadCrc(const uint8_t *payload, uint32_t length)
{
    uint32_t crc = UINT32_MAX;
    while (length > 0)
    {
        uint32_t block = length < 256U ? length : 256U;
        crc = TrackCrc_Update(crc, payload, block);
        if (program_io.service)
            program_io.service();
        payload += block;
        length -= block;
    }
    return crc ^ UINT32_MAX;
}

static MotionProgramResult Program_ValidateUpload(void)
{
    TrackResult decoded = TrackFormat_DecodeHeader(file_data, &header);
    if (decoded == TRACK_BAD_CRC)
        return MOTION_PROGRAM_BAD_CRC;
    if (decoded == TRACK_WRONG_MODEL)
        return MOTION_PROGRAM_WRONG_MODEL;
    if (decoded != TRACK_OK || header.count > MOTION_PROGRAM_MAX_SAMPLES ||
        status.file_bytes != TRACK_HEADER_BYTES + header.count * TRACK_SAMPLE_BYTES)
        return MOTION_PROGRAM_BAD_FORMAT;
    const uint8_t *payload = file_data + TRACK_HEADER_BYTES;
    if (Program_PayloadCrc(payload, header.count * TRACK_SAMPLE_BYTES) != header.payload_crc)
        return MOTION_PROGRAM_BAD_CRC;
    for (uint32_t i = 0; i < header.count; ++i)
        TrackFormat_DecodeSample(payload + i * TRACK_SAMPLE_BYTES, &samples[i]);
    return Program_ValidateMotion();
}

void MotionProgram_Init(MotionProgramIo io)
{
    program_io = io;
    status = (MotionProgramStatus){.state = MOTION_PROGRAM_IDLE};
    header = (TrackHeader){0};
    playback_validation = MOTION_PROGRAM_NOT_READY;
    RobotLimits hard_limits;
    /* A6TR angles and encoder feedback share the same centidegree grid.
     * Canonicalize the integral CAD bounds so 170° minus 2° accepts exactly
     * the same endpoint as a transmitted 16800 cdeg on either side of J1. */
    TrackSample lower, upper;
    if (RobotLimits_MakeCad(&hard_limits, &soft_limits, RobotMath_DegToRad(ROBOT_DEFAULT_SOFT_MARGIN_DEG)) != ARM_OK ||
        TrackFormat_Quantize(&soft_limits.lower_rad, &lower) != TRACK_OK ||
        TrackFormat_Quantize(&soft_limits.upper_rad, &upper) != TRACK_OK)
    {
        soft_limits = (RobotLimits){0};
        status = (MotionProgramStatus){.state = MOTION_PROGRAM_FAULT, .result = MOTION_PROGRAM_LIMIT};
        return;
    }
    TrackFormat_ToJoint(&lower, &soft_limits.lower_rad);
    TrackFormat_ToJoint(&upper, &soft_limits.upper_rad);
    for (unsigned i = 0; i < AXIS_COUNT; ++i)
    {
        motion_limits.velocity_rad_s.q[i] = RobotMath_DegToRad(MOTION_MAX_SPEED_DEG_S);
        motion_limits.acceleration_rad_s2.q[i] = RobotMath_DegToRad(MOTION_MAX_ACCEL_DEG_S2);
    }
}

MotionProgramStatus MotionProgram_GetStatus(void)
{
    return status;
}

MotionProgramResult MotionProgram_BeginUpload(uint32_t file_bytes)
{
    /* The ESP is the single transfer owner. A new begin discards an incomplete
     * RAM upload, including one left by an ESP reset before its commit. */
    if (!Program_CanReplace() && status.state != MOTION_PROGRAM_RECEIVING)
        return MOTION_PROGRAM_BUSY;
    if (file_bytes > MOTION_PROGRAM_MAX_BYTES)
        return MOTION_PROGRAM_FULL;
    if (file_bytes < TRACK_HEADER_BYTES + 2U * TRACK_SAMPLE_BYTES ||
        (file_bytes - TRACK_HEADER_BYTES) % TRACK_SAMPLE_BYTES != 0U)
        return MOTION_PROGRAM_BAD_FORMAT;
    status = (MotionProgramStatus){.state = MOTION_PROGRAM_RECEIVING, .file_bytes = file_bytes};
    playback_validation = MOTION_PROGRAM_NOT_READY;
    return MOTION_PROGRAM_OK;
}

MotionProgramResult MotionProgram_WriteChunk(uint32_t offset, const uint8_t *data, uint32_t length)
{
    if (status.state != MOTION_PROGRAM_RECEIVING)
        return MOTION_PROGRAM_NOT_READY;
    if (!data || !length || offset > status.next_offset || length > status.file_bytes - offset)
        return MOTION_PROGRAM_BAD_FORMAT;
    if (offset < status.next_offset)
    {
        if (length > status.next_offset - offset || memcmp(file_data + offset, data, length) != 0)
            return MOTION_PROGRAM_BAD_FORMAT;
        return MOTION_PROGRAM_OK;
    }
    memcpy(file_data + offset, data, length);
    status.next_offset += length;
    return MOTION_PROGRAM_OK;
}

MotionProgramResult MotionProgram_CommitUpload(void)
{
    if (status.state != MOTION_PROGRAM_RECEIVING || status.next_offset != status.file_bytes)
        return MOTION_PROGRAM_NOT_READY;
    playback_validation = Program_ValidateUpload();
    if (playback_validation != MOTION_PROGRAM_OK)
    {
        status = (MotionProgramStatus){.state = MOTION_PROGRAM_IDLE, .result = playback_validation};
        return playback_validation;
    }
    status.count = header.count;
    status.state = MOTION_PROGRAM_READY;
    return MOTION_PROGRAM_OK;
}

MotionProgramResult MotionProgram_Start(uint32_t now_ms)
{
    if (!Program_HasFile())
        return MOTION_PROGRAM_NOT_READY;
    if (playback_validation != MOTION_PROGRAM_OK)
        return playback_validation;
    if (!program_io.write_joints || !program_io.stop)
        return MOTION_PROGRAM_NOT_READY;
    TrackSample actual;
    MotionProgramResult result = Program_ReadJoints(&actual);
    if (result != MOTION_PROGRAM_OK)
        return result;
    if (!Program_IsNear(&actual, samples, MOTION_START_TOLERANCE_CDEG))
        return MOTION_PROGRAM_START_POSE;
    last_target = samples[0];
    result = program_io.write_joints(last_target.q_cdeg);
    if (result != MOTION_PROGRAM_OK)
        return Program_Fault(result);
    start_ms = last_tick_ms = program_io.get_tick_ms ? program_io.get_tick_ms() : now_ms;
    settling = false;
    status.elapsed_ms = 0;
    status.result = MOTION_PROGRAM_OK;
    status.state = MOTION_PROGRAM_PLAYING;
    return MOTION_PROGRAM_OK;
}

MotionProgramResult MotionProgram_StartTeach(uint32_t now_ms)
{
    /* A physical teach request from the single ESP owner can replace its
     * interrupted RAM transfer. Discard those bytes only after mode confirmation. */
    if (!Program_CanReplace() && status.state != MOTION_PROGRAM_RECEIVING)
        return MOTION_PROGRAM_BUSY;
    if (!program_io.start_teach || !program_io.stop)
        return MOTION_PROGRAM_NOT_READY;
    TrackSample actual;
    MotionProgramResult result = Program_ReadJoints(&actual);
    if (result != MOTION_PROGRAM_OK)
        return result;
    result = program_io.start_teach();
    if (result != MOTION_PROGRAM_OK)
        return Program_Fault(result);
    result = Program_ReadJoints(&actual);
    if (result != MOTION_PROGRAM_OK)
        return Program_Fault(result);
    samples[0] = actual;
    start_ms = last_tick_ms = program_io.get_tick_ms ? program_io.get_tick_ms() : now_ms;
    playback_validation = MOTION_PROGRAM_NOT_READY;
    status = (MotionProgramStatus){.state = MOTION_PROGRAM_TEACHING, .count = 1};
    return MOTION_PROGRAM_OK;
}

static MotionProgramResult Program_SealRecording(void)
{
    MotionProgramResult held = Program_RequestHold();
    if (held != MOTION_PROGRAM_OK)
    {
        status.state = MOTION_PROGRAM_FAULT;
        return status.result = held;
    }
    if (status.count < 2U)
    {
        status = (MotionProgramStatus){.state = MOTION_PROGRAM_IDLE, .result = MOTION_PROGRAM_NOT_READY};
        return status.result;
    }
    uint32_t payload_bytes = status.count * TRACK_SAMPLE_BYTES;
    uint8_t *payload = file_data + TRACK_HEADER_BYTES;
    for (uint32_t i = 0; i < status.count; ++i)
        TrackFormat_EncodeSample(&samples[i], payload + i * TRACK_SAMPLE_BYTES);
    header = (TrackHeader){.period_us = MOTION_PROGRAM_TEACH_PERIOD_MS * 1000U,
                           .count = status.count, .model_id = TrackFormat_GetModelId(),
                           .payload_crc = Program_PayloadCrc(payload, payload_bytes)};
    TrackFormat_EncodeHeader(&header, file_data);
    status.file_bytes = TRACK_HEADER_BYTES + payload_bytes;
    status.elapsed_ms = (status.count - 1U) * MOTION_PROGRAM_TEACH_PERIOD_MS;
    status.state = MOTION_PROGRAM_RECORDED;
    /* Keep the original timing for export even if the motion is too fast for replay. */
    playback_validation = Program_ValidateMotion();
    status.result = playback_validation;
    return MOTION_PROGRAM_OK;
}

MotionProgramResult MotionProgram_FinishTeach(uint32_t now_ms)
{
    if (status.state == MOTION_PROGRAM_RECORDED)
        return MOTION_PROGRAM_OK;
    if (status.state != MOTION_PROGRAM_TEACHING)
        return MOTION_PROGRAM_NOT_READY;
    MotionProgram_Tick(now_ms);
    if (status.state == MOTION_PROGRAM_RECORDED)
        return MOTION_PROGRAM_OK;
    if (status.state == MOTION_PROGRAM_FAULT)
        return status.result;
    return Program_SealRecording();
}

MotionProgramResult MotionProgram_ReadChunk(uint32_t offset, uint8_t *data, uint32_t length)
{
    if (!Program_HasFile())
        return MOTION_PROGRAM_NOT_READY;
    if (!data || !length || offset > status.file_bytes || length > status.file_bytes - offset)
        return MOTION_PROGRAM_BAD_FORMAT;
    memcpy(data, file_data + offset, length);
    return MOTION_PROGRAM_OK;
}

MotionProgramResult MotionProgram_Stop(void)
{
    if (status.state == MOTION_PROGRAM_PLAYING || status.state == MOTION_PROGRAM_TEACHING ||
        status.state == MOTION_PROGRAM_FAULT)
    {
        MotionProgramResult held = Program_RequestHold();
        if (held != MOTION_PROGRAM_OK)
        {
            status.state = MOTION_PROGRAM_FAULT;
            return status.result = held;
        }
    }
    if (status.state == MOTION_PROGRAM_PLAYING)
        status.state = MOTION_PROGRAM_READY;
    else if (!Program_HasFile())
        status = (MotionProgramStatus){.state = MOTION_PROGRAM_IDLE};
    status.result = MOTION_PROGRAM_OK;
    return MOTION_PROGRAM_OK;
}

static void Program_UpdatePlayback(const TrackSample *actual, uint32_t now_ms)
{
    if (!Program_IsNear(actual, &last_target, MOTION_FOLLOW_TOLERANCE_CDEG))
    {
        (void)Program_Fault(MOTION_PROGRAM_FOLLOW_ERROR);
        return;
    }
    uint32_t duration_ms = (header.count - 1U) * (header.period_us / 1000U);
    uint32_t elapsed_ms = now_ms - start_ms;
    status.elapsed_ms = elapsed_ms < duration_ms ? elapsed_ms : duration_ms;
    if (elapsed_ms >= duration_ms)
    {
        last_target = samples[header.count - 1U];
        if (Program_IsNear(actual, &last_target, MOTION_START_TOLERANCE_CDEG))
        {
            if (!settling)
            {
                settled_ms = now_ms;
                settling = true;
            }
            else if (now_ms - settled_ms >= MOTION_SETTLE_MS)
            {
                status.result = Program_RequestHold();
                status.state = status.result == MOTION_PROGRAM_OK ? MOTION_PROGRAM_DONE : MOTION_PROGRAM_FAULT;
                return;
            }
        }
        else
            settling = false;
        if (elapsed_ms - duration_ms > MOTION_SETTLE_TIMEOUT_MS)
        {
            (void)Program_Fault(MOTION_PROGRAM_TIMEOUT);
            return;
        }
    }
    else
    {
        RobotTrajectorySample target;
        if (TrackPlayer_Sample(samples, &header, elapsed_ms * 0.001f, &target) != TRACK_OK ||
            TrackFormat_Quantize(&target.q, &last_target) != TRACK_OK)
        {
            (void)Program_Fault(MOTION_PROGRAM_LIMIT);
            return;
        }
    }
    MotionProgramResult sent = program_io.write_joints(last_target.q_cdeg);
    if (sent != MOTION_PROGRAM_OK)
        (void)Program_Fault(sent);
}

void MotionProgram_Tick(uint32_t now_ms)
{
    if (status.state != MOTION_PROGRAM_PLAYING && status.state != MOTION_PROGRAM_TEACHING)
        return;
    if (program_io.get_tick_ms)
        now_ms = program_io.get_tick_ms();
    uint32_t dt_ms = now_ms - last_tick_ms;
    if (dt_ms == 0)
        return;
    if (dt_ms > MOTION_MAX_TICK_GAP_MS)
    {
        (void)Program_Fault(MOTION_PROGRAM_TIMEOUT);
        return;
    }
    last_tick_ms = now_ms;
    TrackSample actual;
    MotionProgramResult result = Program_ReadJoints(&actual);
    if (result != MOTION_PROGRAM_OK)
    {
        (void)Program_Fault(result);
        return;
    }
    if (status.state == MOTION_PROGRAM_PLAYING)
    {
        Program_UpdatePlayback(&actual, now_ms);
        return;
    }
    status.elapsed_ms = now_ms - start_ms;
    uint32_t next_sample_ms = status.count * MOTION_PROGRAM_TEACH_PERIOD_MS;
    if (status.elapsed_ms < next_sample_ms)
        return;
    if (status.elapsed_ms - next_sample_ms > MOTION_TEACH_JITTER_MS)
    {
        (void)Program_Fault(MOTION_PROGRAM_TIMEOUT);
        return;
    }
    samples[status.count++] = actual;
    if (status.count == MOTION_PROGRAM_MAX_SAMPLES)
        (void)Program_SealRecording();
}
