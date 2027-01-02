#!/usr/bin/python3
"""Tests for the optional Android apps tool that do not need Waydroid."""
import importlib.machinery
import importlib.util
import json
import os
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
LOADER = importlib.machinery.SourceFileLoader("vergos_android", str(ROOT / "bin" / "vergos-android"))
SPEC = importlib.util.spec_from_loader(LOADER.name, LOADER)
android = importlib.util.module_from_spec(SPEC)
LOADER.exec_module(android)


class StatusTests(unittest.TestCase):
    def test_off_when_marker_missing(self):
        with mock.patch.object(android, "MARKER", Path("/no/such/vergos-android-marker")):
            with mock.patch.object(android, "WAYDROID_CFG", Path("/no/such/waydroid.cfg")):
                with mock.patch("shutil.which", return_value=None):
                    data = android.helper_status()
        self.assertFalse(data["enabled"])
        self.assertFalse(data["initialised"])
        self.assertFalse(data["installed"])

    def test_status_json_keys(self):
        data = android.helper_status()
        for key in ("installed", "enabled", "initialised", "binder", "nvidia", "session", "container"):
            self.assertIn(key, data)

    def test_nvidia_from_lspci(self):
        fake = "01:00.0 VGA compatible controller [0300]: NVIDIA Corporation GF108 [GeForce GT 730] [10de:0f02]\n"
        real_is_dir = Path.is_dir

        def is_dir(self):
            if str(self) == "/proc/driver/nvidia":
                return False
            return real_is_dir(self)

        with mock.patch.object(Path, "is_dir", is_dir):
            with mock.patch.object(android, "NVIDIA_FLAG", Path("/no/such/nvidia-software")):
                with mock.patch("subprocess.check_output", return_value=fake):
                    data = android.helper_status()
        self.assertTrue(data["nvidia"])

    def test_cancel_does_not_install(self):
        with mock.patch.object(android, "helper_status", return_value={
            "enabled": False, "initialised": False, "session": "STOPPED",
        }):
            with mock.patch.object(android, "ask", return_value=False):
                with mock.patch.object(android, "show_error") as err:
                    with mock.patch.object(android, "enable") as enable:
                        with mock.patch.object(android.Path, "is_file", return_value=True):
                            code = android.install_apk("/tmp/app.apk", gui=False)
        self.assertEqual(code, 1)
        enable.assert_not_called()
        err.assert_called()

    def test_install_missing_apk(self):
        with mock.patch.object(android, "show_error") as err:
            code = android.install_apk("/no/such/app.apk", gui=False)
        self.assertEqual(code, 1)
        err.assert_called()

    def test_main_status_json(self):
        with mock.patch("sys.stdout") as out:
            buf = []
            out.write = buf.append
            code = android.main(["status", "--json"])
        self.assertEqual(code, 0)
        payload = json.loads("".join(buf))
        self.assertIn("enabled", payload)


class DesktopTests(unittest.TestCase):
    def test_apk_mime(self):
        text = (ROOT / "data" / "org.vergos.android.install.desktop").read_text()
        self.assertIn("application/vnd.android.package-archive", text)
        self.assertIn("vergos-android install", text)

    def test_docs_cover_limits(self):
        text = (ROOT / "data" / "README.md").read_text()
        for needle in ("vanilla", "Google Play", "ARM", "swiftshader", "binder", "libhoudini"):
            self.assertIn(needle, text)


if __name__ == "__main__":
    unittest.main()
