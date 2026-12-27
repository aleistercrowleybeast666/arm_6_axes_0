#include "unitree_protocol.h"

#include <limits.h>
#include <math.h>
#include <string.h>

/* Rotor position scaling: 32768 counts per rotor revolution, gear ratio 6.33:1.
 *   counts = q_cdeg * (633 / 100) * (32768 / 36000) = q_cdeg * 54016 / 9375 */
#define UNITREE_POS_SCALE_NUM 54016LL
#define UNITREE_POS_SCALE_DEN 9375LL

/* Rotor speed scaling: 256 counts per rotor rev/s, gear ratio 6.33:1.
 *   output_1e5_tps = raw_speed / (256 * 6.33) * 100000 = raw_speed * 78125 / 1266 */
#define UNITREE_VEL_SCALE_NUM 78125LL
#define UNITREE_VEL_SCALE_DEN 1266LL
#define UNITREE_SPEED_PER_JOINT_RAD_S (256.0f * UNITREE_GEAR_RATIO_F / 6.28318530718f)

#define UNITREE_TORQUE_RAW_PER_ROTOR_NM 256.0f
#define UNITREE_CRC_SEED 0x0000U
#define UNITREE_MODE_ID_MASK 0x0FU
#define UNITREE_MODE_STATUS_SHIFT 4U
#define UNITREE_MODE_STATUS_MASK 0x07U
#define UNITREE_MERROR_MASK 0x07U
#define UNITREE_FORCE_SHIFT 3U
#define UNITREE_FORCE_MASK 0x0FFFU

/* Linux kernel CRC-CCITT table (reflected polynomial 0x8408). */
static const uint16_t unitree_crc_table[256] = {
    0x0000U, 0x1189U, 0x2312U, 0x329bU, 0x4624U, 0x57adU, 0x6536U, 0x74bfU, 0x8c48U, 0x9dc1U, 0xaf5aU,
    0xbed3U, 0xca6cU, 0xdbe5U, 0xe97eU, 0xf8f7U, 0x1081U, 0x0108U, 0x3393U, 0x221aU, 0x56a5U, 0x472cU,
    0x75b7U, 0x643eU, 0x9cc9U, 0x8d40U, 0xbfdbU, 0xae52U, 0xdaedU, 0xcb64U, 0xf9ffU, 0xe876U, 0x2102U,
    0x308bU, 0x0210U, 0x1399U, 0x6726U, 0x76afU, 0x4434U, 0x55bdU, 0xad4aU, 0xbcc3U, 0x8e58U, 0x9fd1U,
    0xeb6eU, 0xfae7U, 0xc87cU, 0xd9f5U, 0x3183U, 0x200aU, 0x1291U, 0x0318U, 0x77a7U, 0x662eU, 0x54b5U,
    0x453cU, 0xbdcbU, 0xac42U, 0x9ed9U, 0x8f50U, 0xfbefU, 0xea66U, 0xd8fdU, 0xc974U, 0x4204U, 0x538dU,
    0x6116U, 0x709fU, 0x0420U, 0x15a9U, 0x2732U, 0x36bbU, 0xce4cU, 0xdfc5U, 0xed5eU, 0xfcd7U, 0x8868U,
    0x99e1U, 0xab7aU, 0xbaf3U, 0x5285U, 0x430cU, 0x7197U, 0x601eU, 0x14a1U, 0x0528U, 0x37b3U, 0x263aU,
    0xdecdU, 0xcf44U, 0xfddfU, 0xec56U, 0x98e9U, 0x8960U, 0xbbfbU, 0xaa72U, 0x6306U, 0x728fU, 0x4014U,
    0x519dU, 0x2522U, 0x34abU, 0x0630U, 0x17b9U, 0xef4eU, 0xfec7U, 0xcc5cU, 0xddd5U, 0xa96aU, 0xb8e3U,
    0x8a78U, 0x9bf1U, 0x7387U, 0x620eU, 0x5095U, 0x411cU, 0x35a3U, 0x242aU, 0x16b1U, 0x0738U, 0xffcfU,
    0xee46U, 0xdcddU, 0xcd54U, 0xb9ebU, 0xa862U, 0x9af9U, 0x8b70U, 0x8408U, 0x9581U, 0xa71aU, 0xb693U,
    0xc22cU, 0xd3a5U, 0xe13eU, 0xf0b7U, 0x0840U, 0x19c9U, 0x2b52U, 0x3adbU, 0x4e64U, 0x5fedU, 0x6d76U,
    0x7cffU, 0x9489U, 0x8500U, 0xb79bU, 0xa612U, 0xd2adU, 0xc324U, 0xf1bfU, 0xe036U, 0x18c1U, 0x0948U,
    0x3bd3U, 0x2a5aU, 0x5ee5U, 0x4f6cU, 0x7df7U, 0x6c7eU, 0xa50aU, 0xb483U, 0x8618U, 0x9791U, 0xe32eU,
    0xf2a7U, 0xc03cU, 0xd1b5U, 0x2942U, 0x38cbU, 0x0a50U, 0x1bd9U, 0x6f66U, 0x7eefU, 0x4c74U, 0x5dfdU,
    0xb58bU, 0xa402U, 0x9699U, 0x8710U, 0xf3afU, 0xe226U, 0xd0bdU, 0xc134U, 0x39c3U, 0x284aU, 0x1ad1U,
    0x0b58U, 0x7fe7U, 0x6e6eU, 0x5cf5U, 0x4d7cU, 0xc60cU, 0xd785U, 0xe51eU, 0xf497U, 0x8028U, 0x91a1U,
    0xa33aU, 0xb2b3U, 0x4a44U, 0x5bcdU, 0x6956U, 0x78dfU, 0x0c60U, 0x1de9U, 0x2f72U, 0x3efbU, 0xd68dU,
    0xc704U, 0xf59fU, 0xe416U, 0x90a9U, 0x8120U, 0xb3bbU, 0xa232U, 0x5ac5U, 0x4b4cU, 0x79d7U, 0x685eU,
    0x1ce1U, 0x0d68U, 0x3ff3U, 0x2e7aU, 0xe70eU, 0xf687U, 0xc41cU, 0xd595U, 0xa12aU, 0xb0a3U, 0x8238U,
    0x93b1U, 0x6b46U, 0x7acfU, 0x4854U, 0x59ddU, 0x2d62U, 0x3cebU, 0x0e70U, 0x1ff9U, 0xf78fU, 0xe606U,
    0xd49dU, 0xc514U, 0xb1abU, 0xa022U, 0x92b9U, 0x8330U, 0x7bc7U, 0x6a4eU, 0x58d5U, 0x495cU, 0x3de3U,
    0x2c6aU, 0x1ef1U, 0x0f78U
};

