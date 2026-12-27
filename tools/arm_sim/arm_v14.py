"""SRA_ver1.4 (Arm-R9F) 6-DOF Kinematics, Exact RNEA/CRBA Dynamics, and 3D FCL Collision Engine.

Canonical upright zero pose (q = 0):
  - Base frame: Z=0 at top of aluminum base plate, +Z UP, +X forward, +Y left (J2 axis).
  - J1 (CyberGear):   origin (0, 0, 0),       axis +Z
  - J2 (GO-M8010-6):  origin (0, 0, 0.23691), axis +Y (+q2 pitches forward toward +X)
  - J3 (GO-M8010-6):  offset (0, -0.035, 0.330), axis +Y (+q3 pitches forearm forward)
  - J4 (CyberGear):   offset (0, 0, 0),       axis +Z (forearm roll)
  - J5 (CyberGear):   offset (0, 0, 0.251),   axis +Y (wrist pitch)
  - J6 (CyberGear):   offset (0, -0.131, 0),  axis +Z (tool roll)

All units are SI (meters, radians, kg, N*m, seconds).
"""
from __future__ import annotations

import json
import math
from pathlib import Path
import sys
from typing import Dict, List, Optional, Tuple
import numpy as np
from scipy.spatial.transform import Rotation

from .actuators import ActuatorSpec, get_arm_r9f_actuators

MODEL_JSON_PATH = Path(__file__).resolve().parent / "sra_v14_model.json"
DEFAULT_MESH_DIR = Path(__file__).resolve().parents[2] / "3D_model" / "arm_r9f"
FCL_LIB_DIR = Path(__file__).resolve().parents[2] / "SRA_CyberGear_Analysis" / "lib"


def _skew(v: np.ndarray) -> np.ndarray:
    return np.array([[0.0, -v[2], v[1]], [v[2], 0.0, -v[0]], [-v[1], v[0], 0.0]], dtype=float)


def _cross3(a, b):
    """Inline 3D cross product avoiding NumPy dispatch overhead (~20x faster for 3-vectors)."""
    return (
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    )


