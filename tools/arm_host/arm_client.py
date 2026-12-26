"""Host control & fixed-program development SDK for Arm-R9F (SRA_ver1.4).

Talks directly to the ESP32-S3 HTTP/JSON API (default AP http://192.168.4.1 or router STA IP)
using password header `X-OTA-Password`, with local SRA_ver1.4 kinematics, 3D FCL collision,
table-clearance, and static torque pre-checks before sending motion commands to hardware.
"""
from __future__ import annotations

import json
import math
from pathlib import Path
import struct
import sys
import time
from typing import Any, Dict, List, Optional, Sequence, Tuple
import urllib.error
import urllib.request
import zlib

import numpy as np
from scipy.spatial.transform import Rotation

REPO_ROOT = Path(__file__).resolve().parents[2]
if str(REPO_ROOT / "tools") not in sys.path:
    sys.path.insert(0, str(REPO_ROOT / "tools"))

from arm_sim.arm_v14 import ArmV14Model  # noqa: E402

NAMED_POSES_DEG: Dict[str, List[float]] = {
    "INIT_PRONE": [0.0, 100.5, 12.0, 0.0, -22.5, 0.0],
    "HOME_READY": [0.0, 35.0, 75.0, 0.0, -20.0, 0.0],
    "WORK_FRONT": [0.0, 55.0, 50.0, 0.0, -15.0, 0.0],
    "CAKE_APPROACH": [0.0, 65.0, 35.0, 0.0, -10.0, 0.0],
    "STOW_FOLDED": [0.0, 5.0, 155.0, 0.0, -70.0, 0.0],
}

SOFT_LIMITS_DEG: List[Tuple[float, float]] = [
    (-167.0, 167.0),
    (-92.0, 105.0),
    (-147.0, 157.0),
    (-172.0, 172.0),
    (-122.0, 122.0),
    (-177.0, 177.0),
]

SRA_V14_GEOMETRY = [
    (0.0, 0.0, 0.0, 0.0, 0.0, 1.0),
    (0.0, 0.0, 236.907, 0.0, 1.0, 0.0),
    (0.0, -35.0, 330.0, 0.0, 1.0, 0.0),
    (0.0, 0.0, 0.0, 0.0, 0.0, 1.0),
    (0.0, 0.0, 251.0, 0.0, 1.0, 0.0),
    (0.0, -131.0, 0.0, 0.0, 0.0, 1.0),
]
SRA_V14_TOOL_LENGTH_MM = 176.0


def compute_sra_v14_model_id() -> int:
    values = [6]
    for joint in SRA_V14_GEOMETRY:
        values.extend(round(v * (1000 if i < 3 else 1000000)) for i, v in enumerate(joint))
    values.append(round(SRA_V14_TOOL_LENGTH_MM * 1000))
    return zlib.crc32(struct.pack("<" + "i" * len(values), *values)) & 0xFFFFFFFF


class ArmSafetyError(ValueError):
    """Raised when a commanded pose/trajectory violates joint, collision, table, or torque limits."""


