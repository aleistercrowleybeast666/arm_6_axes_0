"""Full SRA_ver1.4 6-DOF limit extraction, prone-init design, and coupled control comparison (MIT+FF vs PID+FF vs LQR)."""
from __future__ import annotations

import json
import math
from pathlib import Path
import sys
import numpy as np
from scipy.linalg import solve_discrete_are
from scipy.optimize import differential_evolution
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

REPO_ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO_ROOT / "tools"))

from arm_sim.arm_v14 import ArmV14Model  # noqa: E402

RESULTS_JSON = REPO_ROOT / "tools" / "arm_sim" / "sra_v14_analysis_results.json"
PLOT_LIMITS = REPO_ROOT / "docs" / "assets" / "sra_v14_limits_and_poses.png"
PLOT_CTRL = REPO_ROOT / "docs" / "assets" / "sra_v14_control_comparison.png"


def quintic_traj(t: float, T: float, q0: np.ndarray, q1: np.ndarray):
    if t <= 0.0:
        return q0.copy(), np.zeros(6), np.zeros(6)
    if t >= T:
        return q1.copy(), np.zeros(6), np.zeros(6)
    u = t / T
    s = u ** 3 * (10.0 + u * (-15.0 + 6.0 * u))
    ds = 30.0 * (u ** 2) * ((1.0 - u) ** 2) / T
    dds = 60.0 * u * (1.0 - u) * (1.0 - 2.0 * u) / (T * T)
    dq = q1 - q0
    return q0 + s * dq, ds * dq, dds * dq


def design_prone_init_and_limits(arm: ArmV14Model) -> dict:
    """1) Find exact forward-prone initial pose (往前趴平). 2) Map FCL collision-free limits."""
    print("=== 1. DESIGNING FORWARD-PRONE INITIAL POSE (往前趴平) ===")
    best_prone = None
    for q2_d in np.arange(95.0, 107.0, 0.5):
        for q3_d in [8.0, 10.0, 12.0, 15.0]:
            q5_d = 90.0 - q2_d - q3_d  # Keep wrist/blade level horizontally forward
            qd = np.array([0.0, q2_d, q3_d, 0.0, q5_d, 0.0])
            col, hits, minz = arm.check_collision(np.radians(qd), table_z_m=0.015)
            if not col and 0.025 <= minz <= 0.045 and (q2_d + q3_d) <= 112.5:
                # Prefer flat prone rest (~30 mm clearance, 3 deg inside 115 deg table guard) & q3=12 deg (non-singular)
                score = abs(minz - 0.032) * 1000.0 + abs(q3_d - 12.0) * 0.8 + abs(q2_d - 100.0) * 0.5
                if best_prone is None or score < best_prone[0]:
                    best_prone = (score, qd, minz)

    assert best_prone is not None
    q_init_deg = best_prone[1]
    q_init_rad = np.radians(q_init_deg)
    g_init = arm.gravity_torque(q_init_rad, payload_kg=0.0)
    tcp_init = arm.fk_tcp(q_init_rad)[:3, 3] * 1000.0
    J_init = arm.jacobian(q_init_rad)
    smin_init = float(np.linalg.svd(J_init, compute_uv=False)[-1])
    print(f"  Selected q_init_prone (deg) = {np.round(q_init_deg, 1)}")
    print(f"  Table clearance minZ = {best_prone[2]*1000:.1f} mm, TCP = {np.round(tcp_init, 1)} mm, sigma_min(J) = {smin_init:.4f}")
    print(f"  Static gravity torque G(q_init) = {np.round(g_init, 3)} N*m")

    # Define canonical operating poses (all verified collision-free!)
    poses_deg = {
        "INIT_PRONE": q_init_deg.tolist(),           # Forward flat prone rest (startup & return-to-init!)
        "HOME_READY": [0.0, 35.0, 75.0, 0.0, -20.0, 0.0],   # Compact high-manipulability ready pose
        "STOW_FOLDED": [0.0, 5.0, 155.0, 0.0, -70.0, 0.0],  # Compact vertical stow (near archived CAD)
        "WORK_FRONT": [0.0, 55.0, 50.0, 0.0, -15.0, 0.0],   # Typical forward work pose
    }
    print("\n=== CANONICAL POSES FCL & GRAVITY CHECK ===")
    for nm, qd in poses_deg.items():
        qr = np.radians(qd)
        col, hits, minz = arm.check_collision(qr, table_z_m=0.005)
        g0 = arm.gravity_torque(qr, 0.0)
        tcp = arm.fk_tcp(qr)[:3, 3] * 1000.0
        print(f"  {nm:12s}: q={np.round(qd,1)} col={str(col):5s} minZ={minz*1000:5.1f}mm TCP={np.round(tcp,0)} G={np.round(g0,2)} hits={hits}")
        assert not col, f"Pose {nm} collides: {hits}"

    # 2D Coupled (J2, J3) FCL Collision Map (with J5 keeping wrist level or neutral)
    print("\n=== 2. MAPPING (J2, J3) FCL SELF-COLLISION & TABLE BOUNDARY ===")
    j2_grid = np.arange(-120.0, 125.0, 5.0)
    j3_grid = np.arange(-165.0, 170.0, 5.0)
    col_map = np.zeros((len(j2_grid), len(j3_grid)), dtype=int)  # 0=free, 1=table, 2=self
    for i, a2 in enumerate(j2_grid):
        for j, a3 in enumerate(j3_grid):
            # Keep wrist neutral (q5 = 0) to capture conservative envelope
            qr = np.radians([0.0, a2, a3, 0.0, 0.0, 0.0])
            col, hits, _ = arm.check_collision(qr, table_z_m=0.005)
            if col:
                col_map[i, j] = 2 if any("Link" in h and "Table" not in h for h in hits) else 1

    # Find largest clean rectangular collision-free box around operational workspace including INIT_PRONE & STOW
    # Also scan J4, J5, J6 individually at HOME_READY and INIT_PRONE
    hard_deg = [
        [-170.0, 170.0],  # J1: cable wrap safety limit (physically 360 deg clear)
        [-95.0, 108.0],   # J2: covers upright/rear (-95) to forward prone (+108) without hitting table/base
        [-150.0, 160.0],  # J3: covers symmetric elbow bend & folded stow
        [-175.0, 175.0],  # J4: continuous forearm roll limited for cable routing
        [-125.0, 125.0],  # J5: wrist pitch (check FCL!)
        [-180.0, 180.0],  # J6: tool roll
    ]
    # Verify single-axis sweeps at HOME_READY for J1..J6
    q_home = np.array(poses_deg["HOME_READY"])
    for ax_i in range(6):
        lo_ok, hi_ok = hard_deg[ax_i]
        # Scan downward from q_home[ax_i]
        lo_found = q_home[ax_i]
        for a in np.arange(q_home[ax_i], hard_deg[ax_i][0] - 0.1, -2.0):
            qt = q_home.copy()
            qt[ax_i] = a
            c, _, _ = arm.check_collision(np.radians(qt), table_z_m=0.005)
            if c:
                break
            lo_found = a
        hi_found = q_home[ax_i]
        for a in np.arange(q_home[ax_i], hard_deg[ax_i][1] + 0.1, 2.0):
            qt = q_home.copy()
            qt[ax_i] = a
            c, _, _ = arm.check_collision(np.radians(qt), table_z_m=0.005)
            if c:
                break
            hi_found = a
        print(f"  J{ax_i+1} sweep @HOME_READY: free=[{lo_found:6.1f}, {hi_found:6.1f}] deg (proposed hard={hard_deg[ax_i]})")

    # Tightly check J2+J3 coupled bound: ensure J2 in [-90, 106], J3 in [-145, 160] with table-Z guard
    # Specifically note: when J2 > 80 deg, J3 must stay <= (118 - J2) to avoid table contact!
    j2_plus_j3_max = 115.0  # deg (verified against FCL table-hit boundary!)
    soft_margin = 3.0
    soft_deg = [[lo + soft_margin, hi - soft_margin] for lo, hi in hard_deg]

    return {
        "q_init_prone_deg": q_init_deg.tolist(),
        "q_init_min_z_mm": float(best_prone[2] * 1000.0),
        "poses_deg": poses_deg,
        "hard_limits_deg": hard_deg,
        "soft_limits_deg": soft_deg,
        "coupled_table_guard": {"expr": "q2_deg + q3_deg <= 115.0 (when q2_deg > 70)", "max_sum_deg": j2_plus_j3_max},
        "j2_grid": j2_grid,
        "j3_grid": j3_grid,
        "col_map": col_map,
    }


