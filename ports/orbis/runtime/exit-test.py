#!/usr/bin/env python3
"""Observe _Exit status, blocked-worker termination and no finalizers/flush."""
import os, subprocess, sys, tempfile
from pathlib import Path
args=sys.argv[1:]
with tempfile.TemporaryDirectory(prefix='cordial-exit-') as directory:
    buffered=Path(directory)/'buffered'
    environment=dict(os.environ,CORDIAL_EXIT_BUFFER=str(buffered))
    for status in (0,37,255,293,-1):
        result=subprocess.run(args+['--immediate-exit',str(status)],env=environment,capture_output=True,text=True,timeout=10)
        assert result.returncode==status%256,(result.returncode,result.stdout,result.stderr)
        assert f'BEGIN Android immediate exit status={status}' in result.stdout and 'FAIL' not in result.stdout
        assert buffered.read_bytes()==b''
    control=subprocess.run(args+['--immediate-exit','37'],env=dict(environment,CORDIAL_EXIT_FINALIZERS='1'),capture_output=True,text=True,timeout=10)
    assert control.returncode==37 and 'FAIL immediate exit ran native finalizer' in control.stdout and 'FAIL immediate exit ran guest finalizer' in control.stdout
    assert buffered.read_bytes()==b'unflushed'
print('PASS _Exit five statuses; no buffered flush; native/guest finalizer and flush control detected')
