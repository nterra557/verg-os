#!/usr/bin/python3
"""Lists everything search can answer with: each Settings page and each
section of the English guides.

    topics.py PAGES_JS GUIDES_DIR > topics.json

A page is "page:<id>". A guide section is "<folder>/<article>#<section>",
the same address help.vergos.example gives it, and the text before an article's
first heading is "<folder>/<article>".
"""
import json
import os
import re
import sys
import unicodedata

SUBJECTS = ("getting-started", "using", "apps", "windows-mode", "security",
            "updates", "troubleshooting", "install")
# The page of one Windows app means nothing without the app.
SKIPPED_PAGES = {"windowsapp"}


def js_string(body, key):
    m = re.search(r'\b%s:\s*(?:QT_TR_NOOP\()?"((?:[^"\\]|\\.)*)"' % key, body)
    return json.loads('"%s"' % m.group(1)) if m else ""


def pages(path):
    text = open(path, encoding="utf-8").read()
    start = text.index("const all = {")
    text = text[start:text.index("\n};", start)]
    heads = list(re.finditer(r'^    "([a-z0-9-]+)": \{', text, re.M))
    found = {}
    for n, head in enumerate(heads):
        end = heads[n + 1].start() if n + 1 < len(heads) else len(text)
        body = text[head.end():end]
        found[head.group(1)] = {k: js_string(body, k)
                                for k in ("title", "description", "keywords", "parent")}
    for page in found.values():
        if not page["title"]:
            raise SystemExit("a page in %s has no title" % path)
    return found


def slug(heading, used):
    # Marks are kept: in Hindi, vowels are marks.
    base = "".join(c for c in heading.strip().lower()
                   if c.isalnum() or c in "_- " or unicodedata.category(c)[0] == "M").replace(" ", "-")
    name, n = base, 0
    while name in used:
        n += 1
        name = "%s-%d" % (base, n)
    used.add(name)
    return name


def plain(markdown):
    text = re.sub(r"^import .*$|</?[A-Za-z][^>]*>|^:::.*$", "", markdown, flags=re.M)
    text = re.sub(r"!\[[^\]]*\]\([^)]*\)", "", text)
    text = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", text)
    return re.sub(r"\s+", " ", re.sub(r"[*`#>|]", "", text)).strip()


def sections(root):
    for subject in SUBJECTS:
        for folder, _, files in sorted(os.walk(os.path.join(root, subject))):
            for name in sorted(files):
                if not name.endswith((".md", ".mdx")):
                    continue
                path = os.path.join(folder, name)
                article = os.path.relpath(path, root).rsplit(".", 1)[0]
                article = re.sub(r"/index$", "", article)
                text = open(path, encoding="utf-8").read()
                front, text = re.match(r"---\n(.*?)\n---\n(.*)", text, re.S).groups()
                meta = {k: v.strip("'\" ") for k, v in
                        re.findall(r"^(title|description):\s*(.*)$", front, re.M)}
                used, fenced, parts = set(), False, [("", "", [])]
                for line in text.split("\n"):
                    if line.lstrip().startswith("```"):
                        fenced = not fenced
                    m = None if fenced else re.match(r"(#{2,6}) +(.*?)\s*$", line)
                    if m:
                        heading = plain(m.group(2))
                        anchor = slug(heading, used)
                        if len(m.group(1)) == 2:
                            parts.append((heading, anchor, []))
                            continue
                    parts[-1][2].append(line)
                for heading, anchor, lines in parts:
                    body = "\n".join(lines).strip()
                    if not plain(body):
                        continue
                    yield {
                        "id": article + ("#" + anchor if anchor else ""),
                        "kind": "guide", "article": article, "anchor": anchor,
                        "articleTitle": meta["title"],
                        "title": heading or meta["title"],
                        "description": meta.get("description", ""),
                        "markdown": body, "text": plain(body),
                    }


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    known = pages(sys.argv[1])
    topics = []
    for name, page in known.items():
        if name in SKIPPED_PAGES:
            continue
        trail, at = [], name
        while at:
            trail.insert(0, known[at]["title"])
            at = known[at]["parent"]
        topics.append({"id": "page:" + name, "kind": "page", "page": name,
                       "title": page["title"], "trail": trail,
                       "description": page["description"], "keywords": page["keywords"]})
    topics.extend(sections(sys.argv[2]))
    ids = [t["id"] for t in topics]
    if len(ids) != len(set(ids)):
        raise SystemExit("two topics share an id")
    json.dump(topics, sys.stdout, ensure_ascii=False, indent=1)


if __name__ == "__main__":
    main()
