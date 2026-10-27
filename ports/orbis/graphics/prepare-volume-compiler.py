#!/usr/bin/env python3
"""Build one reviewed PSBC resource-validator change in a private archive copy."""
import hashlib
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys

native, donor_archive, output, sdk = map(Path, sys.argv[1:])
root = native / 'opengnm-psbc'
source = root / 'libpsbc/psbc_compile.c'
manifest = json.loads(Path(__file__).with_name('volume-compiler-origin.json').read_text())
for path, key in [(source, 'source_sha256'), (donor_archive, 'archive_sha256')]:
    if hashlib.sha256(path.read_bytes()).hexdigest() != manifest[key]:
        raise SystemExit(f'PSBC dependency changed; review before building: {path}')
for name, expected in manifest['configuration_sha256'].items():
    if hashlib.sha256((root / name).read_bytes()).hexdigest() != expected:
        raise SystemExit(f'PSBC configuration changed; review before building: {name}')
old = 'tex->sampler_dim != GLSL_SAMPLER_DIM_2D || tex->is_array'
new = '(tex->sampler_dim != GLSL_SAMPLER_DIM_2D && tex->sampler_dim != GLSL_SAMPLER_DIM_3D) || tex->is_array'
text = source.read_text()
if text.count(old) != 1:
    raise SystemExit('Expected one bounded sampler-dimension guard')
folder = output.parent / 'volume-compiler'
folder.mkdir(parents=True, exist_ok=True)
patched = folder / 'psbc_compile.c'
patched.write_text(text.replace(old, new))
# Ask the donor Makefile for its real compile configuration; this read-only
# target does not regenerate headers or modify the donor checkout.
env = dict(os.environ, OO_PS4_TOOLCHAIN=str(sdk))
flags = subprocess.check_output(['make', '-s', '-f', 'Makefile.orbis',
    '--eval=cordial-print-flags: ; @echo $(CC) $(CFLAGS)', 'cordial-print-flags'],
    cwd=root, env=env, text=True)
obj = folder / 'psbc_compile.orbis.o'
subprocess.run([*shlex.split(flags), '-c', str(patched), '-o', str(obj)], cwd=root, check=True)
# Match the donor archive's existing namespace for its C11 thread shim.
thread_obj = folder / 'threads_posix.orbis.o'
thread_obj.write_bytes(subprocess.check_output(['llvm-ar', 'p', str(donor_archive), 'threads_posix.orbis.o']))
names = subprocess.check_output(['llvm-nm', '--defined-only', '--extern-only', '--just-symbol-name', str(thread_obj)], text=True).split()
assert names and all(n.startswith('ps4gl_psbc_') for n in names)
mapping = folder / 'threads.map'
mapping.write_text(''.join(f'{n.removeprefix("ps4gl_psbc_")} {n}\n' for n in names))
subprocess.run(['llvm-objcopy', '--redefine-syms='+str(mapping), str(obj)], check=True)
shutil.copyfile(donor_archive, output)
subprocess.run(['llvm-ar', 'r', str(output), str(obj)], check=True)
