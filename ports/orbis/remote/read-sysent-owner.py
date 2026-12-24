#!/usr/bin/env python3
"""Read-only ps4debug-NG sysent ownership snapshot for the Robdux ABI bridge.

This tool sends only version, process-list, kernel-base, and kernel-read
commands.  It never sends CMD_KERN_WRITE.  Firmware and debugger identity are
checked before the six data entries and bridge-control entry are read.
"""
import argparse
import datetime
import hashlib
import json
import os
from pathlib import Path
import struct
import sys


FW_SYSENT_OFFSETS = {
    960: 0x10F92F0,
    1352: 0x1102B70,
}
SYSENT_SIZE = 0x30
SLOTS = (0, 3, 8, 138, 257, 263, 264)
CMD_KERN_BASE = 0xBDCC0001
CMD_KERN_READ = 0xBDCC0002


def utc():
    return datetime.datetime.now(datetime.timezone.utc).isoformat()


def decode_sysent(data):
    if len(data) != SYSENT_SIZE:
        raise ValueError("sysent size mismatch")
    return {
        "sy_narg": struct.unpack_from("<I", data, 0x00)[0],
        "sy_call": struct.unpack_from("<Q", data, 0x08)[0],
        "sy_auevent": struct.unpack_from("<H", data, 0x10)[0],
        "sy_systrace_args_func": struct.unpack_from("<Q", data, 0x18)[0],
        "sy_entry": struct.unpack_from("<I", data, 0x20)[0],
        "sy_return": struct.unpack_from("<I", data, 0x24)[0],
        "sy_flags": struct.unpack_from("<I", data, 0x28)[0],
        "sy_thrcnt": struct.unpack_from("<I", data, 0x2C)[0],
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="192.168.32.229")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument(
        "--devkit",
        type=Path,
        default=Path.home() / "ps4-remote-devkit",
    )
    args = parser.parse_args()

    os.umask(0o077)
    if args.output.exists():
        parser.error("output already exists; preserve the previous snapshot")
    args.output.mkdir(parents=True)

    sys.path.insert(0, str(args.devkit / "tools/ps4remote/probe"))
    from debug_client import DebugClient

    record = {
        "started": utc(),
        "host": args.host,
        "operation": "read_only_sysent_owner_snapshot",
        "writes_sent": 0,
        "slots": {},
    }
    client = DebugClient(args.host, timeout=5)
    try:
        record["debugger"] = client.version()
        fw = record["debugger"]["firmware_raw"]
        if fw not in FW_SYSENT_OFFSETS:
            raise RuntimeError(f"firmware {fw} is not a pinned target (960 or 1352)")
        if (
            "ps4debug-NG by OSR v1.3.2" not in record["debugger"]["branding"]
            and "ps4debug-NG by Pharaoh2k v1.3.5" not in record["debugger"]["branding"]
        ):
            raise RuntimeError("debugger is not pinned ps4debug-NG 1.3.2 or 1.3.5")

        processes = client.processes()
        record["process_count"] = len(processes)
        record["eboot_identities"] = [
            client.info(item["pid"])
            for item in processes
            if item["name"] == "eboot.bin"
        ]
        record["robdux_processes"] = [
            item
            for item in record["eboot_identities"]
            if item["title_id"] == "RBDX00002"
        ]
        if record["robdux_processes"]:
            raise RuntimeError("Robdux is running; refusing the clean-state read")

        client.send(CMD_KERN_BASE)
        client.status()
        kernel_base, = client.unpack("<Q")
        if kernel_base < 0xFFFFFFFF80000000:
            raise RuntimeError("kernel base is outside the expected high range")
        sysent_offset = FW_SYSENT_OFFSETS[fw]
        sysent_base = kernel_base + sysent_offset
        record["kernel_base"] = f"0x{kernel_base:016x}"
        record["sysent_base"] = f"0x{sysent_base:016x}"
        record["sysent_offset"] = f"0x{sysent_offset:x}"

        for slot in SLOTS:
            address = sysent_base + slot * SYSENT_SIZE
            client.send(CMD_KERN_READ, struct.pack("<QI", address, SYSENT_SIZE))
            client.status()
            data = client.receive(SYSENT_SIZE)
            path = args.output / f"sysent-{slot}.bin"
            with path.open("xb") as output:
                output.write(data)
            decoded = decode_sysent(data)
            decoded["address"] = f"0x{address:016x}"
            decoded["sy_call"] = f"0x{decoded['sy_call']:016x}"
            decoded["sy_systrace_args_func"] = (
                f"0x{decoded['sy_systrace_args_func']:016x}"
            )
            decoded["bytes"] = len(data)
            decoded["sha256"] = hashlib.sha256(data).hexdigest()
            decoded["raw_file"] = path.name
            record["slots"][str(slot)] = decoded
        record["state"] = "returned"
    except Exception as error:
        record["state"] = "unconfirmed"
        record["error"] = str(error)
    finally:
        client.close()
        record["finished"] = utc()
        journal = args.output / "snapshot.json"
        with journal.open("x") as output:
            json.dump(record, output, indent=2)
            output.write("\n")

    print(json.dumps({"output": str(args.output), **record}, indent=2))
    return 0 if record["state"] == "returned" else 1


if __name__ == "__main__":
    raise SystemExit(main())
