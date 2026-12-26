"""Create the ESP identity partition and Android pairing code for one new robot."""
import argparse
import csv
import datetime as dt
import hashlib
import ipaddress
import json
from pathlib import Path
import re
import secrets
import subprocess
import sys

from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.x509.oid import NameOID

# The archived G4 Studio fingerprint belongs to model 0x6683cdeb.
LEGACY_EDITOR_SHA = "5f723931953dc36984edb0d82c98e62addca1fc69b6522615641361b0a77a174"
CAD_MODEL_ID = 0x4425BA64


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("device_id", help="1 to 22 letters, numbers, hyphens or underscores")
    parser.add_argument("output", type=Path, help="new private directory for this unit")
    parser.add_argument("--editor-sha", help="Optional verified Studio fingerprint for SRA v1.4")
    args = parser.parse_args()
    if not re.fullmatch(r"[a-zA-Z0-9_-]{1,22}", args.device_id) or (
        args.editor_sha is not None and (not re.fullmatch(r"[0-9a-f]{64}", args.editor_sha)
                                         or args.editor_sha == LEGACY_EDITOR_SHA)
    ):
        parser.error("invalid device ID or editor fingerprint")
    root = args.output.resolve()
    root.mkdir(mode=0o700, parents=True, exist_ok=False)
    now = dt.datetime.now(dt.timezone.utc)
    key = ec.generate_private_key(ec.SECP256R1())
    name = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, args.device_id)])
    cert = (x509.CertificateBuilder().subject_name(name).issuer_name(name).public_key(key.public_key())
            .serial_number(x509.random_serial_number()).not_valid_before(now - dt.timedelta(days=1))
            .not_valid_after(now + dt.timedelta(days=3650))
            .add_extension(x509.SubjectAlternativeName([x509.IPAddress(ipaddress.ip_address("192.168.4.1"))]), False)
            .sign(key, hashes.SHA256()))
    (root / "device.pem").write_bytes(cert.public_bytes(serialization.Encoding.PEM))
    (root / "device-key.pem").write_bytes(key.private_bytes(serialization.Encoding.PEM,
                                          serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))
    token, password = secrets.token_hex(32), secrets.token_urlsafe(24)
    with (root / "factory.csv").open("w", newline="", encoding="utf-8") as stream:
        writer = csv.writer(stream)
        writer.writerows([
            ["key", "type", "encoding", "value"], ["factory", "namespace", "", ""],
            ["device_id", "data", "string", args.device_id], ["token", "data", "string", token],
            ["ap_pass", "data", "string", password], ["tls_cert", "file", "string", "device.pem"],
            ["tls_key", "file", "string", "device-key.pem"],
        ])
        if args.editor_sha:
            writer.writerows([["editor_model", "data", "u32", CAD_MODEL_ID],
                              ["editor_sha", "data", "string", args.editor_sha]])
    subprocess.run([sys.executable, "-m", "esp_idf_nvs_partition_gen", "generate",
                    "factory.csv", "identity.bin", "0x6000"], cwd=root, check=True)
    pairing = dict(v=1, deviceId=args.device_id, ssid="LQ-" + args.device_id, passphrase=password,
                   token=token, baseUrl="https://192.168.4.1",
                   tlsSha256=hashlib.sha256(cert.public_bytes(serialization.Encoding.DER)).hexdigest())
    payload = json.dumps(pairing, separators=(",", ":"))
    (root / "pairing.json").write_text(payload, encoding="utf-8")
    try:
        import qrcode
        qrcode.make(payload).save(root / "pairing.png")
    except ImportError:
        print("Use the app's pairing-code input with pairing.json, or install qrcode[pil] for a printed QR.")
    print(f"Created identity.bin and pairing files in {root}")


if __name__ == "__main__":
    main()
