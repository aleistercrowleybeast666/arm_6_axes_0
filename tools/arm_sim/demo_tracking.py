"""Offline Arm-R9F comparison. No board I/O or gain writes.

Reuses the six-body model, actuator/FCL geometry and older 6.2 s disturbance
benchmark. In addition, sample one CAN and one RS-485 axis per millisecond,
quantize commands/feedback, hold commands between bus turns, and model the
zero velocity field used by the original board. A reference stress test is
not a validated trajectory for the actual arm.
"""
from __future__ import annotations

import argparse
import concurrent.futures
from dataclasses import asdict, dataclass
import json
import math
from pathlib import Path
import sys
import time
from zipfile import BadZipFile

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
from arm_sim.arm_v14 import ArmV14Model
from arm_host.arm_client import NAMED_POSES_DEG, SOFT_LIMITS_DEG

TICK = 0.001
CDEG = np.pi / 18000.0
UNIT = 6.33 ** 2 / 1280.0
KP = np.array([68.3, 5120 * UNIT, 1813 * UNIT, 16, 10, 6])
KD = np.array([4.5, 410 * UNIT, 123 * UNIT, 0.78, 0.35, 0.23])
KI = np.array([204.9, 481.1, 170.3, 48, 30, 18])
VMAX = np.array([2.20, 1.80, 2.50, 4.0, 4.0, 5.0])
AMAX = np.array([4.58, 2.45, 8.00, 15, 15, 20])
BUS_MS = np.array([4, 2, 2, 4, 4, 4])
SLOTS = ((0, 1), (3, 2), (4, 1), (5, 2))
CAN = [0, 3, 4, 5]
PRONE = NAMED_POSES_DEG["INIT_PRONE"]
HOME = NAMED_POSES_DEG["HOME_READY"]
FRONT = NAMED_POSES_DEG["WORK_FRONT"]


@dataclass(frozen=True)
class Profile:
    name: str
    velocity: bool = True
    kp: float = 1.0
    ki: float = 1.0
    phase: float = 0.0
    friction: float = 0.0
    inertia: float = 0.0
    configured_kg: float = 0.0
    inverse_dynamics: bool = False


@dataclass(frozen=True)
class Case:
    name: str
    kg: float
    force_n: float
    path: str = "stress"
    seed: int = 42
    bus_phase: int = 0
    delay_ms: int = 1
    friction_scale: float = 1.0
    mass_scale: float = 1.0


PROFILES = {p.name: p for p in [
    Profile("board", velocity=False), Profile("velocity"),
    Profile("lead", phase=1.0),
    Profile("friction", phase=1.0, friction=0.65),
    Profile("diagonal", phase=1.0, friction=0.65, inertia=0.8),
    Profile("gain125", kp=1.25, ki=1.25),
    Profile("gain150", kp=1.50, ki=1.50),
    Profile("gain175", kp=1.75, ki=1.75),
    Profile("integral", ki=1.8),
    Profile("tuned", kp=1.50, ki=2, phase=1.0, friction=0.65, inertia=0.8),
    Profile("configured", configured_kg=0.15),
    Profile("trim", friction=0.65),
    Profile("payload_ff", phase=1.0, friction=0.7, inverse_dynamics=True, configured_kg=0.15),
    Profile("model_ff", phase=1.0, friction=0.7, inverse_dynamics=True),
    Profile("model_tuned", kp=1.5, ki=2, phase=1.0, friction=0.7, inverse_dynamics=True),
]}
CASES = {c.name: c for c in [
    Case("stress", 0.15, 2.0),
    Case("empty", 0.0, 0.0, seed=7, bus_phase=2),
    Case("loaded", 0.15, 0.0, seed=19, bus_phase=1),
    Case("mismatch", 0.075, 1.0, seed=125, bus_phase=3, delay_ms=2, friction_scale=1.25, mass_scale=1.04),
    Case("light", 0.03, 0.0, seed=108, bus_phase=1, friction_scale=0.75, mass_scale=0.96),
    Case("demo", 0.0, 0.0, path="demo", seed=20, bus_phase=2),
    Case("demo_load", 0.15, 2, path="demo", seed=21, bus_phase=3),
    Case("demo_extra", 0.15, 0, path="demo", seed=22, bus_phase=1),
    Case("demo_mismatch", 0.075, 1.0, path="demo", seed=23, bus_phase=3, delay_ms=2,
         friction_scale=1.25, mass_scale=1.04),
    Case("prone", 0.0, 0, path="prone", seed=12),
    Case("complete", 0.0, 0, path="complete", seed=27, bus_phase=1),
    Case("limited", 0.15, 2.0, path="limited", seed=56),
]}


