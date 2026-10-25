#!/usr/bin/env python3
"""Exercise preflight refusal against real fixtures and damaged ELF headers."""
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

scanner = Path(__file__).with_name('inspect-android.py')
emulated, native = map(Path, sys.argv[1:])


def run(path, status, message=None):
    result = subprocess.run([sys.executable, str(scanner), str(path)], capture_output=True, text=True)
    assert result.returncode == status, result.stdout + result.stderr
    report = json.loads(result.stdout)
    assert report['runtime_compatibility_verified'] is False
    if message:
        assert message in result.stdout, result.stdout
    return report


run(emulated, 0)
run(native, 1, 'native PT_TLS')
original = emulated.read_bytes()
with tempfile.TemporaryDirectory() as directory:
    path = Path(directory) / 'mutated.so'
    path.write_bytes(original[:32])
    run(path, 2, 'inspection_failed')
    data = bytearray(original)
    struct.pack_into('<H', data, 18, 183)  # AArch64 is not native PS4 code.
    path.write_bytes(data)
    run(path, 1, 'requires little-endian x86-64')
    phoff = struct.unpack_from('<Q', original, 32)[0]
    entsize, count = struct.unpack_from('<HH', original, 54)
    loads = [phoff + i * entsize for i in range(count)
             if struct.unpack_from('<I', original, phoff + i * entsize)[0] == 1]
    assert len(loads) >= 2
    data = bytearray(original)
    offset = struct.unpack_from('<Q', data, loads[1] + 8)[0]
    struct.pack_into('<Q', data, loads[1] + 8, offset + 1)
    path.write_bytes(data)
    run(path, 1, 'offsets disagree at 16 KiB')
    data = bytearray(original)
    address = struct.unpack_from('<Q', data, loads[0] + 16)[0]
    struct.pack_into('<Q', data, loads[1] + 16, address)
    path.write_bytes(data)
    run(path, 1, 'shared 16 KiB host page')
print('PASS preflight: fixtures, truncation, architecture, alignment and shared pages')
