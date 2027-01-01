#!/usr/bin/python3
"""Puts together what the search service answers with.

    answers.py --topics topics.json --guides DOCS_DIR --phrasings phrasings.txt
               --apps apps.txt [--showme showme.json] --out DIR --passages FILE

Writes DIR/<language>.json.z, the topics of each language with everything an
answer shows, packed as Qt's qUncompress reads it, and FILE, every text the
vector builder turns into a vector.

Fails when a topic has no phrasings, or phrasings.txt, apps.txt or
showme.json name a topic that doesn't exist.
"""
import argparse
import json
import os
import re
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import guides  # noqa: E402
import topics as english  # noqa: E402

PIECE = 300
# The longest paragraph an answer shows before it stops at a sentence.
PARAGRAPH = 320
ITEMS = 5
# Asking on a PC that runs VERGOS, few people mean these.
INSTALLING = ("getting-started/", "install/")
# A section this short that sends the reader on is a pointer.
POINTER = 125
DOING = re.compile(r"\b(choose|click|drag|open|press|select|tap|turn|type)\b", re.I)


def phrasings(path, known):
    found, at, problems = {}, None, []
    for number, line in enumerate(open(path, encoding="utf-8"), 1):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        head = re.fullmatch(r"\[(.+)\]", line)
        if head:
            at = head.group(1)
            if at in found:
                problems.append("line %d: [%s] is there twice" % (number, at))
            elif at not in known:
                problems.append("line %d: there is no topic [%s]" % (number, at))
            found.setdefault(at, [])
        elif at is None:
            problems.append("line %d: a phrasing before the first [topic]" % number)
        else:
            found[at].append(line)
    problems += ["[%s] has no phrasings" % t for t in known if not found.get(t)]
    if problems:
        raise SystemExit("%s:\n  %s" % (path, "\n  ".join(problems)))
    return found


def app_of(path, known):
    found = {}
    for line in open(path, encoding="utf-8"):
        if line.strip() and not line.startswith("#"):
            address, app = line.split()
            if address not in known and not any(k.startswith(address + "#") for k in known):
                raise SystemExit("%s: there is no topic %s" % (path, address))
            found[address] = "" if app == "-" else app
    return found


def sentences(text):
    return [s for s in re.split(r"(?<=[.!?:])\s+(?=\S)|(?<=[。！？])", text) if s]


def add(text, sentence):
    """Chinese and Japanese put no space between sentences."""
    return text + ("" if not text or text[-1] in "。！？" else " ") + sentence


def pieces(text):
    """About 300 characters each, cut between sentences."""
    found, now = [], ""
    for s in sentences(text):
        if now and len(now) + len(s) > PIECE:
            found.append(now)
            now = ""
        now = add(now, s)
    if now:
        found.append(now)
    return found


def inline(text):
    text = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", text)
    text = re.sub(r"<kbd>(.*?)</kbd>", lambda m: "**%s**" % re.sub(r"([\\`*_])", r"\\\1", m.group(1)), text)
    return re.sub(r"\s+", " ", text).strip()


def cells(row):
    return [inline(c) for c in re.split(r"(?<!\\)\|", row.strip().strip("|"))]


def blocks(markdown):
    """The section as ("text", str), ("list", numbered, [items]) and ("other",)."""
    found, lines, fenced = [], markdown.split("\n"), False
    at = 0
    while at < len(lines):
        line = lines[at]
        at += 1
        if line.startswith("```"):
            if not fenced:
                found.append(("other",))
            fenced = not fenced
        elif fenced or not line.strip():
            continue
        elif line.startswith("#"):
            found.append(("other",))
        elif line.startswith(">"):
            quote = [line]
            while at < len(lines) and lines[at].startswith(">"):
                quote.append(lines[at])
                at += 1
            title = re.match(r"> \[!\w+\] ?(.*)", quote[0])
            body = " ".join(q.lstrip("> ") for q in quote[1 if title else 0:])
            head = title.group(1).strip() if title else ""
            found.append(("text", inline(("**%s.** " % head if head else "") + body)))
        elif line.startswith("|"):
            rows = [line]
            while at < len(lines) and lines[at].startswith("|"):
                rows.append(lines[at])
                at += 1
            items = []
            for row in rows[2:]:
                first, *rest = cells(row)
                rest = "; ".join(r for r in rest if r)
                items.append("%s: %s" % (first, rest) if rest else first)
            found.append(("list", False, items))
        elif re.match(r"\s*([-*]|\d+[.)]) ", line):
            numbered = bool(re.match(r"\s*\d", line))
            deep = len(line) - len(line.lstrip())
            items, more = [re.sub(r"^\s*([-*]|\d+[.)]) +", "", line)], False
            while at < len(lines):
                line = lines[at]
                item = re.match(r"(\s*)([-*]|\d+[.)]) +(.*)", line)
                if item and len(item.group(1)) <= deep:
                    items.append(item.group(3))
                elif line.startswith((" ", "\t")) and line.strip():
                    # A list, picture or paragraph inside an item.
                    more = True
                elif line.strip() or at + 1 >= len(lines) or not re.match(r"\s*([-*]|\d+[.)]) |\s+\S", lines[at + 1]):
                    break
                at += 1
            found.append(("list", numbered, [inline(i) for i in items]))
            if more:
                found.append(("other",))
        else:
            text = [line]
            while at < len(lines) and lines[at].strip() and not re.match(r"[>|#]|```|\s*([-*]|\d+[.)]) ", lines[at]):
                text.append(lines[at])
                at += 1
            found.append(("text", inline(" ".join(text))))
    return found