def waypoints(path):
    if path == "stress":
        return [(0.0, PRONE), (0.3, PRONE), (1.6, HOME), (2.8, [45, 60, 45, -35, -15, 40]),
                (4.2, [-45, 75, 25, 35, -10, -40]), (5.6, PRONE), (6.2, PRONE)]
    if path == "limited":
        return [(round(t*1.30, 3), q) for t, q in waypoints("stress")]
    poses = [PRONE, HOME, PRONE] if path == "prone" else [
        HOME, FRONT, [12, 55, 50, -8, -15, 12], [-12, 55, 50, 8, -15, -12], FRONT, HOME]
    if path in ("complete", "complete_dwell"):
        poses = [PRONE, *poses, PRONE]
    points = [(0., poses[0]), (0.3, poses[0])]
    for index, (a, b) in enumerate(zip(poses, poses[1:]), 1):
        delta = np.abs(np.radians(np.subtract(a, b)))
        duration = max(0.35, (1.875 * delta / (0.1 * VMAX)).max(),
                       np.sqrt(5.7735026919 * delta / (0.1 * AMAX)).max())
        end = round(points[-1][0] + duration, 3)
        wait = 1.2 if path == "complete_dwell" and 3 <= index <= 5 else .4
        points.extend([(end, b), (round(end + wait, 3), b)])
    return points


def reference(path):
    points = waypoints(path)
    t = np.arange(round(points[-1][0] * 1000) + 1) * TICK
    pos, vel, acc = (np.zeros((len(t), 6)) for _ in range(3))
    for (s, a), (e, b) in zip(points, points[1:]):
        idx = slice(round(s * 1000), round(e * 1000) + 1)
        x = np.clip((t[idx, None] - s) / (e - s), 0, 1)
        diff = np.radians(np.subtract(b, a))
        pos[idx] = np.radians(a) + (x**3 * (10 + x * (-15 + x * 6))) * diff
        vel[idx] = 30 * x**2 * (1 - x)**2 * diff / (e - s)
        acc[idx] = 60 * x * (1 - x) * (1 - 2*x) * diff / (e - s)**2
    return t, pos, vel, acc


def gains(profile: Profile):
    # Adjust only the position/velocity pairs within the native encoding limits.
    kp, kd = KP * profile.kp, KD * math.sqrt(profile.kp)
    kp[1:3] = np.round(kp[1:3] / UNIT) * UNIT
    kd[1:3] = np.round(kd[1:3] / UNIT) * UNIT
    kp[CAN] = np.floor(np.minimum(kp[CAN], 500) * 65535 / 500) * 500 / 65535
    kd[CAN] = np.floor(np.minimum(kd[CAN], 5) * 65535 / 5) * 5 / 65535
    return kp, kd, KI * profile.ki


def encode_cybergear(value, step):
    # Protocol_MapFloat uses a truncating unsigned cast, including for 0 rad/s.
    return (min(65535, max(0, math.floor(value / step + 32767.5))) - 32767.5) * step