class ArmClient:
    """High-level Python client for Arm-R9F (SRA_ver1.4) over Wi-Fi HTTP/JSON."""

    def __init__(
        self,
        base_url: str = "http://192.168.4.1",
        password: str = "its_lqa6",
        *,
        timeout_s: float = 5.0,
        payload_kg: float = 0.0,
        dry_run: bool = False,
        enable_fcl: bool = True,
    ):
        self.base_url = base_url.rstrip("/")
        self.password = password
        self.timeout_s = timeout_s
        self.payload_kg = float(payload_kg)
        self.dry_run = dry_run
        self.enable_fcl = enable_fcl
        self.model = ArmV14Model()
        self._sim_joints_deg = list(NAMED_POSES_DEG["INIT_PRONE"])

    # -------------------- Low-level HTTP helpers --------------------

    def _request(self, method: str, path: str, body: Optional[dict] = None) -> dict:
        if self.dry_run:
            return {"ok": True, "dryRun": True, "method": method, "path": path, "body": body}
        url = self.base_url + path
        data = json.dumps(body).encode("utf-8") if body is not None else None
        headers = {"X-OTA-Password": self.password}
        if data is not None:
            headers["Content-Type"] = "application/json"
        req = urllib.request.Request(url, data=data, headers=headers, method=method)
        try:
            with urllib.request.urlopen(req, timeout=self.timeout_s) as resp:
                return json.loads(resp.read().decode("utf-8"))
        except urllib.error.HTTPError as exc:
            detail = exc.read().decode("utf-8", errors="replace")
            raise RuntimeError(f"HTTP {exc.code} {method} {path}: {detail}") from exc

    # -------------------- Safety Pre-Check Engine --------------------

    def validate_pose_deg(
        self,
        joints_deg: Sequence[float],
        *,
        check_collision: bool = True,
        torque_margin: float = 0.95,
    ) -> Dict[str, Any]:
        """Validate soft limits, coupled table guard, 3D FCL collision, and continuous torque limits."""
        if len(joints_deg) != 6:
            raise ArmSafetyError(f"Expected 6 joint angles, got {len(joints_deg)}")
        qd = [float(x) for x in joints_deg]
        for i, (val, (lo, hi)) in enumerate(zip(qd, SOFT_LIMITS_DEG)):
            if not math.isfinite(val) or val < lo or val > hi:
                raise ArmSafetyError(f"soft_limit: J{i+1}={val:.2f} deg outside [{lo}, {hi}]")
        if qd[1] > 70.0 and (qd[1] + qd[2]) > 115.0:
            raise ArmSafetyError(f"table_guard: q2+q3={qd[1]+qd[2]:.2f} deg > 115.0 deg")
        if qd[1] < -55.0 and (qd[1] + qd[2]) < -115.0:
            raise ArmSafetyError(f"table_guard: q2+q3={qd[1]+qd[2]:.2f} deg < -115.0 deg")

        qr = np.radians(qd)
        tau_g = self.model.gravity_torque(qr, payload_kg=self.payload_kg)
        for i in range(6):
            limit = self.model.tau_cont[i] * torque_margin
            if abs(float(tau_g[i])) > limit:
                raise ArmSafetyError(
                    f"torque_limit: J{i+1} static gravity {tau_g[i]:.2f} N*m exceeds {limit:.2f} N*m"
                )

        min_z_mm = None
        if check_collision and self.enable_fcl:
            try:
                in_col, hits, min_z_m = self.model.check_collision(qr, table_z_m=0.008)
                min_z_mm = round(min_z_m * 1000.0, 1)
                if in_col:
                    raise ArmSafetyError(f"collision: {', '.join(hits)}")
            except FileNotFoundError:
                pass  # Allow running on hosts without local STL collision meshes

        T = self.model.fk_tcp(qr)
        return {
            "jointsDeg": [round(x, 2) for x in qd],
            "tcpMm": [round(float(x) * 1000.0, 1) for x in T[:3, 3]],
            "gravityTorqueNm": [round(float(x), 3) for x in tau_g],
            "minZMm": min_z_mm,
        }

    # -------------------- Core Robot Commands --------------------

    def get_status(self) -> dict:
        return self._request("GET", "/status")

    def get_state(self) -> dict:
        if self.dry_run:
            qr = np.radians(self._sim_joints_deg)
            T = self.model.fk_tcp(qr)
            tau_g = self.model.gravity_torque(qr, payload_kg=self.payload_kg)
            return {
                "model": "SRA_ver1.4",
                "board": "Arm-R9F",
                "dryRun": True,
                "stmLink": True,
                "canExecute": True,
                "stmState": 0,
                "jointsValid": True,
                "jointsDeg": [round(x, 2) for x in self._sim_joints_deg],
                "gravityTorqueNm": [round(float(x), 3) for x in tau_g],
                "tcp": {
                    "xMm": round(float(T[0, 3]) * 1000.0, 1),
                    "yMm": round(float(T[1, 3]) * 1000.0, 1),
                    "zMm": round(float(T[2, 3]) * 1000.0, 1),
                },
                "initProneDeg": NAMED_POSES_DEG["INIT_PRONE"],
            }
        return self._request("GET", "/robot/state")

    def wait_until_idle(self, timeout_s: float = 20.0, poll_s: float = 0.15) -> dict:
        if self.dry_run:
            return self.get_state()
        deadline = time.monotonic() + timeout_s
        while time.monotonic() < deadline:
            st = self.get_state()
            # MotionProgramState: 3 = PLAYING, 4 = TEACHING, 7 = FAULT
            state = st.get("stmState", 0)
            if state == 7:
                raise RuntimeError(f"STM32 entered FAULT state: {st}")
            if state not in (3, 4):
                return st
            time.sleep(poll_s)
        raise TimeoutError(f"Robot did not finish motion within {timeout_s:.1f}s")

    def return_to_init(self, *, wait: bool = True, timeout_s: float = 20.0) -> dict:
        """Command smooth quintic return to forward flat prone initial pose (往前趴平)."""
        resp = self._request("POST", "/robot/return-init", {})
        if self.dry_run:
            self._sim_joints_deg = list(NAMED_POSES_DEG["INIT_PRONE"])
            return {**resp, "targetDeg": NAMED_POSES_DEG["INIT_PRONE"]}
        if wait:
            self.wait_until_idle(timeout_s=timeout_s)
        return resp

    def move_joints(
        self,
        joints_deg: Sequence[float],
        *,
        speed_pct: int = 50,
        check_collision: bool = True,
        wait: bool = True,
        timeout_s: float = 20.0,
    ) -> dict:
        """Pre-check and smoothly move all 6 joints to target angles (deg)."""
        speed = max(10, min(100, int(speed_pct)))
        check = self.validate_pose_deg(joints_deg, check_collision=check_collision)
        resp = self._request(
            "POST", "/robot/move-joints", {"jointsDeg": check["jointsDeg"], "speedPct": speed}
        )
        if self.dry_run:
            self._sim_joints_deg = list(check["jointsDeg"])
            return {**resp, "check": check}
        if wait:
            self.wait_until_idle(timeout_s=timeout_s)
        return {**resp, "check": check}

    def move_named(self, name: str, *, speed_pct: int = 50, wait: bool = True) -> dict:
        key = name.upper()
        if key not in NAMED_POSES_DEG:
            raise ValueError(f"Unknown pose '{name}'; available: {sorted(NAMED_POSES_DEG)}")
        if key == "INIT_PRONE":
            return self.return_to_init(wait=wait)
        return self.move_joints(NAMED_POSES_DEG[key], speed_pct=speed_pct, wait=wait)

    def plan_cartesian(
        self,
        pos_mm: Sequence[float],
        euler_xyz_deg: Optional[Sequence[float]] = None,
        *,
        seed_deg: Optional[Sequence[float]] = None,
        check_collision: bool = True,
    ) -> Dict[str, Any]:
        """Solve 6-DOF IK + safety/FCL/torque validation without moving hardware."""
        if seed_deg is None:
            st = self.get_state()
            seed_deg = st.get("jointsDeg") or NAMED_POSES_DEG["HOME_READY"]
        q_min = np.radians([lo for lo, _ in SOFT_LIMITS_DEG])
        q_max = np.radians([hi for _, hi in SOFT_LIMITS_DEG])
        target_pos_m = np.asarray(pos_mm, dtype=float) * 1e-3
        target_rot = (
            Rotation.from_euler("xyz", euler_xyz_deg, degrees=True).as_matrix()
            if euler_xyz_deg is not None
            else None
        )
        q_sol, ok, pos_err_m, rot_err_rad = self.model.ik(
            target_pos_m, target_rot=target_rot, q_init=np.radians(seed_deg), q_min=q_min, q_max=q_max
        )
        if not ok:
            raise ArmSafetyError(
                f"ik_failed: pos_err={pos_err_m*1000:.2f} mm, rot_err={math.degrees(rot_err_rad):.2f} deg"
            )
        check = self.validate_pose_deg(np.degrees(q_sol), check_collision=check_collision)
        check["ikPosErrMm"] = round(pos_err_m * 1000.0, 3)
        check["ikRotErrDeg"] = round(math.degrees(rot_err_rad), 3)
        return check

    def move_cartesian(
        self,
        pos_mm: Sequence[float],
        euler_xyz_deg: Optional[Sequence[float]] = None,
        *,
        speed_pct: int = 40,
        check_collision: bool = True,
        wait: bool = True,
    ) -> dict:
        plan = self.plan_cartesian(pos_mm, euler_xyz_deg=euler_xyz_deg, check_collision=check_collision)
        return self.move_joints(
            plan["jointsDeg"], speed_pct=speed_pct, check_collision=check_collision, wait=wait
        )

    def stop(self) -> dict:
        return self._request("POST", "/robot/stop", {})


