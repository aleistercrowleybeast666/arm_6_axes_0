#include "robot_limits.h"
#include <math.h>

/* SRA_ver1.4 FCL-verified non-adjacent self-collision & cable-routing hard limits (deg). */
static const float cad_deg[AXIS_COUNT][2] = {
    {-170.0f, 170.0f},
    {-95.0f, 108.0f},
    {-150.0f, 160.0f},
    {-175.0f, 175.0f},
    {-125.0f, 125.0f},
    {-180.0f, 180.0f}
};

/* SRA_ver1.4 recommended per-axis dynamic limits (100 g payload, continuous thermal margin). */
static const float default_vel_rad_s[AXIS_COUNT] = {2.20f, 1.80f, 2.50f, 4.00f, 4.00f, 5.00f};
static const float default_acc_rad_s2[AXIS_COUNT] = {4.58f, 2.45f, 8.00f, 15.00f, 15.00f, 20.00f};
static const float default_tau_cont_nm[AXIS_COUNT] = {4.00f, 12.00f, 12.00f, 4.00f, 4.00f, 4.00f};
static const float default_tau_peak_nm[AXIS_COUNT] = {12.00f, 23.70f, 23.70f, 12.00f, 12.00f, 12.00f};

bool RobotLimits_IsValid(const RobotLimits *l)
{
    if (l == NULL || !RobotMath_IsFiniteJoint(&l->lower_rad) || !RobotMath_IsFiniteJoint(&l->upper_rad))
        return false;
    for (unsigned i = 0; i < AXIS_COUNT; ++i)
        if (l->lower_rad.q[i] >= l->upper_rad.q[i])
            return false;
    return true;
}

ArmResult RobotLimits_MakeCad(RobotLimits *hard, RobotLimits *soft, float margin)
{
    if (hard == NULL || soft == NULL || hard == soft || !isfinite(margin) || margin < 0.0f)
        return ARM_INVALID_ARGUMENT;
    RobotLimits h, s;
    for (unsigned i = 0; i < AXIS_COUNT; ++i)
    {
        h.lower_rad.q[i] = RobotMath_DegToRad(cad_deg[i][0]);
        h.upper_rad.q[i] = RobotMath_DegToRad(cad_deg[i][1]);
        s.lower_rad.q[i] = h.lower_rad.q[i] + margin;
        s.upper_rad.q[i] = h.upper_rad.q[i] - margin;
    }
    if (!RobotLimits_IsValid(&s))
        return ARM_INVALID_ARGUMENT;
    *hard = h;
    *soft = s;
    return ARM_OK;
}

ArmResult RobotLimits_Check(const RobotLimits *l, const JointVec6f *q)
{
    if (!RobotLimits_IsValid(l) || !RobotMath_IsFiniteJoint(q))
        return ARM_INVALID_ARGUMENT;
    for (unsigned i = 0; i < AXIS_COUNT; ++i)
        if (q->q[i] < l->lower_rad.q[i] || q->q[i] > l->upper_rad.q[i])
            return ARM_OUT_OF_LIMIT;
    return ARM_OK;
}

ArmResult RobotLimits_CheckTableGuard(const JointVec6f *q)
{
    if (!RobotMath_IsFiniteJoint(q))
        return ARM_INVALID_ARGUMENT;
    float q2_deg = RobotMath_RadToDeg(q->q[AXIS_J2]);
    float q3_deg = RobotMath_RadToDeg(q->q[AXIS_J3]);
    float sum_deg = q2_deg + q3_deg;
    if (q2_deg > ROBOT_TABLE_GUARD_Q2_FWD_DEG && sum_deg > ROBOT_TABLE_GUARD_SUM_MAX_DEG)
        return ARM_OUT_OF_LIMIT;
    if (q2_deg < ROBOT_TABLE_GUARD_Q2_REV_DEG && sum_deg < -ROBOT_TABLE_GUARD_SUM_MAX_DEG)
        return ARM_OUT_OF_LIMIT;
    return ARM_OK;
}

ArmResult RobotLimits_CheckWorkspace(const RobotLimits *l, const JointVec6f *q)
{
    ArmResult r = RobotLimits_Check(l, q);
    if (r != ARM_OK)
        return r;
    return RobotLimits_CheckTableGuard(q);
}

ArmResult RobotLimits_Clamp(const RobotLimits *l, JointVec6f *q)
{
    ArmResult r = RobotLimits_Check(l, q);
    if (r == ARM_INVALID_ARGUMENT)
        return r;
    for (unsigned i = 0; i < AXIS_COUNT; ++i)
        q->q[i] = RobotMath_Clamp(q->q[i], l->lower_rad.q[i], l->upper_rad.q[i]);
    return r;
}

ArmResult RobotLimits_DistanceToBoundary(const RobotLimits *l, const JointVec6f *q, JointVec6f *d)
{
    ArmResult r = RobotLimits_Check(l, q);
    if (d == NULL || r == ARM_INVALID_ARGUMENT)
        return ARM_INVALID_ARGUMENT;
    for (unsigned i = 0; i < AXIS_COUNT; ++i)
        d->q[i] = fminf(q->q[i] - l->lower_rad.q[i], l->upper_rad.q[i] - q->q[i]);
    return r;
}

ArmResult RobotLimits_GetDynamicDefaults(RobotDynamicLimits *out)
{
    if (out == NULL)
        return ARM_INVALID_ARGUMENT;
    for (unsigned i = 0; i < AXIS_COUNT; ++i)
    {
        out->velocity_rad_s.q[i] = default_vel_rad_s[i];
        out->acceleration_rad_s2.q[i] = default_acc_rad_s2[i];
        out->torque_continuous_nm.q[i] = default_tau_cont_nm[i];
        out->torque_peak_nm.q[i] = default_tau_peak_nm[i];
    }
    return ARM_OK;
}
