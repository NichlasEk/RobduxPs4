#!/usr/bin/env python3
"""Robdux PS4 Installer — zero-copyright Linux & Windows provisioner (GUI + CLI).

Provisions a user-supplied official signed Roblox Android x86-64 APK onto a
jailbroken PS4 running GoldHEN, uploads the open-source Robdux PS4 Runtime PKG,
and loads the GPL-3.0 Robdux v6 /proc/self/maps kernel ABI bridge.

Pure Python 3 standard library: zero third-party dependencies required.
"""
from __future__ import annotations

import argparse
import ftplib
import hashlib
import io
import json
import os
from pathlib import Path, PurePosixPath
import re
import socket
import sys
import threading
import time
import urllib.request
import zipfile

ENGINE_VERSION_RE = re.compile(rb"\x00(2\.\d{3,4}\.0\.\d{3,5})\x00")
SETTINGS_URL = "https://clientsettingscdn.roblox.com/v2/settings/application/AndroidApp"
FLAG_NAMES_URL = (
    "https://raw.githubusercontent.com/NichlasEk/RobduxPs4/"
    "0e30ad6c76d39173b29311a3dcdfe4cc23bf6c42/docs/traces/native-flag-names.txt"
)
FLAG_NAMES_SHA256 = "0fb265c7eafb948555c5c374dbf6e137fa4eab1920c390379c20a8e7b3c7d386"
CLIENT_SELECTOR = "/data/robdux-active-client"
DEFAULT_FTP_PORT = 2121
DEFAULT_BINLOADER_PORT = 9090
DEFAULT_DEBUG_PORT = 744

TEXTS = {
    "en": {
        "title": "Robdux PS4 Installer",
        "subtitle": "Zero-copyright provisioning for Linux & Windows (Cordial v0.37.0 + ABI Bridge v6)",
        "host": "PS4 IP address:",
        "ftp_port": "FTP port:",
        "apk": "Official Roblox x86-64 APK:",
        "runtime_pkg": "Robdux Runtime PKG (optional):",
        "bridge_bin": "ABI Bridge v6 .bin (optional):",
        "browse": "Browse...",
        "btn_provision": "1. Provision Roblox APK -> PS4 /data",
        "btn_pkg": "2. Upload Runtime PKG -> /data/pkg",
        "btn_bridge": "3. Load ABI Bridge (v6) -> BinLoader",
        "btn_all": "Run Full Setup (APK + PKG + Bridge)",
        "lang_btn": "Svenska",
        "log": "Status & verification log:",
    },
    "sv": {
        "title": "Robdux PS4 Installer",
        "subtitle": "Noll-copyright-installation för Linux & Windows (Cordial v0.37.0 + ABI-brygga v6)",
        "host": "PS4 IP-adress:",
        "ftp_port": "FTP-port:",
        "apk": "Officiell Roblox x86-64 APK:",
        "runtime_pkg": "Robdux Runtime-PKG (valfri):",
        "bridge_bin": "ABI-brygga v6 .bin (valfri):",
        "browse": "Bläddra...",
        "btn_provision": "1. Installera Roblox APK -> PS4 /data",
        "btn_pkg": "2. Ladda upp Runtime-PKG -> /data/pkg",
        "btn_bridge": "3. Ladda ABI-brygga (v6) -> BinLoader",
        "btn_all": "Kör allt (APK + PKG + Brygga)",
        "lang_btn": "English",
        "log": "Status & verifieringslogg:",
    },
}


def load_flag_names(log) -> bytes:
    """Prefer a verified local copy. Standalone scripts can live at a drive root."""
    here = Path(__file__).resolve().parent
    for candidate in (
        here / "native-flag-names.txt",
        here.parent.parent.parent / "docs/traces/native-flag-names.txt",
    ):
        if candidate.is_file():
            data = candidate.read_bytes().replace(b"\r\n", b"\n")
            if hashlib.sha256(data).hexdigest() == FLAG_NAMES_SHA256:
                log(f"Verified {candidate} ({len(data)} bytes)")
                return data
            log(f"Ignoring empty or incorrect {candidate}")
    log("Fetching native-flag-names.txt from the Robdux PS4 repository...")
    try:
        with urllib.request.urlopen(FLAG_NAMES_URL, timeout=15) as response:
            data = response.read(65536)
        if hashlib.sha256(data).hexdigest() != FLAG_NAMES_SHA256:
            raise ValueError("unexpected SHA-256")
    except (OSError, ValueError) as exc:
        raise RuntimeError(
            "Could not verify native-flag-names.txt. Place the file from the Robdux "
            f"release next to this installer and retry. Download error: {exc}"
        ) from exc
    log(f"Verified native-flag-names.txt ({len(data)} bytes)")
    return data