def short(markdown):
    """At most one paragraph and one list of five, and whether that left
    anything out."""
    parts, text, items, numbered, cut = blocks(markdown), "", [], False, False
    for part in parts:
        if part[0] == "text" and not text and not items:
            for s in sentences(part[1]):
                if text and len(text) + len(s) > PARAGRAPH:
                    cut = True
                    break
                text = add(text, s)
        elif part[0] == "list" and not items:
            numbered, items = part[1], part[2][:ITEMS]
            cut = cut or len(part[2]) > ITEMS
        else:
            cut = True
    out = [text] if text else []
    if items:
        out.append("\n".join(("%d. %s" % (n, i)) if numbered else "- " + i for n, i in enumerate(items, 1)))
    return "\n\n".join(out), cut


def name(title):
    """Titles that say the same thing get the same name."""
    words = re.sub(r"[^\w\s]", " ", title.casefold()).split()
    return " ".join(w for w in words if w not in ("the", "a", "an", "your", "and")) or title.casefold()


def pages_named(markdown, by_trail):
    for m in re.finditer(r"\*\*Settings > ([^*]+)\*\*", markdown):
        trail = [p.strip().casefold() for p in m.group(1).split(">")]
        while trail:
            if tuple(trail) in by_trail:
                return by_trail[tuple(trail)]
            trail.pop()
    return ""


def near(one, other):
    """One page is the other, or inside it."""
    least = min(len(one), len(other))
    return one[:least] == other[:least]


def pointer(topic, known):
    """The topic a section only sends its reader to, or nothing."""
    # "Not on a PC. For your phone, see ..." is the answer, not a signpost.
    if not topic["anchor"] or re.match(r"(Yes|No|Not)\b", topic["text"]):
        return ""
    links = re.findall(r"\]\((/[^)]*|#[^)]*)\)", topic["markdown"])
    if len(links) != 1:
        return ""
    article, _, anchor = links[0].partition("#")
    target = (article.strip("/") or topic["article"]) + ("#" + anchor if anchor else "")
    if target not in known or target == topic["id"]:
        return ""
    said = [s for s in sentences(re.sub(r"\s+", " ", topic["markdown"])) if "](" not in s]
    sends = [s for s in sentences(re.sub(r"\s+", " ", topic["markdown"])) if "](" in s]
    rest = english.plain(" ".join(said))
    if DOING.search(rest) or len(rest) > POINTER:
        return ""
    sent = re.search(r"(?:^|[,:] )see (?:the )?\[", sends[0], re.I) and not DOING.search(english.plain(sends[0]))
    return target if sent or len(topic["text"]) < 60 else ""


def write(out, language, topics):
    data = json.dumps({"language": language, "topics": topics}, ensure_ascii=False, separators=(",", ":")).encode()
    with open(os.path.join(out, language + ".json.z"), "wb") as f:
        f.write(struct.pack(">I", len(data)) + zlib.compress(data, 9))