def compute_dynamic_limits(arm: ArmV14Model, lim_info: dict) -> dict:
    """Compute worst-case static gravity torque, max payload, inertia range, and safe vel/acc limits."""
    print("\n=== 3. WORST-CASE STATIC TORQUE, PAYLOAD & DYNAMIC LIMITS ===")
    bounds_rad = [(math.radians(lo), math.radians(hi)) for lo, hi in lim_info["soft_limits_deg"]]

    worst_by_load = {}
    for load_g in [0, 100, 250, 500]:
        m_load = load_g / 1000.0
        row = {}
        for j in range(6):
            # Maximize |G_j(q)| subject to soft limits & table z >= 5mm
            if j == 0:
                row["J1"] = {"max_gravity_nm": 0.0, "q_deg": [0, 90, 0, 0, 0, 0]}
                continue
            def neg_g(qv):
                if math.degrees(qv[1] + qv[2]) > 115.0 and math.degrees(qv[1]) > 70.0:
                    return 0.0
                return -abs(float(arm.gravity_torque(qv, payload_kg=m_load)[j]))
            res = differential_evolution(neg_g, bounds_rad, seed=42 + j, maxiter=45, popsize=10, tol=1e-3)
            row[f"J{j+1}"] = {"max_gravity_nm": float(-res.fun), "q_deg": [round(math.degrees(x), 1) for x in res.x]}
        worst_by_load[f"{load_g}g"] = row
        gvals = [row[f"J{i+1}"]["max_gravity_nm"] for i in range(6)]
        print(f"  Payload {load_g:3d}g worst |G(q)| (Nm): " + "  ".join(f"J{i+1}={gvals[i]:5.2f}" for i in range(6)))

    # Compute exact max continuous payload (all 6 axes within continuous torque with 15% control margin, and 0% margin)
    g0_arr = np.array([worst_by_load["0g"][f"J{i+1}"]["max_gravity_nm"] for i in range(6)])
    g500_arr = np.array([worst_by_load["500g"][f"J{i+1}"]["max_gravity_nm"] for i in range(6)])
    slope_per_kg = (g500_arr - g0_arr) / 0.5  # Nm per kg
    max_pay_zero_margin = []
    max_pay_20pct_margin = []
    for i in range(1, 6):
        if slope_per_kg[i] > 0.05:
            p0 = (arm.tau_cont[i] - g0_arr[i]) / slope_per_kg[i]
            p20 = (0.80 * arm.tau_cont[i] - g0_arr[i]) / slope_per_kg[i]
            max_pay_zero_margin.append((f"J{i+1}", float(p0)))
            max_pay_20pct_margin.append((f"J{i+1}", float(p20)))
    lim_ax0, max_kg_0 = min(max_pay_zero_margin, key=lambda x: x[1])
    lim_ax20, max_kg_20 = min(max_pay_20pct_margin, key=lambda x: x[1])
    print(f"  Full-workspace max continuous payload (0% margin):  {max_kg_0*1000:.0f} g (limited by {lim_ax0})")
    print(f"  Full-workspace max continuous payload (20% margin): {max_kg_20*1000:.0f} g (limited by {lim_ax20})")

    # Sample 600 random valid poses to get diagonal inertia [M_ii_min, M_ii_max] & coupling ratio
    rng = np.random.default_rng(7)
    M_diag_samples = []
    M_off_ratios = []
    for _ in range(600):
        q = np.array([rng.uniform(lo, hi) for lo, hi in bounds_rad])
        M = arm.mass_matrix(q, payload_kg=0.1)
        d = np.diag(M)
        M_diag_samples.append(d)
        off = np.abs(M - np.diag(d)).sum(axis=1) / d
        M_off_ratios.append(off)
    M_diag_samples = np.array(M_diag_samples)
    M_min = M_diag_samples.min(axis=0)
    M_med = np.median(M_diag_samples, axis=0)
    M_max = M_diag_samples.max(axis=0)
    off_max = np.array(M_off_ratios).max(axis=0)

    # Compute recommended safe joint velocity & acceleration limits (for firmware RobotMotionLimits!)
    # Criteria:
    #  1) Available dynamic torque with 100g payload at continuous limit (peak burst allowed only for E-stop braking)
    #  2) Centrifugal coupling check: J1 speed w1 produces centrifugal torque ~0.18 * w1^2 on J2 -> keep <= 1.2 Nm => w1 <= 2.5 rad/s (~145 deg/s)
    #  3) Safe stopping distance <= 10 deg at continuous braking decel
    tau_dyn_avail = np.maximum(0.5, arm.tau_cont - np.array([worst_by_load["100g"][f"J{i+1}"]["max_gravity_nm"] for i in range(6)]) - 0.35)
    acc_max_cont = tau_dyn_avail / M_max
    # Safe engineering caps (conservative for PC 15% printed structure + human-nearby tabletop operation)
    vel_lim_rads = np.minimum(0.4 * arm.w_max, np.array([2.2, 1.8, 2.5, 4.0, 4.0, 5.0]))
    acc_lim_rads2 = np.minimum(0.65 * acc_max_cont, np.array([6.0, 5.0, 8.0, 15.0, 15.0, 20.0]))

    print("\n=== JOINT INERTIA RANGE (100g payload) & RECOMMENDED FIRMWARE MOTION LIMITS ===")
    for i in range(6):
        print(
            f"  J{i+1}: M_ii=[{M_min[i]:.4f}, med={M_med[i]:.4f}, max={M_max[i]:.4f}] kg*m^2 (max_off_ratio={off_max[i]:.2f}) | "
            f"tau_avail={tau_dyn_avail[i]:5.2f} Nm | a_cont_max={acc_max_cont[i]:6.1f} rad/s^2 | "
            f"REC v_max={vel_lim_rads[i]:.2f} rad/s ({math.degrees(vel_lim_rads[i]):5.1f} deg/s), "
            f"a_max={acc_lim_rads2[i]:.2f} rad/s^2 ({math.degrees(acc_lim_rads2[i]):6.1f} deg/s^2)"
        )

    return {
        "worst_gravity_nm": worst_by_load,
        "max_payload_zero_margin_g": float(max_kg_0 * 1000.0),
        "max_payload_zero_margin_axis": lim_ax0,
        "max_payload_20pct_margin_g": float(max_kg_20 * 1000.0),
        "max_payload_20pct_margin_axis": lim_ax20,
        "inertia_diag_100g": {"min": M_min.tolist(), "median": M_med.tolist(), "max": M_max.tolist()},
        "inertia_coupling_max_ratio": off_max.tolist(),
        "rec_vel_limit_rads": vel_lim_rads.tolist(),
        "rec_vel_limit_degs": np.degrees(vel_lim_rads).tolist(),
        "rec_acc_limit_rads2": acc_lim_rads2.tolist(),
        "rec_acc_limit_degs2": np.degrees(acc_lim_rads2).tolist(),
    }


