#!/usr/bin/python3
"""Texts, from a phone's conversations to the notifications and back, with the
real daemon, a fake phone (vergos-link-peer --texts) and a fake notification
server. Runs in a container of its own:

  docker run --rm --network none -v BUILD:/b:ro -v $PWD/tests:/t:ro IMAGE \\
      dbus-run-session /usr/bin/python3 /t/texts.py
"""
import json
import os
import re
import subprocess
import sys
import time

from gi.repository import Gio, GLib

B = "/b"
HOME = "/tmp/texts"
failed = []
os.makedirs(HOME + "/Downloads", exist_ok=True)
os.makedirs(HOME + "/run", mode=0o700, exist_ok=True)
os.makedirs(HOME + "/bin", exist_ok=True)
os.environ.update(HOME=HOME, XDG_RUNTIME_DIR=HOME + "/run", FAKES_LOG=HOME + "/fakes.log", LC_ALL="C.UTF-8",
                  PATH=HOME + "/bin:" + os.environ["PATH"])
open(HOME + "/fakes.log", "w").close()
with open(HOME + "/bin/vergos-messages", "w") as f:
    f.write('#!/bin/sh\necho "$@" >> %s/opened\n' % HOME)
os.chmod(HOME + "/bin/vergos-messages", 0o755)

PICTURE = b"\xff\xd8\xff" + bytes(range(256)) * 700
os.makedirs(HOME + "/phone-files", exist_ok=True)
with open(HOME + "/phone-files/part-9.jpg", "wb") as f:
    f.write(PICTURE)

MAYA = {"address": "+447700900123", "name": "Maya"}
BANK = {"address": "MyBank", "name": ""}
long_ago = [{"id": 1000 + i, "body": "old message %d" % i, "ago": 200000 - i * 60, "type": 1 + i % 2} for i in range(130)]
TEXTS = {
    "folder": HOME + "/phone-files",
    "contacts": [{"name": "Maya Rossi", "numbers": ["07700 900123"]}, {"name": "Tom", "numbers": ["07700 900555", "020 7946 0000"]}],
    "conversations": [
        {"thread": 1, "people": [MAYA], "messages": long_ago + [
            {"id": 9, "body": "", "ago": 7200, "attachments": [
                {"part_id": 9, "mime_type": "image/jpeg", "encoded_thumbnail": "AAAA", "unique_identifier": "part-9.jpg"}]},
            {"id": 10, "body": "Dinner at eight?", "ago": 3600, "read": 0}]},
        {"thread": 2, "people": [BANK], "messages": [{"id": 20, "body": "Your code is 482913", "ago": 90000, "read": 1}]},
        {"thread": 3, "people": [{"address": "+447700900777", "name": "Ali"}, {"address": "+447700900888", "name": "Beth"}],
         "messages": [{"id": 30, "body": "Train is late", "ago": 500000, "from": "+447700900888", "read": 0}]},
    ],
}
with open(HOME + "/texts.json", "w") as f:
    json.dump(TEXTS, f)

bus = Gio.bus_get_sync(Gio.BusType.SESSION)
signals = []
bus.signal_subscribe(None, "org.vergos.Link.Messages", None, None, None, 0, lambda *a: signals.append((a[4], a[5].unpack())))
counts = []
bus.signal_subscribe(None, "com.canonical.Unity.LauncherEntry", "Update", None, None, 0, lambda *a: counts.append(a[5].unpack()[1]["count"]))
codes = []
bus.signal_subscribe(None, "org.vergos.Link", "PairingCode", None, None, 0, lambda *a: codes.append(a[5].unpack()[0]))


def check(ok, what):
    print(("ok   " if ok else "FAIL ") + what, flush=True)
    if not ok:
        failed.append(what)


def pump(seconds):
    end = time.time() + seconds
    context = GLib.MainContext.default()
    while time.time() < end:
        while context.pending():
            context.iteration(False)
        time.sleep(0.02)


def until(what, seconds=8):
    end = time.time() + seconds
    while True:
        got = what()
        if got or time.time() > end:
            return got
        pump(0.1)


def call(iface, path, method, sig=None, *args, name="org.vergos.Link"):
    r = bus.call_sync(name, path, iface, method, GLib.Variant(sig, args) if sig else None, None, 0, 20000)
    return r.unpack()[0] if r.n_children() else None


