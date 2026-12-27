"""Software-in-the-loop comparison. Only runs local host binaries over stdio.

The real motion program and mixed bus poller run on a synthetic millisecond
clock. No radio, serial port, USB or board is accessed.
"""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import struct
import subprocess

import numpy as np

from demo_tracking import ArmV14Model, CDEG, PRONE, ROOT, SLOTS, TICK, UNIT, waypoints

REQUEST = struct.Struct("<6I6h8s17s")
UART_CMD = struct.Struct("<hhiHH")
GEAR = 6.33
POS_SCALE = 32768 * GEAR / math.tau
VEL_SCALE = 256 * GEAR / math.tau
PLAYING, DONE = 3, 6
SEED = 27
WEB = ROOT / "tools" / "arm_ble" / "web"


def decode(can_id, can, uart, commands):
    """Decode output-side [position, speed, feedforward, Kp, Kd] from actual TX bytes."""
    a, b = (can_id & 255) - 1, (uart[2] & 15) - 1
    if (a, b) not in SLOTS or uart[:2] != b"\xfe\xee":
        raise ValueError("Unexpected bus IDs or Unitree header")
    if ((can_id >> 24) & 31) == 1:
        p, v, kp, kd = struct.unpack(">4H", can)
        torque = (can_id >> 8) & 65535
        commands[:, a] = ((p - 32767.5) * (8 * math.pi / 65535),
                          (v - 32767.5) * (60 / 65535), (torque - 32767.5) * (24 / 65535),
                          kp * (500 / 65535), kd * (5 / 65535))
    else:
        commands[:, a] = 0
    if (uart[2] >> 4) == 1:
        torque, v, p, kp, kd = UART_CMD.unpack_from(uart, 3)
        commands[:, b] = (p / POS_SCALE, v / VEL_SCALE, torque * GEAR / 256, kp * UNIT, kd * UNIT)
    else:
        commands[:, b] = 0
    return a, b


def encode(value, full_scale):
    return min(65535, max(0, round((value / full_scale + 1) * 32767.5)))


def feedback(a, b, measured, v, tau):
    # C adapter supplies the reply IDs, run mode, CRC and a fixed 30 C.
    can = struct.pack(">4H", encode(measured[a], 4 * math.pi), encode(v[a], 30),
                      encode(tau[a], 12), 300)
    return can + struct.pack("<hhi", round(tau[b] * 256 / GEAR), round(v[b] * VEL_SCALE),
                             round(measured[b] * POS_SCALE))


def simulate(proc, profile, poses, steps, payload_kg, force_n, dwell):
    model = ArmV14Model()
    q = np.radians(PRONE)
    v = np.zeros(6)
    tau = model.gravity_torque(q, payload_kg=payload_kg)
    commands = np.zeros((5, 6))
    rng = np.random.default_rng(SEED)
    noise = np.array([m.pos_noise_std_out_rad.value for m in model.actuators])
    dt = TICK / steps
    gain = 1 - np.exp(-dt / np.array([m.tau_i_s.value for m in model.actuators]))
    proc.stdin.write(struct.pack("<I", len(poses)) + np.rint(poses * 100).astype("<i2").tobytes()
                     + np.asarray(dwell, dtype="<u2").tobytes())
    proc.stdin.flush()
    # Bound storage by the BLE authorization window, including confirmations.
    trace = np.zeros((120000, 29))
    n = clipped = 0
    while data := proc.stdout.read(REQUEST.size):
        tick, segment, state, elapsed, can_id, variant, *fields = REQUEST.unpack(data)
        if tick != n + 1 or variant != int(profile == "velocity") or n >= len(trace):
            raise ValueError(f"Invalid clock, variant or duration at {tick} ms")
        target = np.array(fields[:6]) * CDEG
        prev = commands.copy()
        a, b = decode(can_id, fields[6], fields[7], commands)
        if (a, b) != SLOTS[n % 4]:
            raise ValueError(f"Unexpected scheduling at {tick} ms")
        proc.stdin.write(feedback(a, b, q + noise * rng.standard_normal(6), v, tau))
        proc.stdin.flush()
        trace[n, :5] = n * TICK, segment, state, elapsed, float(np.all(prev[3] > 0))
        trace[n, 5:11], trace[n, 11:17] = q, target
        trace[n, 17:23], trace[n, 23:] = tau, commands[1]
        n += 1
        # Ideal support until all six axes have received a PD command.
        # Feedback is sampled at the start of this millisecond. The new
        # setpoint is effective next millisecond, the old one stays latched.
        if not trace[n-1, 4]:
            if n > max(12, dwell[0]) + 30:
                raise RuntimeError(f"Lost position control at {tick} ms")
            continue
        p, speed, ff, kp, kd = prev
        disturbed = force_n and segment == 4 and state == PLAYING and 1785 <= elapsed < 2485
        for _ in range(steps):
            cmd = ff + kp * (p - q) + kd * (speed - v)
            for i, motor in enumerate(model.actuators):
                lo, hi = motor.max_torque_at_speed(float(v[i]), 24.)
                if cmd[i] < lo or cmd[i] > hi:
                    cmd[i] = min(hi, max(lo, cmd[i]))
                    clipped += 1
            tau += gain * (cmd - tau)
            effort = tau - model.jacobian(q)[2] * force_n if disturbed else tau
            v += model.forward_dynamics(q, v, effort, payload_kg=payload_kg) * dt
            q += v * dt
    if proc.wait(timeout=5):
        raise RuntimeError(f"Host controller stopped after {n} frames")
    return trace[:n], clipped


