#!/usr/bin/env python3
"""Refuse to package an ELF which binds lstat to the SDK's failure stub."""
import subprocess
import sys

elf, readelf = sys.argv[1:3]
text = subprocess.check_output([readelf, '--dyn-syms', '--wide', elf], text=True)
rows = [line.split() for line in text.splitlines()]
rows = [row for row in rows if len(row) >= 8 and row[7] == 'lstat']
if len(rows) != 1 or rows[0][6] != 'UND':
    raise SystemExit('lstat must be a native undefined import, not the SDK libc wrapper')
dynamic = subprocess.check_output([readelf, '--dynamic', '--wide', elf], text=True)
if '[libkernel.so]' not in dynamic:
    raise SystemExit('Missing libkernel dependency for native lstat')
print('Verified native lstat import from libkernel; SDK wrapper absent')