static uint16_t Unitree_ReadU16(const uint8_t *data)
{
    return (uint16_t)((uint16_t)data[0] | ((uint16_t)data[1] << 8));
}

static int16_t Unitree_ReadS16(const uint8_t *data)
{
    uint16_t raw = Unitree_ReadU16(data);
    int16_t value;
    memcpy(&value, &raw, sizeof(value));
    return value;
}

static int32_t Unitree_ReadS32(const uint8_t *data)
{
    uint32_t raw = (uint32_t)data[0] | ((uint32_t)data[1] << 8) | ((uint32_t)data[2] << 16) |
                   ((uint32_t)data[3] << 24);
    int32_t value;
    memcpy(&value, &raw, sizeof(value));
    return value;
}

static void Unitree_WriteU16(uint8_t *data, uint16_t value)
{
    data[0] = (uint8_t)(value & 0xFFU);
    data[1] = (uint8_t)((value >> 8) & 0xFFU);
}

static void Unitree_WriteS16(uint8_t *data, int16_t value)
{
    uint16_t raw;
    memcpy(&raw, &value, sizeof(raw));
    Unitree_WriteU16(data, raw);
}

static void Unitree_WriteS32(uint8_t *data, int32_t value)
{
    uint32_t raw;
    memcpy(&raw, &value, sizeof(raw));
    data[0] = (uint8_t)(raw & 0xFFU);
    data[1] = (uint8_t)((raw >> 8) & 0xFFU);
    data[2] = (uint8_t)((raw >> 16) & 0xFFU);
    data[3] = (uint8_t)((raw >> 24) & 0xFFU);
}

uint16_t Unitree_CrcCcitt(uint16_t crc, const uint8_t *data, size_t length)
{
    if (data == NULL)
    {
        return crc;
    }
    for (size_t i = 0; i < length; ++i)
    {
        crc = (uint16_t)((crc >> 8) ^ unitree_crc_table[(crc ^ data[i]) & 0xFFU]);
    }
    return crc;
}

