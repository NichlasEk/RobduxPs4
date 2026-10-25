#!/usr/bin/env python3
"""Fatal NDK assertions must write the message and terminate with SIGABRT."""
from pathlib import Path
import resource
import signal
import subprocess
import sys
import tempfile

def no_core():
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))

probe, guest = (str(Path(x).resolve(strict=True)) for x in sys.argv[1:])
with tempfile.TemporaryDirectory(prefix="cordial-log-") as directory:
    output = Path(directory) / "output.txt"
    for case, expected in [(0, "assertion failed: expected-condition"), (1, "fatal 73 2.5")]:
        result = subprocess.run([probe, guest, str(output), str(case)],
                                capture_output=True, text=True, timeout=10, preexec_fn=no_core)
        if result.returncode != -signal.SIGABRT or output.read_text() != f"[0:7] guest-assert: {expected}\n":
            raise SystemExit(f"FAIL Android assertion {case}: exit={result.returncode}")
print("PASS Android assertions log exact guest message then abort")
