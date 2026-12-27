"""Assemble local Arm-R9F engineering builds. No device access, signing, or uploads."""
from __future__ import annotations

import argparse
import csv
from datetime import date
import hashlib
import json
from pathlib import Path, PurePosixPath
import shutil
import struct
from zipfile import ZIP_DEFLATED, ZipFile
from build_mesh import build_mesh

SOURCE = Path(__file__).resolve().parent
ROOT = SOURCE.parents[1]
DIST = ROOT / "build" / "arm-ble"
ESP = ROOT / "build" / "wireless-g4"
STM = ROOT / "build" / "consumer-g474"
DESKTOP = DIST / "windows" / "LinqiaoArmBLE-win-x64.zip"
MOBILE = DIST / "android" / "LinqiaoArmBLE-android.apk"


def require(ok: bool, detail: str) -> None:
    if not ok:
        raise ValueError(detail)


def digest(path: Path) -> str:
    with path.open("rb") as f:
        sha = hashlib.sha256()
        for block in iter(lambda: f.read(1024 * 1024), b""):
            sha.update(block)
        return sha.hexdigest()


def check_archive(archive: ZipFile) -> None:
    names = archive.namelist()
    require(len(names) == len(set(names)) and archive.testzip() is None, "ZIP integrity failed")
    for name in names:
        rel = PurePosixPath(name)
        require(not rel.is_absolute() and ".." not in rel.parts and "\\" not in name and ":" not in name,
                f"Non-portable member {name}")
        require(rel.suffix.lower() not in {".jks", ".key", ".pem", ".keystore", ".pfx"}, name)


def check_clients() -> None:
    with ZipFile(DESKTOP) as win, ZipFile(MOBILE) as apk:
        check_archive(win)
        check_archive(apk)
        prefix = "LinqiaoArmBLE/resources/app/"
        require("LinqiaoArmBLE/LinqiaoArmBLE.exe" in win.namelist(), "Missing executable")
        require("LinqiaoArmBLE/LICENSE" in win.namelist(), "Missing runtime license")
        require("LinqiaoArmBLE/resources/app.asar" not in win.namelist(), "Unexpected app.asar")
        require("classes.dex" in apk.namelist() and "AndroidManifest.xml" in apk.namelist(), "Incomplete APK")
        require(win.read(prefix + "web/mesh.js") == apk.read("assets/web/mesh.js") == build_mesh(), "Stale CAD model")
        for path in (SOURCE / "web").glob("*"):
            key = "web/" + path.name
            require(win.read(prefix + key) == apk.read("assets/" + key) == path.read_bytes(), f"Stale asset {key}")
        for path in (SOURCE / "desktop").glob("*"):
            require(win.read(prefix + path.name) == path.read_bytes(), f"Stale desktop source {path.name}")


def check_firmware(with_velocity: bool = False) -> dict[str, bytes]:
    images = {}
    stm_images = [
        ("consumer_g474_bootloader.bin", "boot", 0x08000000, 0x8000),
        ("consumer_g474_no_j3.bin", "monitor", 0x08008000, 0x38000),
        ("consumer_g474.bin", "motion-test-only", 0x08008000, 0x38000),
    ]
    if with_velocity:
        stm_images.append(("consumer_g474_velocity.bin", "velocity-experiment-only", 0x08008000, 0x38000))
    for name, folder, address, capacity in stm_images:
        data = (STM / name).read_bytes()
        require(512 <= len(data) <= capacity, f"Invalid image length for {name}")
        stack, reset = struct.unpack_from("<II", data)
        require(0x20000000 < stack <= 0x20020000 and stack % 8 == 0, f"Invalid initial SP for {name}")
        require(reset & 1 and address <= (reset & ~1) < address + len(data), f"Invalid reset vector for {name}")
        images[f"stm32/{folder}/{name}"] = data
    require(len(set(images.values())) == len(stm_images), "Duplicate STM32 images")
    spec = json.loads((ESP / "flasher_args.json").read_text(encoding="utf-8"))
    require(spec["extra_esptool_args"]["chip"] == "esp32s3" and spec["flash_settings"]["flash_size"] == "8MB",
            "Unexpected ESP target")
    limits = {0: ("bootloader/bootloader.bin", 0x8000), 0x8000: ("partition_table/partition-table.bin", 0x1000),
              0x15000: ("ota_data_initial.bin", 0x2000), 0x20000: ("linqiao_wireless.bin", 0x280000)}
    require({int(off, 16): p for off, p in spec["flash_files"].items()} == {k: v[0] for k, v in limits.items()},
            "ESP flash map differs from delivery guide")
    for offset, (name, limit) in limits.items():
        data = (ESP / name).read_bytes()
        require(0 < len(data) <= limit, f"Unexpected size for {name}")
        if offset in (0, 0x20000):
            require(data[0] == 0xE9 and struct.unpack_from("<H", data, 12)[0] == 9, f"Not an ESP32-S3 image: {name}")
        images["esp32s3/" + name] = data
    return images


