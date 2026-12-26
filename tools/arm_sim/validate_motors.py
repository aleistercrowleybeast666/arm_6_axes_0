"""Verification, cross-validation, and comparison plots for Arm-R9F Python actuator models."""
from __future__ import annotations

import csv
import math
import os
from pathlib import Path
import sys
import numpy as np
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

REPO_ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO_ROOT / "tools"))

from arm_sim import (  # noqa: E402
    ARM_R9F_JOINT_MAP,
    BAMBU_PC_15_INFILL,
    JointActuatorModel,
    UNITREE_GO_M8010_6,
    XIAOMI_CYBERGEAR,
    export_catalog_json,
)

TWO_PI = 2.0 * math.pi
BENCH_CSV_DIR = Path(os.environ.get("ARM_R9F_BENCH_DIR", REPO_ROOT / "build" / "unitree_data"))
TN_CSV_PATH = REPO_ROOT / "SRA_CyberGear_Analysis" / "official" / "TN.csv"
CATALOG_OUT = REPO_ROOT / "tools" / "arm_sim" / "motor_models.json"
PLOT_OUT = REPO_ROOT / "docs" / "assets" / "arm_r9f_actuators_comparison.png"


def r2_score(y_true: np.ndarray, y_pred: np.ndarray) -> float:
    return float(1.0 - np.sum((y_true - y_pred) ** 2) / max(np.sum((y_true - np.mean(y_true)) ** 2), 1e-12))


def load_bench_csv(name: str):
    p = BENCH_CSV_DIR / f"{name}.csv"
    if not p.exists():
        return None
    rows = list(csv.DictReader(p.open(encoding="utf-8")))
    return {k: np.array([float(r[k]) for r in rows]) for k in rows[0].keys()}


def verify_unitree_against_bench() -> dict:
    """Validate JointActuatorModel(UNITREE_GO_M8010_6) directly against Arm-R9F 1 kHz CSVs."""
    results = {}
    mdl = JointActuatorModel(UNITREE_GO_M8010_6, j_ext_out_kgm2=0.0, enable_noise=False)
    n_gear = UNITREE_GO_M8010_6.gear_ratio

    # 1. Stage 3 unseen 15 rad/s velocity PI step (s3_04)
    d = load_bench_csv("s3_04_mcu_pi_22_900")
    if d is not None:
        t = d["t_ms"][80:] / 1000.0
        w_ref_out = (d["ref_raw"][80:] / 256.0) * TWO_PI / n_gear
        sim = mdl.simulate(
            t, "vel_pi",
            ref_fn=lambda tk: float(w_ref_out[min(len(w_ref_out) - 1, max(0, int(round((tk - t[0]) * 1000.0))))]),
            vel_kp_out=0.022 * n_gear ** 2,
            vel_ki_out=0.90 * n_gear ** 2,
            tau_lim_out=1.2 * n_gear,
        )
        r2 = r2_score(d["out_vel_rads"][80:], sim.w_out_rads)
        rmse = float(np.sqrt(np.mean((d["out_vel_rads"][80:] - sim.w_out_rads) ** 2)))
        results["unitree_vel_pi_15rads_unseen"] = (r2, rmse)
        assert r2 > 0.995, f"Unitree vel PI R2 too low: {r2}"

    # 2. Stage 4A unseen native MIT PD (s4_02: Kp_r=0.45, Kd_r=0.025 -> 30 deg)
    d = load_bench_csv("s4_02_native_pd_045_025_30")
    if d is not None:
        t = d["t_ms"][80:] / 1000.0
        q_ref_out = (d["ref_raw"][80:] * 4.0 / 32768.0) * TWO_PI / n_gear
        kp_out, kd_out = UNITREE_GO_M8010_6.mit_gains_to_output(576 / 1280.0, 32 / 1280.0)
        sim = mdl.simulate(
            t, "mit_pd",
            ref_fn=lambda tk: float(q_ref_out[min(len(q_ref_out) - 1, max(0, int(round((tk - t[0]) * 1000.0))))]),
            kp_out=kp_out, kd_out=kd_out, tau_lim_out=UNITREE_GO_M8010_6.torque_peak_out_nm.value,
            substeps=6,
        )
        r2 = r2_score(d["out_pos_deg"][80:], sim.q_out_deg)
        rmse = float(np.sqrt(np.mean((d["out_pos_deg"][80:] - sim.q_out_deg) ** 2)))
        results["unitree_native_mit_pd_30deg_unseen"] = (r2, rmse)
        assert r2 > 0.998, f"Unitree MIT PD R2 too low: {r2}"

    # 3. Stage 4A unseen 180 deg cascaded P-PI (s4_05: posKp=28, vmax=15 rad/s)
    d = load_bench_csv("s4_05_casc_pkp28_180")
    if d is not None:
        t = d["t_ms"][80:] / 1000.0
        q_ref_out = (d["ref_raw"][80:] * 4.0 / 32768.0) * TWO_PI / n_gear
        g = UNITREE_GO_M8010_6.default_pos_cascade_out
        sim = mdl.simulate(
            t, "pos_cascade",
            ref_fn=lambda tk: float(q_ref_out[min(len(q_ref_out) - 1, max(0, int(round((tk - t[0]) * 1000.0))))]),
            pos_kp=g["pos_kp"], vmax_out=g["vmax_out"],
            vel_kp_out=g["vel_kp_out"], vel_ki_out=g["vel_ki_out"],
            tau_lim_out=g["tau_lim_out"],
        )
        r2 = r2_score(d["out_pos_deg"][80:], sim.q_out_deg)
        rmse = float(np.sqrt(np.mean((d["out_pos_deg"][80:] - sim.q_out_deg) ** 2)))
        results["unitree_cascade_180deg_unseen"] = (r2, rmse)
        assert r2 > 0.999, f"Unitree cascade R2 too low: {r2}"

    return results


