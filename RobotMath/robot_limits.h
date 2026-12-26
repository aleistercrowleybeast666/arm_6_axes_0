#ifndef __ROBOT_LIMITS_H
#define __ROBOT_LIMITS_H
#include "robot_math_types.h"
#define CAD_PROVISIONAL_LIMIT 0
#define ROBOT_DEFAULT_SOFT_MARGIN_DEG 3.0f
#define ROBOT_TABLE_GUARD_Q2_FWD_DEG 70.0f
#define ROBOT_TABLE_GUARD_Q2_REV_DEG -55.0f
#define ROBOT_TABLE_GUARD_SUM_MAX_DEG 115.0f

typedef struct
{
    JointVec6f lower_rad, upper_rad;
} RobotLimits;

typedef struct
{
    JointVec6f velocity_rad_s;
    JointVec6f acceleration_rad_s2;
    JointVec6f torque_continuous_nm;
    JointVec6f torque_peak_nm;
} RobotDynamicLimits;

ArmResult RobotLimits_MakeCad(RobotLimits *hard_limit, RobotLimits *soft_limit, float margin_rad);
ArmResult RobotLimits_Check(const RobotLimits *limits, const JointVec6f *q);
ArmResult RobotLimits_CheckTableGuard(const JointVec6f *q);
ArmResult RobotLimits_CheckWorkspace(const RobotLimits *limits, const JointVec6f *q);
ArmResult RobotLimits_Clamp(const RobotLimits *limits, JointVec6f *q);
ArmResult RobotLimits_DistanceToBoundary(const RobotLimits *limits, const JointVec6f *q,
                                         JointVec6f *distance_rad);
bool RobotLimits_IsValid(const RobotLimits *limits);
ArmResult RobotLimits_GetDynamicDefaults(RobotDynamicLimits *out);
#endif
