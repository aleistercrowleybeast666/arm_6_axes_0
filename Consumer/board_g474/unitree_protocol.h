#ifndef __UNITREE_PROTOCOL_H
#define __UNITREE_PROTOCOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Unitree GO-M8010-6 RS-485 serial protocol (4 Mbit/s, 8N1, half-duplex).
 * Wire frames are little-endian with Linux-kernel CRC-16-CCITT (seed 0x0000). */
#define UNITREE_CMD_BYTES 17U
#define UNITREE_FBK_BYTES 16U
#define UNITREE_CMD_HEAD0 0xFEU
#define UNITREE_CMD_HEAD1 0xEEU
#define UNITREE_FBK_HEAD0 0xFDU
#define UNITREE_FBK_HEAD1 0xEEU
#define UNITREE_MAX_MOTOR_ID 14U
#define UNITREE_BROADCAST_ID 15U

#define UNITREE_MODE_STOP 0U
#define UNITREE_MODE_FOC 1U
#define UNITREE_MODE_CALIBRATE 2U

/* GO-M8010-6 internal planetary reduction ratio (6.33:1). */
#define UNITREE_GEAR_RATIO_NUM 633
#define UNITREE_GEAR_RATIO_DEN 100

/* Bench-tunable rotor-side gains for GO-M8010-6 FOC position holding.
 * Effective output stiffness scales by gear_ratio^2 (~40.07x):
 *   kp_rotor = 1.0 N*m/rad -> ~40.1 N*m/rad output (~0.70 N*m/deg)
 *   kd_rotor = 0.05 N*m/(rad/s) -> ~2.0 N*m/(rad/s) output
 * Raw wire scaling: raw = gain * 1280. */
#define UNITREE_HOLD_KP_RAW 1280U /* 1.00 rotor N*m/rad */
#define UNITREE_HOLD_KD_RAW 64U   /* 0.05 rotor N*m/(rad/s) */
#define UNITREE_MAX_TEMP_C 85

typedef enum
{
    UNITREE_CMD_IDLE = 0,
    UNITREE_CMD_POSITION,
    UNITREE_CMD_HAND_GUIDANCE
} UnitreeCommand;

typedef enum
{
    UNITREE_REPLY_OK = 0,
    UNITREE_REPLY_INVALID,
    UNITREE_REPLY_CRC_ERROR,
    UNITREE_REPLY_ID_MISMATCH,
    UNITREE_REPLY_FAULT,
    UNITREE_REPLY_MODE_MISMATCH
} UnitreeReplyResult;

typedef struct
{
    uint8_t motor_id;
    uint8_t mode;
    uint8_t error_code;
    int8_t temperature_c;
    int16_t torque_raw;
    int16_t position_cdeg;
    int32_t velocity_1e5_tps;
    uint16_t foot_force;
} UnitreeFeedback;

uint16_t Unitree_CrcCcitt(uint16_t crc, const uint8_t *data, size_t length);
int32_t Unitree_JointCdegToRotorCounts(int16_t position_cdeg);
bool Unitree_RotorCountsToJointCdeg(int32_t rotor_counts, int16_t *position_cdeg);
int32_t Unitree_RotorSpeedToOutput1e5Tps(int16_t rotor_speed_raw);

size_t Unitree_EncodeCommand(uint8_t frame[UNITREE_CMD_BYTES], uint8_t motor_id, UnitreeCommand command,
                             int16_t position_cdeg);
UnitreeReplyResult Unitree_DecodeFeedback(const uint8_t *frame, size_t length, uint8_t expected_motor_id,
                                          UnitreeFeedback *feedback);

#endif
