#!/usr/bin/env python3
"""Restore stock firmware-9.60 sysent 263 after the fixture restored 257.

The script refuses to write while the fixture runs, validates every wrapped
data slot, compares slot 263 twice, writes exactly one 48-byte entry, and
requires exact readback. It never modifies a data slot.
"""
import argparse
import datetime
import hashlib
import json
import os
from pathlib import Path
import struct
import sys


SYSENT_SIZE = 0x30
DATA_SLOTS = (0, 3, 8, 138, 257, 264)
FIRMWARE_TABLES = {
    960: {
        "sysent_offset": 0x10F92F0,
        "stock_263_call_offset": 0x28BB50,
        "stock_data_shapes": {
            0: {"sy_narg": 0, "call_offset": 0x28BB50, "sy_auevent": 0,
                "sy_flags": 0, "sy_thrcnt": 1},
            3: {"sy_narg": 3, "call_offset": 0x2B2020, "sy_auevent": 0,
                "sy_flags": 1, "sy_thrcnt": 1},
            8: {"sy_narg": 0, "call_offset": 0x28BB50, "sy_auevent": 4,
                "sy_flags": 0, "sy_thrcnt": 1},
            138: {"sy_narg": 2, "call_offset": 0x1F6270, "sy_auevent": 49,
                  "sy_flags": 0, "sy_thrcnt": 1},
            264: {"sy_narg": 0, "call_offset": 0x28BB50, "sy_auevent": 0,
                  "sy_flags": 0, "sy_thrcnt": 4},
        },
    },
    1352: {
        "sysent_offset": 0x1102B70,
        "stock_263_call_offset": 0x1C0280,
        "stock_data_shapes": {
            0: {"sy_narg": 0, "call_offset": 0x1C0280, "sy_auevent": 0,
                "sy_flags": 0, "sy_thrcnt": 1},
            3: {"sy_narg": 3, "call_offset": 0x20A2E0, "sy_auevent": 0,
                "sy_flags": 1, "sy_thrcnt": 1},
            8: {"sy_narg": 0, "call_offset": 0x1C0280, "sy_auevent": 4,
                "sy_flags": 0, "sy_thrcnt": 1},
            138: {"sy_narg": 2, "call_offset": 0x347B20, "sy_auevent": 49,
                  "sy_flags": 0, "sy_thrcnt": 1},
            264: {"sy_narg": 0, "call_offset": 0x1C0280, "sy_auevent": 0,
                  "sy_flags": 0, "sy_thrcnt": 4},
        },
    },
}
CMD_KERN_BASE = 0xBDCC0001
CMD_KERN_READ = 0xBDCC0002
CMD_KERN_WRITE = 0xBDCC0003


def utc():
    return datetime.datetime.now(datetime.timezone.utc).isoformat()


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def decode(data):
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


def owner_shape(entry):
    return (
        entry["sy_narg"] == 8
        and entry["sy_call"] != 0
        and entry["sy_auevent"] == 0
        and entry["sy_systrace_args_func"] == 0
        and entry["sy_entry"] == 0
        and entry["sy_return"] == 0
        and entry["sy_flags"] == 0
        and entry["sy_thrcnt"] == 1
    )


def stock_data_shape(fw, slot, entry, kernel_base):
    expected = FIRMWARE_TABLES[fw]["stock_data_shapes"][slot]
    return (
        entry["sy_narg"] == expected["sy_narg"]
        and entry["sy_call"] == kernel_base + expected["call_offset"]
        and entry["sy_auevent"] == expected["sy_auevent"]
        and entry["sy_systrace_args_func"] == 0
        and entry["sy_entry"] == 0
        and entry["sy_return"] == 0
        and entry["sy_flags"] == expected["sy_flags"]
        and entry["sy_thrcnt"] == expected["sy_thrcnt"]
    )


