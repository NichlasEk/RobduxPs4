#!/usr/bin/env python3
"""Reject accidental native long-double/compiler-runtime references after renaming."""
import subprocess
import sys
from pathlib import Path
mapping = Path(sys.argv[2]).read_text().splitlines()
allowed = {line.split()[1] for line in mapping if line.split()[0] != 'powl'}
undefined = {line.split()[-1] for line in subprocess.check_output(['nm', '-u', sys.argv[1]], text=True).splitlines() if line.split()}
if undefined - allowed:
    raise SystemExit('Unisolated power imports: ' + ', '.join(sorted(undefined - allowed)))
print('Verified binary128 power object uses only isolated SoftFloat adapters')