def verify_cybergear_model() -> dict:
    """Validate CyberGear T-N curve against official digitized TN.csv and check closed-loop responses."""
    # 1. Verify digitized official T-N curve agreement
    tn_err_max = 0.0
    if TN_CSV_PATH.exists():
        rows = list(csv.DictReader(TN_CSV_PATH.open(encoding="utf-8-sig")))
        for r in rows:
            tau_ref = float(r["图上参考扭矩_Nm"])
            rpm_avg = 0.5 * (float(r["刻度中心插值_rpm"]) + float(r["边框等距插值_rpm"]))
            w_rad = rpm_avg * TWO_PI / 60.0
            _, t_model = XIAOMI_CYBERGEAR.max_torque_at_speed(w_rad, v_bus=24.0, continuous=True)
            tn_err_max = max(tn_err_max, abs(t_model - tau_ref))
        assert tn_err_max < 0.08, f"CyberGear T-N mismatch: {tn_err_max}"

    # 2. Check MIT PD + Cascaded P-PI step on unloaded & loaded (J_ext = 0.01 kg*m^2, typical J4/J5)
    t = np.arange(0.0, 1.2, 0.001)
    mdl_free = JointActuatorModel(XIAOMI_CYBERGEAR, j_ext_out_kgm2=0.0)
    g = XIAOMI_CYBERGEAR.default_pos_cascade_out
    sim_180 = mdl_free.simulate(
        t, "pos_cascade",
        ref_fn=lambda tk: math.pi if tk >= 0.1 else 0.0,
        pos_kp=g["pos_kp"], vmax_out=g["vmax_out"],
        vel_kp_out=g["vel_kp_out"], vel_ki_out=g["vel_ki_out"],
        tau_lim_out=g["tau_lim_out"],
    )
    ss_err_deg = abs(180.0 - float(sim_180.q_out_deg[-100:].mean()))
    os_deg = max(0.0, float(sim_180.q_out_deg.max()) - 180.0)
    assert ss_err_deg < 0.5 and os_deg < 2.0, f"CyberGear 180 deg tracking issue: ss={ss_err_deg}, os={os_deg}"

    # 3. Linearized state-space sanity check
    for spec in (UNITREE_GO_M8010_6, XIAOMI_CYBERGEAR):
        A, B, C, D = spec.linearized_state_space(j_ext_out_kgm2=0.02, include_torque_lag=True)
        eigs = np.linalg.eigvals(A)
        assert np.all(np.real(eigs) <= 1e-12), f"Unstable open-loop pole in {spec.model_name}: {eigs}"

    return {
        "cybergear_tn_max_err_nm": tn_err_max,
        "cybergear_180deg_ss_err_deg": ss_err_deg,
        "cybergear_180deg_os_deg": os_deg,
        "cybergear_180deg_peak_vel_rads": float(sim_180.w_out_rads.max()),
    }


