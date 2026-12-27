#ifndef __MOTION_PROGRAM_H
#define __MOTION_PROGRAM_H

#include "track_format.h"

#define MOTION_PROGRAM_MAX_SAMPLES 2048U
#define MOTION_PROGRAM_MAX_BYTES (TRACK_HEADER_BYTES + MOTION_PROGRAM_MAX_SAMPLES * TRACK_SAMPLE_BYTES)
#define MOTION_PROGRAM_TEACH_PERIOD_MS 40U
#define MOTION_PROGRAM_SPEED_MIN_PCT 10U
#define MOTION_PROGRAM_SPEED_MAX_PCT 100U
#define MOTION_PROGRAM_POSE_TOLERANCE_CDEG 100
#ifndef ARM_BUS_VELOCITY_FF
#define ARM_BUS_VELOCITY_FF 0
#endif
#ifndef ARM_BUS_POINT_HOLD
#define ARM_BUS_POINT_HOLD 0
#endif

typedef enum
{
    MOTION_PROGRAM_OK,
    MOTION_PROGRAM_BUSY,
    MOTION_PROGRAM_BAD_FORMAT,
    MOTION_PROGRAM_BAD_CRC,
    MOTION_PROGRAM_WRONG_MODEL,
    MOTION_PROGRAM_LIMIT,
    MOTION_PROGRAM_NOT_READY,
    MOTION_PROGRAM_FULL,
    MOTION_PROGRAM_BUS_ERROR,
    MOTION_PROGRAM_TIMEOUT,
    MOTION_PROGRAM_START_POSE,
    MOTION_PROGRAM_FOLLOW_ERROR
} MotionProgramResult;

typedef enum
{
    MOTION_PROGRAM_IDLE,
    MOTION_PROGRAM_RECEIVING,
    MOTION_PROGRAM_READY,
    MOTION_PROGRAM_PLAYING,
    MOTION_PROGRAM_TEACHING,
    MOTION_PROGRAM_RECORDED,
    MOTION_PROGRAM_DONE,
    MOTION_PROGRAM_FAULT
} MotionProgramState;

/* All calls are serialized in the board's main loop. IO reads must return
 * calibrated joint positions only for six healthy drives with fresh feedback.
 * start_teach must require supported, load-holding hand guidance. stop requests
 * controlled holding for all joints, including after a partial mode transition. */
typedef struct
{
    MotionProgramResult (*read_joints)(int16_t q_cdeg[AXIS_COUNT]);
    MotionProgramResult (*start_teach)(void);
    MotionProgramResult (*write_joints)(const int16_t q_cdeg[AXIS_COUNT]);
    MotionProgramResult (*stop)(void);
    /* Keep drive watchdogs serviced during batch validation. Neither callback
     * may dispatch another motion command. A real clock accounts for synchronous
     * drive mode confirmations before the first trajectory/recording tick. */
    void (*service)(void);
    uint32_t (*get_tick_ms)(void);
    /* Optional, side-effect-free preflight using this boot's encoder offsets. */
    bool (*can_encode_target)(const int16_t q_cdeg[AXIS_COUNT]);
#if ARM_BUS_POINT_HOLD
    /* Successful 10% point moves only. Preserve the settled command without
     * retargeting. Faults and explicit stops must always go through stop. */
    MotionProgramResult (*finish_point)(const int16_t goal_cdeg[AXIS_COUNT]);
#endif
#if ARM_BUS_VELOCITY_FF
    /* Optional experimental 10% point-move velocity reference. Holding,
     * recorded tracks and direct writes always use write_joints instead. */
    MotionProgramResult (*write_motion)(const int16_t q_cdeg[AXIS_COUNT], const float dq_rad_s[AXIS_COUNT]);
#endif
} MotionProgramIo;

typedef struct
{
    MotionProgramState state;
    MotionProgramResult result;
    uint32_t count, elapsed_ms, file_bytes, next_offset;
} MotionProgramStatus;

void MotionProgram_Init(MotionProgramIo io);
MotionProgramStatus MotionProgram_GetStatus(void);
MotionProgramResult MotionProgram_BeginUpload(uint32_t file_bytes);
MotionProgramResult MotionProgram_WriteChunk(uint32_t offset, const uint8_t *data, uint32_t length);
MotionProgramResult MotionProgram_CommitUpload(void);
MotionProgramResult MotionProgram_Start(uint32_t now_ms);
MotionProgramResult MotionProgram_ReturnToInit(uint32_t now_ms);
MotionProgramResult MotionProgram_MoveToJoints(const int16_t target_cdeg[AXIS_COUNT], uint16_t speed_pct,
                                               uint32_t now_ms);
MotionProgramResult MotionProgram_ReadCurrentJoints(int16_t q_cdeg[AXIS_COUNT]);
MotionProgramResult MotionProgram_StartTeach(uint32_t now_ms);
MotionProgramResult MotionProgram_FinishTeach(uint32_t now_ms);
MotionProgramResult MotionProgram_ReadChunk(uint32_t offset, uint8_t *data, uint32_t length);
MotionProgramResult MotionProgram_Stop(void);
void MotionProgram_Tick(uint32_t now_ms);

#endif
