#!/usr/bin/python3
"""Hardware mapping for the first-run wizard, without installing anything."""
import importlib.machinery
import importlib.util
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
LOADER = importlib.machinery.SourceFileLoader("welcome_setup", str(ROOT / "bin" / "vergos-welcome-setup"))
SPEC = importlib.util.spec_from_loader(LOADER.name, LOADER)
setup = importlib.util.module_from_spec(SPEC)
LOADER.exec_module(setup)


class DetectTests(unittest.TestCase):
    def test_gt730_fermi_uses_nouveau(self):
        devices = setup.pci_devices(
            "01:00.0 VGA compatible controller [0300]: NVIDIA Corporation GF108 [GeForce GT 730] [10de:0f02]\n"
        )
        with mock.patch.object(setup, "package_available", return_value=True):
            plan = setup.gpu_plan(devices)
        self.assertEqual(plan[0]["note"], "legacy-nvidia-nouveau")
        self.assertIn("xserver-xorg-video-nouveau", plan[0]["packages"])

    def test_kepler_uses_tesla_470_when_available(self):
        devices = setup.pci_devices(
            "01:00.0 VGA compatible controller [0300]: NVIDIA Corporation GK208 [GeForce GT 730] [10de:1287]\n"
        )
        with mock.patch.object(setup, "package_available", return_value=True):
            plan = setup.gpu_plan(devices)
        self.assertEqual(plan[0]["packages"], ["nvidia-tesla-470-driver"])

    def test_current_nvidia_uses_nvidia_driver(self):
        devices = setup.pci_devices(
            "01:00.0 VGA compatible controller [0300]: NVIDIA Corporation GA106 [GeForce RTX 3060] [10de:2503]\n"
        )
        plan = setup.gpu_plan(devices)
        self.assertIn("nvidia-driver", plan[0]["packages"])

    def test_amd_uses_firmware_and_mesa(self):
        devices = setup.pci_devices(
            "01:00.0 VGA compatible controller [0300]: Advanced Micro Devices [AMD/ATI] Navi 22 [1002:73df]\n"
        )
        plan = setup.gpu_plan(devices)
        self.assertIn("firmware-amd-graphics", plan[0]["packages"])
        self.assertIn("mesa-vulkan-drivers", plan[0]["packages"])

    def test_intel_uses_firmware_and_mesa(self):
        devices = setup.pci_devices(
            "00:02.0 VGA compatible controller [0300]: Intel Corporation UHD Graphics [8086:9a49]\n"
        )
        plan = setup.gpu_plan(devices)
        self.assertIn("firmware-intel-graphics", plan[0]["packages"])


if __name__ == "__main__":
    unittest.main()
