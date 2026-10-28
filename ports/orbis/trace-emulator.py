#!/usr/bin/env python3
"""Opt-in parent debugger for a standalone Orbis run; never automates login.
Use as run-emulator.py --emulator ports/orbis/trace-emulator.py.
GDB owns its inferior, so no global ptrace policy change is necessary.
"""
import json, os, re, selectors, subprocess, sys, time
from pathlib import Path
ROOT = Path(__file__).resolve().parents[2]
EMULATOR = ROOT / 'build/emulator-fd-build/shadps4'

def main():
    os.umask(0o077)
    if len(sys.argv) != 3 or sys.argv[1] != '--':
        raise SystemExit('Expected -- <staged eboot.bin>')
    eboot = Path(sys.argv[2]).resolve(strict=True)
    if not eboot.is_relative_to(ROOT / 'build/orbis-loader/emulator-runs'):
        raise SystemExit('Only isolated emulator runs are supported')
    data = eboot.parent / 'profile/shadPS4/data'
    status = data / 'cordial-web/browser-status.json'
    output = eboot.parent / 'debugger-stacks.log'
    report = eboot.parent / 'debugger-status.json'
    (eboot.parent/'emulator.log').chmod(0o600)
    fixture = os.environ.get('CORDIAL_TRACE_FIXTURE') == '1'
    symbols = ROOT / 'build/orbis-loader/linker/client_probe.elf'
    symbols_loaded = False
    symbols_eligible = symbols.exists() and symbols.stat().st_mtime <= eboot.stat().st_mtime
    def save(state, **extra):
        tmp=report.with_suffix('.tmp')
        tmp.write_text(json.dumps({'state':state, **extra}));tmp.replace(report)
    proc = subprocess.Popen(['gdb','--quiet','--nx','--interpreter=mi2','--args',str(EMULATOR),*sys.argv[1:]], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    def command(text):
        proc.stdin.write((text+'\n').encode());proc.stdin.flush()
    # Suppress arguments and frame locals; the trace never requests account data.
    for line in ['-gdb-set pagination off','-gdb-set debuginfod enabled off','-gdb-set print thread-events off','-gdb-set print frame-arguments none','-gdb-set print entry-values no','-gdb-set mi-async on',
                 '-interpreter-exec console "handle SIGSEGV SIGBUS SIGILL SIGFPE SIGUSR1 SIGUSR2 SIGPIPE nostop noprint pass"','-exec-run']:
        command(line)
    selector=selectors.DefaultSelector();selector.register(proc.stdout,selectors.EVENT_READ)
    pending=b'';trigger=None;sample=0;stop_requested=False;stopped_at=None;exit_code=0
    save('running',emulator=str(EMULATOR))
    with output.open('wb') as log:
        try:
            while proc.poll() is None:
                for key,_ in selector.select(.1):
                    chunk=os.read(key.fileobj.fileno(),65536)
                    if not chunk:continue
                    log.write(chunk);log.flush();sys.stdout.buffer.write(chunk);sys.stdout.buffer.flush();pending+=chunk
                    while b'\n' in pending:
                        raw,pending=pending.split(b'\n',1);line=raw.decode(errors='replace')
                        if line.startswith('*stopped') and 'reason="exited' not in line:
                            if stop_requested:
                                stopped_at=time.monotonic()
                                if not symbols_loaded and symbols_eligible:
                                    shad_log = eboot.parent / 'profile/shadPS4/log/shad_log.txt'
                                    match = re.search(r'Loading module eboot.bin to (0x[0-9a-fA-F]+)', shad_log.read_text(errors='replace')) if shad_log.exists() else None
                                    if match:
                                        console = f'add-symbol-file {json.dumps(str(symbols))} -o {match[1]}'
                                        command('-interpreter-exec console ' + json.dumps(console))
                                        symbols_loaded = True
                                label = 'FIXTURE STARTUP' if fixture else 'PAGE COMPLETION'
                                log.write(f'\nSAMPLE {sample+1} AFTER {label}\n'.encode())
                                command(f'{100+sample}-interpreter-exec console "thread apply all bt 16"')
                            else:
                                # Unexpected debugger stops are diagnostic, never left paused.
                                command('-exec-continue')
                        if line.startswith(f'{100+sample}^') and stopped_at is not None:
                            command('-exec-continue');sample+=1;stop_requested=False;stopped_at=None
                            save('sampled',samples=sample)
                        if line.startswith('=thread-group-exited'):
                            code = re.search(r'exit-code="([0-7]+)"', line)
                            exit_code = int(code[1], 8) if code else 1
                            command('-gdb-exit')
                            save('inferior exited',samples=sample)
                if trigger is None and fixture:
                    probe=data/'cordial-client-probe.log'
                    if probe.exists() and 'BEGIN client main looper observation' in probe.read_text(errors='replace'):
                        trigger=time.monotonic();save('fixture trigger; no authentication event')
                if trigger is None and status.exists():
                    try:
                        obj=json.loads(status.read_text())
                        if any(c.get('feature')=='challengeCompleted' for c in obj.get('commands',[])):
                            trigger=time.monotonic();save('completion observed')
                    except (ValueError,OSError):pass
                if trigger is not None and sample<2 and not stop_requested and time.monotonic()-trigger >= 1+sample*4:
                    command('-exec-interrupt --all');stop_requested=True
                if stopped_at is not None and time.monotonic()-stopped_at>5:
                    command('-exec-continue');sample+=1;stop_requested=False;stopped_at=None
                    save('sample timed out; resumed',samples=sample)
        finally:
            selector.close()
            if proc.poll() is None:
                proc.terminate()
                try:proc.wait(timeout=3)
                except subprocess.TimeoutExpired:proc.kill();proc.wait()
    return exit_code if proc.returncode==0 else proc.returncode

if __name__=='__main__':raise SystemExit(main())
