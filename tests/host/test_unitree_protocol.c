#include "unitree_protocol.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void BuildFeedback(uint8_t out[UNITREE_FBK_BYTES], uint8_t motor_id, uint8_t mode, int16_t torque,
                          int16_t speed, int32_t pos, int8_t temp_c, uint8_t error_code, uint16_t force)
{
    memset(out, 0, UNITREE_FBK_BYTES);
    out[0] = UNITREE_FBK_HEAD0;
    out[1] = UNITREE_FBK_HEAD1;
    out[2] = (uint8_t)((motor_id & 0x0FU) | ((mode & 0x07U) << 4));
    out[3] = (uint8_t)((uint16_t)torque & 0xFFU);
    out[4] = (uint8_t)(((uint16_t)torque >> 8) & 0xFFU);
    out[5] = (uint8_t)((uint16_t)speed & 0xFFU);
    out[6] = (uint8_t)(((uint16_t)speed >> 8) & 0xFFU);
    uint32_t upos = (uint32_t)pos;
    out[7] = (uint8_t)(upos & 0xFFU);
    out[8] = (uint8_t)((upos >> 8) & 0xFFU);
    out[9] = (uint8_t)((upos >> 16) & 0xFFU);
    out[10] = (uint8_t)((upos >> 24) & 0xFFU);
    out[11] = (uint8_t)temp_c;
    uint16_t status_word = (uint16_t)((error_code & 0x07U) | ((force & 0x0FFFU) << 3));
    out[12] = (uint8_t)(status_word & 0xFFU);
    out[13] = (uint8_t)((status_word >> 8) & 0xFFU);
    uint16_t crc = Unitree_CrcCcitt(0x0000U, out, UNITREE_FBK_BYTES - 2U);
    out[14] = (uint8_t)(crc & 0xFFU);
    out[15] = (uint8_t)((crc >> 8) & 0xFFU);
}

