#!/usr/bin/env python3
"""Package the standalone syscall policy fixture without client inputs."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import xml.etree.ElementTree as ET


ROOT = Path(__file__).resolve().parents[2]
FIXTURES = {
    "policy": {
        "target": "syscall_compat_fixture",
        "title_id": "RBDX00901",
        "content_id": "IV0000-RBDX00901_00-SYSCALLFIXTURE01",
        "version": "00.03",
        "title": "Robdux ABI Fixture",
        "package": "Robdux-ABI-Fixture-0.03.pkg",
        "requires_kernel_bridge": False,
    },
    "kernel-bridge": {
        "target": "kernel_bridge_fixture",
        "title_id": "RBDX00902",
        "content_id": "IV0000-RBDX00902_00-BRIDGEFIXTURE001",
        "version": "00.04",
        "title": "Robdux Kernel Bridge Fixture",
        "package": "Robdux-Kernel-Bridge-Fixture-0.04.pkg",
        "requires_kernel_bridge": True,
    },
}


def sha256(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build/orbis")
    parser.add_argument("--fixture", choices=FIXTURES, default="policy")
    parser.add_argument("--output", type=Path, required=True,
                        help="New directory; existing output is rejected")
    parser.add_argument("--sdk", type=Path,
                        default=Path("/opt/openorbis/OpenOrbis/PS4Toolchain"))
    parser.add_argument("--pkgtool", type=Path,
                        default=Path("/opt/pacbrew/ps4/openorbis/bin/linux/PkgTool.Core"))
    args = parser.parse_args()
    fixture = FIXTURES[args.fixture]
    target = fixture["target"]
    title_id = fixture["title_id"]
    content_id = fixture["content_id"]
    version = fixture["version"]

    os.umask(0o077)
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=False)
    stage = output / "stage"
    (stage / "sce_sys/about").mkdir(parents=True)
    (stage / "sce_module").mkdir()
    (stage / "licenses").mkdir()

    eboot = args.build_dir.resolve() / target / "eboot.bin"
    elf = args.build_dir.resolve() / (target + ".elf")
    if not eboot.is_file() or not elf.is_file():
        raise FileNotFoundError("Build " + target + " before packaging")
    shutil.copy2(eboot, stage / "eboot.bin")
    shutil.copy2(ROOT / "ports/orbis/package/icon0.png", stage / "sce_sys/icon0.png")
    shutil.copy2(args.sdk / "samples/piglet/sce_sys/about/right.sprx",
                 stage / "sce_sys/about/right.sprx")
    for name in ("libc.prx", "libSceFios2.prx"):
        shutil.copy2(args.sdk / "samples/SDL2/sce_module" / name,
                     stage / "sce_module" / name)
    shutil.copy2(ROOT / "LICENSE", stage / "licenses/Cordial-LICENSE")
    shutil.copy2(args.sdk / "LICENSE", stage / "licenses/OpenOrbis-LICENSE")

    environment = dict(os.environ, OO_PS4_TOOLCHAIN=str(args.sdk))

    def run(*command):
        subprocess.run([str(item) for item in command], check=True,
                       cwd=stage, env=environment)

    sfo = stage / "sce_sys/param.sfo"
    run(args.pkgtool, "sfo_new", sfo)
    for key, value in {
            "APP_TYPE": 1, "ATTRIBUTE": 0, "DOWNLOAD_DATA_SIZE": 0,
            "SYSTEM_VER": 0}.items():
        run(args.pkgtool, "sfo_setentry", sfo, key, "--type", "Integer",
            "--maxsize", 4, "--value", value)
    for key, size, value in (
            ("APP_VER", 8, version), ("VERSION", 8, version),
            ("CATEGORY", 4, "gd"), ("CONTENT_ID", 48, content_id),
            ("TITLE_ID", 12, title_id),
            ("TITLE", 128, fixture["title"])):
        run(args.pkgtool, "sfo_setentry", sfo, key, "--type", "Utf8",
            "--maxsize", size, "--value", value)

    files = {path.relative_to(stage).as_posix(): sha256(path)
             for path in sorted(stage.rglob("*")) if path.is_file()}
    required = {"eboot.bin", "sce_sys/param.sfo", "sce_sys/icon0.png",
                "sce_sys/about/right.sprx", "sce_module/libc.prx",
                "sce_module/libSceFios2.prx"}
    if not required.issubset(files):
        raise ValueError("Incomplete OpenOrbis application layout: " +
                         str(sorted(required - set(files))))
    gp4 = output / "package.gp4"
    run(args.sdk / "bin/linux/create-gp4", "-out=" + str(gp4),
        "--content-id=" + content_id,
        "--files", "eboot.bin sce_sys/param.sfo sce_sys/icon0.png")
    tree = ET.parse(gp4)
    entries = tree.getroot().find("files")
    directories = tree.getroot().find("rootdir")
    entries.clear()
    directories.clear()
    for name in files:
        ET.SubElement(entries, "file", targ_path=name,
                      orig_path=str(stage / name))
        node = directories
        for part in Path(name).parts[:-1]:
            child = next((entry for entry in node
                          if entry.attrib.get("targ_name") == part), None)
            if child is None:
                child = ET.SubElement(node, "dir", targ_name=part)
            node = child
    ET.indent(tree)
    tree.write(gp4, encoding="utf-8", xml_declaration=True)
    run(args.pkgtool, "pkg_build", gp4, output)

    package = output / fixture["package"]
    (output / (content_id + ".pkg")).rename(package)
    digest = sha256(package)
    (output / (package.name + ".sha256")).write_text(
        digest + "  " + package.name + "\n")
    manifest = {
        "fixture": args.fixture,
        "title_id": title_id,
        "content_id": content_id,
        "version": version,
        "package": str(package),
        "stage": str(stage),
        "sha256": digest,
        "bytes": package.stat().st_size,
        "elf_sha256": sha256(elf),
        "eboot_sha256": sha256(eboot),
        "files": files,
        "client_inputs": False,
        "kernel_changes": False,
        "requires_kernel_bridge": fixture["requires_kernel_bridge"],
        "physical_run_verified": False,
    }
    (output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    print(json.dumps(manifest, indent=2))


if __name__ == "__main__":
    main()
