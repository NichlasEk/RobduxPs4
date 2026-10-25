#!/usr/bin/env python3
"""Compare metadata imports with exports from the compiled host provider probe.

This never loads the input ELF or claims runtime compatibility. The probe prints
the same symbol tables used by the native provider; no source-text scraping.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess


def inventory(text):
    symbols = {}
    for line in text.splitlines():
        fields = line.split("\t")
        if len(fields) != 2 or fields[0] not in ("libc.so", "libm.so", "libandroid.so", "liblog.so", "libdl.so", "libmediandk.so"):
            raise ValueError("invalid provider inventory line")
        library, name = fields
        if not name or name in symbols:
            raise ValueError("empty or duplicate provider symbol")
        symbols[name] = library
    if not symbols:
        raise ValueError("empty provider inventory")
    return symbols


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("preflight", type=Path)
    parser.add_argument("--provider", required=True, type=Path, action="append",
                        help="trusted locally built host provider probe executable")
    args = parser.parse_args()
    metadata = json.loads(args.preflight.read_text())
    imports = metadata["imports"]
    if not isinstance(imports, list) or not all(isinstance(x, str) and x for x in imports):
        raise ValueError("preflight imports must be a list of symbol names")
    exports = {}
    providers = []
    for path in args.provider:
        executable = path.resolve(strict=True)
        result = subprocess.run([str(executable), "--symbols"], check=True,
                                capture_output=True, text=True, timeout=10)
        addition = inventory(result.stdout)
        if exports.keys() & addition.keys():
            raise ValueError("duplicate symbol across provider executables")
        exports.update(addition)
        providers.append({"path": str(executable),
                          "sha256": hashlib.sha256(executable.read_bytes()).hexdigest()})
    matched = {name: exports[name] for name in sorted(set(imports) & exports.keys())}
    missing = sorted(set(imports) - exports.keys())
    print(json.dumps({
        "input_metadata_sha256": hashlib.sha256(args.preflight.read_bytes()).hexdigest(),
        "input_elf_sha256_from_metadata": metadata["sha256"],
        "provider_executables": providers,
        "unique_imports": len(set(imports)),
        "matched_count": len(matched),
        "missing_count": len(missing),
        "matched_provider_symbols": matched,
        "missing_symbols": missing,
        "runtime_compatibility_verified": False,
        "note": "Name coverage only. Partial pthread semantics, errno/fenv and Android APIs remain gaps."
    }, indent=2))


if __name__ == "__main__":
    main()