def file_sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def apk_assets(zf: zipfile.ZipFile) -> list[zipfile.ZipInfo]:
    assets = {}
    for entry in zf.infolist():
        name = entry.filename
        if not name.startswith("assets/") or entry.is_dir():
            continue
        if any(part in ("", ".", "..") for part in name.split("/")) or any(c in name for c in "\r\n\\"):
            raise ValueError(f"Unsafe archive path: {name!r}")
        if name in assets:
            raise ValueError(f"Duplicate APK asset: {name}")
        assets[name] = entry
    cert = assets.get("assets/ssl/cacert.pem")
    if cert is None or not cert.file_size:
        raise ValueError("APK is missing a non-empty assets/ssl/cacert.pem")
    if not any(name.startswith("assets/content/") for name in assets):
        raise ValueError("APK is missing assets/content/")
    return list(assets.values())


def inspect_roblox_apk(apk_path: Path) -> dict:
    """Inspect a user-supplied Roblox Android x86-64 APK without external tools."""
    if not apk_path.is_file():
        raise FileNotFoundError(f"APK not found: {apk_path}")
    with zipfile.ZipFile(apk_path, "r") as zf:
        names = set(zf.namelist())
        if "lib/x86_64/libroblox.so" not in names:
            raise ValueError(
                "APK does not contain lib/x86_64/libroblox.so (x86-64 Roblox APK required)"
            )
        asset_entries = apk_assets(zf)

        lib_data = zf.read("lib/x86_64/libroblox.so")
        lib_sha = hashlib.sha256(lib_data).hexdigest()

        # Find the embedded engine version string (e.g. 2.749.0.1427).
        matches = ENGINE_VERSION_RE.findall(lib_data)
        if not matches:
            raise ValueError("Could not detect embedded Roblox engine version in libroblox.so")
        # Pick the most frequent valid 2.XXX.0.YYYY version string.
        counts: dict[bytes, int] = {}
        for m in matches:
            counts[m] = counts.get(m, 0) + 1
        engine_version = max(counts, key=lambda k: counts[k]).decode("ascii")

    apk_sha = file_sha256(apk_path)
    return {
        "engine_version": engine_version,
        "engine_sha256": lib_sha,
        "engine_bytes": len(lib_data),
        "apk_sha256": apk_sha,
        "apk_bytes": apk_path.stat().st_size,
        "asset_count": len(asset_entries),
        "token": f"roblox-{engine_version.replace('.', '_')}",
    }


def fetch_client_settings(settings_override: Path | None, log) -> bytes:
    if settings_override is not None:
        data = settings_override.read_bytes()
        parsed = json.loads(data)
        if not isinstance(parsed.get("applicationSettings"), dict):
            raise ValueError("Invalid client-settings.json: missing applicationSettings dict")
        log(f"Using local client-settings.json ({len(data)} bytes)")
        return data
    try:
        log("Fetching live public AndroidApp FastFlags from Roblox CDN...")
        req = urllib.request.Request(SETTINGS_URL, headers={"User-Agent": "RobduxPS4-Installer/1.0"})
        with urllib.request.urlopen(req, timeout=15) as resp:
            data = resp.read()
        parsed = json.loads(data)
        if isinstance(parsed.get("applicationSettings"), dict):
            log(f"Fetched live client-settings.json ({len(data)} bytes)")
            return data
    except Exception as exc:
        log(f"Warning: could not fetch live FastFlags ({exc}); using minimal fallback.")
    return b'{"applicationSettings":{}}\n'


