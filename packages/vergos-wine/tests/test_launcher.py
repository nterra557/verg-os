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


if __name__ == "__main__":
    unittest.main()
