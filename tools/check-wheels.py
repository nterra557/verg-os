#!/usr/bin/env python3
"""Fail if a WheelHandler listens only to a mouse.

Qt's offscreen tests send mouse wheel events. On Wayland a touchpad is a
different device, so a handler that sets acceptedDevices to Mouse alone
never runs on a laptop. Every WheelHandler in the tree must accept both
the mouse and the touchpad, either by leaving the default or by naming
both devices.
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SKIP_DIRS = {".git", "out", "__pycache__"}
HANDLER = re.compile(r"WheelHandler\s*\{")


def qml_files() -> list[Path]:
    found: list[Path] = []
    for path in ROOT.rglob("*.qml"):
        if any(part in SKIP_DIRS for part in path.parts):
            continue
        found.append(path)
    return found


def block_after(text: str, start: int) -> str:
    depth = 0
    for index in range(start, len(text)):
        char = text[index]
        if char == "{":
            depth += 1
        elif char == "}":
            depth -= 1
            if depth == 0:
                return text[start : index + 1]
    return text[start:]


def accepts_touchpad(block: str) -> bool:
    match = re.search(r"acceptedDevices\s*:\s*([^\n]+)", block)
    if not match:
        # Qt's default is Mouse | TouchPad.
        return True
    value = match.group(1)
    if "TouchPad" in value:
        return True
    if "PointerDevice.Any" in value or "PointerDevice.AllDevices" in value:
        return True
    return False


def main() -> int:
    problems: list[str] = []
    checked = 0
    for path in qml_files():
        text = path.read_text(encoding="utf-8", errors="replace")
        for match in HANDLER.finditer(text):
            checked += 1
            block = block_after(text, match.end() - 1)
            if not accepts_touchpad(block):
                line = text.count("\n", 0, match.start()) + 1
                rel = path.relative_to(ROOT).as_posix()
                problems.append(f"{rel}:{line}: WheelHandler does not accept the touchpad")
    if problems:
        print("ERROR: wheel handlers that ignore the touchpad:", file=sys.stderr)
        for line in problems:
            print(f"  {line}", file=sys.stderr)
        return 1
    print(f"check-wheels: {checked} wheel handlers accept the mouse and the touchpad")
    return 0


if __name__ == "__main__":
    sys.exit(main())
