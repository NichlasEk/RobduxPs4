#!/usr/bin/env python3
"""Adapt reviewed PSBC resource and fragment semantics in a private archive copy."""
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
text=text.replace(old,new)
# Texture bank grows to 32 bindings; UBOs retain 0..15 to avoid overlapping it.
# Runtime allocates 256 + 32*64 bytes using the unchanged bank addressing ABI.
texture_limit='var->data.binding >= 16'
if text.count(texture_limit)!=1:raise SystemExit('Expected one texture binding guard')
text=text.replace(texture_limit,'var->data.binding >= 32')

# The existing RADV/ACO path implements explicit gradients and bias. Enable only the
# measured float, non-array 2D fragment case; retain all descriptor checks.
guard_old='(tex->op != nir_texop_tex && tex->op != nir_texop_txl)'
guard_new='(tex->op != nir_texop_tex && tex->op != nir_texop_txl && !((tex->op == nir_texop_txd || tex->op == nir_texop_txb) && tex->sampler_dim == GLSL_SAMPLER_DIM_2D))'
if text.count(guard_old)!=1:
    raise SystemExit('Expected one texture operation guard')
text=text.replace(guard_old,guard_new)

flat_old='if (base < 32) inputs[base].semantic = nir_intrinsic_io_semantics(intr).location;'
flat_new='if (base < 32) {\n                        inputs[base].semantic = nir_intrinsic_io_semantics(intr).location;\n                        inputs[base].isflatshaded = intr->intrinsic == nir_intrinsic_load_input;\n                    }'
if text.count(flat_old)!=1:
    raise SystemExit('Expected one fragment interpolation semantic writer')
text=text.replace(flat_old,flat_new)
# ACO needs an export format for every written color location. The donor
# configures MRT0 only, silently eliminating otherwise valid MRT1..7 stores.
# Preserve sparse output locations; do not compact them or invent outputs.
mrt_old='gfx_state.ps.epilog.spi_shader_col_format = V_028714_SPI_SHADER_FP16_ABGR;'
mrt_new='''gfx_state.ps.epilog.spi_shader_col_format = 0;
    if (mesa_stage == MESA_SHADER_FRAGMENT) {
        uint64_t colors = (nir->info.outputs_written >> FRAG_RESULT_DATA0) & 0xff;
        if (nir->info.outputs_written & (UINT64_C(1) << FRAG_RESULT_COLOR)) colors |= 1;
        for (unsigned rt = 0; rt < 8; ++rt)
            if (colors & (UINT64_C(1) << rt))
                gfx_state.ps.epilog.spi_shader_col_format |= V_028714_SPI_SHADER_FP16_ABGR << (4 * rt);
    }'''
if text.count(mrt_old)!=1:
    raise SystemExit('Expected one standalone fragment export-format assignment')
text=text.replace(mrt_old,mrt_new)
# Mesa lowers front_face to a floating point sign test (and +/-1 for fsign).
# Select the matching GCN encoding, not integer 0/1 (a flushed denormal).
face_old='S_0286E0_FRONT_FACE_ALL_BITS(1)'
if text.count(face_old)!=1:
    raise SystemExit('Expected one fragment face encoding writer')
patched.write_text(text.replace(face_old,'S_0286E0_FRONT_FACE_ALL_BITS(0)'))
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

# WQM hoisting returns a scalar, including its component selection. Returning
# the whole vector here made the caller extract X for every texture axis.
coords = (root / 'src/amd/common/nir/ac_nir_lower_tex_coords.c').read_text()
old_coords = 'return &info.load->def;'
if coords.count(old_coords) != 1:
    raise SystemExit('Expected one WQM coordinate load return')
coords_source = folder / 'ac_nir_lower_tex_coords.c'
coords_source.write_text(coords.replace(old_coords, 'return nir_mov_scalar(b, scalar);'))
coords_obj = folder / 'ac_nir_lower_tex_coords.orbis.o'
subprocess.run([*shlex.split(flags), '-c', str(coords_source), '-o', str(coords_obj)], cwd=root, check=True)
subprocess.run(['llvm-objcopy', '--redefine-syms='+str(mapping), str(coords_obj)], check=True)
subprocess.run(['llvm-ar', 'r', str(output), str(coords_obj)], check=True)
