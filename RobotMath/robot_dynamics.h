#ifndef __ROBOT_DYNAMICS_H
#define __ROBOT_DYNAMICS_H

#include "robot_math_types.h"

/* Recommended maximum continuous payload in full workspace (kg). */
#define ROBOT_DYNAMICS_MAX_PAYLOAD_KG 0.400f

/* Compute exact 6-DOF static gravity compensation torques G(q) in N*m
 * using the SRA_ver1.4 Bambu PC 15%-infill + motor mass/CoM model.
 * Suitable for 1 kHz real-time execution on Cortex-M4F FPU (< 15 us). */
ArmResult RobotDynamics_ComputeGravityNm(const JointVec6f *q, float payload_kg,
                                         float tau_out_nm[AXIS_COUNT]);

#endif