def in_english(args, topics, asked):
    known = {t["id"]: t for t in topics}
    by_trail = {tuple(p.casefold() for p in t["trail"]): t["page"] for t in topics if t["kind"] == "page"}
    trails = {t["page"]: t["trail"] for t in topics if t["kind"] == "page"}
    by_name = {}
    for page, trail in trails.items():
        by_name.setdefault(name(trail[-1]), []).append(page)
    apps = app_of(args.apps, known)
    shown = json.load(open(args.showme, encoding="utf-8")) if args.showme else {}
    for t in shown:
        if t not in known:
            raise SystemExit("%s: there is no topic %s" % (args.showme, t))

    answers = []
    for t in topics:
        said = asked[t["id"]]
        if t["kind"] == "page":
            answers.append({
                "id": t["id"], "kind": "page", "title": t["title"], "name": name(t["title"]),
                "where": " > ".join(["Settings"] + t["trail"]), "page": t["page"], "pageTitle": t["title"], "app": "",
                "article": "", "anchor": "", "steps": t["description"], "cut": False,
                "show": t["id"] in shown, "words": " ".join([t["title"], t["description"], t["keywords"]] + said)})
            continue
        intro = known.get(t["article"], {}).get("markdown", "")
        page = pages_named(t["markdown"], by_trail) or pages_named(intro, by_trail)
        # Mail has notifications of its own, so the same title only means the
        # same page when the guide is about that part of Settings.
        for same in by_name.get(name(t["title"]), []):
            if page and near(trails[page], trails[same]) or not t["anchor"]:
                page = same
        steps, cut = short(guides_text(t))
        app = apps.get(t["id"], apps.get(t["article"], ""))
        answers.append({
            "id": t["id"], "kind": "guide", "title": t["title"], "name": name(t["title"]),
            "where": t["articleTitle"], "page": page, "pageTitle": known["page:" + page]["title"] if page else "", "app": app,
            "article": t["article"], "anchor": t["anchor"], "steps": steps, "cut": cut,
            "show": t["id"] in shown, "to": pointer(t, known),
            "last": t["id"].startswith(INSTALLING),
            "words": " ".join([t["title"], t["articleTitle"], t["description"], t["text"]] + said)})

    # A Settings page and the guide about it are one answer under one name,
    # so the page has the guide's steps to show.
    by_id = {a["id"]: a for a in answers}
    for a in answers:
        if a["kind"] != "page":
            continue
        about = [g for g in answers if g["kind"] == "guide" and g["name"] == a["name"] and g["page"] == a["page"]
                 and not g["last"] and not g["to"] and (not g["anchor"] or not g["id"].startswith("troubleshooting/"))]
        if about:
            best = max(about, key=lambda g: (not g["anchor"], len(known[g["id"]]["text"])))
            a.update({k: best[k] for k in ("article", "anchor", "steps", "cut")})
    for a in answers:
        if a["kind"] == "guide" and a["page"] and a["name"] == by_id["page:" + a["page"]]["name"]:
            a["where"] = " > ".join(["Settings"] + trails[a["page"]])
    return answers


def guides_text(topic):
    """Boxes as the cleaned guides have them."""
    out, inside = [], False
    for line in topic["markdown"].split("\n"):
        box = re.match(r"\s*:::(\w*)(?:\[(.*)\])?\s*$", line)
        if box:
            inside = bool(box.group(1))
            if inside:
                out.append("> [!%s] %s" % (box.group(1).upper(), box.group(2) or ""))
            continue
        line = re.sub(r"</?(?!kbd>)[A-Za-z][^>]*>", "", line)
        out.append("> " + line if inside else line)
    return "\n".join(out)


def passages(topics, asked):
    found = {}

    def stands_for(at, text):
        numbers = found.setdefault(text, [])
        if at not in numbers:
            numbers.append(at)

    for at, t in enumerate(topics):
        about = t["description"] if t["kind"] == "page" or not t["anchor"] else t["articleTitle"]
        stands_for(at, "%s. %s" % (t["title"], about) if about else t["title"])
        for piece in pieces(t.get("text", "")):
            stands_for(at, "%s. %s" % (t["title"], piece))
        for said in asked[t["id"]]:
            stands_for(at, said)
    return found


def in_other_languages(root, answers, out):
    by_id = {a["id"]: a for a in answers}
    for language in guides.languages(root)[1:]:
        found = []
        source = {a: guides.headings(guides.split(p)[3]) for a, p in guides.articles(root)}
        folder = os.path.join(root, language)
        ids = {a: {h["anchor"]: h["id"] for h in guides.with_ids(a, guides.headings(guides.split(p)[3]), source[a])}
               for a, p in guides.articles(folder) if a in source}
        for t in english.sections(folder):
            if t["article"] not in source:
                continue
            address = ids[t["article"]].get(t["anchor"]) if t["anchor"] else t["article"]
            twin = by_id.get(address, {})
            steps, cut = short(guides_text(t))
            found.append({
                "id": address or t["id"], "kind": "guide", "title": t["title"], "name": name(t["title"]),
                "where": t["articleTitle"], "page": twin.get("page", ""), "pageTitle": "", "app": twin.get("app", ""),
                "article": t["article"], "anchor": t["anchor"], "steps": steps, "cut": cut,
                "show": twin.get("show", False), "to": twin.get("to", ""),
                "last": t["id"].startswith(INSTALLING),
                "heading": " ".join([t["articleTitle"], t["description"]]), "words": t["text"]})
        write(out, language, found)


def main():
    p = argparse.ArgumentParser()
    for option in ("topics", "guides", "phrasings", "apps", "out", "passages"):
        p.add_argument("--" + option, required=True)
    p.add_argument("--showme")
    args = p.parse_args()
    topics = json.load(open(args.topics, encoding="utf-8"))
    asked = phrasings(args.phrasings, [t["id"] for t in topics])
    answers = in_english(args, topics, asked)
    os.makedirs(args.out, exist_ok=True)
    write(args.out, "en", answers)
    in_other_languages(args.guides, answers, args.out)
    found = passages(topics, asked)
    with open(args.passages, "w", encoding="utf-8") as f:
        json.dump({"ids": [t["id"] for t in topics],
                   "passages": [{"text": text, "topics": at} for text, at in found.items()]}, f, ensure_ascii=False)
    print("%d topics, %d texts, %d shared between topics" %
          (len(topics), len(found), sum(len(at) > 1 for at in found.values())))


if __name__ == "__main__":
    main()
