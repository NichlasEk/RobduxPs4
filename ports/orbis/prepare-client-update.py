#!/usr/bin/env python3
"""Prepare a private PS4 client candidate in a new directory under build/."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import zipfile

from client_release import client_release

root = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--apk", type=Path, help="Use a local signed APK instead of querying the mirror")
parser.add_argument("--baseline", type=Path, required=True, help="Currently tested package stage")
args = parser.parse_args()
baseline = args.baseline.resolve(strict=True)
apk = args.apk.resolve(strict=True) if args.apk else None
os.chdir(root)
os.umask(0o077)
folder = root / "build/client-updates"
folder.mkdir(parents=True, exist_ok=True)
candidate = Path(tempfile.mkdtemp(dir=folder))
print(candidate, flush=True)
settings = baseline / "client-settings.json"
previous = client_release(baseline / "assets.apk", baseline / "libroblox.so")
inputs = candidate / "inputs"
cargo = ["cargo", "run", "--locked", "--release", "-p", "cordial-update", "--example"]
if apk:
    inputs.mkdir()
    shutil.copyfile(apk, inputs / "candidate-0.apk")
else:
    subprocess.run(cargo + ["fetch_probe", "--", inputs], check=True)
archive = inputs / "candidate-0.apk"
verification = subprocess.check_output(cargo + ["verify-apk", "--", archive], text=True)
signer = "44932ea35a17a267372d71b54d1a0cb3da0dca5113e94406ae2fe18090ba1477"
if f"signing certificate SHA-256: {signer}" not in [line.strip() for line in verification.splitlines()]:
    raise ValueError("Unexpected signing certificate")
library = inputs / "libroblox.so"
with zipfile.ZipFile(archive) as z:
    with z.open("lib/x86_64/libroblox.so") as src, library.open("xb") as dst:
        shutil.copyfileobj(src, dst)
release = client_release(archive, library)
shutil.copyfile(settings, inputs / settings.name)
inspector = root / "ports/orbis/inspect-android.py"
def inspect(path):
    return json.loads(subprocess.check_output(["python3", inspector, path], text=True))
before = inspect(baseline / "libroblox.so")
after = inspect(library)
with archive.open("rb") as src:
    release["apk_sha256"] = hashlib.file_digest(src, "sha256").hexdigest()
release.update(previous=previous, signer=signer,
               new_imports=sorted(set(after["imports"]) - set(before["imports"])),
               new_dependencies=sorted(set(after["needed"]) - set(before["needed"])),
               port_revision=subprocess.check_output(["git","rev-parse","HEAD"],text=True).strip(),
               upstream_base=subprocess.check_output(["git","merge-base","HEAD","upstream/main"],text=True).strip(),
               runtime_tested=False)
(candidate / "preflight.json").write_text(json.dumps(after, indent=2))
(candidate / "release.json").write_text(json.dumps(release, indent=2))
print(json.dumps(release, indent=2))