int main(void)
{
    /* Verify Linux-kernel CRC-CCITT (poly 0x8408, seed 0x0000) on known byte vector. */
    static const uint8_t sample[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
    assert(Unitree_CrcCcitt(0x0000U, sample, sizeof(sample)) == 0x2189U);

    /* Verify exact 6.33:1 gear ratio round-trip across full arm joint range. */
    for (int32_t cdeg = -18000; cdeg <= 18000; cdeg += 137)
    {
        int32_t counts = Unitree_JointCdegToRotorCounts((int16_t)cdeg);
        int16_t recovered = 0;
        assert(Unitree_RotorCountsToJointCdeg(counts, &recovered));
        assert(recovered == (int16_t)cdeg);
    }
    /* +90 deg output = 0.25 * 6.33 * 32768 = 51855.36 -> 51855 rotor counts. */
    assert(Unitree_JointCdegToRotorCounts(9000) == 51855);
    assert(Unitree_JointCdegToRotorCounts(-9000) == -51855);

    /* Output velocity check around 1.8 deg/s (500 in 1e-5 tps). */
    assert(Unitree_RotorSpeedToOutput1e5Tps(8) == 494);
    assert(Unitree_RotorSpeedToOutput1e5Tps(9) == 555);
    assert(Unitree_RotorSpeedToOutput1e5Tps(-8) == -494);

    /* Verify command encoding for idle, position, and hand-guidance modes. */
    uint8_t cmd[UNITREE_CMD_BYTES];
    assert(Unitree_EncodeCommand(cmd, 15U, UNITREE_CMD_IDLE, 0) == 0U);
    assert(Unitree_EncodeCommand(cmd, 2U, UNITREE_CMD_IDLE, 9000) == UNITREE_CMD_BYTES);
    assert(cmd[0] == 0xFEU && cmd[1] == 0xEEU && cmd[2] == 0x02U);
    for (unsigned i = 3U; i < 15U; ++i)
        assert(cmd[i] == 0U);
    uint16_t idle_crc = (uint16_t)((uint16_t)cmd[15] | ((uint16_t)cmd[16] << 8));
    assert(idle_crc == Unitree_CrcCcitt(0x0000U, cmd, 15U));

    assert(Unitree_EncodeCommand(cmd, 3U, UNITREE_CMD_POSITION, -9000) == UNITREE_CMD_BYTES);
    assert(cmd[0] == 0xFEU && cmd[1] == 0xEEU && cmd[2] == 0x13U);
    int32_t encoded_pos;
    memcpy(&encoded_pos, cmd + 7, sizeof(encoded_pos));
    assert(encoded_pos == -51855);
    uint16_t kp, kd;
    memcpy(&kp, cmd + 11, sizeof(kp));
    memcpy(&kd, cmd + 13, sizeof(kd));
    assert(kp == UNITREE_HOLD_KP_RAW && kd == UNITREE_HOLD_KD_RAW);

    assert(Unitree_EncodeCommand(cmd, 2U, UNITREE_CMD_HAND_GUIDANCE, 4500) == UNITREE_CMD_BYTES);
    assert(cmd[2] == 0x12U);
    for (unsigned i = 3U; i < 15U; ++i)
        assert(cmd[i] == 0U);

    /* Verify extended feedforward + tuned SRA_ver1.4 gain encoding. */
    assert(Unitree_OutputTorqueNmToRaw(0.0f) == 0);
    assert(Unitree_OutputTorqueNmToRaw(-8.524f) == -345);
    assert(Unitree_OutputTorqueNmToRaw(100.0f) == Unitree_OutputTorqueNmToRaw(UNITREE_MAX_OUT_TORQUE_NM));
    assert(Unitree_EncodeCommandEx(cmd, 2U, UNITREE_CMD_POSITION, 10050, -8.524f, UNITREE_J2_KP_RAW,
                                   UNITREE_J2_KD_RAW) == UNITREE_CMD_BYTES);
    int16_t tor_raw = 0;
    memcpy(&tor_raw, cmd + 3, sizeof(tor_raw));
    assert(tor_raw == -345);
    memcpy(&kp, cmd + 11, sizeof(kp));
    memcpy(&kd, cmd + 13, sizeof(kd));
    assert(kp == UNITREE_J2_KP_RAW && kd == UNITREE_J2_KD_RAW);
    assert(cmd[5] == 0U && cmd[6] == 0U);
    uint8_t motion[UNITREE_CMD_BYTES];
    assert(Unitree_EncodeMotion(motion, 2U, 10050, 0.0f, -8.524f, kp, kd) == UNITREE_ENCODE_OK);
    assert(memcmp(motion, cmd, sizeof(cmd)) == 0);
    for (int sign = -1; sign <= 1; sign += 2)
    {
        /* 0.1 output revolutions/s is 162.048 counts/s in the wire field. */
        assert(Unitree_EncodeMotion(motion, 2U, 10050, sign * 0.62831853f, -8.524f, kp, kd) ==
               UNITREE_ENCODE_OK);
        int16_t raw;
        memcpy(&raw, motion + 5, sizeof(raw));
        assert(raw == sign * 162);
        assert(Unitree_CrcCcitt(0, motion, 15) == (uint16_t)(motion[15] + 256U * motion[16]));
    }
    assert(Unitree_EncodeMotion(motion, 2U, 0, NAN, 0, kp, kd) == UNITREE_ENCODE_INVALID);
    assert(Unitree_EncodeMotion(motion, 2U, 0, 200, 0, kp, kd) == UNITREE_ENCODE_INVALID);
    assert(Unitree_EncodeMotion(motion, 2U, 0, 0, INFINITY, kp, kd) == UNITREE_ENCODE_INVALID);
    assert(Unitree_EncodeMotion(motion, 15U, 0, 0, 0, kp, kd) == UNITREE_ENCODE_INVALID);

    /* Verify feedback decoding and fault/CRC/ID/range rejections. */
    uint8_t fbk[UNITREE_FBK_BYTES];
    UnitreeFeedback decoded;
    BuildFeedback(fbk, 2U, UNITREE_MODE_FOC, 128, -8, 51855, 34, 0U, 123U);
    assert(Unitree_DecodeFeedback(fbk, sizeof(fbk), 2U, &decoded) == UNITREE_REPLY_OK);
    assert(decoded.motor_id == 2U && decoded.mode == UNITREE_MODE_FOC);
    assert(decoded.position_cdeg == 9000 && decoded.velocity_1e5_tps == -494);
    assert(decoded.temperature_c == 34 && decoded.foot_force == 123U);

    assert(Unitree_DecodeFeedback(fbk, sizeof(fbk) - 1U, 2U, &decoded) == UNITREE_REPLY_INVALID);
    assert(Unitree_DecodeFeedback(fbk, sizeof(fbk), 3U, &decoded) == UNITREE_REPLY_ID_MISMATCH);

    fbk[15] ^= 0x01U;
    assert(Unitree_DecodeFeedback(fbk, sizeof(fbk), 2U, &decoded) == UNITREE_REPLY_CRC_ERROR);

    BuildFeedback(fbk, 2U, UNITREE_MODE_FOC, 0, 0, 0, 35, 2U, 0U);
    assert(Unitree_DecodeFeedback(fbk, sizeof(fbk), 2U, &decoded) == UNITREE_REPLY_FAULT);

    BuildFeedback(fbk, 2U, UNITREE_MODE_FOC, 0, 0, 0, UNITREE_MAX_TEMP_C, 0U, 0U);
    assert(Unitree_DecodeFeedback(fbk, sizeof(fbk), 2U, &decoded) == UNITREE_REPLY_FAULT);

    BuildFeedback(fbk, 2U, UNITREE_MODE_FOC, 0, 0, 500000000, 30, 0U, 0U);
    assert(Unitree_DecodeFeedback(fbk, sizeof(fbk), 2U, &decoded) == UNITREE_REPLY_INVALID);

    puts("Unitree GO-M8010-6 protocol encoding, decoding, CRC-CCITT, and 6.33 gear scaling passed");
    return 0;
}
