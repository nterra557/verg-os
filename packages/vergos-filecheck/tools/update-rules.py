#!/usr/bin/env python3
"""Pick the rules VERGOS ships out of the two public collections.

  update-rules.py REVERSINGLABS_CHECKOUT SIGNATURE_BASE_CHECKOUT

Writes rules/reversinglabs.tar.xz, rules/signature-base.tar.xz and
rules/SOURCES. Only malware families are taken: exploits, hacking tools and
unwanted-but-legal software are other people's work tools, and calling them
malware would be wrong.
"""
import io
import lzma
import os
import re
import subprocess
import sys
import tarfile

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FAMILIES = ("backdoor", "downloader", "infostealer", "ransomware", "rootkit", "trojan", "virus")
PREFIXES = ("mal_", "crime_", "apt_")
TOOLS = re.compile(r"cobaltstrike|eqgrp|hktl|hacktool|pentest|webshell", re.I)
# VERGOS may be sold one day, so anything limited to non-commercial use, or
# under terms that reach past the rule itself, stays out.
LICENCES = re.compile(r"Detection.Rule.License|BSD 2-Clause|volexity/threat-intel|^MIT$|open-government-licence|^CC BY 4\.0|licenses/by/4\.0", re.I)
REFUSED = re.compile(r"by-nc|NonCommercial|GNU General|\bA?GPL", re.I)


def usable(text):
    if REFUSED.search(text):
        return False
    return all(LICENCES.search(found.strip().strip('"'))
               for found in re.findall(r"^\s*licen[cs]e\s*=\s*(.+)$", text, re.I | re.M))


def pack(out, root, paths):
    raw = io.BytesIO()
    with tarfile.open(fileobj=raw, mode="w", format=tarfile.USTAR_FORMAT) as tar:
        for path in sorted(paths):
            with open(os.path.join(root, path), "rb") as f:
                data = f.read()
            info = tarfile.TarInfo(os.path.basename(path))
            info.size = len(data)
            tar.addfile(info, io.BytesIO(data))
    with open(out, "wb") as f:
        f.write(lzma.compress(raw.getvalue(), preset=9))


def commit(root):
    return subprocess.run(["git", "-C", root, "log", "-1", "--format=%H %cs"], capture_output=True, text=True, check=True).stdout.strip()


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    lab, base = sys.argv[1:]
    first = [f"yara/{family}/{name}" for family in FAMILIES
             for name in os.listdir(f"{lab}/yara/{family}") if name.endswith((".yara", ".yar"))]
    second = []
    for name in os.listdir(f"{base}/yara"):
        if not name.endswith(".yar") or not name.startswith(PREFIXES) or TOOLS.search(name):
            continue
        with open(f"{base}/yara/{name}", encoding="utf-8", errors="replace") as f:
            if usable(f.read()):
                second.append(f"yara/{name}")
    pack(f"{HERE}/rules/reversinglabs.tar.xz", lab, first + ["LICENSE"])
    pack(f"{HERE}/rules/signature-base.tar.xz", base, second + ["LICENSE"])
    with open(f"{HERE}/rules/SOURCES", "w", encoding="utf-8") as f:
        f.write(f"https://github.com/reversinglabs/reversinglabs-yara-rules {commit(lab)} {len(first)} files\n"
                f"https://github.com/Neo23x0/signature-base {commit(base)} {len(second)} files\n")


main()
