#!/usr/bin/env python3
"""Read-only ELF preflight for the experimental 16 KiB Orbis loader.

Requires pyelftools. Does not load code, alter the library or certify that its
imports have implementations. JSON stays local unless deliberately published.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import sys

from elftools.elf.elffile import ELFFile
from elftools.elf.dynamic import DynamicSection
from elftools.elf.relocation import RelocationSection
from elftools.elf.sections import SymbolTableSection

PAGE = 16384


def inspect(path):
    blockers, notes, loads, needed, imports = [], [], [], [], []
    relocations = Counter()
    dynamic_tags = []
    with path.open('rb') as stream:
        digest = hashlib.file_digest(stream, 'sha256').hexdigest()
        # file_digest may bypass the stream position; get size separately.
        stream.seek(0, 2)
        size = stream.tell()
        stream.seek(0)
        elf = ELFFile(stream)
        if elf.elfclass != 64 or not elf.little_endian or elf['e_machine'] != 'EM_X86_64':
            blockers.append('requires little-endian x86-64 ELF')
        if elf['e_type'] != 'ET_DYN':
            blockers.append('requires an ET_DYN shared library')
        tls = False
        for index, segment in enumerate(elf.iter_segments()):
            kind = segment['p_type']
            if segment['p_offset'] + segment['p_filesz'] > size:
                raise ValueError('segment extends past EOF')
            if kind == 'PT_TLS':
                tls = True
                blockers.append('native PT_TLS is unsupported')
            if kind != 'PT_LOAD' or not segment['p_memsz']:
                continue
            entry = {key: int(segment['p_' + key]) for key in
                     ('offset', 'vaddr', 'filesz', 'memsz', 'flags', 'align')}
            entry['index'] = index
            loads.append(entry)
            if entry['filesz'] > entry['memsz']:
                raise ValueError('PT_LOAD filesz exceeds memsz')
            if entry['offset'] % PAGE != entry['vaddr'] % PAGE:
                blockers.append(f'PT_LOAD {index}: file/virtual offsets disagree at 16 KiB')
            if entry['align'] < PAGE:
                notes.append(f'PT_LOAD {index}: declared alignment below 16 KiB')
        if not loads:
            blockers.append('no loadable segments')
        for i, a in enumerate(loads):
            for b in loads[:i]:
                start = max(a['vaddr'] // PAGE, b['vaddr'] // PAGE)
                end = min((a['vaddr'] + a['memsz'] + PAGE - 1) // PAGE,
                          (b['vaddr'] + b['memsz'] + PAGE - 1) // PAGE)
                if start < end:
                    blockers.append(f"PT_LOAD {a['index']}/{b['index']}: shared 16 KiB host page needs mapping policy")
        has_dynamic = False
        for section in elf.iter_sections():
            if isinstance(section, DynamicSection):
                has_dynamic = True
                for tag in section.iter_tags():
                    dynamic_tags.append(str(tag.entry.d_tag))
                    if tag.entry.d_tag == 'DT_NEEDED':
                        needed.append(tag.needed)
                    if tag.entry.d_tag == 'DT_TEXTREL':
                        notes.append('text relocations require review')
            if isinstance(section, SymbolTableSection) and section['sh_type'] == 'SHT_DYNSYM':
                for symbol in section.iter_symbols():
                    if symbol['st_shndx'] == 'SHN_UNDEF' and symbol.name:
                        imports.append(symbol.name)
            if isinstance(section, RelocationSection):
                for relocation in section.iter_relocations():
                    relocations[str(relocation['r_info_type'])] += 1
        if not has_dynamic:
            blockers.append('dynamic metadata not inspected: missing section table/dynamic section')
        # This tool reports numeric relocation IDs; it does not claim the
        # current runtime implements every relocation or imported function.
        return dict(sha256=digest, bytes=size, machine=elf['e_machine'],
                    page_bytes=PAGE, native_tls=tls, load_segments=loads,
                    needed=sorted(set(needed)), imports=sorted(set(imports)),
                    dynamic_tags=sorted(set(dynamic_tags)),
                    standard_relocation_counts=dict(sorted(relocations.items())),
                    packed_relocations_decoded=False,
                    blockers=blockers, notes=notes,
                    layout_gate_passed=not blockers,
                    runtime_compatibility_verified=False)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('library', type=Path)
    args = parser.parse_args()
    try:
        report = inspect(args.library)
    except Exception as error:
        print(json.dumps({'inspection_failed': str(error), 'runtime_compatibility_verified': False}))
        return 2
    print(json.dumps(report, indent=2))
    return 0 if report['layout_gate_passed'] else 1


if __name__ == '__main__':
    sys.exit(main())
