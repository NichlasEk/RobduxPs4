#!/usr/bin/env python3
"""Require a real SIGABRT from the compiler-generated guard mismatch."""
import resource
import signal
import subprocess
import sys
resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
r = subprocess.run([sys.argv[1], sys.argv[2], '--corrupt'], capture_output=True, text=True, timeout=15)
if r.returncode != -signal.SIGABRT or 'Cordial: stack protector failure' not in r.stderr or 'FAIL' in r.stdout:
    print(r.returncode, r.stdout, r.stderr)
    raise SystemExit('FAIL stack corruption did not abort through the exported handler')
print('PASS compiler-generated guard mismatch terminated with SIGABRT')
