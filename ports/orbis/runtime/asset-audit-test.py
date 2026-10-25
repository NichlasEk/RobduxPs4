#!/usr/bin/env python3
"""Exercise actual guest asset readback with own data and wrong manifest controls."""
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile

probe, guest = (str(Path(x).resolve(strict=True)) for x in sys.argv[1:])
with tempfile.TemporaryDirectory(prefix="cordial-assets-") as directory:
    root = Path(directory)
    apk, manifest = root / "fixture.apk", root / "assets.manifest"
    with zipfile.ZipFile(apk, "w") as archive:
        archive.writestr("assets/stored.bin", b"stored\x00bytes", compress_type=zipfile.ZIP_STORED)
        archive.writestr("assets/unicode-å.bin", bytes(range(256)) * 128 + b"!", compress_type=zipfile.ZIP_DEFLATED)
        archive.writestr("assets/empty.bin", b"", compress_type=zipfile.ZIP_STORED)
    subprocess.run([sys.executable, str(Path(__file__).with_name("asset-manifest.py")), str(apk), str(manifest)], check=True)
    original = manifest.read_text()
    for case in ("valid", "crc", "length", "missing"):
        lines = original.splitlines()
        fields = lines[0].split()
        if case == "crc": fields[1] = f"{int(fields[1], 16) ^ 1:08x}"
        if case == "length": fields[0] = str(int(fields[0]) + 1)
        if case == "missing": fields[2] = b"absent.bin".hex()
        lines[0] = " ".join(fields)
        manifest.write_text("\n".join(lines) + "\n")
        result = subprocess.run([probe, str(apk), str(manifest), guest], capture_output=True, text=True, timeout=20)
        expected = {"valid": "PASS APK asset guest readback: count=3 bytes=32781; client NOT started",
                    "crc": "FAIL asset audit index=0 code=4",
                    "length": "FAIL asset audit index=0 code=2",
                    "missing": "FAIL asset audit index=0 code=1"}[case]
        if result.returncode != (0 if case == "valid" else 1) or expected not in result.stdout:
            raise SystemExit(f"FAIL asset audit {case}: {result.returncode}\n{result.stdout}{result.stderr}")
print("PASS guest asset audit detects wrong CRC/length/name; Unicode and binary data pass")