int32_t Unitree_JointCdegToRotorCounts(int16_t position_cdeg)
{
    int64_t scaled = (int64_t)position_cdeg * UNITREE_POS_SCALE_NUM;
    int64_t half = UNITREE_POS_SCALE_DEN / 2;
    return (int32_t)((scaled + (scaled < 0 ? -half : half)) / UNITREE_POS_SCALE_DEN);
}

bool Unitree_RotorCountsToJointCdeg(int32_t rotor_counts, int16_t *position_cdeg)
{
    if (position_cdeg == NULL)
    {
        return false;
    }
    int64_t scaled = (int64_t)rotor_counts * UNITREE_POS_SCALE_DEN;
    int64_t half = UNITREE_POS_SCALE_NUM / 2;
    int64_t cdeg = (scaled + (scaled < 0 ? -half : half)) / UNITREE_POS_SCALE_NUM;
    if (cdeg < INT16_MIN || cdeg > INT16_MAX)
    {
        return false;
    }
    *position_cdeg = (int16_t)cdeg;
    return true;
}

int32_t Unitree_RotorSpeedToOutput1e5Tps(int16_t rotor_speed_raw)
{
    int64_t scaled = (int64_t)rotor_speed_raw * UNITREE_VEL_SCALE_NUM;
    int64_t half = UNITREE_VEL_SCALE_DEN / 2;
    return (int32_t)((scaled + (scaled < 0 ? -half : half)) / UNITREE_VEL_SCALE_DEN);
}

int16_t Unitree_OutputTorqueNmToRaw(float torque_out_nm)
{
    if (!isfinite(torque_out_nm))
    {
        return 0;
    }
    if (torque_out_nm > UNITREE_MAX_OUT_TORQUE_NM)
    {
        torque_out_nm = UNITREE_MAX_OUT_TORQUE_NM;
    }
    else if (torque_out_nm < -UNITREE_MAX_OUT_TORQUE_NM)
    {
        torque_out_nm = -UNITREE_MAX_OUT_TORQUE_NM;
    }
    float rotor_nm = torque_out_nm / UNITREE_GEAR_RATIO_F;
    long raw = lroundf(rotor_nm * UNITREE_TORQUE_RAW_PER_ROTOR_NM);
    if (raw < INT16_MIN)
    {
        raw = INT16_MIN;
    }
    else if (raw > INT16_MAX)
    {
        raw = INT16_MAX;
    }
    return (int16_t)raw;
}

size_t Unitree_EncodeCommandEx(uint8_t frame[UNITREE_CMD_BYTES], uint8_t motor_id, UnitreeCommand command,
                               int16_t position_cdeg, float torque_ff_out_nm, uint16_t kp_raw,
                               uint16_t kd_raw)
{
    if (frame == NULL || motor_id > UNITREE_MAX_MOTOR_ID)
    {
        return 0U;
    }
    memset(frame, 0, UNITREE_CMD_BYTES);
    uint8_t status = (command == UNITREE_CMD_IDLE) ? UNITREE_MODE_STOP : UNITREE_MODE_FOC;
    int16_t tor_des = (command == UNITREE_CMD_IDLE) ? 0 : Unitree_OutputTorqueNmToRaw(torque_ff_out_nm);
    int32_t pos_des = (command == UNITREE_CMD_POSITION) ? Unitree_JointCdegToRotorCounts(position_cdeg) : 0;
    uint16_t k_pos = (command == UNITREE_CMD_POSITION) ? kp_raw : 0U;
    uint16_t k_spd = (command == UNITREE_CMD_IDLE) ? 0U : kd_raw;

    frame[0] = UNITREE_CMD_HEAD0;
    frame[1] = UNITREE_CMD_HEAD1;
    frame[2] = (uint8_t)((motor_id & UNITREE_MODE_ID_MASK) |
                         ((status & UNITREE_MODE_STATUS_MASK) << UNITREE_MODE_STATUS_SHIFT));
    Unitree_WriteS16(frame + 3, tor_des);
    /* Bytes 5..6 (spd_des) stay zero for pure position-PD+FF or damped compliant mode. */
    Unitree_WriteS32(frame + 7, pos_des);
    Unitree_WriteU16(frame + 11, k_pos);
    Unitree_WriteU16(frame + 13, k_spd);
    uint16_t crc = Unitree_CrcCcitt(UNITREE_CRC_SEED, frame, UNITREE_CMD_BYTES - 2U);
    Unitree_WriteU16(frame + 15, crc);
    return UNITREE_CMD_BYTES;
}