def summarize(trace, profile, poses, steps, payload_kg, force_n, clipped, file, dwell=None, custom=False):
    model = ArmV14Model()
    t, segment, state, elapsed, active = trace[:, :5].T
    q, target, tau, speed = (trace[:, i:i+6] for i in (5, 11, 17, 23))
    if not np.isfinite(trace).all() or not len(t) or state[-1] != DONE:
        raise ValueError("Invalid or incomplete controller trace")
    motion = state == PLAYING
    if (np.max(np.abs(speed[~motion])) > .0005 or
            (profile == "board" and np.max(np.abs(speed)) > .0005) or
            (profile == "velocity" and not custom and np.max(np.abs(speed)) < .01)):
        raise ValueError("Unexpected speed command during motion or HOLD")
    def rms(values):
        return float(np.sqrt(np.mean(values**2)))

    xyz = np.array([model.fk_tcp(a)[:3, 3] for a in q]) * 1000
    ideal = np.array([model.fk_tcp(a)[:3, 3] for a in target]) * 1000
    error = np.linalg.norm(xyz - ideal, axis=1)
    end_errors = []
    for i, pose in enumerate(poses[1:], 1):
        # ConfirmMode still reports the previous segment's DONE until entry
        # into PLAY. Count only the dwell following this segment's motion.
        playing = np.flatnonzero((segment == i) & motion)
        if not len(playing):
            raise ValueError(f"No motion in segment {i}")
        ix = np.flatnonzero((segment == i) & (state == DONE) & (t > t[playing[-1]]))
        wait = max(1, dwell[i]) if dwell is not None else 400
        if len(ix) != wait:
            raise ValueError(f"Expected a completed move and a {wait} ms dwell in segment {i}")
        end_errors.append(float(np.linalg.norm(xyz[ix[-1]] - model.fk_tcp(np.radians(pose))[:3, 3]*1000)))
    if file:
        np.savez_compressed(file, t=t, segment=segment, state=state, elapsed=elapsed, active=active,
                            q=q, ref=target, xyz=xyz, tcp_ref=ideal, tau=tau, speed=speed, error=error)
    return dict(profile=profile, substeps=steps, kg=payload_kg, force_n=force_n, seed=SEED,
                seconds=len(t) * TICK, active_start_ms=int(np.argmax(active)), segments=len(end_errors),
                tcp_rms_mm=rms(error[::5]), tcp_p95_mm=float(np.percentile(error[::5], 95)),
                tcp_peak_1ms_mm=float(error.max()), final_100ms_rms_mm=rms(error[-100:]),
                dwell_end_tcp_mm=end_errors, joint_peak_deg=np.abs(np.degrees(target-q)).max(axis=0).tolist(),
                tau_peak_nm=np.abs(tau).max(axis=0).tolist(), speed_peak_rad_s=np.abs(speed).max(axis=0).tolist(),
                clipped_axis_substeps=clipped)


def dwell_example(ms):
    """Repeat the dwell experiment using the same reference exported by the console."""
    code = """
const p = require('./chain.js').templates[2];
p.name='前趴完整演示 · 延长停留';
for(const i of [3,4,5])p.points[i].wait=Number(process.argv[1]);
process.stdout.write(JSON.stringify(p,null,2)+'\\n');
"""
    return subprocess.check_output(["node", "-e", code, str(ms)], cwd=WEB, timeout=10)


