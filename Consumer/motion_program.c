#include "motion_program.h"
#include "robot_geometry.h"
#include "track_player.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* SRA_ver1.4 motion supervision thresholds. Per-axis velocity/acceleration caps
 * come from RobotLimits_GetDynamicDefaults(); return-to-init uses conservative
 * low-speed caps for safe homing back to the forward-prone rest pose. */
#define MOTION_START_TOLERANCE_CDEG MOTION_PROGRAM_POSE_TOLERANCE_CDEG
#define MOTION_FOLLOW_TOLERANCE_CDEG 500
#define MOTION_MAX_TICK_GAP_MS 30U
#define MOTION_TEACH_JITTER_MS 10U
#define MOTION_SETTLE_MS 80U
#define MOTION_SETTLE_TIMEOUT_MS 1000U
#define MOTION_RETURN_INIT_MAX_SPEED_DEG_S 45.0f
#define MOTION_RETURN_INIT_MAX_ACCEL_DEG_S2 120.0f
#define MOTION_RETURN_INIT_MIN_DURATION_S 1.0f
#define MOTION_POINT_MOVE_MIN_DURATION_S 0.35f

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
static bool point_move_active;
static RobotTrajectory point_trajectory;
static TrackSample point_goal;
static uint32_t point_duration_ms;
#if ARM_BUS_VELOCITY_FF || ARM_BUS_POINT_HOLD
static bool point_low_speed;
#endif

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
    point_move_active = false;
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
    return RobotLimits_CheckWorkspace(&soft_limits, &joint) == ARM_OK ? MOTION_PROGRAM_OK : MOTION_PROGRAM_LIMIT;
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
    if (TrackPlayer_ValidateWithService(samples, &header, &soft_limits, &motion_limits, program_io.service) != TRACK_OK)
        return MOTION_PROGRAM_LIMIT;
    for (uint32_t i = 0; i < header.count; ++i)
    {
        if (program_io.service && (i % 16U) == 0U)
            program_io.service();
        JointVec6f joint;
        TrackFormat_ToJoint(&samples[i], &joint);
        if (RobotLimits_CheckTableGuard(&joint) != ARM_OK)
            return MOTION_PROGRAM_LIMIT;
    }
    return MOTION_PROGRAM_OK;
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

/* A synchronized quintic follows a straight segment in joint space. Both endpoints
 * have passed the workspace check. Q2+Q3 is affine along that segment, so also
 * test its value where Q2 crosses either guard, even between preview samples.
 * This argument does not apply to the multi-sample cubic A6TR player. */
static bool Program_CrossesTableGuard(const TrackSample *start, const TrackSample *end)
{
    const int16_t *lo = start->q_cdeg, *hi = end->q_cdeg;
    if (lo[AXIS_J2] > hi[AXIS_J2])
    {
        lo = end->q_cdeg;
        hi = start->q_cdeg;
    }
    const int32_t a = lo[AXIS_J2], b = hi[AXIS_J2];
    const int32_t fwd = (int32_t)(ROBOT_TABLE_GUARD_Q2_FWD_DEG * 100.0f);
    const int32_t rev = (int32_t)(ROBOT_TABLE_GUARD_Q2_REV_DEG * 100.0f);
    const int64_t sum_a = a + lo[AXIS_J3], sum_b = b + hi[AXIS_J3];
    const int64_t bound = (int64_t)(ROBOT_TABLE_GUARD_SUM_MAX_DEG * 100.0f) * (b - a);
    return (a <= fwd && b > fwd && sum_a * (b - fwd) + sum_b * (fwd - a) > bound) ||
           (a < rev && b >= rev && sum_a * (b - rev) + sum_b * (rev - a) < -bound);
}

