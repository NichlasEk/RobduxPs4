#!/usr/bin/env python3
"""Compare ELF imports with registrations captured by a native client probe."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess


def digest(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--library", required=True, type=Path)
    parser.add_argument("--report", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    report = json.loads(args.report.read_text())
    runs = [r for r in report["results"] if r["probe"] == "client_probe"]
    if len(runs) != 1 or not report["completed"] or not runs[0]["cleanup_complete"]:
        parser.error("expected one completed, cleaned-up client probe")
    run = runs[0]
    client_hash = digest(args.library)
    if run["guest_libraries"].get("libroblox.so") != client_hash:
        parser.error("library hash does not match the executed client input")
    log = Path(run["log"])
    inventory = log.with_name("cordial-client-providers.tsv")
    providers = {}
    for line in inventory.read_text().splitlines():
        symbol, library = line.split("\t")
        providers.setdefault(symbol, []).append(library)
    marker = re.search(r"PASS provider inventory written: (\d+) distinct symbols", log.read_text())
    if not marker or int(marker[1]) != len(providers):
        parser.error("inventory does not match the completed guest log")
    listing = subprocess.run(
        ["readelf", "--dyn-syms", "--wide", str(args.library)],
        check=True, text=True, capture_output=True,
    ).stdout
    strong, weak = set(), set()
    for line in listing.splitlines():
        fields = line.split()
        if len(fields) < 8 or fields[6] != "UND":
            continue
        name = fields[7].split("@")[0]
        if fields[4] == "GLOBAL":
            strong.add(name)
        elif fields[4] == "WEAK":
            weak.add(name)
    if not strong:
        parser.error("no strong dynamic imports found")
    result = {
        "library_sha256": client_hash,
        "report": str(args.report),
        "probe_eboot_sha256": run["eboot_sha256"],
        "provider_inventory_sha256": digest(inventory),
        "registered_symbols": len(providers),
        "strong_imports": len(strong),
        "weak_imports": len(weak),
        "strong_without_registration_count": len(strong - providers.keys()),
        "strong_without_registration": sorted(strong - providers.keys()),
        "weak_without_registration": sorted(weak - providers.keys()),
        "limits": "Registration inventory only: not symbol-version/dependency resolution, execution, dynamic lookups, constructors, JNI or gameplay proof. Linker builtins can be absent from this list.",
    }
    args.output.write_text(json.dumps(result, indent=2) + "\n")
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