def parse_chain(data):
    """Run the packaged apps' real parser, planner and initial 120 s preflight."""
    # Data goes over stdin, never in executable source or command arguments.
    code = """
const A = require('./chain.js'), P = require('./protocol.js');
const plan = A.compile(A.parse(require('node:fs').readFileSync(0,'utf8').replace(/^\\uFEFF/,'')));
A.preflight(plan,{execute:true,unlocked:true,window:true,seconds:120,joints:P.prone,state:0});
process.stdout.write(JSON.stringify(plan));
"""
    raw = subprocess.check_output(["node", "-e", code], cwd=WEB, input=data, timeout=10)
    steps = json.loads(raw)["steps"]
    return (np.array([s["q"] for s in steps]), [s["wait"] for s in steps],
            hashlib.sha256(data).hexdigest())


def run(directory, profile, steps, loaded, smoke, out, custom=None, legacy=False):
    exe = directory / ("r9f_loop_" + profile + (".exe" if os.name == "nt" else ""))
    poses = np.array([p for _, p in waypoints("complete")[::2]])
    if custom:
        if loaded and not np.array_equal(poses, custom[0]):
            raise ValueError("The 2 N disturbance is timed for the full demonstration poses only")
        poses, dwell, digest = custom
    elif smoke:
        poses = np.array([PRONE, [1, 99.5, 13, 1, -21.5, 1], PRONE])
    if not custom:
        dwell = [300] + [400] * (len(poses)-1)
    kg, force = (.15, 2.) if loaded else (0., 0.)
    command = [str(exe.resolve())] + (["--legacy-hold"] if legacy else [])
    with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
        try:
            trace, clipped = simulate(proc, profile, poses, steps, kg, force, dwell)
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
    case = "load" if loaded else "empty"
    if custom:
        case = f"chain-{digest[:16]}" + ("-load" if loaded else "")
    name = ("legacy-" if legacy else "") + f"{case}-{profile}-{steps}"
    path = out / name
    tracefile = path.with_suffix(".partial.npz")
    result = summarize(trace, profile, poses, steps, kg, force, clipped,
                       None if smoke else tracefile, dwell, custom=bool(custom))
    if custom:
        result.update(chain_sha256=digest, poses_deg=poses.tolist(), dwell_ms=dwell)
    if not smoke:
        summary = path.with_suffix(".partial.json")
        summary.write_text(json.dumps(result, indent=2, allow_nan=False), encoding="utf8")
        tracefile.replace(path.with_suffix(".npz"))
        summary.replace(path.with_suffix(".json"))
    print(f"{name} {result['segments']} DONE {result['seconds']:.3f} s  "
          f"RMS {result['tcp_rms_mm']:.3f} mm  peak {result['tcp_peak_1ms_mm']:.3f} mm  "
          f"max dwell end {max(result['dwell_end_tcp_mm']):.3f} mm  clipped {clipped}", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bin-dir", type=Path, default=ROOT / "build" / "arm-ble" / "host")
    parser.add_argument("--out", type=Path, default=ROOT / "build" / "r9f-simulation" / "firmware")
    parser.add_argument("--profiles", nargs="+", choices=["board", "velocity"], default=["board", "velocity"])
    parser.add_argument("--substeps", type=int, default=5, choices=[2, 5])
    parser.add_argument("--loaded", action="store_true", help="Add 150 g and 2 N downward for 700 ms in move 4")
    parser.add_argument("--smoke", action="store_true", help="Two short simulated moves, no files")
    parser.add_argument("--chain", type=Path, help="Simulate an exported chain starting at prone (Node required)")
    parser.add_argument("--wrist-wait-ms", type=int, help="Set left, right and centre waits in the full demo")
    parser.add_argument("--legacy-hold", action="store_true", help="Reproduce measured-position relatching on DONE")
    args = parser.parse_args()
    if args.smoke and args.loaded or sum((args.smoke, args.chain is not None, args.wrist_wait_ms is not None)) > 1:
        parser.error("Select only one of --chain, --wrist-wait-ms and --smoke. Smoke is always unloaded.")
    custom = None
    if args.chain:
        if args.chain.stat().st_size > 65536:
            raise ValueError("Chain JSON is too large")
        custom = parse_chain(args.chain.read_bytes())
    if args.wrist_wait_ms is not None:
        if not 0 <= args.wrist_wait_ms <= 10000:
            parser.error("Dwell must be 0 to 10000 ms")
        custom = parse_chain(dwell_example(args.wrist_wait_ms))
    if not args.smoke:
        args.out.mkdir(exist_ok=True, parents=True)
    for profile in dict.fromkeys(args.profiles):
        run(args.bin_dir, profile, args.substeps, args.loaded, args.smoke, args.out, custom, args.legacy_hold)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError, struct.error) as exc:
        raise SystemExit(f"Offline loop failed: {exc}") from exc
