#!/usr/bin/env python3
"""Restore v5-r2 sysents after a fixture exit before authenticated rollback.

This is an explicit crash-recovery path. It accepts only the complete measured
v5-r2 wrapper layout, requires the fixture to be absent, compares every entry
twice, restores five data slots before control slot 263, and verifies each
48-byte write immediately. No process memory is read or modified.
"""
import argparse
import datetime
import hashlib
import json
import os
from pathlib import Path
import struct
import sys


SYSENT_OFFSET = 0x10F92F0
SYSENT_SIZE = 0x30
CMD_KERN_BASE = 0xBDCC0001
CMD_KERN_READ = 0xBDCC0002
CMD_KERN_WRITE = 0xBDCC0003
WRAPPER_OFFSETS = {263: 0x000, 257: 0x580, 264: 0x838,
                   3: 0x8B0, 8: 0x960, 138: 0xA60}
WRAPPER_NARGS = {264: 2}
PS4DEBUG_PROC_LIST_OFFSET = 0x298
STOCK_SHAPES = {
    0: (0, 0x28BB50, 0, 0, 1),
    3: (3, 0x2B2020, 0, 1, 1),
    8: (0, 0x28BB50, 4, 0, 1),
    138: (2, 0x1F6270, 49, 0, 1),
    263: (0, 0x28BB50, 0, 0, 4),
    264: (0, 0x28BB50, 0, 0, 4),
}
RESTORE_ORDER = (3, 8, 138, 257, 264, 263)


def utc():
    return datetime.datetime.now(datetime.timezone.utc).isoformat()


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def read_kernel(client, address, length):
    client.send(CMD_KERN_READ, struct.pack("<QI", address, length))
    client.status()
    return client.receive(length)


def sysent(narg, call, auevent=0, flags=0, thrcnt=1):
    data = bytearray(SYSENT_SIZE)
    struct.pack_into("<I", data, 0x00, narg)
    struct.pack_into("<Q", data, 0x08, call)
    struct.pack_into("<H", data, 0x10, auevent)
    struct.pack_into("<I", data, 0x28, flags)
    struct.pack_into("<I", data, 0x2C, thrcnt)
    return bytes(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="192.168.32.229")
    parser.add_argument("--journal", type=Path, required=True)
    parser.add_argument("--devkit", type=Path,
                        default=Path.home() / "ps4-remote-devkit")
    args = parser.parse_args()
    os.umask(0o077)
    if args.journal.exists():
        parser.error("journal already exists; refusing an ambiguous retry")

    record = {"started": utc(), "state": "preflight", "writes_sent": 0,
              "restore_order": list(RESTORE_ORDER), "entries": {}}

    def save():
        args.journal.parent.mkdir(parents=True, exist_ok=True)
        mode = "x" if not args.journal.exists() else "w"
        with args.journal.open(mode) as output:
            json.dump(record, output, indent=2)
            output.write("\n")

    save()
    sys.path.insert(0, str(args.devkit / "tools/ps4remote/probe"))
    from debug_client import DebugClient

    client = DebugClient(args.host, timeout=5)
    try:
        identity = client.version()
        if identity["firmware_raw"] != 960:
            raise RuntimeError("firmware is not 9.60")
        record["debugger"] = identity
        for process in client.processes():
            if process["name"] == "eboot.bin" and \
                    client.info(process["pid"])["title_id"] == "RBDX00902":
                raise RuntimeError("fixture still runs; refusing recovery")

        client.send(CMD_KERN_BASE)
        client.status()
        kernel_base, = client.unpack("<Q")
        sysent_base = kernel_base + SYSENT_OFFSET
        addresses = {slot: sysent_base + slot * SYSENT_SIZE
                     for slot in RESTORE_ORDER}
        before = {slot: read_kernel(client, addresses[slot], SYSENT_SIZE)
                  for slot in RESTORE_ORDER}
        payload_base = struct.unpack_from("<Q", before[263], 0x08)[0]

        for slot, offset in WRAPPER_OFFSETS.items():
            expected = sysent(WRAPPER_NARGS.get(slot, 8),
                              payload_base + offset)
            if before[slot] != expected:
                raise RuntimeError(
                    f"slot {slot} does not match the complete v5-r2 wrapper"
                )
        for slot in RESTORE_ORDER:
            if read_kernel(client, addresses[slot], SYSENT_SIZE) != before[slot]:
                raise RuntimeError(f"slot {slot} changed before recovery")

        restored = {}
        for slot, shape in STOCK_SHAPES.items():
            narg, call_offset, auevent, flags, thrcnt = shape
            restored[slot] = sysent(narg, kernel_base + call_offset,
                                    auevent, flags, thrcnt)
        restored[257] = sysent(8, payload_base + PS4DEBUG_PROC_LIST_OFFSET)

        record.update({
            "kernel_base": f"0x{kernel_base:016x}",
            "payload_base": f"0x{payload_base:016x}",
            "state": "compare_before_write_passed",
        })
        for slot in RESTORE_ORDER:
            record["entries"][str(slot)] = {
                "wrapper_sha256": sha256(before[slot]),
                "restore_sha256": sha256(restored[slot]),
            }
        save()

        for slot in RESTORE_ORDER:
            client.send(CMD_KERN_WRITE,
                        struct.pack("<QI", addresses[slot], SYSENT_SIZE))
            client.status()
            client.sock.sendall(restored[slot])
            record["writes_sent"] += 1
            record["last_written_slot"] = slot
            record["state"] = "write_sent_readback_pending"
            save()
            client.status()
            readback = read_kernel(client, addresses[slot], SYSENT_SIZE)
            if readback != restored[slot]:
                raise RuntimeError(f"slot {slot} readback mismatch")
            record["entries"][str(slot)]["readback_verified"] = True
            save()
        record["state"] = "all_entries_restored_and_readback_verified"
    except Exception as error:
        record["state"] = "unconfirmed"
        record["error"] = str(error)
    finally:
        client.close()
        record["finished"] = utc()
        save()

    print(json.dumps(record, indent=2))
    return 0 if record["state"] == \
        "all_entries_restored_and_readback_verified" else 1


if __name__ == "__main__":
    raise SystemExit(main())
