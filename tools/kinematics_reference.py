"""Independent double-precision homogeneous-matrix reference for SRA_ver1.4 (Arm-R9F).

Python standard library only; no C constants or quaternion code reused.
Generates tests/vectors/mechanical_baseline.{json,h} and tests/vectors/home_track_v1.bin.
"""
import json
import math
from pathlib import Path
import struct
import zlib

ROOT = Path(__file__).resolve().parents[1]

# Exact SRA_ver1.4 kinematic chain (mm, unit axis vectors)
SRA_V14_OFFSETS_MM = [
    (0.0, 0.0, 0.0),
    (0.0, 0.0, 236.907),
    (0.0, -35.0, 330.0),
    (0.0, 0.0, 0.0),
    (0.0, 0.0, 251.0),
    (0.0, -131.0, 0.0),
]
SRA_V14_AXES = [
    (0.0, 0.0, 1.0),
    (0.0, 1.0, 0.0),
    (0.0, 1.0, 0.0),
    (0.0, 0.0, 1.0),
    (0.0, 1.0, 0.0),
    (0.0, 0.0, 1.0),
]
SRA_V14_TOOL_LENGTH_MM = 176.0
SRA_V14_TOOL_OFFSET_MM = (-80.322, -40.602, 146.000)

SRA_V14_POSES_DEG = {
    "STOW": [0.0, 5.0, 160.0, 0.0, -75.0, 0.0],
    "HOME": [0.0, 35.0, 75.0, 0.0, -20.0, 0.0],
    "SAFE_UNFOLD": [0.0, 55.0, 50.0, 0.0, -15.0, 0.0],
    "CAKE_APPROACH": [0.0, 65.0, 35.0, 0.0, -10.0, 0.0],
    "INIT_PRONE": [0.0, 100.5, 12.0, 0.0, -22.5, 0.0],
    "ZERO": [0.0, 0.0, 0.0, 0.0, 0.0, 0.0],
}


def multiply(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(4)) for j in range(4)] for i in range(4)]


def identity():
    return [[float(i == j) for j in range(4)] for i in range(4)]


def rotation(axis, angle):
    x, y, z = axis
    c = math.cos(angle)
    s = math.sin(angle)
    d = 1.0 - c
    return [
        [c + x * x * d, x * y * d - z * s, x * z * d + y * s, 0.0],
        [y * x * d + z * s, c + y * y * d, y * z * d - x * s, 0.0],
        [z * x * d - y * s, z * y * d + x * s, c + z * z * d, 0.0],
        [0.0, 0.0, 0.0, 1.0],
    ]


def quaternion(m):
    scores = [
        1 + m[0][0] + m[1][1] + m[2][2],
        1 + m[0][0] - m[1][1] - m[2][2],
        1 - m[0][0] + m[1][1] - m[2][2],
        1 - m[0][0] - m[1][1] + m[2][2],
    ]
    k = max(range(4), key=lambda i: scores[i])
    q = [0.0] * 4
    q[k] = math.sqrt(max(0.0, scores[k])) / 2.0
    den = 4.0 * q[k]
    if k == 0:
        q[1:] = [(m[2][1] - m[1][2]) / den, (m[0][2] - m[2][0]) / den, (m[1][0] - m[0][1]) / den]
    elif k == 1:
        q[0] = (m[2][1] - m[1][2]) / den
        q[2] = (m[0][1] + m[1][0]) / den
        q[3] = (m[0][2] + m[2][0]) / den
    elif k == 2:
        q[0] = (m[0][2] - m[2][0]) / den
        q[1] = (m[0][1] + m[1][0]) / den
        q[3] = (m[1][2] + m[2][1]) / den
    else:
        q[0] = (m[1][0] - m[0][1]) / den
        q[1] = (m[0][2] + m[2][0]) / den
        q[2] = (m[1][2] + m[2][1]) / den
    return q if q[0] >= 0 else [-v for v in q]


