#!/usr/bin/env python3
"""Read and checksum local APK assets for an independent guest readback audit.

Output is local diagnostic metadata, never bundled into a public build.
"""
import argparse
import binascii
from pathlib import Path
import zipfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("apk", type=Path)
parser.add_argument("output", type=Path)
args = parser.parse_args()
lines = []
seen = set()
with zipfile.ZipFile(args.apk) as archive:
    for entry in archive.infolist():
        if not entry.filename.startswith("assets/") or entry.is_dir():
            continue
        name = entry.filename[len("assets/"):].encode("utf-8")
        if not name or len(name) > 4000 or b"\0" in name or name in seen:
            raise SystemExit("Invalid or duplicate asset name")
        seen.add(name)
        contents = archive.read(entry)  # Python also checks the archive CRC.
        lines.append(f"{len(contents)} {binascii.crc32(contents):08x} {name.hex()}\n")
if not lines:
    raise SystemExit("APK contains no assets")
args.output.write_text("".join(lines), encoding="ascii")
print(f"Prepared independent manifest for {len(lines)} assets")
