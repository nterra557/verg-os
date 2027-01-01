#!/usr/bin/python3
"""A messenger's engine with made-up people, for the tests and for looking at
the app: the protocol of docs/messages-engines.md without any network.

FAKE_ENGINE=signed-in starts with an account; otherwise it asks to sign in,
and takes the number +447700900123, the code 12345 and the password lake.
A line in the file FAKE_ENGINE_SAY is sent on as if the service had said it.
"""
import base64, json, os, sys, threading, time

service = os.path.basename(sys.argv[0])
title = service.capitalize()
now = lambda: int(time.time() * 1000)
MIN, DAY = 60_000, 86_400_000
lock = threading.Lock()


def out(**event):
    with lock:
        sys.stdout.write(json.dumps(event) + "\n")
        sys.stdout.flush()


serial = 100


def msg(text, ago, mine=False, by="", kind="", parts=(), state="sent", **more):
    global serial
    serial += 1
    return {"id": str(serial), "out": mine, "by": by, "text": text, "kind": kind, "time": now() - ago,
            "state": state if mine else "", "parts": list(parts), "sensitive": False, "code": "", **more}


def chat(id, name, messages, kind="person", unread=0, **more):
    return {"id": id, "name": name, "numbers": more.pop("numbers", []), "group": kind == "group", "kind": kind, "people": more.pop("people", 0),
            "unread": unread, "pinned": False, "muted": False, "locked": kind == "channel", "messages": messages, **more}


