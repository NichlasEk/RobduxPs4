#!/usr/bin/env python3
"""Observe exit status and absence of registered guest/native finalizers."""
import os, subprocess, sys
args=sys.argv[1:]
for status in (0,37,255,293,-1):
    result=subprocess.run(args+['--immediate-exit',str(status)],capture_output=True,text=True,timeout=10)
    assert result.returncode==status%256,(result.returncode,result.stdout,result.stderr)
    assert f'BEGIN Android immediate exit status={status}' in result.stdout and 'FAIL' not in result.stdout
control=subprocess.run(args+['--immediate-exit','37'],env=dict(os.environ,CORDIAL_EXIT_FINALIZERS='1'),capture_output=True,text=True,timeout=10)
assert control.returncode==37 and 'FAIL immediate exit ran native finalizer' in control.stdout and 'FAIL immediate exit ran guest finalizer' in control.stdout
print('PASS immediate exit five statuses; native and guest finalizer control detected')
