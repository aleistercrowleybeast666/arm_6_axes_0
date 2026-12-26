#ifndef __ROBOT_GEOMETRY_H
#define __ROBOT_GEOMETRY_H
#include "robot_math_types.h"
#define ROBOT_MECHANICAL_SHA "SRA_ver1.4-Arm-R9F-2026-12-25"
typedef enum
{
    ROBOT_STOW = 0,
    ROBOT_HOME,
    ROBOT_SAFE_UNFOLD,
    ROBOT_CAKE_APPROACH,
    ROBOT_INIT_PRONE,
    ROBOT_POSE_COUNT
} RobotFrozenPose;
typedef struct
{
    Vec3f parent_translation_mm;
    Vec3f local_axis;
} RobotJointGeometry;
const RobotJointGeometry *RobotGeometry_GetJoint(RobotAxis axis);
float RobotGeometry_GetToolLengthMm(void);
Vec3f RobotGeometry_GetToolOffsetMm(void);
ArmResult RobotGeometry_GetFrozenPose(RobotFrozenPose pose, JointVec6f *q);
#endif