def link(method, sig=None, *args):
    return call("org.vergos.Link", "/org/vergos/Link", method, sig, *args)


def texts(method, sig=None, *args):
    got = call("org.vergos.Link.Messages", "/org/vergos/Link/Messages", method, sig, *args)
    return json.loads(got) if isinstance(got, str) and got[:1] in "[{" else got


def shown():
    with open(HOME + "/fakes.log") as f:
        return [e for e in map(json.loads, f) if "title" in e]


def closed():
    with open(HOME + "/fakes.log") as f:
        return [e["closed"] for e in map(json.loads, f) if "closed" in e]


def press(nid, key):
    call("org.vergos.Test", "/org/vergos/Test", "Press", "(us)", nid, key, name="org.vergos.Test")


daemons = []


def daemon():
    daemons.append(subprocess.Popen([B + "/vergos-link", "--type", "desktop"], stdout=open(HOME + "/link.log", "a"), stderr=subprocess.STDOUT))
    until(lambda: bus.call_sync("org.freedesktop.DBus", "/", "org.freedesktop.DBus", "NameHasOwner",
                                GLib.Variant("(s)", ("org.vergos.Link",)), None, 0, -1).unpack()[0])


class Phone:
    runs = 0

    def __init__(self, *more):
        Phone.runs += 1
        self.log = HOME + "/phone-%d.log" % Phone.runs
        # Reading its script from here would hold up everything it does.
        with open(HOME + "/idle", "w") as f:
            f.write("wait 9999\n")
        self.p = subprocess.Popen([B + "/vergos-link-peer", "--dir", HOME + "/phone", "--texts", HOME + "/texts.json", *more, "run", HOME + "/idle"],
                                  stdout=open(self.log, "w"), stderr=subprocess.STDOUT)
        self.connected = until(lambda: "connected to" in self.said())

    def said(self):
        return open(self.log).read()

    def stop(self):
        self.p.kill()
        self.p.wait()
        until(lambda: not any(p["connected"] for p in texts("Phones")))


def script(lines, *more):
    """A run of the phone that sends these packets and leaves."""
    path = HOME + "/script"
    with open(path, "w") as f:
        f.write("wait 0.7\n" + "\n".join(lines) + "\nwait 2\nquit\n")
    Phone.runs += 1
    log = HOME + "/phone-%d.log" % Phone.runs
    p = subprocess.Popen([B + "/vergos-link-peer", "--dir", HOME + "/phone", "--texts", HOME + "/texts.json", *more, "run", path],
                         stdout=open(log, "w"), stderr=subprocess.STDOUT)
    return p, log


def live(body, person, ago=0, **extra):
    return "send kdeconnect.sms.messages " + json.dumps({"messages": [
        {"body": body, "date": int((time.time() - ago) * 1000), "type": 1, "read": False, "addresses": [person], **extra}]})


subprocess.Popen(["/usr/bin/python3", "/t/fakes.py"], stderr=subprocess.DEVNULL)
until(lambda: bus.call_sync("org.freedesktop.DBus", "/", "org.freedesktop.DBus", "NameHasOwner",
                            GLib.Variant("(s)", ("org.vergos.Test",)), None, 0, -1).unpack()[0])
daemon()
link("Pair", "(s)", "usb")
peer = subprocess.Popen([B + "/vergos-link-peer", "--dir", HOME + "/phone", "pair", "127.0.0.1"], stdout=subprocess.DEVNULL)
until(lambda: codes)
link("ConfirmPairing", "(sb)", codes[-1], True)
peer.wait(10)
phones = until(lambda: texts("Phones"))
check(len(phones) == 1, "a phone is linked")
DEV = phones[0]["id"]
link("SetFeature", "(ssb)", DEV, "sms", True)

