#!/usr/bin/env python3
"""Unit tests for the zero-copyright Robdux PS4 Installer and Runtime PKG."""
import ftplib
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import MagicMock, patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
import robdux_ps4_installer as inst


class ProvisionTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.folder = Path(tmp.name)
        self.flags = (Path(__file__).resolve().parents[3] / "docs/traces/native-flag-names.txt").read_bytes()
        self.flags = self.flags.replace(b"\r\n", b"\n")
        self.sibling = self.folder / "native-flag-names.txt"
        self.sibling.write_bytes(self.flags)
        self.apk = self.folder / "synthetic.apk"
        self.settings = self.folder / "client-settings.json"
        self.settings.write_text('{"applicationSettings":{}}')
        self.make_apk()
        self.files = {}
        self.ftp = MagicMock()
        self.ftp.size.side_effect = lambda name: len(self.files[name]) if name in self.files else None
        self.ftp.storbinary.side_effect = self.store
        self.ftp.retrbinary.side_effect = self.retrieve
        self.ftp.rename.side_effect = self.rename
        for obj, attr, value in (
            (inst, "__file__", str(self.folder / "installer.py")),
            (inst.ftplib, "FTP", MagicMock()),
            (inst.urllib.request, "urlopen", MagicMock(side_effect=OSError("offline"))),
        ):
            change = patch.object(obj, attr, value)
            change.start()
            self.addCleanup(change.stop)
        inst.ftplib.FTP.return_value.__enter__.return_value = self.ftp

    def make_apk(self, cert=b"fixture", asset="assets/content/example.bin"):
        with zipfile.ZipFile(self.apk, "w") as archive:
            archive.writestr("lib/x86_64/libroblox.so", b"\x002.749.0.1427\x00")
            archive.writestr("assets/ssl/cacert.pem", cert)
            archive.writestr(asset, b"example")

    def store(self, command, source, blocksize):
        self.files[command.removeprefix("STOR ")] = source.read()

    def retrieve(self, command, receive, **kwargs):
        name = command.removeprefix("RETR ")
        if name not in self.files:
            raise ftplib.error_perm("550 No such file")
        data = self.files[name]
        receive(data[:1])
        receive(data[1:])

    def rename(self, old, new):
        self.files[new] = self.files.pop(old)

    def provision(self):
        return inst.provision_apk_to_ps4("localhost", 2121, self.apk, self.settings, lambda msg: None)

    def test_windows_line_endings_and_verified_download(self):
        self.sibling.write_bytes(self.flags.replace(b"\n", b"\r\n"))
        self.assertEqual(inst.load_flag_names(lambda msg: None), self.flags)
        inst.urllib.request.urlopen.assert_not_called()
        self.sibling.unlink()
        inst.urllib.request.urlopen.side_effect = [io.BytesIO(self.flags)]
        info = self.provision()
        inst.urllib.request.urlopen.assert_called_once_with(inst.FLAG_NAMES_URL, timeout=15)
        root = f"/data/robdux/clients/{info['token']}"
        self.assertEqual(self.files[root + "/native-flag-names.txt"], self.flags)
        self.assertEqual(self.files[inst.CLIENT_SELECTOR], (info["token"] + "\n").encode())

    def test_empty_or_wrong_flags_cannot_activate(self):
        self.sibling.write_bytes(b"")
        inst.urllib.request.urlopen.side_effect = [OSError("offline"), io.BytesIO(b""), io.BytesIO(b"wrong")]
        for _ in range(3):
            with self.assertRaisesRegex(RuntimeError, "native-flag-names"):
                self.provision()
        inst.ftplib.FTP.assert_not_called()

    def test_invalid_assets_fail_before_connect(self):
        self.make_apk(cert=b"")
        with self.assertRaisesRegex(ValueError, "cacert.pem"):
            self.provision()
        self.make_apk(asset="assets/content/../example.bin")
        with self.assertRaisesRegex(ValueError, "Unsafe archive path"):
            self.provision()
        inst.ftplib.FTP.assert_not_called()

    def test_same_size_corruption_is_repaired(self):
        root = "/data/robdux/clients/roblox-2_749_0_1427"
        self.files[root + "/assets/content/example.bin"] = b"corrupt"
        self.files[root + "/native-flag-names.txt"] = b" " * len(self.flags)
        self.provision()
        self.assertEqual(self.files[root + "/assets/content/example.bin"], b"example")
        self.assertEqual(self.files[root + "/native-flag-names.txt"], self.flags)

    def test_failed_reinstall_keeps_active_bundle(self):
        self.provision()
        before = self.files.copy()
        self.ftp.rename.reset_mock()
        for suffix in ("assets.apk", "libroblox.so", "assets/ssl/cacert.pem", "assets/content/example.bin",
                       "client-settings.json", "native-flag-names.txt", "client-cordial-identity-diagnostic"):
            self.files = before.copy()

            def damage(command, source, blocksize):
                self.store(command, source, blocksize)
                if command.endswith("/" + suffix):
                    self.files[command.removeprefix("STOR ")] = b""

            self.ftp.storbinary.side_effect = damage
            with self.assertRaisesRegex(RuntimeError, "FTP readback failed"):
                self.provision()
            self.ftp.rename.assert_not_called()
            for name, data in before.items():
                self.assertEqual(self.files[name], data)
        self.ftp.storbinary.side_effect = self.store
        self.provision()
        self.assertNotEqual(before[inst.CLIENT_SELECTOR], self.files[inst.CLIENT_SELECTOR])

    def test_refused_activation_keeps_old_selector(self):
        self.files[inst.CLIENT_SELECTOR] = b"working\n"
        self.ftp.rename.side_effect = ftplib.error_perm("550 Rename failed")
        with self.assertRaises(ftplib.error_perm):
            self.provision()
        self.assertEqual(self.files[inst.CLIENT_SELECTOR], b"working\n")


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
    unittest.main()
