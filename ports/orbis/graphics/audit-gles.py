#!/usr/bin/env python3
"""Compare NDK GLES3 core declarations with exported provider names, not semantics."""
import argparse
import hashlib
import json
import re
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("header", type=Path, help="NDK sysroot/usr/include/GLES3/gl3.h")
args = parser.parse_args()
exports = Path(__file__).with_name("gl_exports.inc")
header_bytes = args.header.read_bytes()
export_bytes = exports.read_bytes()
required = set(re.findall(r"GL_APICALL.*?GL_APIENTRY\s+(gl\w+)\s*\(", header_bytes.decode()))
provided = set(re.findall(r"GL_SYMBOL\((gl\w+)\)", export_bytes.decode()))
if not required or "glTexStorage3D" not in required or not provided:
    parser.error("input does not contain expected GLES3 declarations/provider names")
print(json.dumps({
    "scope": "Name coverage only. Existing exports do not prove GLES semantics or conformance.",
    "header_sha256": hashlib.sha256(header_bytes).hexdigest(),
    "exports_sha256": hashlib.sha256(export_bytes).hexdigest(),
    "core_entry_points": len(required),
    "mapped_names": sorted(required & provided),
    "missing_names": sorted(required - provided),
    "gles3_supported": False,
}, indent=2))