def write_firmware(destination: Path, images: dict[str, bytes]) -> None:
    pending = destination.with_suffix(".partial.zip")
    with ZipFile(pending, "w", compression=ZIP_DEFLATED) as archive:
        for name, data in images.items():
            archive.writestr(name, data)
        archive.write(SOURCE / "DELIVERY.md", "README_先读.md")
        archive.writestr("SHA256SUMS.txt", "".join(
            f"{hashlib.sha256(data).hexdigest()}  {name}\n" for name, data in sorted(images.items())))
    with ZipFile(pending) as archive:
        check_archive(archive)
        for name, data in images.items():
            require(archive.read(name) == data, name)
    pending.replace(destination)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--date", type=date.fromisoformat, default=date.today())
    parser.add_argument("--with-qa", action="store_true", help="Include offline previews and the model check")
    parser.add_argument("--with-tracking", action="store_true", help="Include simulation curves and CSV summaries")
    parser.add_argument("--with-velocity", action="store_true", help="Also package the separate bench-only image")
    args = parser.parse_args()
    check_clients()
    images = check_firmware(args.with_velocity)
    files = {"README_先读.md": SOURCE / "DELIVERY.md", DESKTOP.name: DESKTOP, MOBILE.name: MOBILE}
    if args.with_qa:
        for name in ("desktop-demo.png", "phone-demo.png", "desktop-chain.png", "phone-chain.png", "model-check.json"):
            files[name] = DIST / "qa" / name
            require(files[name].stat().st_size > 0, name)
        model = json.loads(files["model-check.json"].read_text(encoding="utf-8"))
        require(model["model_id"] == "4425ba64", "Wrong model")
        for asset in ("chain.js", "protocol.js", "scene.js"):
            require(model["sha256"].get(asset) == digest(SOURCE / "web" / asset), f"Stale QA: {asset}")
        require(len(model.get("chains", [])) >= 4 and all(
            not c["fcl_hits"] and all(not s["limit_or_table_guard_indices"] for s in c["segments"])
            for c in model["chains"]), "Re-run verify_model.py --templates")
    if args.with_tracking:
        for name in ("arm_r9f_tracking.png", "arm_r9f_tracking.csv",
                     "arm_r9f_firmware_loop.csv", "arm_r9f_prone_bias.csv"):
            files[name] = ROOT / "docs" / "verification" / name
            require(files[name].stat().st_size > 0, name)
        with files["arm_r9f_firmware_loop.csv"].open(encoding="utf8", newline="") as source:
            rows = list(csv.DictReader(source))
        expected = {(c, p, t) for c in ("empty", "load") for p in ("board", "velocity")
                    for t in ("400", "1200", "1800")}
        require({(r["case"], r["profile"], r["wrist_wait_ms"]) for r in rows
                 if r["segments"] == "7"} == expected, "Incomplete simulation report")
    output = ROOT / "deliverables" / f"arm-r9f-ble-0.4.0-{args.date:%Y%m%d}"
    output.mkdir(parents=True, exist_ok=True)
    names = ["Arm-R9F-firmware.zip"]
    trial = {key: data for key, data in images.items() if "velocity-experiment-only" in key}
    write_firmware(output / names[0], {key: data for key, data in images.items() if key not in trial})
    if trial:
        names.append("Arm-R9F-velocity-bench.zip")
        write_firmware(output / names[-1], trial)
    for name, src in files.items():
        pending = output / (name + ".partial")
        shutil.copyfile(src, pending)
        require(digest(pending) == digest(src), name)
        pending.replace(output / name)
    names = sorted([*names, *files])
    (output / "SHA256SUMS.txt").write_text("".join(f"{digest(output / n)}  {n}\n" for n in names),
                                           encoding="utf-8")
    print(f"Verified {len(images)} firmware images and {len(names)} delivery files in {output}")


if __name__ == "__main__":
    main()
