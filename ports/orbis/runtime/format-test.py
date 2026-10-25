#!/usr/bin/env python3
"""The Android %n prohibition and fortified bounds must terminate, not return."""
import resource
import signal
import subprocess
import sys
from pathlib import Path
probe, modern, legacy = [str(Path(x).resolve(strict=True)) for x in sys.argv[1:]]
def no_core():
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
for guest in (modern, legacy):
    for case in range(3):
        result = subprocess.run([probe, guest, guest, str(case)], capture_output=True, timeout=10, preexec_fn=no_core)
        if result.returncode != -signal.SIGABRT:
            raise SystemExit(f"FAIL format fatal case {case}: exit={result.returncode}")
print("PASS API21/API26 %n and fortified bounds terminate with SIGABRT")