static MotionProgramResult Program_StartPointTrajectory(const JointVec6f *target_rad,
                                                        const RobotMotionLimits *limits,
                                                        float min_duration_s, uint32_t now_ms)
{
    if (!Program_CanReplace() && status.state != MOTION_PROGRAM_RECEIVING)
        return MOTION_PROGRAM_BUSY;
    if (!program_io.read_joints || !program_io.write_joints || !program_io.stop)
        return MOTION_PROGRAM_NOT_READY;
    if (RobotLimits_CheckWorkspace(&soft_limits, target_rad) != ARM_OK)
        return MOTION_PROGRAM_LIMIT;

    TrackSample actual;
    MotionProgramResult result = Program_ReadJoints(&actual);
    if (result != MOTION_PROGRAM_OK)
        return result;

    JointVec6f start_rad;
    TrackFormat_ToJoint(&actual, &start_rad);
    RobotTrajectory traj;
    if (Trajectory_Start(&traj, &start_rad, target_rad, &soft_limits, limits, min_duration_s) != ARM_OK)
        return MOTION_PROGRAM_LIMIT;

    /* Pre-check coupled table clearance along the entire planned quintic path. */
    const unsigned check_steps = 32U;
    RobotTrajectory preview = traj;
    RobotTrajectorySample sample;
    for (unsigned k = 0; k < check_steps; ++k)
    {
        if (Trajectory_Step(&preview, traj.duration_s / (float)check_steps, &sample) != ARM_OK ||
            RobotLimits_CheckTableGuard(&sample.q) != ARM_OK)
            return MOTION_PROGRAM_LIMIT;
    }

    TrackSample quantized_goal;
    if (TrackFormat_Quantize(target_rad, &quantized_goal) != TRACK_OK ||
        (program_io.can_encode_target && !program_io.can_encode_target(quantized_goal.q_cdeg)) ||
        Program_CrossesTableGuard(&actual, &quantized_goal))
        return MOTION_PROGRAM_LIMIT;

    last_target = actual;
    result = program_io.write_joints(last_target.q_cdeg);
    if (result != MOTION_PROGRAM_OK)
        return Program_Fault(result);

    point_trajectory = traj;
#if ARM_BUS_VELOCITY_FF || ARM_BUS_POINT_HOLD
    point_low_speed = false;
#endif
    point_goal = quantized_goal;
    point_duration_ms = (uint32_t)lroundf(traj.duration_s * 1000.0f);
    if (point_duration_ms == 0U)
        point_duration_ms = 1U;
    point_move_active = true;
    start_ms = last_tick_ms = program_io.get_tick_ms ? program_io.get_tick_ms() : now_ms;
    settling = false;
    status.elapsed_ms = 0U;
    status.result = MOTION_PROGRAM_OK;
    status.state = MOTION_PROGRAM_PLAYING;
    return MOTION_PROGRAM_OK;
}

void MotionProgram_Init(MotionProgramIo io)
{
    program_io = io;
    status = (MotionProgramStatus){.state = MOTION_PROGRAM_IDLE};
    header = (TrackHeader){0};
    playback_validation = MOTION_PROGRAM_NOT_READY;
    point_move_active = false;
    RobotLimits hard_limits;
    RobotDynamicLimits dyn_limits;
    /* A6TR angles and encoder feedback share the same centidegree grid.
     * Canonicalize the integral CAD bounds so soft limits match quantized grid. */
    TrackSample lower, upper;
    if (RobotLimits_MakeCad(&hard_limits, &soft_limits, RobotMath_DegToRad(ROBOT_DEFAULT_SOFT_MARGIN_DEG)) != ARM_OK ||
        RobotLimits_GetDynamicDefaults(&dyn_limits) != ARM_OK ||
        TrackFormat_Quantize(&soft_limits.lower_rad, &lower) != TRACK_OK ||
        TrackFormat_Quantize(&soft_limits.upper_rad, &upper) != TRACK_OK)
    {
        soft_limits = (RobotLimits){0};
        status = (MotionProgramStatus){.state = MOTION_PROGRAM_FAULT, .result = MOTION_PROGRAM_LIMIT};
        return;
    }
    TrackFormat_ToJoint(&lower, &soft_limits.lower_rad);
    TrackFormat_ToJoint(&upper, &soft_limits.upper_rad);
    motion_limits.velocity_rad_s = dyn_limits.velocity_rad_s;
    motion_limits.acceleration_rad_s2 = dyn_limits.acceleration_rad_s2;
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
    point_move_active = false;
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
    point_move_active = false;
    start_ms = last_tick_ms = program_io.get_tick_ms ? program_io.get_tick_ms() : now_ms;
    settling = false;
    status.elapsed_ms = 0;
    status.result = MOTION_PROGRAM_OK;
    status.state = MOTION_PROGRAM_PLAYING;
    return MOTION_PROGRAM_OK;
}

MotionProgramResult MotionProgram_ReturnToInit(uint32_t now_ms)
{
    JointVec6f init_prone;
    if (RobotGeometry_GetFrozenPose(ROBOT_INIT_PRONE, &init_prone) != ARM_OK)
        return MOTION_PROGRAM_LIMIT;
    RobotMotionLimits safe_limits = motion_limits;
    float v_cap = RobotMath_DegToRad(MOTION_RETURN_INIT_MAX_SPEED_DEG_S);
    float a_cap = RobotMath_DegToRad(MOTION_RETURN_INIT_MAX_ACCEL_DEG_S2);
    for (unsigned i = 0; i < AXIS_COUNT; ++i)
    {
        if (safe_limits.velocity_rad_s.q[i] > v_cap)
            safe_limits.velocity_rad_s.q[i] = v_cap;
        if (safe_limits.acceleration_rad_s2.q[i] > a_cap)
            safe_limits.acceleration_rad_s2.q[i] = a_cap;
    }
    return Program_StartPointTrajectory(&init_prone, &safe_limits, MOTION_RETURN_INIT_MIN_DURATION_S, now_ms);
}

