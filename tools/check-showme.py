#!/usr/bin/env python3
"""Check Help's showme.json names without opening a window.

Each topic must name a Settings page and a row that page actually has, or
an app and a Show me target that app defines. The live Settings test still
needs a display; this check runs on every ISO build.
"""

from __future__ import annotations

import json
import re
import sys
import tarfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SHOWME = ROOT / "packages/vergos-help/data/showme.json"
PAGES = ROOT / "packages/vergos-settings/qml/components/Pages.js"
SETTINGS_QML = ROOT / "packages/vergos-settings/qml"
GUIDES = ROOT / "packages/vergos-help/guides.tar.xz"

APP_QML = {
    "org.vergos.backup": ROOT / "packages/vergos-backup/qml",
    "org.vergos.taskmanager": ROOT / "packages/vergos-taskmanager/qml",
}


def page_ids() -> set[str]:
    text = PAGES.read_text(encoding="utf-8")
    return set(re.findall(r'^\s*"([^"]+)":\s*\{', text, re.M))


def qml_text(folder: Path) -> str:
    chunks: list[str] = []
    if not folder.is_dir():
        return ""
    for path in folder.rglob("*.qml"):
        chunks.append(path.read_text(encoding="utf-8", errors="replace"))
    return "\n".join(chunks)


def guide_topics() -> set[str]:
    topics: set[str] = set()
    if not GUIDES.is_file():
        return topics
    with tarfile.open(GUIDES, "r:xz") as archive:
        for member in archive.getmembers():
            name = member.name
            if not name.endswith(".md"):
                continue
            marker = "src/content/docs/"
            if marker not in name:
                continue
            rel = name.split(marker, 1)[1][: -len(".md")]
            # Translated copies live under a language folder; English is the
            # address showme.json uses.
            if "/" in rel and rel.split("/", 1)[0] not in {
                "getting-started", "using", "apps", "windows-mode", "security",
                "updates", "troubleshooting", "install",
            }:
                continue
            topics.add(rel)
            extracted = archive.extractfile(member)
            if extracted is None:
                continue
            body = extracted.read().decode("utf-8", "replace")
            for heading in re.findall(r"^#{2,3}\s+(.+)$", body, re.M):
                slug = heading.strip().lower()
                slug = re.sub(r"[^\w\s-]", "", slug, flags=re.U)
                slug = re.sub(r"\s+", "-", slug).strip("-")
                if slug:
                    topics.add(f"{rel}#{slug}")
    return topics


def named_in(text: str, label: str) -> bool:
    quoted = re.escape(label)
    patterns = (
        rf'qsTr\("{quoted}"\)',
        rf"qsTr\('{quoted}'\)",
        rf'qsTranslate\("[^"]+",\s*"{quoted}"\)',
        rf'title:\s*"{quoted}"',
        rf'text:\s*"{quoted}"',
        rf'"{quoted}"',
    )
    return any(re.search(pattern, text) for pattern in patterns)


def main() -> int:
    entries = json.loads(SHOWME.read_text(encoding="utf-8"))
    pages = page_ids()
    settings = qml_text(SETTINGS_QML)
    topics = guide_topics()
    problems: list[str] = []

    for topic, entry in entries.items():
        if topic.startswith("page:"):
            page = topic.split(":", 1)[1]
            if page not in pages:
                problems.append(f"{topic}: there is no Settings page {page}")
        elif topics and topic not in topics and topic.split("#", 1)[0] not in topics:
            problems.append(f"{topic}: there is no help topic with that name")

        if "page" in entry:
            page = entry["page"]
            if page not in pages:
                problems.append(f"{topic}: page {page} is not in Pages.js")
            for key in ("setting", "or"):
                label = entry.get(key)
                if label and not named_in(settings, label):
                    problems.append(f"{topic}: Settings has no row named {label!r}")
        elif "app" in entry and "target" in entry:
            folder = APP_QML.get(entry["app"])
            if folder is None:
                problems.append(f"{topic}: no QML folder is known for {entry['app']}")
                continue
            text = qml_text(folder)
            target = entry["target"]
            if f'"{target}"' not in text and f"'{target}'" not in text:
                problems.append(f"{topic}: {entry['app']} has no Show me target {target}")
        else:
            problems.append(f"{topic}: needs a page and setting, or an app and target")

    if problems:
        print("ERROR: showme.json names that the apps do not have:", file=sys.stderr)
        for line in problems:
            print(f"  {line}", file=sys.stderr)
        return 1
    print(f"check-showme: {len(entries)} Show me topics match Settings and the apps")
    return 0


if __name__ == "__main__":
    sys.exit(main())
