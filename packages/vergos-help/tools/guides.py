#!/usr/bin/python3
"""Turns the help centre's articles into the ones the Help app shows.

    guides.py DOCS_DIR OUT_DIR

Writes OUT_DIR/<language>/<article>.md, plain Markdown, and
OUT_DIR/<language>/index.json with each article's title, description, place in
its subject and sections. A section's "id" is the English one, so an address
is the same in every language, and its "anchor" is the one its own heading
gives. Links between guides become help:<article>#<section>, with the
English section where it is known.

What Starlight adds to Markdown, and what becomes of it here:
  :::caution[Title] ... :::   a quote starting "> [!CAUTION] Title"
  <kbd>                       kept
  <span class="gesture">      left out, it draws a moving picture with CSS
  <span class="gesture-name"> its words
  import, front matter        left out
  index.mdx                   left out, the app has its own home
Anything else fails the build, so new markup is never shown as code.
"""
import json
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import topics as english  # noqa: E402

CALLOUTS = {"note", "tip", "caution", "danger"}
SITE = re.compile(r"^(?:https://help\.vergos\.io)?/")


def languages(root):
    return ["en"] + sorted(d for d in os.listdir(root)
                           if os.path.isdir(os.path.join(root, d)) and d not in english.SUBJECTS)


def articles(folder):
    for subject in english.SUBJECTS:
        for at, _, files in sorted(os.walk(os.path.join(folder, subject))):
            for name in sorted(files):
                if name.endswith((".md", ".mdx")):
                    path = os.path.join(at, name)
                    article = os.path.relpath(path, folder).rsplit(".", 1)[0]
                    yield re.sub(r"/index$", "", article), path


def split(path):
    """Title, description, place in the subject, and the text."""
    text = open(path, encoding="utf-8").read()
    front, body = re.match(r"---\n(.*?)\n---\n(.*)", text, re.S).groups()
    meta = {k: v.strip("'\" ") for k, v in re.findall(r"^(title|description):\s*(.*)$", front, re.M)}
    order = re.search(r"^\s+order:\s*([\d.]+)", front, re.M)
    return meta["title"], meta.get("description", ""), float(order.group(1)) if order else 999, body


def headings(body):
    used, fenced, found = set(), False, []
    for line in body.split("\n"):
        if line.lstrip().startswith("```"):
            fenced = not fenced
        m = None if fenced else re.match(r"(#{2,6}) +(.*?)\s*$", line)
        if m:
            title = english.plain(m.group(2))
            found.append({"level": len(m.group(1)), "title": title, "anchor": english.slug(title, used)})
    return found


def with_ids(article, own, source):
    """Gives each section its English id, or None. A translation has the same
    headings in the same order unless the English moved on since."""
    same = [h["level"] for h in own] == [h["level"] for h in source]
    known = {h["anchor"] for h in source}
    for at, h in enumerate(own):
        anchor = source[at]["anchor"] if same else h["anchor"]
        h["id"] = article + "#" + anchor if anchor in known else None
    return own


def outside_code(line, change):
    return "".join(part if n % 2 else change(part) for n, part in enumerate(re.split(r"(`+[^`]+`+)", line)))


def clean(path, article, language, body, every):
    def link(m):
        address = m.group(1)
        if address.startswith("#"):
            target, anchor = article, address[1:]
        elif SITE.match(address):
            target, _, anchor = SITE.sub("", address).partition("#")
            target = target.strip("/")
            if target.startswith(language + "/"):
                target = target[len(language) + 1:]
        else:
            return m.group(0)
        if target not in every["en"]:
            raise SystemExit("%s: links to %s, which isn't an article" % (path, address))
        for h in every[language].get(target, []):
            if anchor and h["anchor"] == anchor and h["id"]:
                anchor = h["id"].split("#")[1]
        return "](help:%s%s)" % (target, "#" + anchor if anchor else "")

    def words(text):
        while True:
            fewer = re.sub(r"<(i|b)\b[^>]*></\1>", "", text)
            fewer = re.sub(r'<span class="gesture"[^>]*>\s*</span>\s*', "", fewer)
            if fewer == text:
                break
            text = fewer
        text = re.sub(r'<span class="gesture-name">(.*?)</span>', r"\1", text)
        left = re.search(r"</?(?!kbd>)[A-Za-z][^>]*>|!\[", text)
        if left:
            raise SystemExit("%s: Help can't show %s" % (path, left.group(0)))
        return text

    out, fenced, inside = [], False, False
    for line in body.split("\n"):
        if line.lstrip().startswith("```"):
            fenced = not fenced
        elif not fenced:
            if re.match(r"import .* from ", line):
                continue
            box = re.match(r"\s*:::(\w*)(?:\[(.*)\])?\s*$", line)
            if box and box.group(1):
                if box.group(1) not in CALLOUTS or inside:
                    raise SystemExit("%s: Help can't show %s" % (path, line.strip()))
                inside = True
                out += [("> [!%s] %s" % (box.group(1).upper(), box.group(2) or "")).rstrip(), ">"]
                continue
            if box:
                inside = False
                continue
            if ":::" in line:
                raise SystemExit("%s: Help can't show %s" % (path, line.strip()))
            # A link's words can be code, so links are done on the whole line.
            line = re.sub(r"\]\(([^)\s]*)\)", link, outside_code(line, words))
        out.append(("> " + line).rstrip() if inside else line)
    if inside or fenced:
        raise SystemExit("%s: a box or code block is never closed" % path)
    return re.sub(r"\n{3,}", "\n\n", "\n".join(out)).strip() + "\n"


def read(root):
    """Every article of every language: its own facts and cleaned text."""
    folders = {lang: root if lang == "en" else os.path.join(root, lang) for lang in languages(root)}
    raw = {lang: {a: (p,) + split(p) for a, p in articles(folder)} for lang, folder in folders.items()}
    source = {a: headings(one[4]) for a, one in raw["en"].items()}
    # A translation can outlive the English article it was made from.
    every = {lang: {a: with_ids(a, headings(one[4]), source[a]) for a, one in found.items() if a in source}
             for lang, found in raw.items()}
    return {lang: {a: {"title": raw[lang][a][1], "description": raw[lang][a][2], "order": raw[lang][a][3],
                       "sections": sections,
                       "markdown": clean(raw[lang][a][0], a, lang, raw[lang][a][4], every)}
                   for a, sections in found.items()}
            for lang, found in every.items()}


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    found = read(sys.argv[1])
    if not found["en"]:
        raise SystemExit("no guides in " + sys.argv[1])
    for lang, all_ in found.items():
        for article, one in all_.items():
            path = os.path.join(sys.argv[2], lang, article + ".md")
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "w", encoding="utf-8") as f:
                f.write(one["markdown"])
        index = {a: {k: v for k, v in one.items() if k != "markdown"} for a, one in all_.items()}
        with open(os.path.join(sys.argv[2], lang, "index.json"), "w", encoding="utf-8") as f:
            json.dump(index, f, ensure_ascii=False, separators=(",", ":"))


if __name__ == "__main__":
    main()