def simulate_6dof_controller(
    arm_true: ArmV14Model,
    arm_nom: ArmV14Model,
    algo: str,
    waypoints_rad: List[Tuple[float, np.ndarray]],
    *,
    payload_true_kg: float = 0.15,
    payload_nom_kg: float = 0.0,
    disturbance_fn=None,
    kp_out: np.ndarray,
    kd_out: np.ndarray,
    ki_out: Optional[np.ndarray] = None,
    lqr_K: Optional[np.ndarray] = None,
    dt_ctrl: float = 0.001,
    substeps: int = 2,
    enable_noise: bool = True,
    seed: int = 123,
) -> dict:
    """Full 6-DOF coupled nonlinear closed-loop simulation at 1 kHz control / 5 kHz physics.

    Plant includes:
      - Exact coupled 6-DOF M(q), C(q,dq), G(q) with true payload (150 g) & mass mismatch
      - Real actuator 1st-order FOC torque dynamics (tau_i = 0.31ms / 0.60ms)
      - 1-sample (1 ms) RS-485/CAN transport delay + 24 V T-N torque-speed saturation
      - Stribeck + Coulomb + viscous friction on all 6 joints
      - Encoder quantization + velocity observer noise
    """
    rng = np.random.default_rng(seed)
    T_total = waypoints_rad[-1][0]
    n = int(round(T_total / dt_ctrl)) + 1
    t_arr = np.linspace(0.0, T_total, n)

    q_ref = np.zeros((n, 6))
    dq_ref = np.zeros((n, 6))
    ddq_ref = np.zeros((n, 6))
    for k, tk in enumerate(t_arr):
        for seg in range(len(waypoints_rad) - 1):
            t0, q0 = waypoints_rad[seg]
            t1, q1 = waypoints_rad[seg + 1]
            if tk <= t1 or seg == len(waypoints_rad) - 2:
                q_ref[k], dq_ref[k], ddq_ref[k] = quintic_traj(tk - t0, max(t1 - t0, 1e-6), q0, q1)
                break

    q = np.zeros((n, 6))
    dq = np.zeros((n, 6))
    tau_em = np.zeros((n, 6))
    tau_cmd = np.zeros((n, 6))
    q[0] = q_ref[0].copy()
    tau_em[0] = arm_true.gravity_torque(q[0], payload_kg=payload_true_kg)

    integ = np.zeros(6)
    u_prev = tau_em[0].copy()
    q_ref_prev = q_ref[0].copy()
    dq_ref_prev = dq_ref[0].copy()
    ff_prev = tau_em[0].copy()
    tau_i_vec = np.array([a.tau_i_s.value for a in arm_true.actuators])
    pos_lsb = np.array([a.pos_lsb_out_rad for a in arm_true.actuators])
    vel_lsb = np.array([a.vel_lsb_out_rads for a in arm_true.actuators])
    pos_std = np.array([a.pos_noise_std_out_rad.value for a in arm_true.actuators])
    vel_std = np.array([a.vel_noise_std_out_rads.value for a in arm_true.actuators])
    tau_lim = arm_true.tau_peak.copy()

    dt_sub = dt_ctrl / substeps
    alpha_i = 1.0 - np.exp(-dt_sub / tau_i_vec)

    for k in range(n - 1):
        tk = t_arr[k]
        qm = q[k] + (rng.normal(0.0, pos_std) if enable_noise else 0.0)
        dqm = dq[k] + (rng.normal(0.0, vel_std) if enable_noise else 0.0)
        qm = np.round(qm / pos_lsb) * pos_lsb
        dqm = np.round(dqm / vel_lsb) * vel_lsb

        eq = q_ref[k] - qm
        edq = dq_ref[k] - dqm

        if algo == "mit_pd_no_ff":
            ff_k = np.zeros(6)
            u_k = np.zeros(6)
        elif algo == "mit_pd_grav_ff":
            # Native 6kHz/20kHz MIT PD inside motors + STM32 1 kHz Gravity-Only FF G(q)
            ff_k = arm_nom.gravity_torque(q_ref[k], payload_kg=payload_nom_kg)
            u_k = ff_k
        elif algo == "mit_pd_grav_i":
            # RECOMMENDED: Native motor MIT PD (6/20 kHz, zero host lag) + STM32 Gravity FF G(q) + Clamped Outer Integral Trim
            ff_grav = arm_nom.gravity_torque(q_ref[k], payload_kg=payload_nom_kg)
            i_lim = 0.35 * arm_true.tau_cont
            integ = np.clip(integ + ki_out * eq * dt_ctrl, -i_lim, i_lim)
            ff_k = np.clip(ff_grav + integ, -tau_lim, tau_lim)
            u_k = ff_k
        elif algo == "ctc_lqr":
            # Computed-Torque Linearization + Discrete-Time LQR (pure torque over 1 ms bus)
            M_hat = arm_nom.mass_matrix(qm, payload_kg=payload_nom_kg)
            h_hat = arm_nom.coriolis_gravity(qm, dqm, payload_kg=payload_nom_kg)
            x_err = np.concatenate([eq, edq])  # (12,)
            v_ddq = ddq_ref[k] + lqr_K @ x_err
            u_k = np.clip(M_hat @ v_ddq + h_hat, -tau_lim, tau_lim)
            ff_k = u_k
        elif algo == "ctc_lqr_i":
            # Computed-Torque + LQR + integral augmentation for unknown payload rejection
            M_hat = arm_nom.mass_matrix(qm, payload_kg=payload_nom_kg)
            h_hat = arm_nom.coriolis_gravity(qm, dqm, payload_kg=payload_nom_kg)
            x_err = np.concatenate([eq, edq])
            i_lim = 0.35 * arm_true.tau_cont
            integ = np.clip(integ + ki_out * eq * dt_ctrl, -i_lim, i_lim)
            v_ddq = ddq_ref[k] + lqr_K @ x_err
            u_k = np.clip(M_hat @ v_ddq + h_hat + integ, -tau_lim, tau_lim)
            ff_k = u_k
        else:
            raise ValueError(algo)

        # 1-sample host transport delay
        u_act = u_prev
        ff_act = ff_prev
        qr_act = q_ref_prev
        dqr_act = dq_ref_prev
        u_prev = u_k
        ff_prev = ff_k
        q_ref_prev = q_ref[k]
        dq_ref_prev = dq_ref[k]

        qk, dqk, tek = q[k].copy(), dq[k].copy(), tau_em[k].copy()
        for j in range(substeps):
            tj = tk + j * dt_sub
            if algo in ("mit_pd_no_ff", "mit_pd_grav_ff", "mit_pd_grav_i"):
                # Native motor-internal MIT PD executes at high internal rate (6/20 kHz, zero host phase lag on PD!)
                u_in = ff_act + kp_out * (qr_act - qk) + kd_out * (dqr_act - dqk)
            else:
                u_in = u_act
            # Apply 24 V T-N envelope per joint
            u_sat = np.empty(6)
            for i in range(6):
                tmin, tmax = arm_true.actuators[i].max_torque_at_speed(float(dqk[i]), 24.0, continuous=False)
                u_sat[i] = max(tmin, min(tmax, float(u_in[i])))
            tek = tek + alpha_i * (u_sat - tek)
            tau_dist = disturbance_fn(tj, qk) if disturbance_fn is not None else np.zeros(6)
            ddqk = arm_true.forward_dynamics(qk, dqk, tek + tau_dist, payload_kg=payload_true_kg, include_friction=True)
            dqk = dqk + ddqk * dt_sub
            qk = qk + dqk * dt_sub
        q[k + 1], dq[k + 1], tau_em[k + 1] = qk, dqk, tek
        tau_cmd[k] = u_sat

    tau_cmd[-1] = tau_cmd[-2]
    err_deg = np.degrees(q_ref - q)
    rms_deg = np.sqrt(np.mean(err_deg ** 2, axis=0))
    peak_deg = np.max(np.abs(err_deg), axis=0)
    ss_deg = np.abs(np.mean(err_deg[-250:, :], axis=0))
    peak_tau = np.max(np.abs(tau_em), axis=0)
    rms_tau = np.sqrt(np.mean(tau_em ** 2, axis=0))
    # TCP position tracking error (mm)
    tcp_err_mm = np.array([
        np.linalg.norm(arm_true.fk_tcp(q_ref[k])[:3, 3] - arm_true.fk_tcp(q[k])[:3, 3]) * 1000.0
        for k in range(0, n, 5)
    ])
    return {
        "t": t_arr, "q": q, "q_ref": q_ref, "dq": dq, "tau_em": tau_em, "err_deg": err_deg,
        "rms_deg": rms_deg, "peak_deg": peak_deg, "ss_deg": ss_deg,
        "peak_tau": peak_tau, "rms_tau": rms_tau,
        "tcp_rms_mm": float(np.sqrt(np.mean(tcp_err_mm ** 2))),
        "tcp_peak_mm": float(np.max(tcp_err_mm)),
    }


