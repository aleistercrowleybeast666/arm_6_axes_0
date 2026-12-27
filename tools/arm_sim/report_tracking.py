"""Validate and publish small, deterministic summaries from local simulation traces."""
import argparse
import csv
import json
import math
from pathlib import Path

import numpy as np

from demo_tracking import ArmV14Model, ROOT, suite, valid_result, waypoints


def save_rows(path, rows):
    def pretty(value):
        return f"{value:.6f}" if isinstance(value, (float, np.floating)) else value

    with path.open("w", newline="", encoding="utf8") as output:
        writer = csv.DictWriter(output, fieldnames=list(rows[0]), lineterminator="\n")
        writer.writeheader()
        for row in rows:
            writer.writerow({key: pretty(value) for key, value in row.items()})


def metrics(r):
    return dict(rms_mm=r["tcp_rms_mm"], p95_mm=r["tcp_p95_mm"], peak_1ms_mm=r["tcp_peak_1ms_mm"],
                last_100ms_rms_mm=r["final_100ms_rms_mm"], max_axis_deg=max(r["joint_peak_deg"]),
                peak_j2_Nm=r["tau_peak_nm"][1], clipped=r["clipped_axis_substeps"])


def model_rows(root):
    results, traces = [], {}
    for task in suite(root):
        case, profile, steps, _ = task
        base = root / f"{case.name}-{profile.name}-{steps}"
        if not valid_result(task):
            raise ValueError(f"Missing or damaged result: {base}")
        r = json.loads(base.with_suffix(".json").read_text(encoding="utf8"))
        with np.load(base.with_suffix(".npz"), allow_pickle=False) as trace:
            if not (np.allclose(r["joint_peak_deg"], np.max(np.abs(np.degrees(trace["ref"]-trace["q"])), axis=0))
                    and np.allclose(r["tau_peak_nm"], np.max(np.abs(trace["tau"]), axis=0))
                    and math.isclose(r["tcp_p95_mm"], np.percentile(trace["error"][::5], 95))
                    and math.isclose(r["final_100ms_rms_mm"], np.sqrt(np.mean(trace["error"][-100:]**2)))):
                raise ValueError(f"Metrics mismatch: {base}")
            if steps == 5:
                traces[case.name, profile.name] = (trace["t"], trace["error"])
        results.append(dict(case=case.name, path=case.path, profile=profile.name, dt_ms=1/steps,
                            seconds=r["seconds"], mass_kg=case.kg, configured_kg=profile.configured_kg,
                            force_N=case.force_n, friction_scale=case.friction_scale, mass_scale=case.mass_scale,
                            delay_ms=case.delay_ms, bus_phase=case.bus_phase, seed=case.seed,
                            **metrics(r), limit_samples=r["invalid_samples"],
                            velocity_ratio=r["reference_peak_velocity_ratio"],
                            accel_ratio=r["reference_peak_acceleration_ratio"]))
    return results, traces


def zero_offset_rows(directory):
    """Pure FK sensitivity at 10 ms samples, one axis at a time, no tracking error."""
    model, rows = ArmV14Model(), []
    with np.load(directory / "complete-board-5.npz", allow_pickle=False) as data:
        q = data["ref"][::10]
        tcp = data["tcp_ref"][::10]
    for i in range(6):
        offset = q.copy()
        offset[:, i] += np.radians(.1)
        actual = np.array([model.fk_tcp(a)[:3, 3] for a in offset])*1000
        delta = np.linalg.norm(actual-tcp, axis=1)
        rows.append(dict(axis=f"J{i+1}", offset_deg=.1, rms_mm=np.sqrt(np.mean(delta**2)),
                         peak_mm=delta.max(), t_peak_s=np.argmax(delta)*.01))
    return rows


