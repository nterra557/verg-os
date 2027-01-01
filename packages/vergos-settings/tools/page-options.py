#!/usr/bin/python3
"""Collects the names of the settings on every page for the search.

    page-options.py QML_DIR OUTPUT.js

A page's keywords are written by hand and never name everything on it, so the
switches and choices themselves are read from the pages when Settings is built.
"""
import json
import os
import re
import sys

PAGE = re.compile(r'^    "([a-z0-9]+)": \{(.*?)\n(?=    "[a-z0-9]+": \{|\n|\};)', re.S | re.M)
TITLE = re.compile(r'\btitle:\s*qsTr\("((?:[^"\\]|\\.)*)"\)')


def options(qml):
    with open(os.path.join(qml, "components", "Pages.js"), encoding="utf-8") as f:
        pages = PAGE.findall(f.read())
    found = {}
    for page, body in pages:
        component = re.search(r'component: "(\w+)"', body)
        if not component or component[1] == "CategoryPage":
            continue
        with open(os.path.join(qml, "pages", component[1] + ".qml"), encoding="utf-8") as f:
            names = [json.loads('"' + t + '"') for t in TITLE.findall(f.read())]
        names = [n for n in dict.fromkeys(names) if "%" not in n]
        if names:
            found[page] = {"context": component[1], "names": names}
    return found


def main():
    found = options(sys.argv[1])
    if len(found) < 40:
        sys.exit("page-options.py: only %d pages have settings, has Pages.js changed?" % len(found))
    with open(sys.argv[2], "w", encoding="utf-8") as f:
        f.write(".pragma library\n\nconst all = " + json.dumps(found, ensure_ascii=False, indent=1) + ";\n")


if __name__ == "__main__":
    main()