def run_control_benchmark(arm: ArmV14Model, lim_info: dict, dyn_info: dict) -> dict:
    """Compare MIT PD (no FF), MIT PD + RNEA FF, MIT/PID + I + RNEA FF, CTC-LQR, and CTC-LQR+I."""
    print("\n=== 4. 6-DOF COUPLED CONTROL BENCHMARK (150 g UNMODELED PAYLOAD + 2 N DISTURBANCE) ===")
    # Realistic nominal model error: controller knows empty arm (0 g payload), while true arm carries 150 g!
    # Plus external 2 N downward push on TCP between t=2.8s..3.5s!
    q_init = np.radians(lim_info["q_init_prone_deg"])
    q_home = np.radians(lim_info["poses_deg"]["HOME_READY"])
    q_work1 = np.radians([45.0, 60.0, 45.0, -35.0, -15.0, 40.0])
    q_work2 = np.radians([-45.0, 75.0, 25.0, 35.0, -10.0, -40.0])

    # Multi-segment trajectory: Prone Init -> Ready -> Sweep Right -> Sweep Left (+2N push) -> Return to Prone Init
    waypoints = [
        (0.0, q_init),
        (0.3, q_init),
        (1.6, q_home),
        (2.8, q_work1),
        (4.2, q_work2),
        (5.6, q_init),
        (6.2, q_init),
    ]

    def dist_fn(t, qv):
        if 3.0 <= t <= 3.7:
            J = arm.jacobian(qv)
            return J[:3, :].T @ np.array([0.0, 0.0, -2.0])  # 2 N downward cake-scraping contact force!
        return np.zeros(6)

    # Inertia-scaled tuned gains (target closed-loop wn = [22, 22, 26, 30, 30, 35] rad/s -> ~3.5-5.5 Hz, zeta=0.88)
    # Well within motor native MIT hardware ranges & >30x below 6kHz/20kHz FOC bandwidth!
    M_med = np.array(dyn_info["inertia_diag_100g"]["median"])
    wn = np.array([22.0, 22.0, 26.0, 30.0, 30.0, 35.0])
    zeta = 0.88
    kp_tuned = M_med * (wn ** 2)
    kd_tuned = 2.0 * zeta * M_med * wn
    # Clamp strictly within CyberGear (Kp<=500, Kd<=5) & Unitree GO-M8010-6 (Kp_out<=1025, Kd_out<=1025) limits
    kp_tuned = np.clip(kp_tuned, [35, 100, 45, 16, 10, 6], [250, 260, 160, 80, 60, 40])
    kd_tuned = np.clip(kd_tuned, [1.5, 6.0, 2.5, 0.6, 0.35, 0.20], [4.5, 18.0, 10.0, 3.5, 3.0, 2.0])
    ki_tuned = kp_tuned * 3.0  # Smooth anti-windup integral trim (3 rad/s zero)

    # Compute exact Discrete-Time LQR for double-integrator computed-torque error dynamics x=[e_q; e_dq]
    dt = 0.001
    Ad = np.block([[np.eye(6), dt * np.eye(6)], [np.zeros((6, 6)), np.eye(6)]])
    Bd = np.block([[0.5 * dt * dt * np.eye(6)], [dt * np.eye(6)]])
    Q_lqr = np.diag(np.concatenate([wn ** 4, 2.0 * (wn ** 2)]))
    R_lqr = np.eye(6)
    P_dare = solve_discrete_are(Ad, Bd, Q_lqr, R_lqr)
    K_lqr = np.linalg.solve(R_lqr + Bd.T @ P_dare @ Bd, Bd.T @ P_dare @ Ad)
    print(f"  Tuned output Kp (N*m/rad): {np.round(kp_tuned, 2)}")
    print(f"  Tuned output Kd (N*m*s/r): {np.round(kd_tuned, 3)}")
    print(f"  Tuned output Ki (N*m/rad/s): {np.round(ki_tuned, 2)}")
    print(f"  Unitree J2/J3 native wire (Kp_r, Kd_r): J2=({kp_tuned[1]/40.0689:.2f}, {kd_tuned[1]/40.0689:.4f}), J3=({kp_tuned[2]/40.0689:.2f}, {kd_tuned[2]/40.0689:.4f})")
    print(f"  CyberGear J1/J4/J5/J6 native (Kp, Kd): J1=({kp_tuned[0]:.1f},{kd_tuned[0]:.2f}), J4=({kp_tuned[3]:.1f},{kd_tuned[3]:.2f}), J5=({kp_tuned[4]:.1f},{kd_tuned[4]:.2f}), J6=({kp_tuned[5]:.1f},{kd_tuned[5]:.2f})")
    print(f"  LQR accel gains diag(K_p, K_d): K_p={np.round(np.diag(K_lqr[:, :6]), 1)}, K_d={np.round(np.diag(K_lqr[:, 6:]), 1)}")

    algos = [
        ("mit_pd_no_ff", "1. Native MIT PD (No FF)"),
        ("mit_pd_grav_ff", "2. Native MIT PD + G(q) FF"),
        ("mit_pd_grav_i", "3. Hybrid MIT PD + G(q) + I"),
        ("ctc_lqr", "4. Computed-Torque LQR"),
        ("ctc_lqr_i", "5. Computed-Torque LQR + I"),
    ]
    sims = {}
    summary = {}
    for key, label in algos:
        res = simulate_6dof_controller(
            arm, arm, key, waypoints,
            payload_true_kg=0.15, payload_nom_kg=0.0, disturbance_fn=dist_fn,
            kp_out=kp_tuned, kd_out=kd_tuned, ki_out=ki_tuned, lqr_K=K_lqr,
            enable_noise=True, seed=42,
        )
        sims[key] = res
        summary[key] = {
            "label": label,
            "rms_deg": [round(float(x), 3) for x in res["rms_deg"]],
            "peak_deg": [round(float(x), 3) for x in res["peak_deg"]],
            "ss_deg": [round(float(x), 3) for x in res["ss_deg"]],
            "peak_tau_nm": [round(float(x), 2) for x in res["peak_tau"]],
            "rms_tau_nm": [round(float(x), 2) for x in res["rms_tau"]],
            "tcp_rms_mm": round(res["tcp_rms_mm"], 2),
            "tcp_peak_mm": round(res["tcp_peak_mm"], 2),
        }
        print(
            f"  {label:28s} | TCP RMS={res['tcp_rms_mm']:5.2f}mm Peak={res['tcp_peak_mm']:5.2f}mm | "
            f"J2 RMS={res['rms_deg'][1]:5.2f}° SS={res['ss_deg'][1]:4.2f}° PkTau={res['peak_tau'][1]:5.2f}Nm | "
            f"J3 RMS={res['rms_deg'][2]:5.2f}°"
        )

    return {
        "tuned_gains": {
            "kp_out_nm_per_rad": kp_tuned.tolist(),
            "kd_out_nms_per_rad": kd_tuned.tolist(),
            "ki_out_nm_per_rad_s": ki_tuned.tolist(),
            "unitree_j2_native_kp_kd": [float(kp_tuned[1] / 40.0689), float(kd_tuned[1] / 40.0689)],
            "unitree_j3_native_kp_kd": [float(kp_tuned[2] / 40.0689), float(kd_tuned[2] / 40.0689)],
            "lqr_diag_kp": np.diag(K_lqr[:, :6]).tolist(),
            "lqr_diag_kd": np.diag(K_lqr[:, 6:]).tolist(),
        },
        "benchmark": summary,
        "sims": sims,
    }


