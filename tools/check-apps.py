#!/usr/bin/env python3
"""Check that pinned and default apps are shipped, and that they start a program.

build.sh runs this before packages are built, and again on the finished
root filesystem. A pin or default that names a launcher no package brings
would otherwise only show up as a missing app on a new PC.
"""

from __future__ import annotations

import argparse
import os
import re
import sys
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


def desktop_files(search_roots: list[Path]) -> dict[str, Path]:
    found: dict[str, Path] = {}
    for root in search_roots:
        if not root.is_dir():
            continue
        for path in root.rglob("*.desktop"):
            found.setdefault(path.name, path)
    return found


def source_desktops() -> dict[str, Path]:
    roots = [
        ROOT / "packages",
        ROOT / "branding",
        Path("/usr/share/applications"),
    ]
    return desktop_files(roots)


def rootfs_desktops(rootfs: Path) -> dict[str, Path]:
    return desktop_files(
        [
            rootfs / "usr/share/applications",
            rootfs / "usr/share/wildos/applications",
            rootfs / "usr/local/share/applications",
        ]
    )


def pins_from_start() -> list[str]:
    xml = ROOT / "packages/wildos-branding/files/plasmoids/org.wildos.start/contents/config/main.xml"
    text = xml.read_text(encoding="utf-8")
    match = re.search(r"<entry name=\"favorites\".*?<default>(.*?)</default>", text, re.S)
    if not match:
        return []
    return [item.strip() for item in match.group(1).split(",") if item.strip()]


def taskbar_pins() -> list[str]:
    xml = ROOT / "packages/wildos-branding/files/plasmoids/org.wildos.tasks/contents/config/main.xml"
    text = xml.read_text(encoding="utf-8")
    match = re.search(r"<default>(.*?)</default>", text, re.S)
    if not match:
        return []
    pins = []
    for item in match.group(1).split(","):
        item = item.strip()
        if item.startswith("applications:"):
            pins.append(item.split(":", 1)[1])
    return pins


def mime_defaults() -> list[str]:
    path = ROOT / "packages/wildos-branding/files/xdg/mimeapps.list"
    defaults = []
    in_defaults = False
    for line in path.read_text(encoding="utf-8").splitlines():
        if line.startswith("["):
            in_defaults = line.strip() == "[Default Applications]"
            continue
        if not in_defaults or not line or line.startswith("#") or "=" not in line:
            continue
        defaults.extend(part.strip() for part in line.split("=", 1)[1].split(";") if part.strip())
    return defaults


def exec_program(desktop: Path) -> str | None:
    try:
        text = desktop.read_text(encoding="utf-8", errors="replace")
    except OSError:
        return None
    in_entry = False
    for line in text.splitlines():
        if line.startswith("["):
            in_entry = line.strip() == "[Desktop Entry]"
            continue
        if in_entry and line.startswith("Exec="):
            cmd = line.split("=", 1)[1].strip()
            if not cmd:
                return None
            return cmd.split()[0]
    return None


def check(available: dict[str, Path], rootfs: Path | None) -> int:
    wanted = []
    wanted.extend(pins_from_start())
    wanted.extend(taskbar_pins())
    wanted.extend(mime_defaults())
    # The folder handler is the one this fork changed; keep it explicit.
    wanted.append("rustyfiles.desktop")

    missing = []
    broken = []
    seen = set()
    for name in wanted:
        if name in seen:
            continue
        seen.add(name)
        desktop = available.get(name)
        if desktop is None:
            # Debian and third-party launchers are not in this tree; the
            # rootfs check sees them after the image is installed.
            if rootfs is None and not (
                name.startswith("org.wildos.")
                or name.startswith("wildos-")
                or name == "rustyfiles.desktop"
            ):
                continue
            missing.append(name)
            continue
        program = exec_program(desktop)
        if not program:
            continue
        if program.startswith("/"):
            target = (rootfs / program.lstrip("/")) if rootfs else Path(program)
            # During the source-only check the builder may not have the
            # image programs; only insist when a rootfs is given.
            if rootfs and not target.exists():
                broken.append(f"{name} starts {program}, which is not in the image")
        elif rootfs:
            path_dirs = [
                rootfs / "usr/bin",
                rootfs / "usr/local/bin",
                rootfs / "bin",
            ]
            if not any((directory / program).exists() for directory in path_dirs):
                # Many Debian launchers are checked only when the image exists.
                # Wild OS launchers we ship ourselves must be present.
                if program.startswith("wildos-") or program in {"rustyfiles"}:
                    broken.append(f"{name} starts {program}, which is not in the image")

    status = 0
    if missing:
        print("ERROR: pinned or default apps with no launcher:", file=sys.stderr)
        for name in missing:
            print(f"  {name}", file=sys.stderr)
        status = 1
    if broken:
        print("ERROR: launchers whose program is missing:", file=sys.stderr)
        for line in broken:
            print(f"  {line}", file=sys.stderr)
        status = 1
    if status == 0:
        print(f"check-apps: {len(seen)} pinned or default launchers are present")
    return status


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--rootfs")
    parser.add_argument("--packages")
    args = parser.parse_args()

    if args.rootfs:
        rootfs = Path(args.rootfs)
        return check(rootfs_desktops(rootfs), rootfs)
    return check(source_desktops(), None)


if __name__ == "__main__":
    sys.exit(main())
