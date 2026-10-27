#!/usr/bin/env python3
"""Linux regression: the wrapper exits while a child ignores SIGTERM."""
import importlib.util
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile

spec = importlib.util.spec_from_file_location('runner', Path(__file__).with_name('run-emulator.py'))
runner = importlib.util.module_from_spec(spec)
spec.loader.exec_module(runner)
child = 'import signal,time; signal.signal(signal.SIGTERM,signal.SIG_IGN); print("ready",flush=True); time.sleep(60)'
wrapper = 'import subprocess,sys; subprocess.Popen([sys.executable,"-c",sys.argv[1]])'
process = subprocess.Popen([sys.executable, '-c', wrapper, child], stdout=subprocess.PIPE,
                           text=True, start_new_session=True)
try:
    assert process.stdout.readline().strip() == 'ready'
    process.wait(timeout=5)
    assert runner.group_running(process.pid), 'Parent-only wait must leave the child alive'
    print('PASS control: parent exit does not imply group exit')
    assert runner.stop_process_group(process, grace=0.2) == (True, True, True)
    print('PASS forced cleanup removes the live child')
finally:
    if runner.group_running(process.pid):
        os.killpg(process.pid, signal.SIGKILL)
process = subprocess.Popen([sys.executable, '-c', 'pass'], start_new_session=True)
process.wait(timeout=5)
assert runner.stop_process_group(process, grace=0.2) == (False, False, True)
print('PASS already-exited group needs no signal')

with tempfile.TemporaryDirectory() as directory:
    log = Path(directory) / 'guest.log'
    assert runner.read_guest_log(log) == ("", True)
    log.write_bytes(b"PASS fixture\n\xcd")
    text, valid = runner.read_guest_log(log)
    assert "PASS fixture" in text and not valid
    log.write_text("PASS fixture åäö\n")
    assert runner.read_guest_log(log) == ("PASS fixture åäö\n", True)
print('PASS malformed guest log stays diagnostic and cannot validate success')
