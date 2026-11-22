"""Identify the Android client using its manifest and its packed x86-64 engine."""
import hashlib
from pathlib import Path
import re
import subprocess
import zipfile


def client_release(apk: Path, library: Path):
    badging = subprocess.check_output(["aapt", "dump", "badging", apk], text=True)
    match = re.search(r"^package: name='com\.roblox\.client' versionCode='(\d+)' versionName='([^']+)'", badging, re.M)
    if not match:
        raise ValueError("Unknown Android package or missing version")
    code, version = match.groups()
    with library.open("rb") as source:
        digest = hashlib.file_digest(source, "sha256").hexdigest()
    with zipfile.ZipFile(apk) as archive:
        with archive.open("lib/x86_64/libroblox.so") as packed:
            if hashlib.file_digest(packed, "sha256").hexdigest() != digest:
                raise ValueError("Selected engine differs from the APK's x86-64 library")
    # An Android version like 2.742.1059 corresponds to engine 2.742.0.1059.
    # Require the actual embedded string before applying this convention.
    parts = version.split(".")
    if len(parts) == 3:
        parts.insert(2, "0")
    engine = ".".join(parts)
    if not re.fullmatch(r"\d+\.\d+\.\d+\.\d+", engine) or (
        b"\0" + engine.encode() + b"\0" not in library.read_bytes()
    ):
        raise ValueError(f"Cannot confirm embedded engine version for Android {version}")
    return dict(android_version=version, version_code=int(code), engine_version=engine,
                engine_sha256=digest)