def make_comparison_plot():
    PLOT_OUT.parent.mkdir(parents=True, exist_ok=True)
    plt.rcParams.update({"font.size": 9.5, "axes.grid": True, "grid.alpha": 0.3, "figure.facecolor": "white"})
    fig, axes = plt.subplots(2, 2, figsize=(13, 8.2), dpi=160)
    fig.suptitle("Arm-R9F Unified Python Actuator Models: Unitree GO-M8010-6 (J2/J3) vs Xiaomi CyberGear (J1/J4/J5/J6)",
                 fontsize=12.0, fontweight="bold", y=0.98)

    # Panel 1: T-N Envelopes (Continuous & Peak at 24 V)
    ax = axes[0, 0]
    w_grid = np.linspace(0.0, 32.0, 200)
    for spec, col in [(UNITREE_GO_M8010_6, "#1f77b4"), (XIAOMI_CYBERGEAR, "#d62728")]:
        t_pk = [spec.max_torque_at_speed(w, 24.0, continuous=False)[1] for w in w_grid]
        t_ct = [spec.max_torque_at_speed(w, 24.0, continuous=True)[1] for w in w_grid]
        ax.plot(w_grid, t_pk, color=col, lw=1.8, ls="--", label=f"{spec.model_name} Peak (24V)")
        ax.plot(w_grid, t_ct, color=col, lw=2.0, label=f"{spec.model_name} Cont.")
    if TN_CSV_PATH.exists():
        rows = list(csv.DictReader(TN_CSV_PATH.open(encoding="utf-8-sig")))
        w_off = [0.5 * (float(r["刻度中心插值_rpm"]) + float(r["边框等距插值_rpm"])) * TWO_PI / 60.0 for r in rows]
        t_off = [float(r["图上参考扭矩_Nm"]) for r in rows]
        ax.scatter(w_off, t_off, c="#d62728", s=26, zorder=5, label="CyberGear Official T-N pts")
    ax.axvline(15.0, color="gray", ls=":", lw=1.0, label="Half-max test speed (15 rad/s)")
    ax.set_title("Output Torque-Speed Envelope (24 V DC)")
    ax.set_xlabel("Output Speed (rad/s)")
    ax.set_ylabel("Output Torque (N·m)")
    ax.set_ylim(0, 26)
    ax.legend(fontsize=7.6, loc="upper right")

    # Panel 2: 180 deg Position Response (Unloaded bench-tuned vs Loaded inertia-scaled)
    ax = axes[0, 1]
    t = np.arange(0.0, 1.0, 0.001)
    cases = [
        (UNITREE_GO_M8010_6, "#1f77b4", 0.0, 28.0, 15.0, 0.72, 10.0, "-", "GO-M8010-6 unloaded (vmax=15)"),
        (UNITREE_GO_M8010_6, "#1f77b4", 0.25, 8.0, 6.0, 4.5, 18.0, "--", "GO-M8010-6 J=0.25 kg·m² (J2 tuned)"),
        (XIAOMI_CYBERGEAR, "#d62728", 0.0, 24.0, 15.0, 0.45, 6.0, "-", "CyberGear unloaded (vmax=15)"),
        (XIAOMI_CYBERGEAR, "#d62728", 0.05, 10.0, 6.0, 1.5, 8.0, "--", "CyberGear J=0.05 kg·m² (J4 tuned)"),
    ]
    for spec, col, j_ext, pkp, vm, vkp, vki, ls, lbl in cases:
        mdl = JointActuatorModel(spec, j_ext_out_kgm2=j_ext)
        sim = mdl.simulate(
            t, "pos_cascade",
            ref_fn=lambda tk: math.pi if tk >= 0.05 else 0.0,
            pos_kp=pkp, vmax_out=vm, vel_kp_out=vkp, vel_ki_out=vki,
            tau_lim_out=spec.torque_continuous_out_nm.value,
        )
        ax.plot(t * 1000, sim.q_out_deg, color=col, ls=ls, lw=1.6, label=lbl)
    ax.axhline(180.0, color="k", ls=":", lw=0.9)
    ax.set_title("180° Cascaded Position Response (Continuous Torque Cap)")
    ax.set_xlabel("Time (ms)")
    ax.set_ylabel("Output Angle (deg)")
    ax.set_ylim(-5, 198)
    ax.legend(fontsize=7.6, loc="lower right")

    # Panel 3: Open-loop Velocity Frequency Response (Bode Magnitude |w_out / tau_out|)
    ax = axes[1, 0]
    freqs = np.logspace(-1, 3, 400)
    s_jw = 1j * TWO_PI * freqs
    for spec, col in [(UNITREE_GO_M8010_6, "#1f77b4"), (XIAOMI_CYBERGEAR, "#d62728")]:
        j_o = spec.j_reflected_out_kgm2
        b_o = spec.b_out_nms_per_rad
        ti = spec.tau_i_s.value
        H = 1.0 / ((ti * s_jw + 1.0) * (j_o * s_jw + b_o))
        ax.semilogx(freqs, 20.0 * np.log10(np.abs(H)), color=col, lw=1.8,
                    label=f"{spec.model_name} (J_out={j_o*1e3:.2f}e-3, f_i={spec.torque_bw_hz:.0f} Hz)")
    ax.set_title("Linearized Plant Velocity Bode Magnitude |Ω_out(jω) / T_out(jω)|")
    ax.set_xlabel("Frequency (Hz)")
    ax.set_ylabel("Magnitude (dB rel. 1 rad/s per N·m)")
    ax.legend(fontsize=7.8, loc="lower left")

    # Panel 4: Arm-R9F 6-Axis Joint Torque & Reflected Inertia Allocation Bar Chart
    ax = axes[1, 1]
    labels = [j for j, _, _ in ARM_R9F_JOINT_MAP]
    t_cont = [sp.torque_continuous_out_nm.value for _, _, sp in ARM_R9F_JOINT_MAP]
    t_peak = [sp.torque_peak_out_nm.value for _, _, sp in ARM_R9F_JOINT_MAP]
    colors = ["#1f77b4" if sp is UNITREE_GO_M8010_6 else "#d62728" for _, _, sp in ARM_R9F_JOINT_MAP]
    x = np.arange(len(labels))
    ax.bar(x - 0.18, t_cont, width=0.35, color=colors, alpha=0.9, label="Continuous Torque (N·m)")
    ax.bar(x + 0.18, t_peak, width=0.35, color=colors, alpha=0.35, edgecolor=colors, lw=1.2, label="Peak Torque (N·m)")
    for i, (tc, tp) in enumerate(zip(t_cont, t_peak)):
        ax.text(i - 0.18, tc + 0.4, f"{tc:.0f}", ha="center", va="bottom", fontsize=8)
        ax.text(i + 0.18, tp + 0.4, f"{tp:.1f}", ha="center", va="bottom", fontsize=8)
    ax.set_xticks(x)
    ax.set_xticklabels([f"{j}\n({'GO-8010' if sp is UNITREE_GO_M8010_6 else 'CyberGear'})" for j, _, sp in ARM_R9F_JOINT_MAP])
    ax.set_title("Arm-R9F 6-Axis Torque Capability (Blue=Unitree J2/J3, Red=CyberGear)")
    ax.set_ylabel("Output Torque (N·m)")
    ax.set_ylim(0, 27)
    ax.legend(fontsize=8, loc="upper right")

    plt.tight_layout(rect=[0, 0, 1, 0.955])
    plt.savefig(PLOT_OUT)
    print(f"Saved comparison plot: {PLOT_OUT}")


