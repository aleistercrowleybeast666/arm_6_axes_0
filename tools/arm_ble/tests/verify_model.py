"""Read-only engineering check. Never connects to a robot or edits the simulation inputs."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import sys

import numpy as np

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "tools"))
from arm_host.arm_client import NAMED_POSES_DEG, SOFT_LIMITS_DEG, compute_sra_v14_model_id
from arm_sim.arm_v14 import ArmV14Model, DEFAULT_MESH_DIR, MODEL_JSON_PATH


def fingerprint(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def workspace_ok(angles: np.ndarray) -> bool:
    if not all(lo <= q <= hi for q, (lo, hi) in zip(angles, SOFT_LIMITS_DEG)):
        return False
    q2, q3 = angles[1:3]
    return not ((q2 > 70 and q2 + q3 > 115) or (q2 < -55 and q2 + q3 < -115))


def inspect_path(model: ArmV14Model, pose: str) -> dict:
    start = np.asarray(NAMED_POSES_DEG[pose])
    end = np.asarray(NAMED_POSES_DEG["INIT_PRONE"])
    blocked, collisions, heights, peak = [], [], [], np.zeros(6)
    for i in range(101):
        u = i / 100
        q_deg = start + (end - start) * (u ** 3 * (10 + u * (-15 + 6 * u)))
        q = np.radians(q_deg)
        if not workspace_ok(q_deg):
            blocked.append(i)
        hit, contacts, min_z = model.check_collision(q, table_z_m=0.008)
        if hit:
            collisions.append([i, contacts])
        heights.append(min_z * 1000)
        peak = np.maximum(peak, np.abs(model.gravity_torque(q, payload_kg=0.0)))
    return dict(start=pose, end="INIT_PRONE", samples=101, limit_or_table_guard_indices=blocked,
                fcl_hits=len(collisions), first_fcl_hit=collisions[:1],
                min_link_2_to_6_z_mm=round(min(heights), 3), max_abs_static_gravity_nm=peak.round(4).tolist())


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mesh-dir", type=Path, default=DEFAULT_MESH_DIR)
    parser.add_argument("--bench-dir", type=Path)
    parser.add_argument("--with-bench", action="store_true", help="Also require the historical single-motor samples")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    paths = [args.mesh_dir / f"link_{i}.stl" for i in range(7)]
    if not all(p.is_file() for p in paths):
        parser.error("Seven SRA 1.4 meshes required. Supply --mesh-dir containing link_0.stl to link_6.stl.")
    model = ArmV14Model(mesh_dir=args.mesh_dir)
    results = dict(model_id=f"{compute_sra_v14_model_id():08x}",
                   scope="Offline simulation only. Static, zero extra payload. No adjacent links, wiring or fixtures.",
                   mesh_table_threshold_mm=8, sha256={p.name: fingerprint(p) for p in [MODEL_JSON_PATH, *paths]},
                   paths=[inspect_path(model, p) for p in ("HOME_READY", "WORK_FRONT", "CAKE_APPROACH", "STOW_FOLDED")])
    if args.with_bench or args.bench_dir:
        from arm_sim import validate_motors as bench
        if args.bench_dir:
            bench.BENCH_CSV_DIR = args.bench_dir
        for stem in ("s3_04_mcu_pi_22_900", "s4_02_native_pd_045_025_30", "s4_05_casc_pkp28_180"):
            path = bench.BENCH_CSV_DIR / (stem + ".csv")
            results["sha256"][path.name] = fingerprint(path)
        results["sha256"]["TN.csv"] = fingerprint(bench.TN_CSV_PATH)
        results["unitree_bench_r2_and_rmse"] = bench.verify_unitree_against_bench()
        results["cybergear_model_only"] = bench.verify_cybergear_model()
        if len(results["unitree_bench_r2_and_rmse"]) != 3:
            raise ValueError("Expected all three single-motor benchmark runs.")
    report = json.dumps(results, indent=2, ensure_ascii=False, allow_nan=False)
    if args.output:
        args.output.write_text(report + "\n", encoding="utf-8")
    print(report)
    if results["model_id"] != "4425ba64" or any(
        p["fcl_hits"] or p["limit_or_table_guard_indices"] for p in results["paths"][:3]
    ) or not results["paths"][3]["limit_or_table_guard_indices"]:
        raise SystemExit("Path regression detected. Inspect each model and any affected motion before proceeding.")


if __name__ == "__main__":
    main()
