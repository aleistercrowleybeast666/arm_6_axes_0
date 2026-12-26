#include "robot_geometry.h"

/* Exact SRA_ver1.4 (Arm-R9F) kinematic chain extracted from CAD (< 0.001 mm fit).
 * Base frame: Z=0 at aluminum base plate top, +Z up, +X forward, +Y left (J2 axis).
 * Canonical q=0 is straight upright; +q2/+q3 pitch forward toward +X. */
static const RobotJointGeometry joints[AXIS_COUNT] = {
    {{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}},
    {{0.0f, 0.0f, 236.907f}, {0.0f, 1.0f, 0.0f}},
    {{0.0f, -35.0f, 330.0f}, {0.0f, 1.0f, 0.0f}},
    {{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}},
    {{0.0f, 0.0f, 251.0f}, {0.0f, 1.0f, 0.0f}},
    {{0.0f, -131.0f, 0.0f}, {0.0f, 0.0f, 1.0f}}
};

/* Axial flange-to-blade-corner length (mm) used in canonical model ID hash. */
#define ROBOT_TOOL_LENGTH_MM 176.0f
/* Cake-scraper blade midpoint TCP expressed in Link 6 local frame (mm). */
static const Vec3f tool_offset_mm = {-80.322f, -40.602f, 146.000f};

/* FCL collision-free canonical operating poses (deg):
 *   ROBOT_STOW          : Compact upright fold (J3 on +160 deg hard boundary)
 *   ROBOT_HOME          : Compact high-manipulability ready pose
 *   ROBOT_SAFE_UNFOLD   : Forward mid-reach working pose
 *   ROBOT_CAKE_APPROACH : Forward approach pose
 *   ROBOT_INIT_PRONE    : Forward flat prone rest (35.7 mm table clearance,
 *                         single-encoder default startup & RETURN_INIT target) */
static const float poses_deg[ROBOT_POSE_COUNT][AXIS_COUNT] = {
    {0.0f, 5.0f, 160.0f, 0.0f, -75.0f, 0.0f},
    {0.0f, 35.0f, 75.0f, 0.0f, -20.0f, 0.0f},
    {0.0f, 55.0f, 50.0f, 0.0f, -15.0f, 0.0f},
    {0.0f, 65.0f, 35.0f, 0.0f, -10.0f, 0.0f},
    {0.0f, 100.5f, 12.0f, 0.0f, -22.5f, 0.0f}
};

const RobotJointGeometry *RobotGeometry_GetJoint(RobotAxis axis)
{
    return (unsigned)axis < AXIS_COUNT ? &joints[axis] : NULL;
}

float RobotGeometry_GetToolLengthMm(void)
{
    return ROBOT_TOOL_LENGTH_MM;
}

Vec3f RobotGeometry_GetToolOffsetMm(void)
{
    return tool_offset_mm;
}

ArmResult RobotGeometry_GetFrozenPose(RobotFrozenPose pose, JointVec6f *q)
{
    if ((unsigned)pose >= ROBOT_POSE_COUNT || q == NULL)
        return ARM_INVALID_ARGUMENT;
    for (unsigned i = 0; i < AXIS_COUNT; ++i)
        q->q[i] = RobotMath_DegToRad(poses_deg[pose][i]);
    return ARM_OK;
}