def run(case: Case, profile: Profile, substeps=2, *, save_trace=None):
    nominal = ArmV14Model()
    plant = ArmV14Model()
    plant.link_mass *= case.mass_scale
    plant.link_inertia *= case.mass_scale
    plant._m_list = plant.link_mass.tolist()
    plant._I_tup = [tuple(tuple(row) for row in matrix) for matrix in plant.link_inertia]
    kp, kd, ki = gains(profile)
    t, qref, vref, aref = reference(case.path)
    hold = np.zeros_like(qref)
    speed = np.zeros_like(qref)
    torque = np.zeros_like(qref)
    q, v, actual_torque = (np.zeros_like(qref) for _ in range(3))
    q[0] = qref[0]
    # Begin at equilibrium to compare tracking only, not initial energization.
    actual_torque[0] = plant.gravity_torque(q[0], payload_kg=case.kg)
    hold[0], torque[0] = q[0], actual_torque[0]
    current_sample = q[0].copy()
    integral = np.zeros(6)
    rng = np.random.default_rng(case.seed)
    pos_noise = rng.standard_normal(q.shape) * [m.pos_noise_std_out_rad.value for m in plant.actuators]
    pos_step = np.array([m.pos_lsb_out_rad for m in plant.actuators])
    pos_step[CAN] = 8.0 * np.pi / 65535  # G474 uses CG_PROFILE_MANUAL_4PI.
    vel_step = np.array([m.vel_lsb_out_rads for m in plant.actuators])
    torque_step = np.array([m.tau_lsb_out_nm for m in plant.actuators])
    tau_i = np.array([m.tau_i_s.value for m in plant.actuators])
    alpha = 1 - np.exp(-TICK / (tau_i * substeps))
    limit_i = 0.35 * nominal.tau_cont
    # Advance by the mean command age for the schedule, never by the simulated disturbance.
    lead = profile.phase * TICK * (1.0 + (BUS_MS - 1) / 2.0)
    inertia = profile.inertia * np.array([0.1411, 0.3313, 0.08397, 0.01484, 0.00624, 0.00370])
    n_clipped = 0
    window = (3.0, 3.7) if case.path == "stress" else (t[-1] * 0.50, t[-1] * 0.50 + 0.7)
    if case.path == "limited":
        window = (3.90, 4.81)
    for k in range(len(t)-1):
        slots = SLOTS[(k + case.bus_phase) % 4]
        for axis in slots:
            measured = q[k, axis] + pos_noise[k, axis]
            bias = 0.5 if axis in CAN else 0.
            raw = (round(measured / pos_step[axis] + bias) - bias) * pos_step[axis]
            current_sample[axis] = round(raw / CDEG) * CDEG
        target = np.round(qref[k] / CDEG) * CDEG
        integral = np.clip(integral + TICK * ki * (target - current_sample), -limit_i, limit_i)
        if profile.inverse_dynamics:
            feed = nominal.rnea(target, vref[k], aref[k], payload_kg=profile.configured_kg) + integral
        else:
            feed = nominal.gravity_torque(target, payload_kg=profile.configured_kg) + integral
        if profile.friction:
            feed += profile.friction * nominal.friction_torques(vref[k])
        if profile.inertia:
            feed += inertia * aref[k]
        hold[k+1], speed[k+1], torque[k+1] = hold[k], speed[k], torque[k]
        for axis in slots:
            desired = target[axis] + round(lead[axis] * vref[k, axis] / CDEG) * CDEG
            velocity = vref[k, axis] if profile.velocity else 0.
            if axis in CAN:
                hold[k+1, axis] = encode_cybergear(desired, pos_step[axis])
                speed[k+1, axis] = encode_cybergear(velocity, vel_step[axis])
                torque[k+1, axis] = encode_cybergear(feed[axis], torque_step[axis])
            else:
                hold[k+1, axis] = round(desired / pos_step[axis]) * pos_step[axis]
                speed[k+1, axis] = round(velocity / vel_step[axis]) * vel_step[axis]
                torque[k+1, axis] = round(min(23.7, max(-23.7, feed[axis])) / torque_step[axis]) * torque_step[axis]
        index = max(0, k + 1 - case.delay_ms)
        qi, vi, tau = q[k].copy(), v[k].copy(), actual_torque[k].copy()
        for sub in range(substeps):
            cmd = torque[index] + kp * (hold[index] - qi) + kd * (speed[index] - vi)
            for i, axis_model in enumerate(plant.actuators):
                lo, hi = axis_model.max_torque_at_speed(float(vi[i]), 24.0)
                if cmd[i] > hi or cmd[i] < lo:
                    n_clipped += 1
                    cmd[i] = min(hi, max(lo, cmd[i]))
            tau += alpha * (cmd - tau)
            effort = tau.copy()
            now = t[k] + TICK * sub / substeps
            if case.force_n and window[0] <= now <= window[1]:
                effort -= plant.jacobian(qi)[2] * case.force_n
            if case.friction_scale != 1:
                effort -= (case.friction_scale - 1) * plant.friction_torques(vi)
            vi += plant.forward_dynamics(qi, vi, effort, payload_kg=case.kg) * (TICK / substeps)
            qi += vi * (TICK / substeps)
        q[k+1], v[k+1], actual_torque[k+1] = qi, vi, tau
    err = np.degrees(qref - q)
    # Same 5 ms reporting grid as the published study, full-rate peaks also retained.
    xyz = np.array([plant.fk_tcp(a)[:3, 3] for a in q]) * 1000
    ref = np.array([plant.fk_tcp(a)[:3, 3] for a in qref]) * 1000
    norm = np.linalg.norm(xyz - ref, axis=1)
    sample = norm[::5]
    if not np.isfinite(norm).all():
        raise RuntimeError("Non-finite tracking result")
    if save_trace:
        np.savez_compressed(save_trace, t=t, q=q, ref=qref, tau=actual_torque, error=norm, xyz=xyz, tcp_ref=ref)
    lower, upper = np.radians(np.array(SOFT_LIMITS_DEG)).T
    invalid = np.any((q < lower) | (q > upper), axis=1)
    q2, q3 = np.degrees(q[:, 1:3]).T
    invalid |= ((q2 > 70) & (q2 + q3 > 115)) | ((q2 < -55) & (q2 + q3 < -115))
    return dict(case=asdict(case), profile=asdict(profile), substeps=substeps, seconds=t[-1],
                tcp_rms_mm=float(np.sqrt(np.mean(sample**2))), tcp_p95_mm=float(np.percentile(sample, 95)),
                tcp_peak_mm=float(sample.max()), tcp_peak_1ms_mm=float(norm.max()),
                final_100ms_rms_mm=float(np.sqrt(np.mean(norm[-100:]**2))),
                joint_rms_deg=np.sqrt(np.mean(err**2, axis=0)).tolist(),
                joint_peak_deg=np.abs(err).max(axis=0).tolist(),
                tau_peak_nm=np.abs(actual_torque).max(axis=0).tolist(),
                tau_rms_nm=np.sqrt(np.mean(actual_torque**2, axis=0)).tolist(),
                clipped_axis_substeps=n_clipped, invalid_samples=int(invalid.sum()),
                reference_peak_velocity_ratio=float((np.abs(vref)/VMAX).max()),
                reference_peak_acceleration_ratio=float((np.abs(aref)/AMAX).max()))