def controller_rows(root, profiles, wait):
    from firmware_loop import dwell_example, parse_chain, summarize
    poses = np.array([p for _, p in waypoints("complete")[::2]])
    custom = wait != 400
    if custom:
        expected, dwell, digest = parse_chain(dwell_example(wait))
        if not np.array_equal(expected, poses):
            raise ValueError("Dwell comparison must use the same eight poses")
    else:
        dwell = [300] + [400] * (len(poses) - 1)
    rows, traces = [], {}
    for case, kg, force in (("empty", 0., 0.), ("load", .15, 2.)):
        for profile in profiles:
            key = (f"chain-{digest[:16]}" + ("-load" if kg else "")) if custom else case
            base = root / f"{key}-{profile}-5"
            r = json.loads(base.with_suffix(".json").read_text(encoding="utf8"))
            if custom and (r["chain_sha256"] != digest or r["dwell_ms"] != dwell or
                           not np.array_equal(r["poses_deg"], poses)):
                raise ValueError(f"Wrong chain data: {base}")
            with np.load(base.with_suffix(".npz"), allow_pickle=False) as data:
                trace = np.column_stack([data[k] for k in ("t", "segment", "state", "elapsed", "active",
                                                           "q", "ref", "tau", "speed")])
                if not (np.isfinite(data["error"]).all() and
                        np.allclose(data["error"], np.linalg.norm(data["xyz"]-data["tcp_ref"], axis=1))
                        and np.allclose(trace[:, 0], np.arange(len(trace))*.001)):
                    raise ValueError(f"Invalid controller trace: {base}")
                check = summarize(trace, profile, poses, 5, kg, force, r["clipped_axis_substeps"],
                                  None, dwell, custom=custom)
                if any(not np.allclose(v, r[k], rtol=1e-8) if isinstance(v, (list, float))
                       else v != r[k] for k, v in check.items()):
                    raise ValueError(f"Mismatched controller summary: {base}")
                traces[case, profile] = (data["t"], data["error"])
                if force:
                    hits = (data["segment"] == 4) & (data["state"] == 3) & (data["elapsed"] >= 1785)
                    traces["force", profile] = float(data["t"][hits][0])
            ends = r["dwell_end_tcp_mm"]
            rows.append(dict(case=case, profile=profile, wrist_wait_ms=wait, mass_kg=kg, force_N=force, dt_ms=.2,
                             seconds=r["seconds"], segments=r["segments"], active_ms=r["active_start_ms"],
                             **metrics(r), max_dwell_end_mm=max(ends),
                             **{f"end_{i+1}_mm": val for i, val in enumerate(ends)}))
    return rows, traces