print("-- reading the phone's conversations")
phone = Phone()
check(phone.connected, "the phone connects")
until(lambda: len(texts("Conversations")) == 3)
pump(1.5)
conversations = {c["name"]: c for c in texts("Conversations")}
check(set(conversations) == {"Maya Rossi", "MyBank", "Ali, Beth"}, "its conversations are here, by the names in its contacts")
check([c["name"] for c in texts("Conversations")][0] == "Maya Rossi", "newest first")
maya = conversations["Maya Rossi"]["id"]
bank = conversations["MyBank"]["id"]
group = conversations["Ali, Beth"]
check(conversations["Maya Rossi"]["unread"] == 1 and group["unread"] == 0, "today's unread one counts, an old one does not")
check(group["group"] and group["last"]["by"] == "Beth", "a group says who wrote")
check(not shown(), "nothing from before pops up")
thread = texts("Thread", "(sxi)", maya, 0, 50)
check(len(thread["messages"]) == 50 and thread["messages"][-1]["text"] == "Dinner at eight?" and thread["more"], "the newest 50 are read ahead")
first = thread["messages"][0]["time"]
texts("Thread", "(sxi)", maya, first, 100)
check(until(lambda: len(texts("Thread", "(sxi)", maya, first, 200)["messages"]) == 82), "older ones come from the phone when asked for")
check(until(lambda: not texts("Thread", "(sxi)", maya, first, 200)["more"]), "and it knows when there are no more")
check(len(texts("Search", "(s)", "MESSAGE 12")) == 11, "search finds words in any case")
check(texts("Search", "(s)", "482913") == [], "a sign-in code is not found by searching")
check(len(texts("Contacts")) == 2, "the contacts are here for a new message")
picture = [m for m in thread["messages"] if m["parts"]][0]
got = bytes(texts("Attachment", "(sss)", maya, picture["id"], picture["parts"][0]["id"]))
check(got == PICTURE, "a picture comes whole")

print("-- sending")
sent = texts("Send", "(ssas)", maya, "Yes! See you there", [])
state = lambda conversation, message: [m["state"] for m in texts("Thread", "(sxi)", conversation, 0, 50)["messages"] if m["id"] == message][0]
check(state(maya, sent) == "sending", "a message is on its way")
check(until(lambda: state(maya, sent) == "sent"), "and says when the phone has sent it")
with open(HOME + "/pic.png", "wb") as f:
    f.write(PICTURE)
withPicture = texts("Send", "(ssas)", maya, "", [HOME + "/pic.png"])
check(until(lambda: state(maya, withPicture) == "sent") and "vergos.sms.file" in phone.said() and "payload %d bytes" % len(PICTURE) in phone.said(),
      "a picture goes with its bytes")
unlucky = texts("StartConversation", "(sss)", DEV, "07700 900013", "")
bad = texts("Send", "(ssas)", unlucky, "Hello?", [])
check(until(lambda: state(unlucky, bad) == "failed"), "one that did not go says so")
note = until(lambda: [n for n in shown() if "not sent" in n["title"]])
check(note and "retry" in note[0]["actions"], "with a notification to try again")
texts("Retry", "(ss)", unlucky, bad)
check(state(unlucky, bad) == "sending", "trying again sends it again")
until(lambda: state(unlucky, bad) == "failed")
check(phone.said().count('"id":"%s"' % bad) == 2, "under the same id, so the phone can tell")
texts("MarkRead", "(sb)", maya, True)
check(texts("Conversations")[0]["unread"] == 0 and until(lambda: "vergos.sms.read" in phone.said()), "read here is read on the phone")

print("-- with the phone away")
phone.stop()
waiting = texts("Send", "(ssas)", maya, "On my way", [])
check(state(maya, waiting) == "waiting", "a message waits for the phone")
check(len(texts("Search", "(s)", "dinner")) == 1, "conversations can still be searched")
pump(1)
raw = b"".join(open(os.path.join(d, n), "rb").read() for d, _, names in os.walk(HOME + "/.local/share/vergos-link/messages") for n in names)
check(raw and b"Dinner" not in raw and b"7700900123" not in raw and b"482913" not in raw, "nothing on the disk can be read")
daemons[-1].terminate()
daemons[-1].wait()
daemon()
check(state(maya, waiting) == "waiting" and len(texts("Conversations")) == 4, "it is all still here after a restart")
code = texts("Thread", "(sxi)", bank, 0, 50)["messages"][0]
check(code["sensitive"] and code["text"] == "" and code["code"] == "", "but the code's words were not kept")
phone = Phone()
check(until(lambda: state(maya, waiting) == "sent"), "the phone comes back and it goes")
check(until(lambda: texts("Thread", "(sxi)", bank, 0, 50)["messages"][0]["code"] == "482913"), "and brings the code's words again")
phone.stop()