def ftp_mkdirs(ftp: ftplib.FTP, remote_dir: str, created_cache: set[str]) -> None:
    parts = PurePosixPath(remote_dir).parts
    cur = ""
    for part in parts:
        if part == "/":
            cur = "/"
            continue
        cur = f"{cur.rstrip('/')}/{part}"
        if cur in created_cache:
            continue
        try:
            ftp.mkd(cur)
        except ftplib.error_perm:
            pass
        created_cache.add(cur)


def ftp_matches(ftp: ftplib.FTP, remote: str, size: int, sha256: str) -> bool:
    digest = hashlib.sha256()
    received = 0

    def check(chunk: bytes) -> None:
        nonlocal received
        digest.update(chunk)
        received += len(chunk)

    ftp.retrbinary(f"RETR {remote}", check, blocksize=262144)
    return received == size and digest.hexdigest() == sha256


def ftp_store_verified(
    ftp: ftplib.FTP, remote: str, source, size: int, sha256: str,
    created_cache: set[str], *, resume: bool = True,
) -> bool:
    """Return True for uploaded files, False for a verified existing copy."""
    if resume:
        try:
            existing = ftp.size(remote)
        except ftplib.error_perm:
            existing = None
        if existing == size and ftp_matches(ftp, remote, size, sha256):
            return False
    ftp_mkdirs(ftp, str(PurePosixPath(remote).parent), created_cache)
    ftp.storbinary(f"STOR {remote}", source, blocksize=262144)
    if not ftp_matches(ftp, remote, size, sha256):
        raise RuntimeError(f"FTP readback failed for {remote}. Check free space and retry.")
    return True


def ftp_upload_bytes(
    ftp: ftplib.FTP, remote: str, data: bytes, created_cache: set[str],
) -> bool:
    return ftp_store_verified(
        ftp, remote, io.BytesIO(data), len(data), hashlib.sha256(data).hexdigest(), created_cache,
    )


def ftp_upload_file_verified(
    ftp: ftplib.FTP, local_path: Path, remote_path: str, created_cache: set[str], log,
) -> str:
    size = local_path.stat().st_size
    sha256 = file_sha256(local_path)
    log(f"Uploading and verifying {local_path.name} ({size:,} bytes) -> {remote_path} ...")
    start = time.monotonic()
    with local_path.open("rb") as source:
        ftp_store_verified(ftp, remote_path, source, size, sha256, created_cache, resume=False)
    log(f"VERIFIED {remote_path} in {time.monotonic() - start:.1f}s (sha256={sha256[:16]}...)")
    return sha256


def read_selector(ftp: ftplib.FTP) -> bytes:
    data = bytearray()

    def collect(chunk: bytes) -> None:
        if len(data) + len(chunk) > 65:
            raise RuntimeError(f"Unexpected size of {CLIENT_SELECTOR}")
        data.extend(chunk)

    try:
        ftp.retrbinary(f"RETR {CLIENT_SELECTOR}", collect)
    except ftplib.error_perm as exc:
        if not str(exc).startswith("550"):
            raise
        return b""
    return bytes(data)


