#!/usr/bin/env python3
"""Require a real Android-imported abort to terminate the host subprocess."""
from pathlib import Path
import resource
import signal
import subprocess
import sys
args=[str(Path(value).resolve(strict=True)) for value in sys.argv[1:]]
def no_core():
    resource.setrlimit(resource.RLIMIT_CORE,(0,0))
for variant in range(5):
    run=subprocess.run(args+['--abort',str(variant)],capture_output=True,text=True,timeout=10,preexec_fn=no_core)
    assert run.returncode==-signal.SIGABRT,(run.returncode,run.stdout,run.stderr)
    assert 'BEGIN Android abort' in run.stdout and 'FAIL' not in run.stdout
    expected='(null)' if variant==3 else '' if variant==4 else 'copied %s abort explanation'
    assert 'Cordial abort message: '+expected+'\n' in run.stderr,run.stderr
    assert 'must not replace' not in run.stderr and 'XXXX' not in run.stderr
    if variant==1:
        assert 'android-fixture.cpp:123' in run.stderr and 'value == 7' in run.stderr
    if variant==2:
        assert 'android-fixture.cpp:456' in run.stderr and 'guest_function' in run.stderr and 'value != 0' in run.stderr
print('PASS Android abort/__assert/__assert2 imports terminate with SIGABRT and diagnostics')