PICTURE = os.environ.get("FAKE_ENGINE_PICTURE", "")
# Its folder may have more to show: film.mp4, gif.mp4 and a still of each.
FILES = os.path.dirname(PICTURE)
more = {n: os.path.join(FILES, n) for n in ("p1.jpg", "p2.jpg", "p3.jpg", "film.mp4", "film.jpg", "gif.mp4", "gif.jpg") if PICTURE and os.path.exists(os.path.join(FILES, n))}
GIF = {"id": "gif.mp4", "still": "gif.jpg", "mime": "video/mp4", "name": "", "size": 9000, "width": 320, "height": 240, "seconds": 2}
FILM = {"id": "film.mp4", "still": "film.jpg", "mime": "video/mp4", "name": "", "size": 90000, "width": 640, "height": 360, "seconds": 12}
chats = {c["id"]: c for c in ([
    chat("1", "Jo Carter", [msg("Are you getting the early one?", 50 * MIN), msg("No, the one after lunch", 48 * MIN, True, state="read"),
                            msg("Train gets in at 18:40", 44 * MIN)], unread=1, numbers=["+447700900411"], here=True, seen=0, photo="p2.jpg" if more else ""),
    chat("5", "Ana Ruiz", [
        msg("Look what I found on the walk", 90 * MIN),
        msg("", 89 * MIN, kind="picture", parts=[{"id": "p1.jpg", "mime": "image/jpeg", "name": "", "size": 90000, "width": 1200, "height": 800}],
            reactions=[{"emoji": "😍", "count": 1, "mine": True, "own": True}]),
        msg("", 80 * MIN, kind="video", parts=[FILM]),
        msg("", 60 * MIN, True, kind="gif", state="read", parts=[GIF]),
        msg("Was that by the old mill?", 58 * MIN, True, state="read", reply={"id": "104", "out": False, "by": "Ana Ruiz", "text": "Look what I found on the walk", "kind": ""}),
        msg("Yes, bring boots. Map is here", 50 * MIN, edited=True, marks=[{"from": 5, "length": 11, "kind": "bold"}, {"from": 18, "length": 3, "kind": "link", "url": "https://example.com/map"}],
            preview={"url": "https://example.com/map", "site": "Example", "title": "Paths round the old mill", "text": "Four walks from the car park, all under two hours.", "part": "p3.jpg", "width": 1200, "height": 800}),
    ], here=False, seen=now() - 3 * 60 * MIN),
    chat("-2", "Allotment", [msg("", 3 * DAY, by="Fiona Hughes", kind="note-joined"), msg("Who has the spare key?", 26 * 60 * MIN, by="Fiona Hughes"),
                             msg("", 26 * 60 * MIN - MIN, by="Tom Ellis", kind="voice", parts=[{"id": "v", "still": "", "mime": "audio/ogg", "name": "", "seconds": 14, "size": 4000}]),
                             msg("Mine, I will drop it round", 25 * 60 * MIN, True, state="sent"),
                             msg("🙌", 25 * 60 * MIN - MIN, by="Fiona Hughes", kind="sticker"),
                             msg("Saturday", 24 * 60 * MIN + 5 * MIN, by="Tom Ellis", photo="p3.jpg" if more else "", **{"from": "Hill Weather"}),
                             msg("Which day?", 24 * 60 * MIN, by="Tom Ellis", kind="poll")], "group", people=6),
    chat("-3", "Hill Weather", [msg("Clear above 600 m until four, then cloud from the west.", 5 * 60 * MIN, kind="picture",
                                    parts=[{"id": "p", "mime": "image/jpeg", "name": "", "size": 90000, "width": 1200, "height": 800}] if PICTURE else []),
                                msg("Wind easing overnight.", 2 * 60 * MIN)], "channel", people=18240,
         sponsored={"id": "900", "title": "Northgate Outdoor", "text": "Waterproofs, repaired and resold.", "button": "Open", "url": "https://example.com", "about": ""}),
    chat("777", "Telegram", [msg("Login code: 48213. Do not give this code to anyone.", 4 * DAY, sensitive=True, code="48213")], locked=True),
] if service == "telegram" else [
    chat("c:sam", "Sam Reed", [msg("", 60 * DAY, kind="picture", parts=[{"id": "0", "mime": "image/jpeg", "name": "", "size": 90000, "width": 1200, "height": 800, "gone": True}]),
                               msg("Did the files come through?", 80 * MIN, True, state="read"), msg("All of them, thank you", 70 * MIN)], numbers=["+447700900655"]),
])}
# A long one, with pictures only the phone has all the way up.
if service == "signal" and os.path.exists(os.environ.get("FAKE_ENGINE_SAY", "") + ".long"):
    chats["c:lena"] = chat("c:lena", "Lena Park", [
        msg("", (400 - i) * 8 * 60 * MIN, i % 14 == 0, kind="picture", state="read", parts=[{"id": "0", "mime": "image/jpeg", "name": "", "size": 90000, "width": 1200, "height": 800, "gone": True}])
        if i % 7 == 0 and i < 390 else msg(f"Message {i}", (400 - i) * 8 * 60 * MIN, i % 3 == 0, state="read") for i in range(400)])
if not more:
    chats.pop("5", None)
people = [{"id": "p1", "name": "Jo Carter", "number": "+447700900411"}, {"id": "p2", "name": "Fiona Hughes", "number": ""}] if service == "telegram" \
    else [{"id": "p3", "name": "Sam Reed", "number": "+447700900655"}]
state = {}


def say(name, /, **more):
    state.clear()
    state.update(state=name, online=True, **more)
    out(type="state", **state)


def described(c, whole=False):
    last = c["messages"][-1] if c["messages"] else {}
    d = {k: v for k, v in c.items() if k not in ("messages", "sponsored") or whole}
    return {**d, "time": last.get("time", 0), "last": last, **({"more": False} if whole else {})}


def tell(*ids):
    out(type="chats", chats=[described(chats[i]) for i in ids or chats], gone=[])


def ready():
    open(os.path.join(folder, "signed-in"), "w").close()
    say("ready", name="Alex Reed", number="+447700900123")
    tell()