def plot(path, model, controller):
    import matplotlib
    matplotlib.use("Agg")
    from matplotlib import font_manager, pyplot as plt
    from matplotlib.lines import Line2D
    from matplotlib.patches import Patch

    fonts = {f.name for f in font_manager.fontManager.ttflist}
    cjk = next((f for f in ["Microsoft YaHei", "Noto Sans CJK SC", "PingFang SC"] if f in fonts), None)
    def label(zh, en):
        return zh if cjk else en

    ink, grey, blue, green = "#132e45", "#546b7b", "#41628e", "#008375"
    plt.rcParams.update({"font.family": cjk or "DejaVu Sans", "axes.unicode_minus": False,
                         "text.color": ink, "axes.labelcolor": grey, "axes.spines.top": False,
                         "axes.spines.right": False, "axes.edgecolor": "#cbd9de",
                         "xtick.color": grey, "ytick.color": grey, "font.size": 10})
    fig, axes = plt.subplots(2, 2, figsize=(14, 8.8), dpi=150)
    fig.subplots_adjust(left=.071, right=.966, bottom=.11, top=.768, wspace=.175, hspace=.59)
    fig.text(.048, .947, "ARM-R9F    /    SRA 1.4      •      10%   /   24 V      •      2026-12-27",
             color=green, fontsize=10, weight="bold")
    fig.text(.047, .888, label("工具中心跟踪误差", "Tool centre tracking error"), fontsize=23, weight="bold")
    handles = [Line2D([], [], color=blue, lw=2.5, label=label("零速度指令", "Zero velocity reference")),
               Line2D([], [], color=green, lw=2.5, label=label("轨迹速度前馈", "Trajectory velocity")),
               Patch(facecolor="#ffe6c0", label=label("额外 2 N 下压 0.7 s", "Extra 2 N for 0.7 s"))]
    fig.legend(handles=handles, frameon=False, loc="center right", bbox_to_anchor=(.975, .908),
               ncol=3, fontsize=11)
    panels = [
        (model, "demo", label("左右巡回  ·  空载", "Sweep  /  no payload")),
        (model, "demo_load", label("左右巡回  ·  150 g 与下压力", "Sweep  /  150 g and force")),
        (controller, "empty", label("完整演示  ·  空载", "Full demonstration  /  no payload")),
        (controller, "load", label("完整演示  ·  150 g 与下压力", "Full demonstration  /  150 g and force")),
    ]
    for i, (ax, (dataset, case, title)) in enumerate(zip(axes.flat, panels)):
        if i == 1:
            start = waypoints("demo")[-1][0] * .5
            ax.axvspan(start, start + .7, color="#ffe6c0", lw=0)
        rms = []
        for profile, color in (("board", blue), ("velocity", green)):
            t, err = dataset[case, profile]
            rms.append(np.sqrt(np.mean(err[::5]**2)))
            ax.plot(t, err, color=color, linewidth=1.35, alpha=.96)
            if i == 3:
                start = dataset["force", profile]
                # The two controllers enter segment four a few milliseconds apart.
                ax.axvspan(start, start + .7, color="#ffe6c0", alpha=.6, lw=0)
        method = (label("固定时序", "Model") if i < 2 else label("固件闭环", "C loop"))
        ax.text(0, 1.17, f"{method}   /   {title}", transform=ax.transAxes, fontsize=13, weight="bold")
        ax.text(0, 1.055, f"RMS    {rms[0]:.3f}   →   {rms[1]:.3f} mm", transform=ax.transAxes,
                fontsize=10.5, color=green)
        ax.set_xlabel(label("时间  (s)", "Time (s)"))
        ax.set_ylabel(label("位置误差  (mm)", "Position error (mm)"))
        ax.set_xlim(0, max(dataset[case, p][0][-1] for p in ("board", "velocity")))
        ax.set_ylim(bottom=0)
        ax.grid(axis="y", color="#e2eaee", lw=.7)
        ax.set_axisbelow(True)
    fig.text(.048, .028,
             label("仿真结果，未测实物绝对精度。上排按规划时序，下排含取零、模式确认和保持。纵轴量程随工况变化。",
                   "Simulation only. Top row uses a fixed schedule. Bottom row includes the C controller and HOLD. "
                   "Vertical scales differ by case."), color=grey)
    fig.savefig(path, facecolor="white")
    plt.close(fig)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--results", type=Path, default=ROOT / "build" / "r9f-simulation")
    parser.add_argument("--out", type=Path, default=ROOT / "docs" / "verification")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    rows, traces = model_rows(args.results / "v2")
    profiles = ("board", "velocity")
    sim_rows, sim_traces = controller_rows(args.results / "firmware", profiles, 400)
    for wait in (1200, 1800):
        additional, _ = controller_rows(args.results / "firmware", profiles, wait)
        sim_rows.extend(additional)
    offsets = zero_offset_rows(args.results / "v2")
    save_rows(args.out / "arm_r9f_tracking.csv", rows)
    save_rows(args.out / "arm_r9f_firmware_loop.csv", sim_rows)
    save_rows(args.out / "arm_r9f_prone_bias.csv", offsets)
    plot(args.out / "arm_r9f_tracking.png", traces, sim_traces)
    print(f"Validated {len(rows)} model and {len(sim_rows)} controller traces. Wrote reports to {args.out}")


if __name__ == "__main__":
    main()
