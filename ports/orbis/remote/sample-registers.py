#!/usr/bin/env python3
"""Bounded read-only register/stack snapshot of a fingerprinted Robdux process.

Use the host's PS4-only callback relay, port 755 to localhost:1755. The 1.3.2
debugger consumes SIGSTOP without emitting an interrupt packet; do not wait
for that packet. Register commands still have to succeed. Always detach.
"""
import argparse
import json
import os
from pathlib import Path
import socket
import struct
import subprocess
import sys
import time

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--host', default='192.168.32.229')
p.add_argument('--pid', type=int, required=True)
p.add_argument('--elf', type=Path, required=True)
p.add_argument('--output', type=Path, required=True)
p.add_argument('--devkit', type=Path, default=Path.home()/'ps4-remote-devkit')
p.add_argument('--callback-port', type=int, default=1755)
a = p.parse_args()
os.umask(0o077)
if a.output.exists():
    p.error('Output already exists; preserve previous snapshots')
sys.path.insert(0, str(a.devkit/'tools/ps4remote/probe'))
from debug_client import DebugClient, cstr

blob = a.elf.read_bytes()
symbols = {}
for line in subprocess.check_output(['nm', '-an', str(a.elf)], text=True).splitlines():
    fields = line.split()
    if len(fields) == 3:
        symbols[fields[2]] = int(fields[0], 16)
assert blob[:6] == b'\x7fELF\x02\x01'
phoff = struct.unpack_from('<Q', blob, 32)[0]
phsize, phcount = struct.unpack_from('<HH', blob, 54)
segments = [struct.unpack_from('<IIQQQQQQ', blob, phoff+i*phsize) for i in range(phcount)]

c = DebugClient(a.host, timeout=5)
listener = socket.socket()
event = None
attached = False
r = dict(pid=a.pid, threads=[], started=time.time(), detached=False)
try:
    r['identity'] = c.identity(a.pid, 'RBDX00002')
    maps = c.maps(a.pid)
    base = next(m['start'] for m in maps if m['name'] == 'executable' and m['prot'] == 5)
    for name in ('main', 'cordial_gl_present_count', 'cordial_egl_presentations'):
        address = symbols[name]
        segment = next(s for s in segments if s[0] == 1 and s[3] <= address and address+64 <= s[3]+s[5])
        offset = segment[2]+address-segment[3]
        assert c.read(a.pid, base+address, 64) == blob[offset:offset+64], 'ELF fingerprint mismatch'
    r['base'] = base
    listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    listener.bind(('127.0.0.1', a.callback_port))
    listener.listen(1)
    listener.settimeout(5)
    c.send(0xBDBB0001, struct.pack('<I', a.pid)); c.status(); attached = True
    event, _ = listener.accept()
    c.send(0xBDBB0500, struct.pack('<IB', a.pid, 1)); c.status()
    time.sleep(0.05)
    c.send(0xBDBB0005); c.status(); count, = c.unpack('<I')
    assert count < 128
    tids = c.unpack('<'+'I'*count)
    deadline = time.monotonic()+10
    for tid in tids:
        if time.monotonic() > deadline:
            r['truncated'] = True
            break
        c.send(0xBDBB0011, struct.pack('<I', tid)); c.status()
        actual, priority, name = c.unpack('<II32s'); assert actual == tid
        c.send(0xBDBB0008, struct.pack('<I', tid)); c.status(); raw = c.receive(176)
        rbp, = struct.unpack_from('<Q', raw, 80)
        rip, = struct.unpack_from('<Q', raw, 136)
        rsp, = struct.unpack_from('<Q', raw, 160)
        frames = [rip]
        mapping = next((m for m in maps if m['start'] <= rsp < m['end'] and m['prot'] & 1), None)
        if mapping:
            size = min(mapping['end']-rsp, 65536)
            data = c.read(a.pid, rsp, size)
            for _ in range(35):
                if not rsp <= rbp <= rsp+size-16:
                    break
                nxt, pc = struct.unpack_from('<QQ', data, rbp-rsp)
                if nxt <= rbp or not any(m['start'] <= pc < m['end'] and m['prot'] & 4 for m in maps):
                    break
                frames.append(pc); rbp = nxt
        r['threads'].append(dict(tid=tid, name=cstr(name), priority=priority, frames=frames))
finally:
    try:
        if attached:
            c.send(0xBDBB0002); c.status(); r['detached'] = True
    finally:
        c.close(); listener.close()
        if event:
            event.close()
        r['finished'] = time.time()
        with a.output.open('x') as f:
            json.dump(r, f, indent=2)
print(json.dumps(dict(output=str(a.output), threads=len(r['threads']), detached=r['detached'])))