def provision_apk_to_ps4(
    host: str,
    ftp_port: int,
    apk_path: Path,
    settings_override: Path | None,
    log,
) -> dict:
    log(f"Inspecting APK: {apk_path}")
    info = inspect_roblox_apk(apk_path)
    log(
        f"Detected Roblox engine {info['engine_version']} "
        f"(libroblox.so {info['engine_bytes']:,} bytes, {info['asset_count']} assets)"
    )

    flag_names = load_flag_names(log)
    metadata = {
        "native-flag-names.txt": flag_names,
        "client-settings.json": fetch_client_settings(settings_override, log),
        "client-cordial-identity-diagnostic": f"{info['engine_version']} 8192 android\n".encode("ascii"),
    }
    for name, data in metadata.items():
        if not data.strip():
            raise ValueError(f"Missing required file: {name}")

    created_cache: set[str] = set()
    log(f"Connecting to PS4 FTP {host}:{ftp_port} ...")
    with ftplib.FTP() as ftp:
        ftp.connect(host, ftp_port, timeout=30)
        ftp.login()
        ftp.voidcmd("TYPE I")
        previous = read_selector(ftp)
        # Reinstalling the same version must leave the active files intact on failure.
        if previous.strip() == info["token"].encode("ascii"):
            info["token"] += "-b"
        bundle_root = f"/data/robdux/clients/{info['token']}"
        log(f"Staging {info['token']} with full FTP readback before activation.")
        log(f"Transferring and verifying assets.apk ({info['apk_bytes']:,} bytes)...")
        with apk_path.open("rb") as source:
            ftp_store_verified(ftp, f"{bundle_root}/assets.apk", source,
                               info["apk_bytes"], info["apk_sha256"], created_cache)

        with zipfile.ZipFile(apk_path, "r") as zf:
            log(f"Transferring and verifying libroblox.so ({info['engine_bytes']:,} bytes)...")
            with zf.open("lib/x86_64/libroblox.so") as source:
                ftp_store_verified(ftp, f"{bundle_root}/libroblox.so", source,
                                   info["engine_bytes"], info["engine_sha256"], created_cache)
            assets = apk_assets(zf)
            uploaded = 0
            for idx, entry in enumerate(assets, 1):
                remote = f"{bundle_root}/{entry.filename}"
                if ftp_upload_bytes(ftp, remote, zf.read(entry), created_cache):
                    uploaded += 1
                if idx % 100 == 0 or idx == len(assets):
                    log(f"Verified assets {idx}/{len(assets)} (uploaded={uploaded}, reused={idx - uploaded})")

        for name, data in metadata.items():
            ftp_upload_bytes(ftp, f"{bundle_root}/{name}", data, created_cache)

        selector = f"{info['token']}\n".encode("ascii")
        pending = CLIENT_SELECTOR + ".tmp"
        ftp_upload_bytes(ftp, pending, selector, created_cache)
        if read_selector(ftp) != previous:
            raise RuntimeError("The active client changed during installation. Please retry.")
        ftp.rename(pending, CLIENT_SELECTOR)
        if read_selector(ftp) != selector:
            raise RuntimeError(f"Could not verify {CLIENT_SELECTOR} after activation.")

    log(f"DONE! Activated /data/robdux-active-client -> {info['token']}")
    return info


def upload_runtime_pkg(host: str, ftp_port: int, pkg_path: Path, log) -> str:
    if not pkg_path.is_file():
        raise FileNotFoundError(f"Runtime PKG not found: {pkg_path}")
    remote = f"/data/pkg/000{pkg_path.name}"
    created_cache: set[str] = set()
    with ftplib.FTP() as ftp:
        ftp.connect(host, ftp_port, timeout=30)
        ftp.login()
        ftp.voidcmd("TYPE I")
        sha = ftp_upload_file_verified(ftp, pkg_path, remote, created_cache, log)
    log(f"Install {remote} via GoldHEN Package Installer on your PS4.")
    return sha


def port_open(host: str, port: int, timeout: float = 1.0) -> bool:
    try:
        conn = socket.create_connection((host, port), timeout=timeout)
    except OSError:
        return False
    conn.close()
    return True


def load_abi_bridge(host: str, bridge_path: Path, log) -> None:
    if not bridge_path.is_file():
        raise FileNotFoundError(f"ABI bridge payload not found: {bridge_path}")
    if port_open(host, DEFAULT_DEBUG_PORT):
        log("Port 744 is already open (bridge or ps4debug already loaded). Skipping send.")
        return
    data = bridge_path.read_bytes()
    sha = hashlib.sha256(data).hexdigest()
    log(f"Sending {bridge_path.name} ({len(data):,} bytes, sha256={sha[:16]}...) -> {host}:{DEFAULT_BINLOADER_PORT}")
    with socket.create_connection((host, DEFAULT_BINLOADER_PORT), timeout=10) as sock:
        sock.sendall(data)
        sock.shutdown(socket.SHUT_WR)
    deadline = time.monotonic() + 15.0
    while time.monotonic() < deadline and not port_open(host, DEFAULT_DEBUG_PORT):
        time.sleep(0.25)
    if not port_open(host, DEFAULT_DEBUG_PORT):
        raise RuntimeError(
            "Payload sent to BinLoader (9090), but port 744 did not open. "
            "Robdux gameplay is verified on firmware 9.60, 13.52, and 14.00. "
            "Make sure GoldHEN (e.g. v2.4b19+ on 14.00) and BinLoader (port 9090) are enabled, "
            "and that no other ps4debug payload is already loaded."
        )
    log("SUCCESS! ABI Bridge (v6) is active on port 744. You can now launch Robdux PS4!")