def arrive(id, message, quiet=False):
    chats[id]["messages"].append(message)
    chats[id]["unread"] += 1
    out(type="changed", chat=id)
    tell(id)
    out(type="received", chat=id, message=message, quiet=quiet)


def listen(path):
    done = 0
    while True:
        time.sleep(0.05)
        lines = open(path).read().splitlines() if os.path.exists(path) else []
        for line in lines[done:]:
            what = json.loads(line)
            if "arrive" in what:
                arrive(what["arrive"], msg(what["text"], 0, by=what.get("by", ""), **what.get("more", {})), what.get("quiet", False))
            elif "typing" in what:
                chats[what["typing"]]["typing"] = what["who"]
                tell(what["typing"])
            elif "sign-out" in what:
                say("signed-out")
            elif "die" in what:
                os._exit(3)
            else:
                out(**what)
        done = len(lines)


def later(seconds, what):
    t = threading.Timer(seconds, what)
    t.daemon = True
    t.start()


if os.environ.get("FAKE_ENGINE_SAY"):
    threading.Thread(target=listen, args=(os.environ["FAKE_ENGINE_SAY"] + "." + service,), daemon=True).start()

for line in sys.stdin:
    ask = json.loads(line)
    op = ask["op"]
    c = chats.get(ask.get("chat", ""))
    if os.environ.get("FAKE_ENGINE_LOG"):
        with open(os.environ["FAKE_ENGINE_LOG"], "a") as f:
            f.write(service + " " + json.dumps({k: v for k, v in ask.items() if k != "key"}) + "\n")
    if op == "start":
        folder = ask["data"]
        assert len(ask["key"]) == 64
        say("starting")
        if os.environ.get("FAKE_ENGINE") == "signed-in" or os.path.exists(os.path.join(folder, "signed-in")):
            ready()
        else:
            later(0.4, lambda: say("scan", link="tg://login?token=made-up-for-the-tests" if service == "telegram" else "sgnl://linkdevice?uuid=made-up&pub_key=made-up"))
    elif op == "sign-in":
        step, value = ask["step"], ask.get("value", "")
        if step == "by-phone":
            say("phone")
        elif step == "qr":
            say("scan", link="tg://login?token=made-up-again")
        elif step == "scanned":
            ready()
        elif step == "phone":
            if value.replace(" ", "") == "+447700900123":
                say("code", number="+447700900123", length=5, by="telegram", again=True)
            else:
                say("phone", error="number")
        elif step == "code":
            say("password", hint="where we walk") if value == "12345" else say("code", number="+447700900123", length=5, by="telegram", again=True, error="code")
        elif step == "password":
            ready() if value == "lake" else say("password", hint="where we walk", error="password")
    elif op == "sign-out":
        say("signed-out")
    elif op == "history":
        # As long as a real one can take.
        time.sleep(float(os.environ.get("FAKE_ENGINE_SLOW", 0)))
        out(type="reply", n=ask["n"], **({"thread": {**described(c, True), "messages": c["messages"][-ask["count"]:], "more": len(c["messages"]) > ask["count"]}} if c else {}))
    elif op == "file":
        out(type="reply", n=ask["n"], path=more.get(ask["part"]) or PICTURE if ask["part"] == "p" or ask["part"] in more else os.environ.get("FAKE_ENGINE_VOICE", ""))
    elif op == "send" and c:
        extra = {}
        if ask.get("reply"):
            to = next(m for m in c["messages"] if m["id"] == ask["reply"])
            extra["reply"] = {k: to[k] for k in ("id", "out", "by", "text", "kind")}
        if ask.get("gif"):
            extra.update(kind="gif", parts=[GIF])
        elif ask.get("sticker"):
            extra.update(kind="sticker", parts=[{"id": "p2.jpg", "mime": "image/webp", "name": "", "size": 1}])
        elif ask.get("voice"):
            extra.update(kind="voice", parts=[{"id": "v", "mime": "audio/ogg", "name": "", "size": 1, "seconds": ask["voice"]}])
        new = [msg(ask["text"], 0, True, state="sending", **extra)]
        c["messages"] += new
        out(type="changed", chat=c["id"])
        tell(c["id"])

        def sent(c=c, new=new):
            for m in new:
                m["state"] = "failed" if "fail" in m["text"] else "sent"
            out(type="changed", chat=c["id"])
            tell(c["id"])
            if new[0]["state"] == "failed":
                out(type="failed", chat=c["id"], message=new[0])
        later(0.3, sent)
    elif op == "retry" and c:
        for m in c["messages"]:
            if m["id"] == ask["message"]:
                m["state"] = "sent"
        out(type="changed", chat=c["id"])
    elif op == "read" and c:
        if (c["unread"] > 0) == ask["on"]:
            c["unread"] = 0 if ask["on"] else 1
            tell(c["id"])
    elif op in ("pin", "mute", "archive") and c:
        c[{"pin": "pinned", "mute": "muted", "archive": "archived"}[op]] = ask["on"]
        tell(c["id"])
    elif op == "again" and c:
        part = next((p for m in c["messages"] if m["id"] == ask["message"] for p in m["parts"]), {})
        part["again"] = "asked"
        out(type="changed", chat=c["id"])

        def came(c=c, part=part):
            part.pop("again")
            part.update(id="p1.jpg", gone=False) if more else part.update(again="lost")
            out(type="changed", chat=c["id"])
        later(1.2, came)
    elif op == "can" and c:
        m = next((m for m in c["messages"] if m["id"] == ask["message"]), None)
        out(type="reply", n=ask["n"], **({"reply": True, "edit": m["out"] and not m["parts"], "delete": True, "everyone": m["out"], "reactions": ["👍", "❤️", "😂", "😮", "😢", "🔥"]} if m else {}))
    elif op == "edit" and c:
        for m in c["messages"]:
            if m["id"] == ask["message"]:
                m.update(text=ask["text"], edited=True)
        out(type="changed", chat=c["id"])
    elif op == "react" and c:
        for m in c["messages"]:
            if m["id"] == ask["message"]:
                m["reactions"] = [r for r in m.get("reactions", []) if not r["mine"]] + ([{"emoji": ask["emoji"], "count": 1, "mine": True, "own": True}] if ask["on"] else [])
        out(type="changed", chat=c["id"])
    elif op == "gifs":
        out(type="reply", n=ask["n"], gifs=[{"id": str(i), "query": "7", "part": GIF} for i in range(6)] if ask["words"] != "nothing" else [])
    elif op == "stickers":
        out(type="reply", n=ask["n"], sets=[{"title": t, "stickers": [{"id": f"s{i}", "show": f"p{i % 3 + 1}.jpg", "emoji": "🐸", "width": 512, "height": 512} for i in range(n)]} for t, n in (("", 3), ("Frogs", 14), ("Boats", 9))])
    elif op == "delete" and c:
        c["messages"] = [m for m in c["messages"] if m["id"] != ask["message"]]
        out(type="changed", chat=c["id"])
        tell(c["id"])
    elif op == "search":
        words = ask["words"].lower()
        out(type="reply", n=ask["n"], found=[{**m, "chat": c["id"], "name": c["name"], "group": c["group"]}
                                             for c in chats.values() for m in c["messages"] if words in m["text"].lower() and not m["sensitive"]])
    elif op == "contacts":
        out(type="reply", n=ask["n"], people=[{**p, "photo": "p2.jpg" if more and p["id"] == "p1" else ""} for p in people])
    elif op == "write-to":
        name = next((p["name"] for p in people if p["id"] == ask["person"]), "")
        found = next((c for c in chats.values() if c["name"] == name), None)
        if name and not found:
            found = chats[ask["person"]] = chat(ask["person"], name, [])
        out(type="reply", n=ask["n"], chat=described(found) if found else {})
