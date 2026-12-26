#include "robot_dynamics.h"
#include "robot_fk.h"
#include "robot_geometry.h"
#include <math.h>

#define ROBOT_GRAVITY_M_S2 9.80665f
#define ROBOT_MM_TO_M 0.001f

typedef struct
{
    float mass_kg;
    Vec3f com_local_mm;
} LinkGravityParams;

/* Exact SRA_ver1.4 Link 1..6 masses & local CoMs (Bambu Studio 15% PC G-code + motors). */
static const LinkGravityParams link_params[AXIS_COUNT] = {
    {0.620919f, {-0.201f, -12.769f, 221.468f}},
    {0.326245f, {0.000f, 28.705f, 165.000f}},
    {0.841779f, {-0.021f, 13.256f, 32.408f}},
    {0.206759f, {-0.001f, -12.699f, 182.592f}},
    {0.634571f, {0.162f, -93.794f, 9.385f}},
    {0.093064f, {-12.828f, -6.490f, 55.344f}}
};

ArmResult RobotDynamics_ComputeGravityNm(const JointVec6f *q, float payload_kg,
                                         float tau_out_nm[AXIS_COUNT])
{
    if (!RobotMath_IsFiniteJoint(q) || tau_out_nm == NULL || !isfinite(payload_kg) || payload_kg < 0.0f)
        return ARM_INVALID_ARGUMENT;

    RobotFrames frames;
    ArmResult r = RobotFK_ComputeFrames(q, &frames);
    if (r != ARM_OK)
        return r;

    /* Compute each link's world-frame CoM position (m) and accumulate subtree mass*r from tip to base. */
    float sub_mass_kg = 0.0f;
    Vec3f sub_mr_m = {0.0f, 0.0f, 0.0f};

    if (payload_kg > 0.0f)
    {
        Vec3f tcp_m = Vec3_Scale(frames.tcp.position_mm, ROBOT_MM_TO_M);
        sub_mass_kg += payload_kg;
        sub_mr_m = Vec3_Add(sub_mr_m, Vec3_Scale(tcp_m, payload_kg));
    }

    for (int i = (int)AXIS_COUNT - 1; i >= 0; --i)
    {
        Vec3f com_mm = Vec3_Add(frames.joints[i].position_mm,
                                Quat_Rotate(frames.joints[i].orientation, link_params[i].com_local_mm));
        Vec3f com_m = Vec3_Scale(com_mm, ROBOT_MM_TO_M);
        sub_mass_kg += link_params[i].mass_kg;
        sub_mr_m = Vec3_Add(sub_mr_m, Vec3_Scale(com_m, link_params[i].mass_kg));

        /* Torque required to hold subtree against g = (0, 0, -g):
         *   tau_i = u_i . ( (sum m_k r_k - M_sub p_i) x (0, 0, +g) )
         *         = u_i . ( d_mr x (0, 0, +g) )
         *         = g * ( u_ix * d_mr_y - u_iy * d_mr_x ) */
        Vec3f p_i_m = Vec3_Scale(frames.joints[i].position_mm, ROBOT_MM_TO_M);
        Vec3f d_mr = Vec3_Subtract(sub_mr_m, Vec3_Scale(p_i_m, sub_mass_kg));
        Vec3f u_i = frames.world_axes[i];
        tau_out_nm[i] = ROBOT_GRAVITY_M_S2 * (u_i.x * d_mr.y - u_i.y * d_mr.x);
    }
    return ARM_OK;
}