def launch_gui() -> int:
    import tkinter as tk
    from tkinter import filedialog, messagebox, scrolledtext

    root = tk.Tk()
    root.geometry("760x600")
    root.configure(bg="#111622")

    lang = tk.StringVar(value="sv")
    host_var = tk.StringVar(value="192.168.1.100")
    ftp_var = tk.StringVar(value=str(DEFAULT_FTP_PORT))
    apk_var = tk.StringVar(value="")
    pkg_var = tk.StringVar(value="")
    bridge_var = tk.StringVar(value="")

    # Auto-detect sibling release artifacts if present
    here = Path(__file__).resolve().parent
    for p in sorted(here.glob("Robdux-PS4-Runtime-*.pkg")):
        pkg_var.set(str(p))
    for b in sorted(here.glob("*robdux-bridge*.bin")):
        bridge_var.set(str(b))

    widgets: dict[str, tk.Widget] = {}

    header = tk.Frame(root, bg="#111622")
    header.pack(fill="x", padx=14, pady=(12, 4))
    widgets["title"] = tk.Label(header, font=("Segoe UI", 16, "bold"), fg="#66e0ff", bg="#111622")
    widgets["title"].pack(side="left")
    widgets["lang_btn"] = tk.Button(header, bg="#1e2940", fg="#ffffff", relief="flat", padx=10)
    widgets["lang_btn"].pack(side="right")

    widgets["subtitle"] = tk.Label(root, font=("Segoe UI", 9), fg="#9fb3c8", bg="#111622")
    widgets["subtitle"].pack(anchor="w", padx=14, pady=(0, 10))

    form = tk.Frame(root, bg="#182032", padx=12, pady=10)
    form.pack(fill="x", padx=14, pady=4)

    def add_row(row: int, key: str, var: tk.StringVar, browse_types=None):
        lbl = tk.Label(form, fg="#e2e8f0", bg="#182032", anchor="w")
        lbl.grid(row=row, column=0, sticky="w", pady=4, padx=(0, 8))
        widgets[key] = lbl
        ent = tk.Entry(form, textvariable=var, bg="#0f1522", fg="#ffffff", insertbackground="#ffffff", relief="flat")
        ent.grid(row=row, column=1, sticky="ew", pady=4, ipady=4)
        if browse_types is not None:
            btn = tk.Button(
                form, bg="#253451", fg="#ffffff", relief="flat", padx=8,
                command=lambda: var.set(filedialog.askopenfilename(filetypes=browse_types) or var.get()),
            )
            btn.grid(row=row, column=2, padx=(8, 0), pady=4)
            widgets[f"browse_{key}"] = btn

    form.columnconfigure(1, weight=1)
    add_row(0, "host", host_var)
    add_row(1, "ftp_port", ftp_var)
    add_row(2, "apk", apk_var, [("Roblox APK", "*.apk"), ("All files", "*.*")])
    add_row(3, "runtime_pkg", pkg_var, [("PS4 PKG", "*.pkg"), ("All files", "*.*")])
    add_row(4, "bridge_bin", bridge_var, [("Bridge payload", "*.bin"), ("All files", "*.*")])

    btns = tk.Frame(root, bg="#111622")
    btns.pack(fill="x", padx=14, pady=10)
    for column in range(2):
        btns.columnconfigure(column, weight=1, uniform="actions")

    log_lbl = tk.Label(root, fg="#9fb3c8", bg="#111622")
    log_lbl.pack(anchor="w", padx=14)
    widgets["log"] = log_lbl

    log_box = scrolledtext.ScrolledText(
        root, height=13, bg="#0b0f19", fg="#d6e4f0", font=("Consolas", 9), relief="flat"
    )
    log_box.pack(fill="both", expand=True, padx=14, pady=(4, 14))

    def log(msg: str) -> None:
        root.after(0, lambda: (log_box.insert("end", msg + "\n"), log_box.see("end")))

    def set_busy(busy):
        for button in btns.winfo_children():
            button.configure(state=tk.DISABLED if busy else tk.NORMAL)

    def run_bg(fn):
        set_busy(True)

        def target():
            try:
                fn()
            except Exception as exc:
                log(f"ERROR: {exc}")
                root.after(0, messagebox.showerror, "Robdux PS4 Installer", str(exc))
            finally:
                root.after(0, set_busy, False)
        threading.Thread(target=target, daemon=True).start()

    def do_provision():
        if not apk_var.get():
            raise ValueError("Please select an official Roblox x86-64 .apk file first.")
        provision_apk_to_ps4(host_var.get().strip(), int(ftp_var.get()), Path(apk_var.get()), None, log)

    def do_pkg():
        if not pkg_var.get():
            raise ValueError("Please select Robdux-PS4-Runtime-*.pkg first.")
        upload_runtime_pkg(host_var.get().strip(), int(ftp_var.get()), Path(pkg_var.get()), log)

    def do_bridge():
        if not bridge_var.get():
            raise ValueError("Please select ps4debug-ng-1.3.5-robdux-bridge-v6.bin first.")
        load_abi_bridge(host_var.get().strip(), Path(bridge_var.get()), log)

    def do_all():
        if apk_var.get():
            do_provision()
        if pkg_var.get():
            do_pkg()
        if bridge_var.get():
            do_bridge()

    actions = (
        ("btn_provision", "#1f6feb", do_provision),
        ("btn_pkg", "#238636", do_pkg),
        ("btn_bridge", "#8957e5", do_bridge),
        ("btn_all", "#d29922", do_all),
    )
    for index, (key, color, fn) in enumerate(actions):
        b = tk.Button(btns, bg=color, fg="#ffffff", relief="flat", padx=10, pady=6, command=lambda f=fn: run_bg(f))
        b.grid(row=index // 2, column=index % 2, padx=4, pady=3, sticky="ew")
        widgets[key] = b

    def refresh_text():
        t = TEXTS[lang.get()]
        root.title(t["title"])
        for k in ("title", "subtitle", "host", "ftp_port", "apk", "runtime_pkg", "bridge_bin",
                  "btn_provision", "btn_pkg", "btn_bridge", "btn_all", "lang_btn", "log"):
            widgets[k].configure(text=t[k])
        for k in ("browse_apk", "browse_runtime_pkg", "browse_bridge_bin"):
            widgets[k].configure(text=t["browse"])

    widgets["lang_btn"].configure(command=lambda: (lang.set("en" if lang.get() == "sv" else "sv"), refresh_text()))
    refresh_text()
    root.mainloop()
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", help="PS4 IP address (enables CLI mode)")
    parser.add_argument("--ftp-port", type=int, default=DEFAULT_FTP_PORT)
    parser.add_argument("--apk", type=Path, help="Official signed Roblox Android x86-64 .apk")
    parser.add_argument("--settings", type=Path, help="Optional local client-settings.json")
    parser.add_argument("--runtime-pkg", type=Path, help="Upload open-source Robdux-PS4-Runtime-*.pkg")
    parser.add_argument("--bridge-payload", type=Path, help="Load ABI bridge .bin via GoldHEN BinLoader (9090)")
    args = parser.parse_args()

    if not args.host:
        return launch_gui()

    def log(msg: str) -> None:
        print(msg, flush=True)

    if args.apk:
        provision_apk_to_ps4(args.host, args.ftp_port, args.apk, args.settings, log)
    if args.runtime_pkg:
        upload_runtime_pkg(args.host, args.ftp_port, args.runtime_pkg, log)
    if args.bridge_payload:
        load_abi_bridge(args.host, args.bridge_payload, log)
    if not (args.apk or args.runtime_pkg or args.bridge_payload):
        parser.error("In CLI mode, specify at least one of --apk, --runtime-pkg, or --bridge-payload")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
