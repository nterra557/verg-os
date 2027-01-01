import os
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LAUNCHER = ROOT / "bin" / "vergos-wine-run"


class LauncherTests(unittest.TestCase):
    def run_dry(self, name: str) -> str:
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / name
            path.write_bytes(b"MZ")
            env = os.environ.copy()
            env["VERGOS_WINE_YES"] = "1"
            out = subprocess.check_output(
                ["python3", str(LAUNCHER), "--dry-run", str(path)],
                env=env,
                text=True,
            )
            return out.strip()

    def test_exe_uses_wine(self):
        line = self.run_dry("Setup.exe")
        self.assertTrue(line.startswith("wine ") or line.startswith("wine64 "))
        self.assertTrue(line.endswith("Setup.exe"))
        self.assertNotIn("msiexec", line)

    def test_msi_uses_msiexec(self):
        line = self.run_dry("Setup.msi")
        self.assertIn("msiexec /i", line)
        self.assertTrue(line.endswith("Setup.msi"))

    def test_desktop_claims_exe_and_msi(self):
        text = (ROOT / "data" / "vergos-wine.desktop").read_text(encoding="utf-8")
        self.assertIn("application/x-ms-dos-executable", text)
        self.assertIn("application/x-msi", text)
        self.assertIn("Exec=vergos-wine-run %f", text)

    def test_config_uses_the_vergos_prefix(self):
        text = (ROOT / "data" / "vergos-wine-config.desktop").read_text(encoding="utf-8")
        self.assertIn("Exec=vergos-wine-config", text)
        wrapper = (ROOT / "bin" / "vergos-wine-config").read_text(encoding="utf-8")
        self.assertIn("vergos-wine/prefix", wrapper)

    def test_refuses_without_confirmation(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "Setup.exe"
            path.write_bytes(b"MZ")
            marker = Path(tmp) / "wine-ran"
            fake = Path(tmp) / "wine"
            fake.write_text(f"#!/bin/sh\necho ran > '{marker}'\n", encoding="utf-8")
            fake.chmod(0o755)
            env = os.environ.copy()
            env.pop("VERGOS_WINE_YES", None)
            env.pop("DISPLAY", None)
            env.pop("WAYLAND_DISPLAY", None)
            env["PATH"] = tmp + os.pathsep + env.get("PATH", "")
            result = subprocess.run(
                ["python3", str(LAUNCHER), str(path)],
                env=env,
                stdin=subprocess.DEVNULL,
                capture_output=True,
                text=True,
            )
            self.assertFalse(marker.exists(), result.stderr)
            self.assertIn("refusing to open", result.stderr)


if __name__ == "__main__":
    unittest.main()