class ActionProgram:
    """Declarative builder for fixed-action robot scripts & offline A6TR trajectory export."""

    def __init__(self, name: str):
        self.name = name
        self.steps: List[Dict[str, Any]] = []

    def move_named(self, pose_name: str, speed_pct: int = 50) -> "ActionProgram":
        self.steps.append({"type": "named", "pose": pose_name.upper(), "speed_pct": speed_pct})
        return self

    def move_joints(self, joints_deg: Sequence[float], speed_pct: int = 50) -> "ActionProgram":
        self.steps.append({"type": "joints", "joints_deg": list(joints_deg), "speed_pct": speed_pct})
        return self

    def move_cartesian(
        self, pos_mm: Sequence[float], euler_xyz_deg: Optional[Sequence[float]] = None, speed_pct: int = 40
    ) -> "ActionProgram":
        self.steps.append(
            {"type": "cartesian", "pos_mm": list(pos_mm), "euler_xyz_deg": euler_xyz_deg, "speed_pct": speed_pct}
        )
        return self

    def dwell(self, seconds: float) -> "ActionProgram":
        self.steps.append({"type": "dwell", "seconds": float(seconds)})
        return self

    def return_to_init(self) -> "ActionProgram":
        self.steps.append({"type": "return_init"})
        return self

    def run(self, client: ArmClient, *, return_init_on_error: bool = False) -> List[dict]:
        """Execute the scripted action program step-by-step on ArmClient."""
        results: List[dict] = []
        try:
            for step in self.steps:
                kind = step["type"]
                if kind == "named":
                    results.append(client.move_named(step["pose"], speed_pct=step["speed_pct"]))
                elif kind == "joints":
                    results.append(client.move_joints(step["joints_deg"], speed_pct=step["speed_pct"]))
                elif kind == "cartesian":
                    results.append(
                        client.move_cartesian(
                            step["pos_mm"], euler_xyz_deg=step["euler_xyz_deg"], speed_pct=step["speed_pct"]
                        )
                    )
                elif kind == "dwell":
                    if not client.dry_run:
                        time.sleep(step["seconds"])
                    results.append({"ok": True, "dwell_s": step["seconds"]})
                elif kind == "return_init":
                    results.append(client.return_to_init())
        except Exception:
            if return_init_on_error:
                try:
                    client.return_to_init()
                except Exception:
                    client.stop()
            raise
        return results

    def export_a6tr(
        self,
        output_path: Path,
        *,
        period_us: int = 20000,
        min_segment_s: float = 0.8,
        speed_scale: float = 0.85,
    ) -> Path:
        """Bake joint-space waypoints into an offline A6TR v1 binary honoring SRA_ver1.4 dynamic limits."""
        waypoints: List[np.ndarray] = []
        for step in self.steps:
            if step["type"] == "named":
                waypoints.append(np.array(NAMED_POSES_DEG[step["pose"]], dtype=float))
            elif step["type"] == "joints":
                waypoints.append(np.array(step["joints_deg"], dtype=float))
            elif step["type"] == "return_init":
                waypoints.append(np.array(NAMED_POSES_DEG["INIT_PRONE"], dtype=float))
        if len(waypoints) < 2:
            raise ValueError("ActionProgram needs at least 2 joint waypoints to export A6TR")
        v_lim = np.array([2.20, 1.80, 2.50, 4.00, 4.00, 5.00]) * float(speed_scale)
        a_lim = np.array([4.58, 2.45, 8.00, 15.00, 15.00, 20.00]) * float(speed_scale)
        dt = period_us / 1e6
        rows: List[Tuple[int, ...]] = []
        for seg_i in range(len(waypoints) - 1):
            q0, q1 = waypoints[seg_i], waypoints[seg_i + 1]
            dq_rad = np.abs(np.radians(q1 - q0))
            t_seg = max(
                float(min_segment_s),
                float(np.max(1.875 * dq_rad / v_lim)),
                float(np.max(np.sqrt(5.7735027 * dq_rad / a_lim))),
            )
            n_seg = max(2, int(math.ceil(t_seg / dt)))
            start_k = 0 if seg_i == 0 else 1
            for k in range(start_k, n_seg + 1):
                u = k / n_seg
                s = u ** 3 * (10.0 + u * (-15.0 + 6.0 * u))
                q = q0 + s * (q1 - q0)
                rows.append(tuple(int(round(v * 100.0)) for v in q))
        payload = b"".join(struct.pack("<6h", *row) for row in rows)
        pcrc = zlib.crc32(payload) & 0xFFFFFFFF
        hdr_wo_crc = struct.pack(
            "<4sHHBBH6I",
            b"A6TR",
            1,
            40,
            6,
            1,
            0,
            period_us,
            len(rows),
            compute_sra_v14_model_id(),
            len(payload),
            pcrc,
            0,
        )
        hcrc = zlib.crc32(hdr_wo_crc) & 0xFFFFFFFF
        data = hdr_wo_crc + struct.pack("<I", hcrc) + payload
        output_path = Path(output_path)
        output_path.write_bytes(data)
        return output_path
