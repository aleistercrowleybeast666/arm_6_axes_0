"""Losslessly index the seven local binary STL links for offline WebGL.

Both clients load the resulting script from their own local origin. No filesystem
bridge, internet, STL parser dependency or extra Android permission is needed.
"""
from __future__ import annotations

import argparse
from base64 import b64encode
import json
import math
from pathlib import Path
import struct

MESHES = Path(__file__).resolve().parents[2] / "3D_model" / "arm_r9f"


def mesh_data(path: Path) -> dict:
    data = path.read_bytes()
    count, = struct.unpack_from("<I", data, 80)
    if not count or len(data) != 84 + 50 * count:
        raise ValueError(f"Malformed binary STL {path}")
    points = bytearray()
    triangles = bytearray()
    indices = {}
    for i in range(count):
        offset = 84 + i * 50 + 12
        for j in range(offset, offset + 36, 12):
            point = data[j:j+12]
            if point not in indices:
                if not all(math.isfinite(x) and abs(x) < 1000 for x in struct.unpack("<3f", point)):
                    raise ValueError(f"Unexpected link coordinates in {path}")
                indices[point] = len(indices)
                points += point
            triangles += struct.pack("<H", indices[point])
    return {"vertices": b64encode(points).decode("ascii"),
            "indices": b64encode(triangles).decode("ascii")}


def build_mesh() -> bytes:
    meshes = [mesh_data(MESHES / f"link_{i}.stl") for i in range(7)]
    return ("'use strict';\nwindow.ArmMesh=" + json.dumps(meshes, separators=(",", ":")) + ";\n").encode("ascii")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    blob = build_mesh()
    if args.check:
        if args.output.read_bytes() != blob:
            raise ValueError("Packaged model differs from the repository STL files")
    else:
        args.output.write_bytes(blob)