def solve(degrees):
    m = identity()
    origins = []
    world_axes = []
    joint_quaternions = []
    for t, axis, q in zip(SRA_V14_OFFSETS_MM, SRA_V14_AXES, degrees):
        shift = identity()
        for i in range(3):
            shift[i][3] = t[i]
        m = multiply(m, shift)
        origins.append([m[i][3] for i in range(3)])
        world_axes.append([sum(m[i][j] * axis[j] for j in range(3)) for i in range(3)])
        m = multiply(m, rotation(axis, math.radians(q)))
        joint_quaternions.append(quaternion(m))
    tx, ty, tz = SRA_V14_TOOL_OFFSET_MM
    tcp = [m[i][3] + m[i][0] * tx + m[i][1] * ty + m[i][2] * tz for i in range(3)]
    return dict(
        q_rad=[math.radians(q) for q in degrees],
        joint_origins_mm=origins,
        joint_axes=world_axes,
        joint_quaternions=joint_quaternions,
        tcp_mm=tcp,
        tcp_quaternion=quaternion(m),
    )


def model_id():
    values = [6]
    for off, ax in zip(SRA_V14_OFFSETS_MM, SRA_V14_AXES):
        values.extend(round(v * 1000) for v in off)
        values.extend(round(v * 1000000) for v in ax)
    values.append(round(SRA_V14_TOOL_LENGTH_MM * 1000))
    return zlib.crc32(struct.pack("<" + "i" * len(values), *values)) & 0xFFFFFFFF


def initializer(value):
    if isinstance(value, list):
        return "{" + ",".join(initializer(x) for x in value) + "}"
    s = format(value, ".12g")
    if "." not in s and "e" not in s:
        s += ".0"
    return s + "f"


def main():
    vectors = {name: solve(q) for name, q in SRA_V14_POSES_DEG.items()}
    out = ROOT / "tests/vectors"
    out.mkdir(parents=True, exist_ok=True)
    mid = model_id()
    payload = {
        "mechanical_sha": "SRA_ver1.4-Arm-R9F-2026-12-25",
        "model_id_hex": f"{mid:08x}",
        "units": "mm/rad",
        "poses": vectors,
    }
    (out / "mechanical_baseline.json").write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
    keys = ["q_rad", "joint_origins_mm", "joint_axes", "joint_quaternions", "tcp_mm", "tcp_quaternion"]
    header = "#ifndef __MECHANICAL_BASELINE_H\n#define __MECHANICAL_BASELINE_H\n"
    header += "typedef struct { float q[6],origins[6][3],axes[6][3],rotations[6][4],tcp[3],quat[4]; } BaselineVector;\n"
    header += "static const BaselineVector baseline_vectors[] = {\n"
    header += ",\n".join("{" + ",".join(initializer(v[k]) for k in keys) + "}" for v in vectors.values())
    header += "\n};\n#endif\n"
    (out / "mechanical_baseline.h").write_text(header, encoding="utf-8")

    # Regenerate golden 8-sample home track fixture matching SRA_ver1.4 HOME & model_id
    home_cdeg = tuple(int(round(v * 100)) for v in SRA_V14_POSES_DEG["HOME"])
    track_payload = b"".join(struct.pack("<6h", *home_cdeg) for _ in range(8))
    pcrc = zlib.crc32(track_payload) & 0xFFFFFFFF
    hdr_wo_crc = struct.pack("<4sHHBBH6I", b"A6TR", 1, 40, 6, 1, 0, 20000, 8, mid, len(track_payload), pcrc, 0)
    hcrc = zlib.crc32(hdr_wo_crc) & 0xFFFFFFFF
    (out / "home_track_v1.bin").write_bytes(hdr_wo_crc + struct.pack("<I", hcrc) + track_payload)

    for name, v in vectors.items():
        print(f"{name:14s} TCP mm: {', '.join(f'{x:.3f}' for x in v['tcp_mm'])}")
    print(f"SRA_ver1.4 model_id = 0x{mid:08X}")


if __name__ == "__main__":
    main()
