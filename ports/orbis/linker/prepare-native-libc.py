#!/usr/bin/env python3
"""Create a verified build-only SDK archive without the broken lstat wrapper."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

source, destination = map(Path, sys.argv[1:3])
ar = sys.argv[3]
expected = 'dd3f25830490bc0aab6a87a1bce890a502e2ec874ac8c3169e37210c4e49aef7'
if hashlib.sha256(source.read_bytes()).hexdigest() != expected:
    raise SystemExit('Unaudited SDK libc: refusing archive overlay')
def archive_members(path):
    data=path.read_bytes()
    if not data.startswith(b'!<arch>\n'):
        raise SystemExit('Invalid archive header')
    result=[]; offset=8; names=b''
    while offset<len(data):
        header=data[offset:offset+60]
        if len(header)!=60 or header[58:60]!=b'`\n':
            raise SystemExit('Invalid archive member header')
        size=int(header[48:58]); payload=data[offset+60:offset+60+size]
        if len(payload)!=size:
            raise SystemExit('Truncated archive member')
        name=header[:16].decode().strip(); offset+=60+size+(size&1)
        if name=='//':
            names=payload; continue
        if name in ('/','/SYM64/'):
            continue
        if name.startswith('#1/'):
            length=int(name[3:]); name=payload[:length].rstrip(b'\0').decode(); payload=payload[length:]
        elif name.startswith('/'):
            position=int(name[1:]); name=names[position:names.index(b'/\n',position)].decode()
        else:
            name=name.rstrip('/')
        if not name.startswith('__.SYMDEF'):
            result.append((name,payload))
    return result

members=archive_members(source)
if sum(name=='lstat.lo' for name,_ in members)!=1:
    raise SystemExit('Unexpected SDK lstat member count')
kept=[entry for entry in members if entry[0]!='lstat.lo']
destination.parent.mkdir(parents=True, exist_ok=True)
fd, temporary = tempfile.mkstemp(dir=destination.parent, suffix='.a')
os.close(fd)
try:
    shutil.copyfile(source, temporary)
    subprocess.run([ar, 'd', temporary, 'lstat.lo'], check=True)
    if archive_members(Path(temporary)) != kept:
        raise SystemExit('A retained archive member changed or was reordered')
    if hashlib.sha256(source.read_bytes()).hexdigest() != expected:
        raise SystemExit('SDK archive changed during preparation')
    os.replace(temporary, destination)
    print(f'Preserved {len(kept)} SDK members byte-for-byte; excluded only lstat.lo')
finally:
    if os.path.exists(temporary):
        os.unlink(temporary)
