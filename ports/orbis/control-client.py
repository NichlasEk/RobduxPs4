#!/usr/bin/env python3
"""Drive an opted-in Orbis probe through its private platform input boundary.

No compositor input, engine introspection or account material. The standalone
Orbis probe has no Cordial MCP endpoint. Run with --client-control (without pad).
"""
import argparse
import json
import os
import time
from pathlib import Path


def wait_for(predicate, timeout):
    deadline = time.monotonic() + timeout
    while not predicate():
        if time.monotonic() >= deadline:
            raise TimeoutError('client did not acknowledge diagnostic request')
        time.sleep(0.05)


def move(data, x, y, timeout, button=-1):
    command = data / 'cordial-pointer-command'
    if command.exists():
        raise RuntimeError('previous pointer command is still pending')
    temporary = data / 'cordial-pointer-command.tmp'
    fd = os.open(temporary, os.O_WRONLY | os.O_CREAT | os.O_TRUNC | os.O_NOFOLLOW, 0o600)
    with os.fdopen(fd, 'w') as stream:
        stream.write(f'{x} {y} {button}\n')
    temporary.replace(command)
    wait_for(lambda: not command.exists(), timeout)


def click(data, x, y, timeout):
    for button in (-1, 1, 0):
        move(data, x, y, timeout, button)
        time.sleep(0.15)


def wheel(data, x, y, steps, timeout):
    command = data / 'cordial-wheel-command'
    if command.exists():
        raise RuntimeError('previous wheel command is still pending')
    temporary = data / 'cordial-wheel-command.tmp'
    fd = os.open(temporary, os.O_WRONLY | os.O_CREAT | os.O_TRUNC | os.O_NOFOLLOW, 0o600)
    with os.fdopen(fd, 'w') as stream:
        stream.write(f'{x} {y} {steps}\n')
    temporary.replace(command)
    wait_for(lambda: not command.exists(), timeout)


def key(data, name, hold_ms, timeout, keepalive=False):
    codes = {'w': 17, 'a': 30, 's': 31, 'd': 32, 'space': 57, 'escape': 1}
    command = data / 'cordial-key-command'
    result = data / 'cordial-key-result'
    if command.exists():
        raise RuntimeError('previous key command is still pending')
    result.unlink(missing_ok=True)
    temporary = data / 'cordial-key-command.tmp'
    fd = os.open(temporary, os.O_WRONLY | os.O_CREAT | os.O_TRUNC | os.O_NOFOLLOW, 0o600)
    with os.fdopen(fd, 'w') as stream:
        stream.write(f'{codes[name]} {hold_ms} {int(keepalive)}\n')
    temporary.replace(command)
    wait_for(lambda: result.exists(), timeout + hold_ms / 1000)
    if result.read_text() != 'released\n':
        raise RuntimeError('unexpected key result')


def game_seed(data, enabled, timeout):
    command = data / 'cordial-game-seed-command'
    if command.exists():
        raise RuntimeError('previous game seed command is still pending')
    temporary = data / 'cordial-game-seed-command.tmp'
    fd = os.open(temporary, os.O_WRONLY | os.O_CREAT | os.O_TRUNC | os.O_NOFOLLOW, 0o600)
    with os.fdopen(fd, 'w') as stream:
        stream.write(f'{int(enabled)}\n')
    temporary.replace(command)
    wait_for(lambda: not command.exists(), timeout)


def capture(data, timeout):
    frame = data / 'cordial-frame-latest.ppm'
    before = frame.stat().st_mtime_ns if frame.exists() else 0
    (data / 'cordial-frame-request').touch(mode=0o600)
    wait_for(lambda: frame.exists() and frame.stat().st_mtime_ns != before, timeout)
    return frame


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('run', type=Path, help='run-emulator output run directory')
    parser.add_argument('--move', nargs=2, type=int, metavar=('X', 'Y'))
    parser.add_argument('--click', nargs=2, type=int, metavar=('X', 'Y'))
    parser.add_argument('--wheel', nargs=3, type=int, metavar=('X', 'Y', 'STEPS'))
    parser.add_argument('--key', choices=('w', 'a', 's', 'd', 'space', 'escape'))
    parser.add_argument('--hold-ms', type=int, default=500, help='key hold duration, 50..2000 ms')
    parser.add_argument('--key-keepalive', action='store_true', help='resend the last real pointer position while the key is held')
    parser.add_argument('--game-seed', choices=('on', 'off'), help='diagnostic startup pointer hovers; default off')
    parser.add_argument('--capture', action='store_true')
    parser.add_argument('--timeout', type=float, default=10)
    args = parser.parse_args()
    results = args.run / 'results.json'
    if results.is_file() and json.loads(results.read_text()).get('completed'):
        parser.error('run has finished; start a new controlled observation')
    if not 50 <= args.hold_ms <= 2000:
        parser.error('hold duration must be 50..2000 ms')
    if not 0 < args.timeout <= 30:
        parser.error('timeout must be positive and at most30 seconds')
    if args.move and not (0 <= args.move[0] < 1280 and 0 <= args.move[1] < 720):
        parser.error('coordinates outside1280x720 client surface')
    if args.click and not (0 <= args.click[0] < 1280 and 0 <= args.click[1] < 720):
        parser.error('coordinates outside1280x720 client surface')
    if args.wheel and not (0 <= args.wheel[0] < 1280 and 0 <= args.wheel[1] < 720 and -20 <= args.wheel[2] <= 20):
        parser.error('invalid wheel coordinates or steps outside -20..20')
    stage = args.run / 'client_probe'
    if not (stage / 'client-control').is_file():
        parser.error('run was not started with --client-control')
    data = stage / 'profile/shadPS4/data'
    if not data.is_dir():
        parser.error('client data directory is absent')
    if not args.click and not args.wheel and not args.key and not args.capture and not args.game_seed and not args.move:
        parser.error('choose --move, --click, --wheel, --key, --game-seed or --capture')
    try:
        if args.game_seed:
            game_seed(data, args.game_seed == 'on', args.timeout)
            print('Startup pointer hover policy acknowledged.')
        if args.move:
            move(data, *args.move, args.timeout)
            print('Pointer hover consumed; inspect frame/log for UI result.')
        if args.click:
            click(data, *args.click, args.timeout)
            print('Pointer sequence consumed; inspect frame/log for UI result.')
        if args.wheel:
            wheel(data, *args.wheel, args.timeout)
            print('Wheel event consumed; inspect frame/log for UI result.')
        if args.key:
            key(data, args.key, args.hold_ms, args.timeout, args.key_keepalive)
            print('Key press and automatic release acknowledged; inspect frame for movement.')
        if args.capture:
            print(capture(data, args.timeout))
    except (OSError, RuntimeError, TimeoutError) as error:
        parser.exit(1, f'{error}\n')


if __name__ == '__main__':
    main()