MotionProgramResult MotionProgram_MoveToJoints(const int16_t target_cdeg[AXIS_COUNT], uint16_t speed_pct,
                                               uint32_t now_ms)
{
    if (target_cdeg == NULL || speed_pct < MOTION_PROGRAM_SPEED_MIN_PCT ||
        speed_pct > MOTION_PROGRAM_SPEED_MAX_PCT)
        return MOTION_PROGRAM_BAD_FORMAT;
    TrackSample target_sample;
    memcpy(target_sample.q_cdeg, target_cdeg, sizeof(target_sample.q_cdeg));
    JointVec6f target_rad;
    TrackFormat_ToJoint(&target_sample, &target_rad);

    float scale = (float)speed_pct * 0.01f;
    RobotMotionLimits scaled = motion_limits;
    for (unsigned i = 0; i < AXIS_COUNT; ++i)
    {
        scaled.velocity_rad_s.q[i] *= scale;
        scaled.acceleration_rad_s2.q[i] *= scale;
    }
    MotionProgramResult result = Program_StartPointTrajectory(&target_rad, &scaled,
                                                               MOTION_POINT_MOVE_MIN_DURATION_S, now_ms);
#if ARM_BUS_VELOCITY_FF || ARM_BUS_POINT_HOLD
    if (result == MOTION_PROGRAM_OK)
        point_low_speed = speed_pct == 10U;
#endif
    return result;
}

MotionProgramResult MotionProgram_ReadCurrentJoints(int16_t q_cdeg[AXIS_COUNT])
{
    if (q_cdeg == NULL || !program_io.read_joints)
        return MOTION_PROGRAM_NOT_READY;
    return program_io.read_joints(q_cdeg);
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
    point_move_active = false;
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
    {
        bool was_point = point_move_active;
        point_move_active = false;
        status.state = (was_point && playback_validation != MOTION_PROGRAM_OK) ? MOTION_PROGRAM_IDLE
                                                                               : MOTION_PROGRAM_READY;
    }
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
    uint32_t duration_ms = point_move_active ? point_duration_ms : (header.count - 1U) * (header.period_us / 1000U);
    uint32_t elapsed_ms = now_ms - start_ms;
    status.elapsed_ms = elapsed_ms < duration_ms ? elapsed_ms : duration_ms;
    if (elapsed_ms >= duration_ms)
    {
        last_target = point_move_active ? point_goal : samples[header.count - 1U];
        if (Program_IsNear(actual, &last_target, MOTION_START_TOLERANCE_CDEG))
        {
            if (!settling)
            {
                settled_ms = now_ms;
                settling = true;
            }
            else if (now_ms - settled_ms >= MOTION_SETTLE_MS)
            {
#if ARM_BUS_POINT_HOLD
                if (point_move_active && point_low_speed && program_io.finish_point)
                {
                    MotionProgramResult finished = program_io.finish_point(last_target.q_cdeg);
                    if (finished != MOTION_PROGRAM_OK)
                    {
                        (void)Program_Fault(finished);
                        return;
                    }
                    point_move_active = false;
                    status.result = MOTION_PROGRAM_OK;
                    status.state = MOTION_PROGRAM_DONE;
                    return;
                }
#endif
                point_move_active = false;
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
    else if (point_move_active)
    {
        RobotTrajectory eval = point_trajectory;
        eval.elapsed_s = 0.0f;
        RobotTrajectorySample target;
        if (Trajectory_Step(&eval, (float)elapsed_ms * 0.001f, &target) != ARM_OK ||
            RobotLimits_CheckTableGuard(&target.q) != ARM_OK ||
            TrackFormat_Quantize(&target.q, &last_target) != TRACK_OK)
        {
            (void)Program_Fault(MOTION_PROGRAM_LIMIT);
            return;
        }
#if ARM_BUS_VELOCITY_FF
        if (point_low_speed && program_io.write_motion)
        {
            MotionProgramResult sent = program_io.write_motion(last_target.q_cdeg, target.dq_rad_s.q);
            if (sent != MOTION_PROGRAM_OK)
                (void)Program_Fault(sent);
            return;
        }
#endif
    }
    else
    {
        RobotTrajectorySample target;
        if (TrackPlayer_Sample(samples, &header, (float)elapsed_ms * 0.001f, &target) != TRACK_OK ||
            RobotLimits_CheckTableGuard(&target.q) != ARM_OK ||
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
