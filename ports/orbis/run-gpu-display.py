#!/usr/bin/env python3
"""Run a diagnostic command on an isolated, GPU-backed headless Xwayland.

Use run-emulator.py --visible as the command: visible then refers only to this
private display. The Orbis probe has no Cordial MCP endpoint; its existing
private file controls still supply all input. No compositor input is injected.
"""
import argparse
import json
import os
from pathlib import Path
import re
import shlex
import signal
import subprocess
import tempfile
import time


def interrupt(signum, frame):
    raise KeyboardInterrupt


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output-dir', type=Path, required=True,
                        help='new directory for compositor logs and display evidence')
    parser.add_argument('--render-node', default='/dev/dri/renderD128')
    parser.add_argument('command', nargs=argparse.REMAINDER)
    args = parser.parse_args()
    command = args.command[1:] if args.command[:1] == ['--'] else args.command
    if not command:
        parser.error('supply a command after --')
    base = args.output_dir.resolve()
    base.mkdir(mode=0o700, parents=True, exist_ok=False)
    # Unix socket paths are short; a runtime directory under a long checkout
    # path can prevent sway from starting its control socket.
    runtime = Path(tempfile.mkdtemp(prefix='cordial-gpu-',
                                  dir=os.environ.get('XDG_RUNTIME_DIR')))
    ready = base / 'display.json'
    helper = base / 'ready.py'
    helper.write_text('import os,json\nfrom pathlib import Path\n'
                      'p=Path(__file__).with_name("display.tmp")\np.write_text('
                      'json.dumps({k:os.environ.get(k) for k in '
                      '["DISPLAY","WAYLAND_DISPLAY","SWAYSOCK","XDG_RUNTIME_DIR"]}))\n'
                      'p.replace(p.with_name("display.json"))\n')
    config = base / 'sway.conf'
    config.write_text('xwayland force\noutput HEADLESS-1 mode 1280x720@60Hz\n'
                      'seat seat0 fallback true\ndefault_border none\n'
                      'exec python3 ' + shlex.quote(str(helper)) + '\n')
    env = os.environ.copy()
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'SWAYSOCK', 'WAYLAND_DEBUG'):
        env.pop(key, None)
    for key, name in [('XDG_DATA_HOME', 'data'), ('XDG_CONFIG_HOME', 'config'),
                      ('XDG_CACHE_HOME', 'cache')]:
        (base / name).mkdir(mode=0o700)
        env[key] = str(base / name)
    env.update(WLR_BACKENDS='headless', WLR_HEADLESS_OUTPUTS='1',
               WLR_RENDERER='gles2', WLR_RENDER_DRM_DEVICE=args.render_node,
               XDG_RUNTIME_DIR=str(runtime))
    evidence = {'render_node': args.render_node, 'cleanup_complete': False}
    compositor = None
    display_env = None
    try:
        with (base / 'sway.log').open('w') as log:
            compositor = subprocess.Popen(
                ['dbus-run-session', '--', 'sway', '--unsupported-gpu', '-c', str(config)],
                env=env, stdout=log, stderr=subprocess.STDOUT, start_new_session=True)
        evidence['compositor_pid'] = compositor.pid
        deadline = time.monotonic() + 30
        while not ready.exists():
            if compositor.poll() is not None or time.monotonic() >= deadline:
                raise RuntimeError('isolated compositor did not become ready; inspect sway.log')
            time.sleep(0.1)
        values = json.loads(ready.read_text())
        if any(not values.get(key) for key in
               ('DISPLAY', 'WAYLAND_DISPLAY', 'SWAYSOCK', 'XDG_RUNTIME_DIR')):
            raise RuntimeError('isolated compositor did not supply all display endpoints')
        if values['XDG_RUNTIME_DIR'] != str(runtime) or Path(values['SWAYSOCK']).parent != runtime:
            raise RuntimeError('display endpoints are outside the owned runtime directory')
        display_env = os.environ | values
        display_env.pop('WAYLAND_DEBUG', None)
        outputs = json.loads(subprocess.check_output(
            ['swaymsg', '-t', 'get_outputs'], env=display_env, text=True, timeout=10))
        if len(outputs) != 1 or outputs[0]['current_mode'] != {
                'width': 1280, 'height': 720, 'refresh': 60000}:
            raise RuntimeError('isolated output is not 1280x720 at 60 Hz')
        gl = subprocess.check_output(['glxinfo', '-B'], env=display_env,
                                     text=True, timeout=15)
        renderer = re.search(r'^OpenGL renderer string: (.+)$', gl, re.MULTILINE)
        if not renderer or 'direct rendering: Yes' not in gl or re.search(
                r'llvmpipe|softpipe|software rasterizer', renderer[1], re.IGNORECASE):
            raise RuntimeError('isolated Xwayland is not hardware accelerated')
        evidence.update(renderer=renderer[1], output_mode=outputs[0]['current_mode'])
        (base / 'glxinfo.txt').write_text(gl)
        (base / 'outputs.json').write_text(json.dumps(outputs, indent=2) + '\n')
        print(f'Isolated GPU display: {renderer[1]}, 1280x720 at 60 Hz', flush=True)
        child = subprocess.Popen(command, env=display_env, start_new_session=True)
        try:
            child.wait()
        except BaseException:
            # Let run-emulator.py run its own finally block, which owns shad's
            # separate process group, before closing the display underneath it.
            for sig, grace in [(signal.SIGINT, 15), (signal.SIGTERM, 5),
                               (signal.SIGKILL, 5)]:
                if child.poll() is not None:
                    break
                try:
                    os.killpg(child.pid, sig)
                except ProcessLookupError:
                    break
                try:
                    child.wait(timeout=grace)
                except subprocess.TimeoutExpired:
                    continue
            raise
        finally:
            evidence['command_returncode'] = child.poll()
        return child.returncode
    finally:
        if compositor is not None:
            if compositor.poll() is None and display_env is not None:
                try:
                    subprocess.run(['swaymsg', 'exit'], env=display_env, timeout=5,
                                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                except (OSError, subprocess.TimeoutExpired):
                    pass
            try:
                compositor.wait(timeout=5)
            except subprocess.TimeoutExpired:
                os.killpg(compositor.pid, signal.SIGTERM)
                try:
                    compositor.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    os.killpg(compositor.pid, signal.SIGKILL)
                    compositor.wait(timeout=5)
            evidence['compositor_returncode'] = compositor.returncode
            endpoints_closed = display_env is None or (
                not Path(display_env['SWAYSOCK']).exists() and
                not (runtime / display_env['WAYLAND_DISPLAY']).exists())
            evidence['cleanup_complete'] = compositor.poll() is not None and endpoints_closed
        # Leave any unexpected runtime contents for inspection instead of
        # recursively deleting a directory on the user's runtime filesystem.
        try:
            runtime.rmdir()
        except OSError:
            evidence['runtime_retained'] = str(runtime)
        (base / 'result.json').write_text(json.dumps(evidence, indent=2) + '\n')
        if compositor is not None and not evidence['cleanup_complete']:
            raise RuntimeError('isolated compositor cleanup incomplete; inspect result.json')


if __name__ == '__main__':
    signal.signal(signal.SIGTERM, interrupt)
    raise SystemExit(main())
