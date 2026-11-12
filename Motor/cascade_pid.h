#ifndef CASCADE_PID_H
#define CASCADE_PID_H
#include <stdbool.h>
typedef struct { float kp, ki, kd; } CascadePidGains;
typedef struct {
    /* integral is the I contribution, in output units (not accumulated error). */
    float integral;
    float previous_measurement;
    float filtered_derivative;
    bool initialized;
} CascadePid;
/* Nonnegative, finite gains. Hardware-specific upper bounds belong to caller. */
bool CascadePid_ValidGains(const CascadePidGains *gains);
void CascadePid_Reset(CascadePid *pid);
/*
 * Position loop: rad -> rad/s. Speed loop: rad/s -> torque.
 * derivative is on measurement, low-pass time constant derivative_tau seconds.
 * integral_limit is the absolute I-contribution limit, output_limit > 0.
 * 0 < dt <= 0.03 seconds. Invalid input/arithmetic leaves state and *out unchanged.
 * Caller must reset on disable, axis/mode/reference changes and feedback loss.
 * This software limiter is NOT a hardware stop or motor communication watchdog.
 */
bool CascadePid_Step(CascadePid *pid, const CascadePidGains *gains,
                     float setpoint, float measurement, float dt,
                     float output_limit, float integral_limit,
                     float derivative_tau, float *out);
#endif
