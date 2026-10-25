#!/usr/bin/env python3
"""Check that each invalid NDK guest fortify call aborts the host process."""
from pathlib import Path
import resource
import signal
import subprocess
import sys


def no_core():
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))


probe, guest = (str(Path(x).resolve(strict=True)) for x in sys.argv[1:])
for case in range(9):
    result = subprocess.run([probe, "--fortify-fault", str(case), guest],
                            capture_output=True, text=True, timeout=10,
                            preexec_fn=no_core)
    if result.returncode != -signal.SIGABRT:
        raise SystemExit(f"FAIL fortify case {case}: exit={result.returncode}\n"
                         + result.stdout + result.stderr)
print("PASS nine guest fortify violations abort; returning normally is a failure")
