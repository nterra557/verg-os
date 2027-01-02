"""Runs the checker on files made here. None of them is malware: the match
comes from the standard EICAR test text."""
import importlib.machinery
import importlib.util
import os
import subprocess
import tarfile
import tempfile
import unittest
import zipfile

TOOL = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "files/vergos-filecheck")
EICAR = b"X5O!P%@AP[4\\PZX54(P^)7CC)7}$" + b"EICAR-STANDARD-ANTIVIRUS-TEST-FILE!$H+H*"


def load():
    """The tool's functions, without the call to main at its end."""
    with open(TOOL, encoding="utf-8") as f:
        source = f.read().replace("\nsys.exit(main())\n", "\n")
    module = importlib.util.module_from_spec(importlib.machinery.ModuleSpec("filecheck", None))
    module.__file__ = TOOL
    exec(compile(source, TOOL, "exec"), module.__dict__)
    return module


class FileCheck(unittest.TestCase):
    def setUp(self):
        self.tool = load()
        self.folder = tempfile.TemporaryDirectory()
        self.addCleanup(self.folder.cleanup)

    def put(self, name, data):
        path = os.path.join(self.folder.name, name)
        with open(path, "wb") as f:
            f.write(data)
        return path

    def names(self, *targets):
        found, finished = self.tool.scan(targets)
        self.assertTrue(finished)
        return [match["name"] for match in found]

    def test_ordinary_files_pass(self):
        self.assertEqual(self.names("/bin/sh", self.put("a.sh", b"#!/bin/sh\necho hello\n")), [])

    def test_test_file_matches(self):
        self.assertEqual(self.names(self.put("eicar.com", EICAR)), ["Test file EICAR"])

    def test_archives_are_read(self):
        path = os.path.join(self.folder.name, "a.zip")
        with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as archive:
            archive.writestr("folder/eicar.com", EICAR)
        out = os.path.join(self.folder.name, "zip")
        self.assertEqual(self.tool.unpack_archive(path, out), "")
        self.assertEqual(self.names(out), ["Test file EICAR"])
        with open(path, "rb") as f:
            data = bytearray(f.read())
        # The bit in both headers that says a file needs a password.
        data[6] |= 1
        data[data.index(b"PK\x01\x02") + 8] |= 1
        locked = self.put("locked.zip", data)
        self.assertEqual(self.tool.unpack_archive(locked, out + "2"), "locked")

    def test_blank_files_are_not_archives(self):
        self.assertFalse(self.tool.is_archive(self.put("part.iso", bytes(1 << 20)), bytes(8)))
        path = os.path.join(self.folder.name, "a.tar")
        with tarfile.open(path, "w") as archive:
            archive.add(self.put("a.txt", b"hello"), "a.txt")
        with open(path, "rb") as f:
            self.assertTrue(self.tool.is_archive(path, f.read(8)))

    def test_names_people_can_read(self):
        self.assertEqual(self.tool.plain_name("reversinglabs", "Win32_Ransomware_WannaCry"), "WannaCry ransomware")
        self.assertEqual(self.tool.plain_name("signaturebase", "MAL_Emotet_Jan20_1"), "MAL Emotet Jan20 1")

    def test_rules_load(self):
        self.assertTrue(self.tool.rules_load())
        self.tool.RULES = self.put("broken.yac", b"not rules")
        self.assertFalse(self.tool.rules_load())

    def test_package_scripts_are_read(self):
        root = os.path.join(self.folder.name, "pkg")
        os.makedirs(f"{root}/DEBIAN")
        os.chmod(f"{root}/DEBIAN", 0o755)
        with open(f"{root}/DEBIAN/control", "w", encoding="utf-8") as f:
            f.write("Package: x\nVersion: 1\nArchitecture: all\nMaintainer: x <x@example.com>\nDescription: x\n")
        with open(f"{root}/DEBIAN/postinst", "wb") as f:
            f.write(b"#!/bin/sh\n# " + EICAR + b"\n")
        os.chmod(f"{root}/DEBIAN/postinst", 0o755)
        deb = os.path.join(self.folder.name, "x.deb")
        subprocess.run(["dpkg-deb", "--root-owner-group", "-b", root, deb], check=True, capture_output=True)
        out = os.path.join(self.folder.name, "out")
        self.assertTrue(self.tool.unpack_deb(deb, out))
        self.assertEqual(self.names(out), ["Test file EICAR"])

    def test_hacking_tools_are_not_malware(self):
        for name in ("HKTL_Thing", "SUSP_Thing", "PUA_Thing", "EXPL_Thing", "Impacket_Tools_x"):
            self.assertTrue(self.tool.NOT_MALWARE.match(name), name)
        self.assertFalse(self.tool.NOT_MALWARE.match("MAL_Thing"))


unittest.main()