def _add3(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def _matvec3(R, v):
    return (
        R[0][0] * v[0] + R[0][1] * v[1] + R[0][2] * v[2],
        R[1][0] * v[0] + R[1][1] * v[1] + R[1][2] * v[2],
        R[2][0] * v[0] + R[2][1] * v[1] + R[2][2] * v[2],
    )


def _matTvec3(R, v):
    return (
        R[0][0] * v[0] + R[1][0] * v[1] + R[2][0] * v[2],
        R[0][1] * v[0] + R[1][1] * v[1] + R[2][1] * v[2],
        R[0][2] * v[0] + R[1][2] * v[1] + R[2][2] * v[2],
    )


def _rot_axis_angle_tuple(axis_idx: int, angle: float):
    """Return 3x3 tuple-of-tuples rotation for cardinal axis (0=X, 1=Y, 2=Z)."""
    c = math.cos(angle)
    s = math.sin(angle)
    if axis_idx == 2:
        return ((c, -s, 0.0), (s, c, 0.0), (0.0, 0.0, 1.0))
    if axis_idx == 1:
        return ((c, 0.0, s), (0.0, 1.0, 0.0), (-s, 0.0, c))
    return ((1.0, 0.0, 0.0), (0.0, c, -s), (0.0, s, c))


def _rot_axis_angle(axis: np.ndarray, angle: float) -> np.ndarray:
    """Fast Rodrigues rotation matrix (~30x faster than scipy Rotation.from_rotvec)."""
    c = math.cos(angle)
    s = math.sin(angle)
    ax, ay, az = float(axis[0]), float(axis[1]), float(axis[2])
    if az == 1.0 and ax == 0.0 and ay == 0.0:
        return np.array([[c, -s, 0.0], [s, c, 0.0], [0.0, 0.0, 1.0]], dtype=float)
    if ay == 1.0 and ax == 0.0 and az == 0.0:
        return np.array([[c, 0.0, s], [0.0, 1.0, 0.0], [-s, 0.0, c]], dtype=float)
    if ax == 1.0 and ay == 0.0 and az == 0.0:
        return np.array([[1.0, 0.0, 0.0], [0.0, c, -s], [0.0, s, c]], dtype=float)
    ic = 1.0 - c
    return np.array([
        [c + ax * ax * ic, ax * ay * ic - az * s, ax * az * ic + ay * s],
        [ay * ax * ic + az * s, c + ay * ay * ic, ay * az * ic - ax * s],
        [az * ax * ic - ay * s, az * ay * ic + ax * s, c + az * az * ic],
    ], dtype=float)


class ArmV14Model:
    """Exact 6-DOF rigid-body kinematics, dynamics, actuator coupling, and collision model."""

    def __init__(self, model_path: Path = MODEL_JSON_PATH, mesh_dir: Optional[Path] = DEFAULT_MESH_DIR):
        self.meta = json.loads(Path(model_path).read_text(encoding="utf-8"))
        self.actuators: List[ActuatorSpec] = get_arm_r9f_actuators()
        self.joint_trans = np.array(self.meta["joint_trans_m"], dtype=float)   # (6, 3)
        self.joint_axes = np.array(self.meta["joint_axes"], dtype=float)       # (6, 3)
        self.g_vec = np.array(self.meta["gravity_m_s2"], dtype=float)          # [0, 0, -9.80665]
        self.q_cad = np.radians(np.array(self.meta["q_cad_archived_deg"], dtype=float))

        self.link_mass = np.array([lk["mass_kg"] for lk in self.meta["links"]], dtype=float)
        self.link_com = np.array([lk["com_local_m"] for lk in self.meta["links"]], dtype=float)
        self.link_inertia = np.array([lk["inertia_com_local_kgm2"] for lk in self.meta["links"]], dtype=float)
        self.tcp_mid_local = np.array(self.meta["tcp_blade_mid_local_m"], dtype=float)
        self.tcp_corner_local = np.array(self.meta["tcp_blade_corner_local_m"], dtype=float)
        self.tcp_tip_local = np.array(self.meta["tcp_blade_tip_local_m"], dtype=float)

        # Precomputed pure-Python tuples for ultra-fast scalar RNEA (30x faster than NumPy 3-vectors)
        self._p_tup = [tuple(float(x) for x in row) for row in self.joint_trans]
        self._ax_idx = [int(np.argmax(np.abs(ax))) for ax in self.joint_axes]
        self._ax_sgn = [float(ax[idx]) for ax, idx in zip(self.joint_axes, self._ax_idx)]
        self._m_list = [float(x) for x in self.link_mass]
        self._c_tup = [tuple(float(x) for x in row) for row in self.link_com]
        self._I_tup = [tuple(tuple(float(x) for x in r) for r in mat) for mat in self.link_inertia]
        self._neg_g_tup = (-float(self.g_vec[0]), -float(self.g_vec[1]), -float(self.g_vec[2]))
        self._tcp_mid_tup = tuple(float(x) for x in self.tcp_mid_local)
        # Repeated np.eye() allocations retained flat iterators in the local
        # CPython 3.14.0 / NumPy 2.4.0 build. No flat assignment in hot loops.
        self._identities = {}
        for size in (3, 4, 6):
            identity = np.zeros((size, size))
            for i in range(size):
                identity[i, i] = 1.
            identity.flags.writeable = False
            self._identities[size] = identity

        # Actuator reflected rotor inertias on joint diagonal (N^2 * J_r)
        self.j_reflected = np.array([a.j_reflected_out_kgm2 for a in self.actuators], dtype=float)
        self.tau_cont = np.array([a.torque_continuous_out_nm.value for a in self.actuators], dtype=float)
        self.tau_peak = np.array([a.torque_peak_out_nm.value for a in self.actuators], dtype=float)
        self.w_max = np.array([a.speed_no_load_out_rads.value for a in self.actuators], dtype=float)

        # Optional FCL collision meshes
        self._mesh_dir = mesh_dir
        self._fcl_loaded = False
        self._link_meshes = {}
        self._fcl_geoms = {}
        self._fcl = None

    # ==================== KINEMATICS ====================

    def fk_all(self, q: np.ndarray) -> List[np.ndarray]:
        """Return transforms [T_0, T_1, ..., T_6] (each 4x4 in meters) from base to Link k."""
        q = np.asarray(q, dtype=float)
        Ts = [self._identities[4].copy()]
        R = self._identities[3]
        p = np.zeros(3)
        for j in range(6):
            p = p + R @ self.joint_trans[j]
            R = R @ _rot_axis_angle(self.joint_axes[j], float(q[j]))
            T = self._identities[4].copy()
            T[:3, :3] = R
            T[:3, 3] = p
            Ts.append(T)
        return Ts

    def fk_tcp(self, q: np.ndarray, tcp_local: Optional[np.ndarray] = None) -> np.ndarray:
        """Return 4x4 transform of TCP in base frame."""
        Ts = self.fk_all(q)
        T6 = Ts[6].copy()
        offset = self.tcp_mid_local if tcp_local is None else np.asarray(tcp_local, dtype=float)
        T6[:3, 3] = T6[:3, 3] + T6[:3, :3] @ offset
        return T6

    def jacobian(self, q: np.ndarray, tcp_local: Optional[np.ndarray] = None) -> np.ndarray:
        """Return 6x6 geometric Jacobian [J_v; J_w] at TCP in base frame."""
        Ts = self.fk_all(q)
        offset = self.tcp_mid_local if tcp_local is None else np.asarray(tcp_local, dtype=float)
        p_tcp = Ts[6][:3, 3] + Ts[6][:3, :3] @ offset
        J = np.zeros((6, 6), dtype=float)
        for j in range(6):
            # Joint j rotates frame j+1 about origin Ts[j+1][:3,3] and axis Ts[j+1][:3,:3] @ u_j
            p_j = Ts[j + 1][:3, 3]
            z_j = Ts[j + 1][:3, :3] @ self.joint_axes[j]
            J[:3, j] = np.cross(z_j, p_tcp - p_j)
            J[3:, j] = z_j
        return J

    def ik(
        self,
        target_pos: np.ndarray,
        target_rot: Optional[np.ndarray] = None,
        q_init: Optional[np.ndarray] = None,
        q_min: Optional[np.ndarray] = None,
        q_max: Optional[np.ndarray] = None,
        max_iter: int = 80,
        tol_pos: float = 1e-4,
        tol_rot: float = 1e-3,
    ) -> Tuple[np.ndarray, bool, float, float]:
        """Damped least-squares (Levenberg-Marquardt) IK with joint limit clamping."""
        q = np.zeros(6) if q_init is None else np.array(q_init, dtype=float).copy()
        target_pos = np.asarray(target_pos, dtype=float)
        for _ in range(max_iter):
            T = self.fk_tcp(q)
            ep = target_pos - T[:3, 3]
            pos_err = float(np.linalg.norm(ep))
            if target_rot is not None:
                R_err = target_rot @ T[:3, :3].T
                er = Rotation.from_matrix(R_err).as_rotvec()
                rot_err = float(np.linalg.norm(er))
                err = np.concatenate([ep, er])
                J = self.jacobian(q)
            else:
                rot_err = 0.0
                err = ep
                J = self.jacobian(q)[:3, :]
            if pos_err < tol_pos and rot_err < tol_rot:
                return q, True, pos_err, rot_err
            lam = 1e-3 + 0.05 * (pos_err ** 2)
            JT = J.T
            dq = JT @ np.linalg.solve(J @ JT + lam * self._identities[J.shape[0]], err)
            step_norm = np.linalg.norm(dq)
            if step_norm > 0.35:
                dq *= 0.35 / step_norm
            q = q + dq
            if q_min is not None and q_max is not None:
                q = np.clip(q, q_min, q_max)
        T = self.fk_tcp(q)
        pos_err = float(np.linalg.norm(target_pos - T[:3, 3]))
        rot_err = float(np.linalg.norm(Rotation.from_matrix(target_rot @ T[:3, :3].T).as_rotvec())) if target_rot is not None else 0.0
        return q, (pos_err < tol_pos * 5 and rot_err < tol_rot * 5), pos_err, rot_err

    # ==================== EXACT MULTI-BODY DYNAMICS (RNEA + CRBA) ====================

    def potential_energy(self, q: np.ndarray, payload_kg: float = 0.0,
                         payload_local_m: Optional[np.ndarray] = None) -> float:
        """Total gravitational potential energy U(q) [J] (for analytical verification)."""
        Ts = self.fk_all(q)
        U = 0.0
        for k in range(6):
            p_com = Ts[k + 1][:3, 3] + Ts[k + 1][:3, :3] @ self.link_com[k]
            U -= self.link_mass[k] * float(np.dot(self.g_vec, p_com))
        if payload_kg > 0.0:
            pl = self.tcp_mid_local if payload_local_m is None else np.asarray(payload_local_m, dtype=float)
            p_load = Ts[6][:3, 3] + Ts[6][:3, :3] @ pl
            U -= payload_kg * float(np.dot(self.g_vec, p_load))
        return float(U)

    def _rnea_fast(
        self,
        R_par,
        dq,
        ddq,
        m5: float,
        c5,
        I5,
        include_gravity: bool,
        include_rotor_inertia: bool,
        f_ext_6=None,
        n_ext_6=None,
    ) -> np.ndarray:
        """Pure-scalar RNEA reusing precomputed joint rotation tuples R_par."""
        w = (0.0, 0.0, 0.0)
        dw = (0.0, 0.0, 0.0)
        a = self._neg_g_tup if include_gravity else (0.0, 0.0, 0.0)

        F_net = [None] * 6
        N_net = [None] * 6
        p_tup = self._p_tup
        ax_idx = self._ax_idx
        ax_sgn = self._ax_sgn
        m_list = self._m_list
        c_tup = self._c_tup
        I_tup = self._I_tup

        for k in range(6):
            Rk = R_par[k]
            pk = p_tup[k]
            # Origin accel in parent frame
            a_par = _add3(_add3(a, _cross3(dw, pk)), _cross3(w, _cross3(w, pk)))
            a = _matTvec3(Rk, a_par)
            wp = _matTvec3(Rk, w)
            dwp = _matTvec3(Rk, dw)

            idx = ax_idx[k]
            dqk = float(dq[k]) * ax_sgn[k]
            ddqk = float(ddq[k]) * ax_sgn[k]
            if idx == 2:
                w = (wp[0], wp[1], wp[2] + dqk)
                dw = (dwp[0] + wp[1] * dqk, dwp[1] - wp[0] * dqk, dwp[2] + ddqk)
            elif idx == 1:
                w = (wp[0], wp[1] + dqk, wp[2])
                dw = (dwp[0] - wp[2] * dqk, dwp[1] + ddqk, dwp[2] + wp[0] * dqk)
            else:
                w = (wp[0] + dqk, wp[1], wp[2])
                dw = (dwp[0] + ddqk, dwp[1] + wp[2] * dqk, dwp[2] - wp[1] * dqk)

            if k == 5:
                mk, ck, Ik = m5, c5, I5
            else:
                mk, ck, Ik = m_list[k], c_tup[k], I_tup[k]

            a_com = _add3(_add3(a, _cross3(dw, ck)), _cross3(w, _cross3(w, ck)))
            F_net[k] = (mk * a_com[0], mk * a_com[1], mk * a_com[2])
            Iw = _matvec3(Ik, w)
            Idw = _matvec3(Ik, dw)
            N_net[k] = _add3(Idw, _cross3(w, Iw))

        tau = np.empty(6, dtype=float)
        f_next = (0.0, 0.0, 0.0) if f_ext_6 is None else f_ext_6
        n_next = (0.0, 0.0, 0.0) if n_ext_6 is None else n_ext_6

        for k in range(5, -1, -1):
            ck = c5 if k == 5 else c_tup[k]
            Fk = F_net[k]
            Nk = N_net[k]
            if k == 5:
                fk = _add3(Fk, f_next)
                nk = _add3(_add3(Nk, n_next), _cross3(ck, Fk))
            else:
                Rc = R_par[k + 1]
                pc = p_tup[k + 1]
                fc = _matvec3(Rc, f_next)
                nc = _matvec3(Rc, n_next)
                fk = _add3(Fk, fc)
                nk = _add3(_add3(_add3(Nk, nc), _cross3(ck, Fk)), _cross3(pc, fc))
            tau[k] = nk[ax_idx[k]] * ax_sgn[k]
            f_next, n_next = fk, nk

        if include_rotor_inertia:
            tau += self.j_reflected * ddq
        return tau

    def _link6_with_payload(self, payload_kg: float, payload_local_m: Optional[np.ndarray]):
        if payload_kg <= 0.0:
            return self._m_list[5], self._c_tup[5], self._I_tup[5]
        pl = self.tcp_mid_local if payload_local_m is None else np.asarray(payload_local_m, dtype=float)
        m0 = self.link_mass[5]
        c0 = self.link_com[5]
        m_new = float(m0 + payload_kg)
        c_new = (m0 * c0 + payload_kg * pl) / m_new
        d1 = c0 - c_new
        d2 = pl - c_new
        I_new = (self.link_inertia[5]
                 + m0 * (float(np.dot(d1, d1)) * self._identities[3] - np.outer(d1, d1))
                 + payload_kg * (float(np.dot(d2, d2)) * self._identities[3] - np.outer(d2, d2)))
        return (
            m_new,
            (float(c_new[0]), float(c_new[1]), float(c_new[2])),
            tuple(tuple(float(x) for x in r) for r in I_new),
        )

    def _rot_tuples(self, q) -> list:
        return [_rot_axis_angle_tuple(self._ax_idx[k], float(q[k]) * self._ax_sgn[k]) for k in range(6)]

    def rnea(
        self,
        q: np.ndarray,
        dq: np.ndarray,
        ddq: np.ndarray,
        *,
        payload_kg: float = 0.0,
        payload_local_m: Optional[np.ndarray] = None,
        ext_force_world: Optional[np.ndarray] = None,
        ext_moment_world: Optional[np.ndarray] = None,
        include_gravity: bool = True,
        include_rotor_inertia: bool = True,
    ) -> np.ndarray:
        """Exact Recursive Newton-Euler Algorithm returning joint torques tau [N*m] (6,)."""
        R_par = self._rot_tuples(q)
        m5, c5, I5 = self._link6_with_payload(payload_kg, payload_local_m)
        f_ext_6 = None
        n_ext_6 = None
        if ext_force_world is not None or ext_moment_world is not None:
            R6 = self._identities[3]
            for Rk in R_par:
                R6 = R6 @ np.array(Rk)
            R6T = R6.T
            fe = R6T @ (np.zeros(3) if ext_force_world is None else np.asarray(ext_force_world, dtype=float))
            ne = R6T @ (np.zeros(3) if ext_moment_world is None else np.asarray(ext_moment_world, dtype=float))
            pl = self.tcp_mid_local if payload_local_m is None else np.asarray(payload_local_m, dtype=float)
            f_ext_6 = (-float(fe[0]), -float(fe[1]), -float(fe[2]))
            ne_tot = -ne - np.cross(pl, fe)
            n_ext_6 = (float(ne_tot[0]), float(ne_tot[1]), float(ne_tot[2]))
        return self._rnea_fast(
            R_par, dq, ddq, m5, c5, I5, include_gravity, include_rotor_inertia, f_ext_6, n_ext_6
        )

    def gravity_torque(self, q: np.ndarray, payload_kg: float = 0.0,
                       payload_local_m: Optional[np.ndarray] = None) -> np.ndarray:
        R_par = self._rot_tuples(q)
        m5, c5, I5 = self._link6_with_payload(payload_kg, payload_local_m)
        z = (0.0, 0.0, 0.0, 0.0, 0.0, 0.0)
        return self._rnea_fast(R_par, z, z, m5, c5, I5, True, False)

    def mass_matrix(self, q: np.ndarray, payload_kg: float = 0.0,
                    payload_local_m: Optional[np.ndarray] = None,
                    include_rotor_inertia: bool = True) -> np.ndarray:
        R_par = self._rot_tuples(q)
        m5, c5, I5 = self._link6_with_payload(payload_kg, payload_local_m)
        M = np.zeros((6, 6), dtype=float)
        z = (0.0, 0.0, 0.0, 0.0, 0.0, 0.0)
        for j in range(6):
            ej = np.zeros(6)
            ej[j] = 1.0
            M[:, j] = self._rnea_fast(R_par, z, ej, m5, c5, I5, False, include_rotor_inertia)
        return 0.5 * (M + M.T)

    def coriolis_gravity(self, q: np.ndarray, dq: np.ndarray, payload_kg: float = 0.0,
                         payload_local_m: Optional[np.ndarray] = None) -> np.ndarray:
        R_par = self._rot_tuples(q)
        m5, c5, I5 = self._link6_with_payload(payload_kg, payload_local_m)
        z = (0.0, 0.0, 0.0, 0.0, 0.0, 0.0)
        return self._rnea_fast(R_par, dq, z, m5, c5, I5, True, False)

    def friction_torques(self, dq: np.ndarray) -> np.ndarray:
        return np.array([self.actuators[i].friction_torque_out(float(dq[i])) for i in range(6)], dtype=float)

    def forward_dynamics(self, q: np.ndarray, dq: np.ndarray, tau_em: np.ndarray,
                         payload_kg: float = 0.0, include_friction: bool = True) -> np.ndarray:
        R_par = self._rot_tuples(q)
        m5, c5, I5 = self._link6_with_payload(payload_kg, None)
        z = (0.0, 0.0, 0.0, 0.0, 0.0, 0.0)
        M = np.zeros((6, 6), dtype=float)
        for j in range(6):
            ej = np.zeros(6)
            ej[j] = 1.0
            M[:, j] = self._rnea_fast(R_par, z, ej, m5, c5, I5, False, True)
        M = 0.5 * (M + M.T)
        h = self._rnea_fast(R_par, dq, z, m5, c5, I5, True, False)
        if include_friction:
            h = h + self.friction_torques(dq)
        return np.linalg.solve(M, tau_em - h)

    # ==================== 3D FCL SELF-COLLISION & TABLE CHECK ====================

    def _ensure_fcl(self):
        if self._fcl_loaded:
            return
        if str(FCL_LIB_DIR) not in sys.path:
            sys.path.insert(0, str(FCL_LIB_DIR))
        import fcl
        import trimesh as tm

        self._fcl = fcl
        for k in range(7):
            p = self._mesh_dir / f"link_{k}.stl"
            if not p.exists():
                raise FileNotFoundError(f"Missing link collision mesh: {p}")
            mesh = tm.load(str(p), force="mesh")
            # Scale vertices from mm to meters
            mesh.apply_scale(1e-3)
            self._link_meshes[k] = mesh
            bvh = fcl.BVHModel()
            bvh.beginModel(len(mesh.vertices), len(mesh.faces))
            bvh.addSubModel(mesh.vertices, mesh.faces)
            bvh.endModel()
            self._fcl_geoms[k] = bvh
        self._fcl_loaded = True

    def check_collision(
        self,
        q: np.ndarray,
        table_z_m: float = 0.005,
        skip_adjacent: bool = True,
    ) -> Tuple[bool, List[str], float]:
        """Check non-adjacent 3D self-collision + table clearance (links 2..6 vs Z <= table_z_m).

        Returns: (in_collision, hit_descriptions, min_z_links2to6_m)
        """
        self._ensure_fcl()
        fcl = self._fcl
        Ts = self.fk_all(q)
        objs = {}
        min_z = 1e9
        hits: List[str] = []

        for k in range(7):
            T = Ts[k]
            tf = fcl.Transform(T[:3, :3], T[:3, 3])
            objs[k] = fcl.CollisionObject(self._fcl_geoms[k], tf)
            if k >= 2:
                # Exact vertex minimum Z in world frame
                v_world_z = self._link_meshes[k].vertices @ T[2, :3] + T[2, 3]
                z_lo = float(v_world_z.min())
                if z_lo < min_z:
                    min_z = z_lo
                if z_lo < table_z_m:
                    hits.append(f"Link{k}_vs_Table(z={z_lo*1000:.1f}mm)")

        req = fcl.CollisionRequest(num_max_contacts=1, enable_contact=False)
        for i in range(7):
            for j in range(i + (2 if skip_adjacent else 1), 7):
                res = fcl.CollisionResult()
                if fcl.collide(objs[i], objs[j], req, res) > 0:
                    hits.append(f"Link{i}_vs_Link{j}")

        return (len(hits) > 0), hits, min_z
