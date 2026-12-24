#!/usr/bin/env python3
"""Unit tests for the zero-copyright Robdux PS4 Installer and Runtime PKG."""
import json
from pathlib import Path
import sys
import tempfile
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
import robdux_ps4_installer as inst


def test_inspect_synthetic_apk():
    with tempfile.TemporaryDirectory() as tmp:
        apk = Path(tmp) / "roblox.apk"
        with zipfile.ZipFile(apk, "w") as zf:
            zf.writestr("lib/x86_64/libroblox.so", b"\x7fELF\x002.749.0.1427\x00\x002.749.0.1427\x00")
            zf.writestr("assets/ssl/cacert.pem", b"-----BEGIN CERTIFICATE-----\n")
            zf.writestr("assets/content/test.txt", b"ok")
        info = inst.inspect_roblox_apk(apk)
        assert info["engine_version"] == "2.749.0.1427", info
        assert info["token"] == "roblox-2_749_0_1427", info
        assert info["asset_count"] == 2, info


def test_reject_non_x86_64_apk():
    with tempfile.TemporaryDirectory() as tmp:
        apk = Path(tmp) / "arm64.apk"
        with zipfile.ZipFile(apk, "w") as zf:
            zf.writestr("lib/arm64-v8a/libroblox.so", b"\x7fELF")
        try:
            inst.inspect_roblox_apk(apk)
            raise AssertionError("Expected ValueError for non-x86_64 APK")
        except ValueError as exc:
            assert "x86_64" in str(exc)


def test_runtime_pkg_manifest_has_zero_roblox():
    root = Path(__file__).resolve().parents[3]
    manifest_path = root / "build/release-110-runtime/manifest.json"
    if not manifest_path.is_file():
        return
    manifest = json.loads(manifest_path.read_text())
    assert manifest["local_proprietary_inputs"] is False
    for rel in manifest["files"]:
        low = rel.lower()
        assert "roblox" not in low, f"Forbidden Roblox file in runtime PKG: {rel}"
        assert not low.endswith(".apk"), f"Forbidden APK in runtime PKG: {rel}"
        assert not low.startswith("assets/"), f"Forbidden assets/ in runtime PKG: {rel}"


if __name__ == "__main__":
    test_inspect_synthetic_apk()
    test_reject_non_x86_64_apk()
    test_runtime_pkg_manifest_has_zero_roblox()
    print("PASS: all robdux_ps4_installer tests passed!")