def main():
    export_catalog_json(CATALOG_OUT)
    print(f"Exported unified catalog: {CATALOG_OUT}")

    print("\n=== 1. Unitree GO-M8010-6 Python Model vs Arm-R9F Hardware Bench ===")
    u_res = verify_unitree_against_bench()
    for k, (r2, rmse) in u_res.items():
        print(f"  {k:36s}: R² = {r2:.4f}, RMSE = {rmse:.3f}")

    print("\n=== 2. Xiaomi CyberGear Python Model Verification ===")
    c_res = verify_cybergear_model()
    for k, v in c_res.items():
        print(f"  {k:36s}: {v:.4f}")

    print("\n=== 3. Arm-R9F 6-Axis Summary & Bambu PC Material ===")
    print(f"  Material: {BAMBU_PC_15_INFILL.name}, rho_TDS={BAMBU_PC_15_INFILL.filament_density_kg_m3:.0f} kg/m^3, "
          f"infill={BAMBU_PC_15_INFILL.infill_ratio*100:.0f}%, walls={BAMBU_PC_15_INFILL.wall_loops}, "
          f"top/bot={BAMBU_PC_15_INFILL.top_shell_layers}/{BAMBU_PC_15_INFILL.bottom_shell_layers}")
    total_motor_mass = 0.0
    for j, role, sp in ARM_R9F_JOINT_MAP:
        total_motor_mass += sp.mass_total_kg
        print(f"  {j} ({role:28s}): m={sp.mass_total_kg*1000:5.0f}g, N={sp.gear_ratio:4.2f}, "
              f"T_cont/pk={sp.torque_continuous_out_nm.value:4.1f}/{sp.torque_peak_out_nm.value:4.1f} Nm, "
              f"w_max={sp.speed_no_load_out_rads.value:4.1f} rad/s, J_out={sp.j_reflected_out_kgm2*1e3:5.2f}e-3 kg*m^2 "
              f"[{sp.j_rotor_kgm2.provenance}]")
    print(f"  Total 6 motors mass = {total_motor_mass:.3f} kg (vs 1.902 kg all-CyberGear, +{(total_motor_mass-1.902)*1000:.0f} g on J2/J3)")

    make_comparison_plot()
    print("\nALL ACTUATOR MODEL CHECKS PASSED!")


if __name__ == "__main__":
    main()