print("-- new messages")
before = len(shown())
p, log = script([live("Are you up?", MAYA)])
until(lambda: len(shown()) > before)
new = shown()[before:]
check(len(new) == 1 and new[0]["title"] == "Maya Rossi" and new[0]["body"] == "Are you up?" and new[0]["app"] == "Messages"
      and new[0]["hints"]["desktop-entry"] == "org.vergos.messages", "a new text pops up once, from Messages")
check(texts("Conversations")[0]["unread"] == 1 and counts[-1] == 1, "and counts on the taskbar")
press(new[0]["id"], "default")
check(until(lambda: os.path.exists(HOME + "/opened") and maya in open(HOME + "/opened").read()), "clicking it opens that conversation")
p.wait()
before = len(shown())
p, log = script([live("Still there?", MAYA)])
until(lambda: len(shown()) > before)
call("org.vergos.Test", "/org/vergos/Test", "Reply", "(us)", shown()[-1]["id"], "Yes", name="org.vergos.Test")
check(until(lambda: '"messageBody":"Yes"' in open(log).read()), "an answer in the notification reaches the phone")
check(texts("Conversations")[0]["unread"] == 0, "and marks it read")
p.wait()
before = len(shown())
p, log = script([live("Your code is 771204", BANK, sensitive=True)])
until(lambda: len(shown()) > before)
hidden = shown()[-1]
check("771204" not in json.dumps(hidden) and "copy" in hidden["actions"], "a sign-in code is hidden, with Copy code")
press(hidden["id"], "copy")
pump(0.4)
check(call("org.vergos.Test", "/org/vergos/Test", "Paste", name="org.vergos.Test") == "771204", "which copies just the code")
p.wait()
texts("SetSetting", "(ss)", "show", "name")
before = len(shown())
p, log = script([live("A secret", MAYA)])
until(lambda: len(shown()) > before)
check("secret" not in json.dumps(shown()[-1]) and shown()[-1]["title"] == "Maya Rossi", "name only shows no words")
p.wait()
texts("SetSetting", "(ss)", "show", "all")
texts("SetOpen", "(s)", maya)
before = len(shown())
p, log = script([live("On screen", MAYA)])
until(lambda: texts("Conversations")[0]["last"]["text"] == "On screen")
pump(0.5)
check(len(shown()) == before, "the conversation on screen gets no pop-up")
texts("SetOpen", "(s)", "")
p.wait()
texts("SetMuted", "(sb)", maya, True)
p, log = script([live("Quiet", MAYA)])
until(lambda: texts("Conversations")[0]["last"]["text"] == "Quiet")
pump(0.5)
check(len(shown()) == before, "nor does a muted one")
p.wait()

print("-- an older app on the phone")
texts("SetMuted", "(sb)", maya, False)
phone = Phone("--old-texts")
pump(3.5)
old = texts("Send", "(ssas)", maya, "To the old app", [])
check(state(maya, old) == "passed", "it is handed over, not called sent")
refused = texts("Send", "(ssas)", maya, "", [HOME + "/pic.png"])
check(state(maya, refused) == "failed", "a picture says the phone's app is too old")
phone.stop()

print("-- deleting, and keeping nothing")
last = texts("Thread", "(sxi)", maya, 0, 50)["messages"][-3]
texts("DeleteMessage", "(ss)", maya, last["id"])
check(last["id"] not in [m["id"] for m in texts("Thread", "(sxi)", maya, 0, 50)["messages"]], "a message can be deleted here")
texts("DeleteConversation", "(s)", maya)
phone = Phone()
pump(3)
check(maya not in [c["id"] for c in texts("Conversations")], "a deleted conversation does not come back with the phone")
texts("SetSetting", "(ss)", "keep", "false")
pump(1)
check(not [n for _, _, names in os.walk(HOME + "/.local/share/vergos-link/messages") for n in names if n.startswith("t-") and "waiting" in n]
      and len(texts("Conversations")) >= 2, "without a copy it still shows them while linked")
kept = [n for _, _, names in os.walk(HOME + "/.local/share/vergos-link/messages") for n in names]
check(len(kept) <= 2, "and next to nothing is on the disk (%s)" % kept)
link("Unpair", "(s)", DEV)
pump(1)
check(texts("Conversations") == [] and not os.path.exists(HOME + "/.local/share/vergos-link/messages/" + DEV), "unlinking takes everything with it")

print("%d failed" % len(failed))
for p in daemons:
    p.terminate()
sys.exit(bool(failed))
