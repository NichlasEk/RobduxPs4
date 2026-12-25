#!/usr/bin/env python3
"""Load the exact Robdux ABI bridge payload after a verified clean reboot.

The script refuses to send anything when debugger port 744 is already open.
It never performs an empty BinLoader probe: the first 9090 connection carries
the complete hash-pinned payload.
"""
import argparse
import datetime
import hashlib
import json
import os
from pathlib import Path
import socket
import sys
import time


EXPECTED_PAYLOADS = {
    "890077761eedc53a8f9469283717619c6024d65ab97419a8707263750fd3ec06": "v3",
    "ba3f1f4ed78ec184a0707e0c0e895e40433723bcb6093a742211813351996bf3": "v4-r2",
    "f5b68e8fdef57a8170bd310ed65101467d7a6338720ccec48a1199fa267a9f84": "v5-r2",
    "ac878eec2be4ffa6b969bd8dd7f7aea6230a373942d67fe3735d55217345d29b": "v5-135",
    "2e1d3d8e4fa534219c34ba79fe3e3cb8e42d530e31f97886c7a0f68c49e2fcca": "v6-135",
    "476729ed2ed38b43b8b0bac45eb2b04a88d44234453aa566f6eda2774ae961c0": "v6-135-universal",
}


def utc():
    return datetime.datetime.now(datetime.timezone.utc).isoformat()


def port_open(host, port, timeout=1):
    try:
        connection = socket.create_connection((host, port), timeout=timeout)
    except OSError:
        return False
    connection.close()
    return True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="192.168.32.229")
    parser.add_argument("--payload", type=Path, required=True)
    parser.add_argument("--journal", type=Path, required=True)
    parser.add_argument(
        "--devkit",
        type=Path,
        default=Path.home() / "ps4-remote-devkit",
    )
    args = parser.parse_args()

    os.umask(0o077)
    if args.journal.exists():
        parser.error("journal already exists; preserve prior load evidence")
    data = args.payload.read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    if digest not in EXPECTED_PAYLOADS:
        parser.error("payload hash does not match the reviewed bridge build")

    record = {
        "started": utc(),
        "host": args.host,
        "payload": str(args.payload.resolve()),
        "bytes": len(data),
        "sha256": digest,
        "bridge_generation": EXPECTED_PAYLOADS[digest],
        "state": "preflight",
    }

    def save():
        args.journal.parent.mkdir(parents=True, exist_ok=True)
        mode = "x" if not args.journal.exists() else "w"
        with args.journal.open(mode) as output:
            json.dump(record, output, indent=2)
            output.write("\n")

    save()
    try:
        if port_open(args.host, 744):
            raise RuntimeError(
                "debugger port 744 is already open; refusing a second owner"
            )
        record["port_744_closed_before_send"] = True
        record["state"] = "sending_once"
        save()

        with socket.create_connection((args.host, 9090), timeout=10) as loader:
            loader.sendall(data)
            loader.shutdown(socket.SHUT_WR)
        record["bytes_sent"] = len(data)
        record["state"] = "sent_waiting_for_identity"
        save()

        deadline = time.monotonic() + 20
        while time.monotonic() < deadline and not port_open(args.host, 744):
            time.sleep(0.25)
        if not port_open(args.host, 744):
            raise RuntimeError("payload sent but debugger port 744 did not open")

        sys.path.insert(0, str(args.devkit / "tools/ps4remote/probe"))
        from debug_client import DebugClient

        client = DebugClient(args.host, timeout=5)
        try:
            identity = client.version()
            if identity["firmware_raw"] not in (960, 1352):
                raise RuntimeError(
                    f"loaded debugger reported unsupported firmware {identity['firmware_raw']}"
                )
            if (
                "ps4debug-NG by OSR v1.3.2" not in identity["branding"]
                and "ps4debug-NG by Pharaoh2k v1.3.5" not in identity["branding"]
            ):
                raise RuntimeError("loaded debugger identity mismatch")
            processes = client.processes()
        finally:
            client.close()

        record["debugger"] = identity
        record["process_list_count"] = len(processes)
        record["state"] = "identity_and_foreign_chain_returned"
    except Exception as error:
        record["state"] = "unconfirmed"
        record["error"] = str(error)
    finally:
        record["finished"] = utc()
        save()

    print(json.dumps(record, indent=2))
    return 0 if record["state"] == "identity_and_foreign_chain_returned" else 1


if __name__ == "__main__":
    raise SystemExit(main())
