#!/usr/bin/env python3
"""Build a deterministic own-data APK-shaped ZIP, including one corrupt member."""
from pathlib import Path
import struct
import sys
import zipfile

out = Path(sys.argv[1])
with zipfile.ZipFile(out, "w") as archive:
    for name, data, method in [
        ("assets/stored.bin", b"stored!\0", zipfile.ZIP_STORED),
        ("assets/deflated.bin", bytes(range(256)) * 4, zipfile.ZIP_DEFLATED),
        ("assets/empty.bin", b"", zipfile.ZIP_STORED),
        ("assets/bad.bin", b"checksum", zipfile.ZIP_STORED),
        ("assets/../escape", b"must not be reachable", zipfile.ZIP_STORED),
    ]:
        info = zipfile.ZipInfo(name, (2020, 1, 1, 0, 0, 0))
        info.compress_type = method
        archive.writestr(info, data)
with zipfile.ZipFile(out) as archive:
    offset = archive.getinfo("assets/bad.bin").header_offset
data = bytearray(out.read_bytes())
name_size, extra_size = struct.unpack_from("<HH", data, offset + 26)
data[offset + 30 + name_size + extra_size] ^= 1
out.write_bytes(data)
