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
#define UNITREE_GEAR_RATIO_F 6.33f
#define UNITREE_MAX_OUT_TORQUE_NM 23.7f

/* Legacy conservative hold gains retained for Unitree_EncodeCommand(). */
#define UNITREE_HOLD_KP_RAW 1280U /* 1.00 rotor N*m/rad (~40.1 output N*m/rad) */
#define UNITREE_HOLD_KD_RAW 64U   /* 0.05 rotor N*m/(rad/s) (~2.0 output) */

/* SRA_ver1.4 coupled 6-DOF tuned rotor-side MIT gains (raw = gain * 1280):
 *   J2: Kp_r=4.00 (160.4 output N*m/rad), Kd_r=0.320 (12.83 output N*m*s/rad)
 *   J3: Kp_r=1.42 ( 56.8 output N*m/rad), Kd_r=0.096 ( 3.84 output N*m*s/rad)
 *   Teach hand-guidance damping: Kd_r=0.025 (~1.0 output N*m*s/rad) */
#define UNITREE_J2_KP_RAW 5120U
#define UNITREE_J2_KD_RAW 410U
#define UNITREE_J3_KP_RAW 1813U
#define UNITREE_J3_KD_RAW 123U
#define UNITREE_TEACH_KD_RAW 32U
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

typedef enum
{
    UNITREE_ENCODE_OK,
    UNITREE_ENCODE_INVALID
} UnitreeEncodeResult;

uint16_t Unitree_CrcCcitt(uint16_t crc, const uint8_t *data, size_t length);
int32_t Unitree_JointCdegToRotorCounts(int16_t position_cdeg);
bool Unitree_RotorCountsToJointCdeg(int32_t rotor_counts, int16_t *position_cdeg);
int32_t Unitree_RotorSpeedToOutput1e5Tps(int16_t rotor_speed_raw);
int16_t Unitree_OutputTorqueNmToRaw(float torque_out_nm);

size_t Unitree_EncodeCommand(uint8_t frame[UNITREE_CMD_BYTES], uint8_t motor_id, UnitreeCommand command,
                             int16_t position_cdeg);
size_t Unitree_EncodeCommandEx(uint8_t frame[UNITREE_CMD_BYTES], uint8_t motor_id, UnitreeCommand command,
                               int16_t position_cdeg, float torque_ff_out_nm, uint16_t kp_raw,
                               uint16_t kd_raw);
/* Position mode only. Velocity is measured at the joint, in radians per second. */
UnitreeEncodeResult Unitree_EncodeMotion(uint8_t frame[UNITREE_CMD_BYTES], uint8_t motor_id,
                                         int16_t position_cdeg, float velocity_rad_s,
                                         float torque_ff_out_nm, uint16_t kp_raw, uint16_t kd_raw);
UnitreeReplyResult Unitree_DecodeFeedback(const uint8_t *frame, size_t length, uint8_t expected_motor_id,
                                          UnitreeFeedback *feedback);

#endif