UnitreeEncodeResult Unitree_EncodeMotion(uint8_t frame[UNITREE_CMD_BYTES], uint8_t motor_id,
                                         int16_t position_cdeg, float velocity_rad_s,
                                         float torque_ff_out_nm, uint16_t kp_raw, uint16_t kd_raw)
{
    float raw = velocity_rad_s * UNITREE_SPEED_PER_JOINT_RAD_S;
    if (!isfinite(raw) || raw < INT16_MIN || raw > INT16_MAX || !isfinite(torque_ff_out_nm))
        return UNITREE_ENCODE_INVALID;
    /* Keep the released position/teach/idle encoder byte-for-byte independent
     * of the experiment. Only the experimental motion path patches speed. */
    if (Unitree_EncodeCommandEx(frame, motor_id, UNITREE_CMD_POSITION, position_cdeg,
                                torque_ff_out_nm, kp_raw, kd_raw) != UNITREE_CMD_BYTES)
        return UNITREE_ENCODE_INVALID;
    Unitree_WriteS16(frame + 5, (int16_t)lroundf(raw));
    Unitree_WriteU16(frame + 15, Unitree_CrcCcitt(UNITREE_CRC_SEED, frame, UNITREE_CMD_BYTES - 2U));
    return UNITREE_ENCODE_OK;
}

size_t Unitree_EncodeCommand(uint8_t frame[UNITREE_CMD_BYTES], uint8_t motor_id, UnitreeCommand command,
                             int16_t position_cdeg)
{
    uint16_t kp = (command == UNITREE_CMD_POSITION) ? UNITREE_HOLD_KP_RAW : 0U;
    uint16_t kd = (command == UNITREE_CMD_POSITION) ? UNITREE_HOLD_KD_RAW : 0U;
    return Unitree_EncodeCommandEx(frame, motor_id, command, position_cdeg, 0.0f, kp, kd);
}

UnitreeReplyResult Unitree_DecodeFeedback(const uint8_t *frame, size_t length, uint8_t expected_motor_id,
                                          UnitreeFeedback *feedback)
{
    if (frame == NULL || feedback == NULL || length != UNITREE_FBK_BYTES ||
        expected_motor_id > UNITREE_MAX_MOTOR_ID)
    {
        return UNITREE_REPLY_INVALID;
    }
    if (frame[0] != UNITREE_FBK_HEAD0 || frame[1] != UNITREE_FBK_HEAD1)
    {
        return UNITREE_REPLY_INVALID;
    }
    uint16_t expected_crc = Unitree_CrcCcitt(UNITREE_CRC_SEED, frame, UNITREE_FBK_BYTES - 2U);
    if (Unitree_ReadU16(frame + 14) != expected_crc)
    {
        return UNITREE_REPLY_CRC_ERROR;
    }
    uint8_t motor_id = (uint8_t)(frame[2] & UNITREE_MODE_ID_MASK);
    uint8_t mode = (uint8_t)((frame[2] >> UNITREE_MODE_STATUS_SHIFT) & UNITREE_MODE_STATUS_MASK);
    if (motor_id != expected_motor_id)
    {
        return UNITREE_REPLY_ID_MISMATCH;
    }
    uint16_t status_word = Unitree_ReadU16(frame + 12);
    uint8_t error_code = (uint8_t)(status_word & UNITREE_MERROR_MASK);
    int8_t temp_c = (int8_t)frame[11];
    if (error_code != 0U || temp_c >= UNITREE_MAX_TEMP_C)
    {
        return UNITREE_REPLY_FAULT;
    }
    int16_t position_cdeg = 0;
    if (!Unitree_RotorCountsToJointCdeg(Unitree_ReadS32(frame + 7), &position_cdeg))
    {
        return UNITREE_REPLY_INVALID;
    }
    feedback->motor_id = motor_id;
    feedback->mode = mode;
    feedback->error_code = error_code;
    feedback->temperature_c = temp_c;
    feedback->torque_raw = Unitree_ReadS16(frame + 3);
    feedback->position_cdeg = position_cdeg;
    feedback->velocity_1e5_tps = Unitree_RotorSpeedToOutput1e5Tps(Unitree_ReadS16(frame + 5));
    feedback->foot_force = (uint16_t)((status_word >> UNITREE_FORCE_SHIFT) & UNITREE_FORCE_MASK);
    return UNITREE_REPLY_OK;
}
