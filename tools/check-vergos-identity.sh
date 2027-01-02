#!/bin/bash
# Fail if previous-distribution identity remains outside the files licences require.
set -euo pipefail
cd "$(dirname "$0")/.."

python3 - <<'PY'
import os, re, sys, tarfile
from pathlib import Path

root = Path(".")
pat = re.compile(r"wildos|wild os|wildorigins|wild-os", re.I)
skip_line = re.compile(r"copyright|spdx-filecopyrighttext|spdx-license-identifier", re.I)
allowed_names = {"LICENSE", "COPYING", "COPYING.VERGOS", "NOTICE"}
# The apt pin that blocks the previous distribution's repository has to name
# that origin. It is not shown in the desktop.
allowed_line = re.compile(
    r"Pin:\s*origin\s+deb\.wildos\.io|"
    r"^VERGOS is a fork of Wild OS, with thanks to the upstream project\.$"
)
hits = []

def consider(rel: str, line_no: int | None, line: str) -> None:
    if skip_line.search(line) or allowed_line.search(line):
        return
    if pat.search(line):
        where = f"{rel}:{line_no}" if line_no else rel
        hits.append(f"{where}:{line.strip()[:160]}")

for dirpath, dirnames, filenames in os.walk(root):
    dirnames[:] = [d for d in dirnames if d not in {".git", "out"}]
    for name in filenames:
        path = Path(dirpath) / name
        rel = path.as_posix()
        if path.name in allowed_names or path.name == "check-vergos-identity.sh":
            continue
        if path.name == "copyright" and "debian" in path.parts:
            continue
        if pat.search(path.name):
            hits.append(f"{rel}: filename")
        if path.name == "guides.tar.xz":
            try:
                with tarfile.open(path, "r:xz") as archive:
                    for member in archive.getmembers():
                        if pat.search(member.name):
                            hits.append(f"{rel}:{member.name}: filename")
                        if not member.isfile():
                            continue
                        extracted = archive.extractfile(member)
                        if extracted is None:
                            continue
                        raw = extracted.read()
                        try:
                            text = raw.decode("utf-8")
                        except UnicodeDecodeError:
                            continue
                        for i, line in enumerate(text.splitlines(), 1):
                            consider(f"{rel}:{member.name}", i, line)
                            if hits and hits[-1].startswith(f"{rel}:{member.name}:{i}:"):
                                break
            except tarfile.TarError:
                pass
            continue
        try:
            text = path.read_text(encoding="utf-8")
        except (UnicodeDecodeError, OSError):
            continue
        for i, line in enumerate(text.splitlines(), 1):
            consider(rel, i, line)
            if hits and hits[-1].startswith(f"{rel}:{i}:"):
                break

if hits:
    print("Previous-distribution identity remains outside the allowed legal files:")
    print("\n".join(hits[:80]))
    if len(hits) > 80:
        print(f"... and {len(hits) - 80} more")
    sys.exit(1)
print("VERGOS identity check passed")
PY