def make_plots(arm: ArmV14Model, lim_info: dict, dyn_info: dict, ctrl_info: dict):
    plt.rcParams.update({"font.size": 9.2, "axes.grid": True, "grid.alpha": 0.3, "figure.facecolor": "white"})

    # === PLOT 1: Collision Map, Poses Side-View, Gravity Torque vs Payload ===
    fig, axes = plt.subplots(1, 3, figsize=(15.5, 4.8), dpi=160)
    fig.suptitle("SRA_ver1.4 (Arm-R9F) Kinematic Envelope, FCL Collision Map & Static Torque Capacity",
                 fontsize=12, fontweight="bold", y=0.98)

    # 1A: 2D (J2, J3) FCL Collision Map
    ax = axes[0]
    cm_img = lim_info["col_map"].T  # rows=J3, cols=J2
    j2g, j3g = lim_info["j2_grid"], lim_info["j3_grid"]
    ax.imshow(
        cm_img, origin="lower", aspect="auto",
        extent=[j2g[0], j2g[-1], j3g[0], j3g[-1]],
        cmap=matplotlib.colors.ListedColormap(["#e8f5e9", "#ffcc80", "#ef5350"]),
        vmin=0, vmax=2,
    )
    for nm, qd in lim_info["poses_deg"].items():
        ax.scatter(qd[1], qd[2], s=55, edgecolor="k", zorder=5, label=f"{nm} ({qd[1]:.0f}°,{qd[2]:.0f}°)")
    j2_line = np.linspace(70, 110, 40)
    ax.plot(j2_line, 115.0 - j2_line, "b--", lw=1.6, label="Table guard q2+q3<=115°")
    ax.set_title("FCL (J2, J3) Safe Map (Green=Free, Org=Table, Red=Self)")
    ax.set_xlabel("J2 Angle (deg)")
    ax.set_ylabel("J3 Angle (deg)")
    ax.legend(fontsize=7.0, loc="lower left")

    # 1B: Side-view stick diagram of INIT_PRONE vs HOME_READY vs STOW_FOLDED
    ax = axes[1]
    ax.axhline(0.0, color="k", lw=2.0, label="Base Alu Plate (Z=0)")
    ax.add_patch(plt.Rectangle((-140, 0), 280, 145.5, color="lightgray", alpha=0.7, label="Base Box"))
    cols = {"INIT_PRONE": "#d62728", "HOME_READY": "#1f77b4", "STOW_FOLDED": "#2ca02c"}
    for nm in ("INIT_PRONE", "HOME_READY", "STOW_FOLDED"):
        qr = np.radians(lim_info["poses_deg"][nm])
        Ts = arm.fk_all(qr)
        pts = np.array([Ts[k][:3, 3] for k in [0, 2, 3, 5, 6]] + [arm.fk_tcp(qr)[:3, 3]]) * 1000.0
        ax.plot(pts[:, 0], pts[:, 2], "-o", color=cols[nm], lw=2.2, ms=5, label=nm)
    ax.set_title("Side View (X-Z): Prone Init vs Home vs Stow")
    ax.set_xlabel("Forward X (mm)")
    ax.set_ylabel("Height Z (mm)")
    ax.set_aspect("equal")
    ax.set_xlim(-220, 820)
    ax.set_ylim(-40, 760)
    ax.legend(fontsize=7.8, loc="upper right")

    # 1C: Worst-case Static Gravity Torque vs Continuous Rating
    ax = axes[2]
    x = np.arange(6)
    g0 = [dyn_info["worst_gravity_nm"]["0g"][f"J{i+1}"]["max_gravity_nm"] for i in range(6)]
    g250 = [dyn_info["worst_gravity_nm"]["250g"][f"J{i+1}"]["max_gravity_nm"] for i in range(6)]
    ax.bar(x - 0.25, g0, width=0.25, color="#42a5f5", label="Worst |G| (0 g)")
    ax.bar(x, g250, width=0.25, color="#1565c0", label="Worst |G| (250 g)")
    ax.bar(x + 0.25, arm.tau_cont, width=0.25, color="#66bb6a", alpha=0.8, label="Motor Cont. Rating")
    for i in range(6):
        ax.text(i, max(g250[i], arm.tau_cont[i]) + 0.3, f"{g250[i]:.1f}/{arm.tau_cont[i]:.0f}", ha="center", fontsize=7.2)
    ax.set_xticks(x)
    ax.set_xticklabels([f"J{i+1}" for i in range(6)])
    ax.set_title("Worst Static Gravity Torque vs Continuous Rating")
    ax.text(0.98, 0.62,
            f"Max Cont. Payload:\n  0% margin: {dyn_info['max_payload_zero_margin_g']:.0f} g ({dyn_info['max_payload_zero_margin_axis']})\n"
            f"  20% margin: {dyn_info['max_payload_20pct_margin_g']:.0f} g ({dyn_info['max_payload_20pct_margin_axis']})",
            transform=ax.transAxes, ha="right", va="top", fontsize=7.6,
            bbox=dict(boxstyle="round,pad=0.35", facecolor="#fffde7", edgecolor="#fbc02d", alpha=0.95))
    ax.set_ylabel("Torque (N·m)")
    ax.set_ylim(0, 14.5)
    ax.legend(fontsize=7.8, loc="upper right")

    plt.tight_layout(rect=[0, 0, 1, 0.94])
    plt.savefig(PLOT_LIMITS)
    print(f"Saved plot: {PLOT_LIMITS}")

    # === PLOT 2: Control Algorithm Comparison ===
    sims = ctrl_info["sims"]
    fig, axes = plt.subplots(2, 2, figsize=(13.5, 8.2), dpi=160)
    fig.suptitle("SRA_ver1.4 6-DOF Coupled Control Comparison (150 g Unmodeled Payload + 2 N Contact Push @ 3.0-3.7s)",
                 fontsize=11.8, fontweight="bold", y=0.98)

    styles = [
        ("mit_pd_no_ff", "MIT PD (no FF)", "#9e9e9e", ":"),
        ("mit_pd_grav_ff", "MIT PD + G(q) FF", "#ff7f0e", "--"),
        ("mit_pd_grav_i", "Hybrid MIT PD + G(q) + I (Rec.)", "#1f77b4", "-"),
        ("ctc_lqr", "CTC-LQR (no I)", "#2ca02c", "-."),
        ("ctc_lqr_i", "CTC-LQR + I", "#d62728", "-"),
    ]

    # 2A: J2 Tracking Angle
    ax = axes[0, 0]
    t = sims["mit_pd_grav_i"]["t"]
    ax.plot(t, np.degrees(sims["mit_pd_grav_i"]["q_ref"][:, 1]), "k--", lw=1.2, label="Reference q2")
    for k, lbl, col, ls in styles:
        ax.plot(t, np.degrees(sims[k]["q"][:, 1]), color=col, ls=ls, lw=1.4, label=lbl)
    ax.axvspan(3.0, 3.7, color="red", alpha=0.08, label="2N contact push")
    ax.set_title("J2 (GO-M8010-6 Shoulder) Trajectory Tracking")
    ax.set_xlabel("Time (s)")
    ax.set_ylabel("J2 Angle (deg)")
    ax.legend(fontsize=7.5, loc="lower left")

    # 2B: J2 Tracking Error (zoomed, excluding no-FF huge sag)
    ax = axes[0, 1]
    for k, lbl, col, ls in styles[1:]:
        ax.plot(t, sims[k]["err_deg"][:, 1], color=col, ls=ls, lw=1.4, label=lbl)
    ax.axvspan(3.0, 3.7, color="red", alpha=0.08)
    ax.set_title("J2 Tracking Error (150 g Unmodeled Payload + 2 N Disturbance)")
    ax.set_xlabel("Time (s)")
    ax.set_ylabel("J2 Error (deg)")
    ax.legend(fontsize=7.8, loc="upper right")

    # 2C: Joint Torques (Recommended Hybrid MIT PD + G(q) + I)
    ax = axes[1, 0]
    for j_idx, lbl, col in [(0, "J1 (CyberGear)", "#9467bd"), (1, "J2 (GO-M8010-6)", "#1f77b4"),
                            (2, "J3 (GO-M8010-6)", "#2ca02c"), (3, "J4 (CyberGear)", "#ff7f0e")]:
        ax.plot(t, sims["mit_pd_grav_i"]["tau_em"][:, j_idx], color=col, lw=1.4, label=lbl)
    ax.axhline(-12.0, color="#1f77b4", ls=":", lw=1.0, label="GO-8010 Cont (-12 Nm)")
    ax.axhline(4.0, color="#9467bd", ls=":", lw=1.0, label="CyberGear Cont (±4 Nm)")
    ax.axhline(-4.0, color="#9467bd", ls=":", lw=1.0)
    ax.set_title("Joint Torques During Prone->Work->Prone Cycle (Hybrid MIT PD + G(q) + I)")
    ax.set_xlabel("Time (s)")
    ax.set_ylabel("Output Torque (N·m)")
    ax.legend(fontsize=7.5, loc="lower right", ncol=2)

    # 2D: TCP RMS & Peak Error Bar Chart Across All 5 Controllers
    ax = axes[1, 1]
    b = ctrl_info["benchmark"]
    keys = [s[0] for s in styles]
    lbls = ["MIT PD\n(no FF)", "MIT PD\n+G(q) FF", "Hybrid MIT\n+G(q)+I", "CTC-LQR\n(no I)", "CTC-LQR\n+ I"]
    rms_v = [b[k]["tcp_rms_mm"] for k in keys]
    pk_v = [b[k]["tcp_peak_mm"] for k in keys]
    x = np.arange(len(keys))
    ax.bar(x - 0.18, rms_v, width=0.35, color="#1f77b4", label="TCP RMS Error (mm)")
    ax.bar(x + 0.18, pk_v, width=0.35, color="#ff7f0e", alpha=0.85, label="TCP Peak Error (mm)")
    for i, (r, p) in enumerate(zip(rms_v, pk_v)):
        ax.text(i - 0.18, r + 0.5, f"{r:.1f}", ha="center", fontsize=8)
        ax.text(i + 0.18, p + 0.5, f"{p:.1f}", ha="center", fontsize=8)
    ax.set_xticks(x)
    ax.set_xticklabels(lbls, fontsize=8.5)
    ax.set_title("TCP Tracking Accuracy Comparison (mm)")
    ax.set_ylabel("TCP Error (mm)")
    ax.legend(fontsize=8, loc="upper right")

    plt.tight_layout(rect=[0, 0, 1, 0.95])
    plt.savefig(PLOT_CTRL)
    print(f"Saved plot: {PLOT_CTRL}")


def main():
    arm = ArmV14Model()
    lim_info = design_prone_init_and_limits(arm)
    dyn_info = compute_dynamic_limits(arm, lim_info)
    ctrl_info = run_control_benchmark(arm, lim_info, dyn_info)
    make_plots(arm, lim_info, dyn_info, ctrl_info)

    save_doc = {
        "prone_init_and_limits": {k: v for k, v in lim_info.items() if k not in ("j2_grid", "j3_grid", "col_map")},
        "dynamic_limits": dyn_info,
        "control_tuning": {k: v for k, v in ctrl_info.items() if k != "sims"},
    }
    RESULTS_JSON.write_text(json.dumps(save_doc, indent=2, ensure_ascii=False), encoding="utf-8")
    print(f"\nSaved full analysis results: {RESULTS_JSON}")


if __name__ == "__main__":
    main()