def read_kernel(client, address, length):
    client.send(CMD_KERN_READ, struct.pack("<QI", address, length))
    client.status()
    return client.receive(length)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="192.168.32.229")
    parser.add_argument("--journal", type=Path, required=True)
    parser.add_argument(
        "--devkit",
        type=Path,
        default=Path.home() / "ps4-remote-devkit",
    )
    args = parser.parse_args()
    os.umask(0o077)
    if args.journal.exists():
        parser.error("journal already exists; refusing an ambiguous retry")

    sys.path.insert(0, str(args.devkit / "tools/ps4remote/probe"))
    from debug_client import DebugClient

    record = {"started": utc(), "state": "preflight", "writes_sent": 0}

    def save():
        args.journal.parent.mkdir(parents=True, exist_ok=True)
        mode = "x" if not args.journal.exists() else "w"
        with args.journal.open(mode) as output:
            json.dump(record, output, indent=2)
            output.write("\n")

    save()
    client = DebugClient(args.host, timeout=5)
    try:
        identity = client.version()
        fw = identity["firmware_raw"]
        if fw not in FIRMWARE_TABLES:
            raise RuntimeError(f"firmware {fw} is not 960 or 1352")
        record["debugger"] = identity

        running = []
        for process in client.processes():
            if process["name"] == "eboot.bin":
                info = client.info(process["pid"])
                if info["title_id"] == "RBDX00902":
                    running.append(info)
        if running:
            raise RuntimeError("fixture still runs; refusing sysent write")

        client.send(CMD_KERN_BASE)
        client.status()
        kernel_base, = client.unpack("<Q")
        sysent_base = kernel_base + FIRMWARE_TABLES[fw]["sysent_offset"]
        address_263 = sysent_base + 263 * SYSENT_SIZE
        data_entries = {
            slot: read_kernel(client, sysent_base + slot * SYSENT_SIZE,
                              SYSENT_SIZE)
            for slot in DATA_SLOTS
        }
        before_263 = read_kernel(client, address_263, SYSENT_SIZE)
        decoded_263 = decode(before_263)
        if not owner_shape(decode(data_entries[257])):
            raise RuntimeError("slot 257 is not the restored ps4debug owner shape")
        for slot in FIRMWARE_TABLES[fw]["stock_data_shapes"]:
            if not stock_data_shape(fw, slot, decode(data_entries[slot]),
                                    kernel_base):
                raise RuntimeError(
                    f"slot {slot} is not the expected restored stock shape"
                )
        if not owner_shape(decoded_263):
            raise RuntimeError("slot 263 is not the bridge control shape")

        stock_263 = bytearray(SYSENT_SIZE)
        struct.pack_into("<Q", stock_263, 0x08,
                         kernel_base + FIRMWARE_TABLES[fw]["stock_263_call_offset"])
        struct.pack_into("<I", stock_263, 0x2C, 4)
        stock_263 = bytes(stock_263)
        record.update({
            "kernel_base": f"0x{kernel_base:016x}",
            "data_slots_before_sha256": {
                str(slot): sha256(data) for slot, data in data_entries.items()
            },
            "slot_263_bridge_sha256": sha256(before_263),
            "slot_263_stock_sha256": sha256(stock_263),
            "state": "compare_before_write",
        })
        save()

        if read_kernel(client, address_263, SYSENT_SIZE) != before_263:
            raise RuntimeError("slot 263 changed during pre-write comparison")
        client.send(CMD_KERN_WRITE,
                    struct.pack("<QI", address_263, SYSENT_SIZE))
        client.status()
        client.sock.sendall(stock_263)
        record["writes_sent"] = 1
        record["bytes_written"] = SYSENT_SIZE
        record["state"] = "write_sent_readback_pending"
        save()
        client.status()

        after_263 = read_kernel(client, address_263, SYSENT_SIZE)
        if after_263 != stock_263:
            raise RuntimeError("slot 263 readback mismatch")
        for slot, before in data_entries.items():
            after = read_kernel(client, sysent_base + slot * SYSENT_SIZE,
                                SYSENT_SIZE)
            if after != before:
                raise RuntimeError(
                    f"slot {slot} changed during slot-263 restoration"
                )
        record["slot_263_readback_sha256"] = sha256(after_263)
        record["data_slots_unchanged"] = True
        record["state"] = "restored_and_readback_verified"
    except Exception as error:
        record["state"] = "unconfirmed"
        record["error"] = str(error)
    finally:
        client.close()
        record["finished"] = utc()
        save()

    print(json.dumps(record, indent=2))
    return 0 if record["state"] == "restored_and_readback_verified" else 1


if __name__ == "__main__":
    raise SystemExit(main())
