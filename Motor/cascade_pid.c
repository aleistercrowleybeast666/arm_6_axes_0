#include "cascade_pid.h"
#include <math.h>
#include <string.h>

static float bounded(float x, float limit)
{
    if (x > limit) return limit;
    if (x < -limit) return -limit;
    return x;
}
bool CascadePid_ValidGains(const CascadePidGains *g)
{
    return g && isfinite(g->kp) && isfinite(g->ki) && isfinite(g->kd)
        && g->kp >= 0.0f && g->ki >= 0.0f && g->kd >= 0.0f;
}
void CascadePid_Reset(CascadePid *p)
{
    if (p) memset(p, 0, sizeof(*p));
}
bool CascadePid_Step(CascadePid *p, const CascadePidGains *g,
                     float target, float measured, float dt,
                     float limit, float ilimit, float tau, float *out)
{
    if (!p || !out || !CascadePid_ValidGains(g)
        || !isfinite(target) || !isfinite(measured)
        || !isfinite(dt) || dt <= 0.0f || dt > 0.03f
        || !isfinite(limit) || limit <= 0.0f
        || !isfinite(ilimit) || ilimit < 0.0f
        || !isfinite(tau) || tau < 0.0f
        || !isfinite(p->integral) || !isfinite(p->previous_measurement)
        || !isfinite(p->filtered_derivative)) return false;
    CascadePid next = *p;
    float error = target - measured;
    float slope = p->initialized ? (measured - p->previous_measurement) / dt : 0.0f;
    float alpha = dt / (tau + dt);
    float derivative = p->initialized
        ? p->filtered_derivative + alpha * (slope - p->filtered_derivative) : 0.0f;
    float proportional = g->kp * error;
    float dterm = g->kd * derivative;
    float base_i = g->ki == 0.0f ? 0.0f : bounded(p->integral, ilimit);
    float delta_i = g->ki * error * dt;
    float raw_i = base_i + delta_i;
    if (!isfinite(error) || !isfinite(slope) || !isfinite(alpha)
        || !isfinite(derivative) || !isfinite(proportional) || !isfinite(dterm)
        || !isfinite(delta_i) || !isfinite(raw_i)) return false;
    float candidate_i = bounded(raw_i, ilimit);
    float raw_out = proportional + candidate_i - dterm;
    if (!isfinite(raw_out)) return false;
    /* Freeze only integration that pushes further into saturation.
       Opposite-sign integration is allowed to unwind a saturated integral. */
    if ((raw_out > limit && delta_i > 0.0f)
        || (raw_out < -limit && delta_i < 0.0f)) candidate_i = base_i;
    raw_out = proportional + candidate_i - dterm;
    if (!isfinite(raw_out)) return false;
    next.integral = candidate_i;
    next.previous_measurement = measured;
    next.filtered_derivative = derivative;
    next.initialized = true;
    *p = next;
    *out = bounded(raw_out, limit);
    return true;
}
