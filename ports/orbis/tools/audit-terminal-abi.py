#!/usr/bin/env python3
"""Measure installed terminal headers without executing a target binary.

This is an ABI inventory, not a terminal-behaviour test. The optional BSD header
must come from the pinned public source in runtime/TERMINALS.md.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--sdk', type=Path, default=Path('/opt/openorbis/OpenOrbis/PS4Toolchain'))
parser.add_argument('--ndk-sysroot', type=Path, default=Path('/opt/android-ndk/toolchains/llvm/prebuilt/linux-x86_64/sysroot'))
parser.add_argument('--bsd-header', type=Path)
args = parser.parse_args()
fields = {
    'bytes': 'sizeof(struct termios)', 'alignment': '_Alignof(struct termios)',
    'cc_offset': '__builtin_offsetof(struct termios,c_cc)', 'cc_count': 'NCCS',
    'VINTR': 'VINTR', 'VEOF': 'VEOF', 'VMIN': 'VMIN', 'VTIME': 'VTIME',
    'IXON': 'IXON', 'ONLCR': 'ONLCR', 'ICANON': 'ICANON',
    'CS8': 'CS8', 'B9600': 'B9600',
}
variants = {
    'android': ('#include <termios.h>', ['--target=x86_64-linux-android28', '--sysroot='+str(args.ndk_sysroot)]),
    'sdk': ('#include <termios.h>', ['--target=x86_64-pc-freebsd12-elf', '--sysroot='+str(args.sdk), '-isystem', str(args.sdk/'include')]),
    'host': ('#include <termios.h>', []),
}
if args.bsd_header:
    if hashlib.sha256(args.bsd_header.read_bytes()).hexdigest() != '506f8d4b8e593c2eb48a87b15034f6434c6b8e295e2f00e94e9709e1e918fc48':
        parser.error('BSD header does not match the pinned reference')
    variants['freebsd_reference'] = ('#include '+json.dumps(str(args.bsd_header.resolve())), [])
result = {'scope': 'Compiler header measurements only; no physical Orbis ABI or terminal behaviour proof', 'layouts': {}}
with tempfile.TemporaryDirectory(prefix='cordial-terminal-abi-') as directory:
    root = Path(directory)
    for name, (include, flags) in variants.items():
        source, obj, data = root/'audit.c', root/'audit.o', root/'audit.bin'
        source.write_text(include+'\n__attribute__((section(".cordial_terminal_abi"),used))\nconst unsigned int layout[] = {'+','.join(fields.values())+'};\n')
        subprocess.run(['clang', *flags, '-std=c11', '-D_GNU_SOURCE', '-c', str(source), '-o', str(obj)], check=True)
        subprocess.run(['llvm-objcopy', '--dump-section', '.cordial_terminal_abi='+str(data), str(obj)], check=True)
        values = struct.unpack('<'+'I'*len(fields), data.read_bytes())
        result['layouts'][name] = dict(zip(fields, values))
result['sdk_libc_sha256'] = hashlib.sha256((args.sdk/'lib/libc.a').read_bytes()).hexdigest()
if args.bsd_header:
    result['bsd_header_sha256'] = hashlib.sha256(args.bsd_header.read_bytes()).hexdigest()
print(json.dumps(result, indent=2))