def valid_result(task):
    case, profile, substeps, out = task
    name = f"{case.name}-{profile.name}-{substeps}"
    try:
        result = json.loads((out / (name + ".json")).read_text(encoding="utf8"))
        if (result["case"] != asdict(case) or result["profile"] != asdict(profile) or
                result["substeps"] != substeps):
            return False
        with (out / (name + ".npz")).open("rb") as file, np.load(file, allow_pickle=False) as trace:
            # Reading every array checks the archive CRCs, not just the directory.
            count = round(result["seconds"] * 1000) + 1
            for key, shape in (("t", (count,)), ("error", (count,)), ("q", (count, 6)),
                               ("ref", (count, 6)), ("tau", (count, 6)),
                               ("xyz", (count, 3)), ("tcp_ref", (count, 3))):
                a = trace[key]
                if a.shape != shape or not np.isfinite(a).all():
                    return False
            error = trace["error"]
            return bool(np.allclose(error, np.linalg.norm(trace["xyz"] - trace["tcp_ref"], axis=1)) and
                        math.isclose(result["tcp_rms_mm"], np.sqrt(np.mean(error[::5]**2))) and
                        math.isclose(result["tcp_peak_1ms_mm"], error.max()))
    except (OSError, ValueError, TypeError, KeyError, EOFError, BadZipFile):
        return False


