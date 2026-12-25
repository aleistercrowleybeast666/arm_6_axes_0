"""One-command password-protected wireless flasher for Arm-R9F (ESP32-S3 and STM32G474)."""
import argparse
import json
from pathlib import Path
import sys
import urllib.error
import urllib.request


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="cmd", required=True)

    p_status = sub.add_parser("status", help="Query Arm-R9F status")
    p_status.add_argument("--host", default="192.168.4.1", help="Board IP or hostname")

    p_flash = sub.add_parser("flash", help="Wirelessly flash stm32 or esp32 firmware .bin")
    p_flash.add_argument("target", choices=("stm32", "esp32"))
    p_flash.add_argument("firmware", type=Path, help="Path to .bin firmware image")
    p_flash.add_argument("--host", default="192.168.4.1", help="Board IP or hostname")
    p_flash.add_argument("--password", default="its_lqa6", help="Wireless OTA password")

    p_wifi = sub.add_parser("wifi", help="Configure router Wi-Fi STA credentials on the board")
    p_wifi.add_argument("ssid", help="Router SSID (empty string clears STA)")
    p_wifi.add_argument("wifi_pass", nargs="?", default="", help="Router Wi-Fi password")
    p_wifi.add_argument("--host", default="192.168.4.1", help="Board IP or hostname")
    p_wifi.add_argument("--password", default="its_lqa6", help="Wireless OTA password")

    args = parser.parse_args()
    base = f"http://{args.host}"

    try:
        if args.cmd == "status":
            with urllib.request.urlopen(f"{base}/status", timeout=10) as resp:
                print(resp.read().decode("utf-8"))
            return 0

        if args.cmd == "wifi":
            body = json.dumps({
                "password": args.password,
                "ssid": args.ssid,
                "pass": args.wifi_pass,
            }).encode("utf-8")
            req = urllib.request.Request(
                f"{base}/wifi",
                data=body,
                headers={"Content-Type": "application/json", "X-OTA-Password": args.password},
                method="POST",
            )
            with urllib.request.urlopen(req, timeout=15) as resp:
                print(resp.read().decode("utf-8"))
            return 0

        data = args.firmware.read_bytes()
        req = urllib.request.Request(
            f"{base}/ota/{args.target}",
            data=data,
            headers={
                "Content-Type": "application/octet-stream",
                "X-OTA-Password": args.password,
            },
            method="POST",
        )
        print(f"Uploading {len(data)} bytes to {base}/ota/{args.target} ...")
        with urllib.request.urlopen(req, timeout=120) as resp:
            print(resp.read().decode("utf-8"))
        return 0
    except urllib.error.HTTPError as exc:
        print(f"HTTP {exc.code}: {exc.read().decode('utf-8', errors='replace')}", file=sys.stderr)
        return 1
    except Exception as exc:
        print(f"Error: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