def evaluate(task):
    case, profile, substeps, out = task
    name = f"{case.name}-{profile.name}-{substeps}"
    start = time.monotonic()
    trace = out / (name + ".partial.npz")
    summary = out / (name + ".partial.json")
    res = run(case, profile, substeps, save_trace=trace)
    summary.write_text(json.dumps(res, indent=2, allow_nan=False), encoding="utf8")
    trace.replace(out / (name + ".npz"))
    summary.replace(out / (name + ".json"))
    if not valid_result(task):
        raise ValueError(f"Invalid result for {name}")
    return (f"{name:28s} {res['tcp_rms_mm']:7.3f} RMS mm  {res['tcp_peak_mm']:7.3f} peak  "
            f"J2 {res['tau_peak_nm'][1]:6.3f} Nm  max-axis {max(res['joint_peak_deg']):5.2f} deg  "
            f"clipped {res['clipped_axis_substeps']} invalid {res['invalid_samples']}  {time.monotonic()-start:.1f}s")


def suite(out):
    for steps, cases, profiles in (
        (2, "demo demo_load prone limited demo_mismatch demo_extra mismatch light stress empty loaded",
         "board velocity trim model_ff model_tuned"),
        (2, "demo_load demo_extra limited", "configured payload_ff"),
        (5, "demo demo_load prone limited demo_mismatch complete", "board velocity trim model_tuned"),
    ):
        for case in cases.split():
            for profile in profiles.split():
                yield CASES[case], PROFILES[profile], steps, out


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--profiles", nargs="+", choices=list(PROFILES), default=["board", "velocity"])
    parser.add_argument("--cases", nargs="+", choices=list(CASES), default=["demo"])
    parser.add_argument("--substeps", type=int, default=2, choices=[2, 4, 5])
    parser.add_argument("--workers", type=int, default=3, choices=range(1, 7))
    parser.add_argument("--suite", action="store_true", help="Use the complete comparison and convergence matrix")
    parser.add_argument("--resume", action="store_true",
                        help="Reuse verified results from this same model and source revision")
    parser.add_argument("--out", type=Path, default=ROOT / "build" / "r9f-simulation" / "v2")
    args = parser.parse_args()
    args.out.mkdir(exist_ok=True, parents=True)
    tasks = list(suite(args.out)) if args.suite else [
        (CASES[c], PROFILES[p], args.substeps, args.out)
        for c in dict.fromkeys(args.cases) for p in dict.fromkeys(args.profiles)]
    count = len(tasks)
    if args.resume:
        tasks = [task for task in tasks if not valid_result(task)]
    print(f"{count-len(tasks)} verified, {len(tasks)} remaining", flush=True)
    if not tasks:
        return
    with concurrent.futures.ProcessPoolExecutor(max_workers=args.workers) as pool:
        for job in concurrent.futures.as_completed([pool.submit(evaluate, task) for task in tasks]):
            print(job.result(), flush=True)


if __name__ == "__main__":
    main()
