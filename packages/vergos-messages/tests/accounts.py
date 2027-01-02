#!/usr/bin/python3
"""The messengers' service against a made-up engine (engine.py), on a session
bus of its own with a made-up notification server.

accounts.py SERVICE [LINK]   the built vergos-messages-accounts, and
                             vergos-link to test the two together
"""
import atexit, json, os, stat, subprocess, sys, tempfile, time
from gi.repository import Gio, GLib

here = os.path.dirname(os.path.abspath(__file__))
work = tempfile.mkdtemp()
env = {**os.environ, "HOME": work, "XDG_DATA_HOME": work + "/data", "XDG_CONFIG_HOME": work + "/config", "QT_FORCE_STDERR_LOGGING": "1",
       "VERGOS_MESSAGES_ENGINES": work + "/engines", "FAKE_ENGINE_SAY": work + "/say", "FAKE_ENGINE_LOG": work + "/asked", "FAKE_ENGINE_VOICE": work + "/v.ogg"}
open(work + "/v.ogg", "w").write("voice message")
os.makedirs(work + "/engines")
for service in ("telegram", "signal"):
    os.symlink(here + "/engine.py", f"{work}/engines/{service}")
bus = Gio.bus_get_sync(Gio.BusType.SESSION)
failed = 0


def ok(what, good, got=None):
    global failed
    failed += not good
    print(("ok   " if good else "FAIL ") + what + ("" if good else f"   {got}"), flush=True)


def pump(until, seconds=8):
    end = time.time() + seconds
    while time.time() < end:
        while GLib.MainContext.default().iteration(False):
            pass
        got = until()
        if got:
            return got
        time.sleep(0.01)
    return until()


def call(method, signature=None, *args, name="org.vergos.Messages.Accounts", path="/org/vergos/Messages/Accounts"):
    interface = "org.vergos.Link.Messages" if name == "org.vergos.Link" else name
    got = bus.call_sync(name, path, interface, method, GLib.Variant(signature, args) if signature else None, None, 0, 15000).unpack()
    got = got[0] if got else None
    return json.loads(got) if isinstance(got, str) and got[:1] in ("[", "{") else got


notes, closed, signals = {}, [], []
XML = """<node><interface name="org.freedesktop.Notifications">
<method name="Notify"><arg type="s" direction="in"/><arg type="u" direction="in"/><arg type="s" direction="in"/><arg type="s" direction="in"/><arg type="s" direction="in"/>
<arg type="as" direction="in"/><arg type="a{sv}" direction="in"/><arg type="i" direction="in"/><arg type="u" direction="out"/></method>
<method name="CloseNotification"><arg type="u" direction="in"/></method>
<signal name="ActionInvoked"><arg type="u"/><arg type="s"/></signal><signal name="NotificationReplied"><arg type="u"/><arg type="s"/></signal></interface></node>"""


def served(connection, sender, path, interface, method, parameters, invocation):
    a = parameters.unpack()
    if method == "Notify":
        number = a[1] or len(notes) + 1
        notes[number] = {"title": a[3], "body": a[4], "actions": a[5][::2], "hints": a[6]}
        invocation.return_value(GLib.Variant("(u)", (number,)))
    else:
        closed.append(a[0])
        invocation.return_value(None)


Gio.bus_own_name_on_connection(bus, "org.freedesktop.Notifications", 0, None, None)
bus.register_object("/org/freedesktop/Notifications", Gio.DBusNodeInfo.new_for_xml(XML).interfaces[0], served, None, None)
bus.signal_subscribe(None, "org.vergos.Messages.Accounts", None, None, None, 0, lambda *a: signals.append((a[4], a[5].unpack())))
counts = []
bus.signal_subscribe(None, "com.canonical.Unity.LauncherEntry", "Update", None, None, 0, lambda *a: counts.append(a[5].unpack()[1]["count"]))


def owned(name):
    return bus.call_sync("org.freedesktop.DBus", "/", "org.freedesktop.DBus", "NameHasOwner", GLib.Variant("(s)", (name,)), None, 0, -1).unpack()[0]


def press(number, signal, what):
    bus.emit_signal(None, "/org/freedesktop/Notifications", "org.freedesktop.Notifications", signal, GLib.Variant("(us)", (number, what)))


def say(service="telegram", **what):
    with open(f"{work}/say.{service}", "a") as f:
        f.write(json.dumps(what) + "\n")


def state(service="telegram"):
    return next(s for s in call("Services") if s["id"] == service)


def asked(op):
    lines = open(work + "/asked").read().splitlines() if os.path.exists(work + "/asked") else []
    return [json.loads(l.split(" ", 1)[1]) for l in lines if f'"op": "{op}"' in l]


def begin():
    process = subprocess.Popen([sys.argv[1]], env=env)
    # Or a test that falls over leaves it holding the output open.
    atexit.register(process.kill)
    pump(lambda: owned("org.vergos.Messages.Accounts"))
    return process


link = None
if len(sys.argv) > 2:
    link = subprocess.Popen([sys.argv[2], "--type", "desktop"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    atexit.register(link.kill)
    pump(lambda: owned("org.vergos.Link"))
hub = begin()

s = state()
ok("installed and not connected", s["installed"] and not s["connected"] and "state" not in s, s)
ok("nothing to show", call("Conversations") == [])
call("Connect", "(s)", "telegram")
ok("a code to scan", pump(lambda: state().get("state") == "scan") and state()["link"].startswith("tg://"), state())
call("SignIn", "(sss)", "telegram", "cancel", "")
ok("cancelled, it is forgotten", "state" not in state() and not os.path.exists(work + "/data/vergos-messages/telegram"), state())
call("Connect", "(s)", "telegram")
pump(lambda: state().get("state") == "scan")
call("SignIn", "(sss)", "telegram", "by-phone", "")
pump(lambda: state()["state"] == "phone")
call("SignIn", "(sss)", "telegram", "phone", "12")
ok("a wrong number is said", pump(lambda: state().get("error") == "number"), state())
call("SignIn", "(sss)", "telegram", "phone", "+447700900123")
ok("then the code", pump(lambda: state()["state"] == "code") and state()["length"] == 5, state())
call("SignIn", "(sss)", "telegram", "code", "11111")
ok("a wrong code is said", pump(lambda: state().get("error") == "code"), state())
call("SignIn", "(sss)", "telegram", "code", "12345")
ok("then the password", pump(lambda: state()["state"] == "password") and state()["hint"] == "where we walk", state())
call("SignIn", "(sss)", "telegram", "password", "lake")
ok("signed in", pump(lambda: state()["connected"]), state())
chats = pump(lambda: len(call("Conversations")) == 4 and call("Conversations"))
ok("its conversations, newest first", [c["name"] for c in chats][:2] == ["Jo Carter", "Hill Weather"], chats)
ok("each says whose it is", all(c["service"] == "telegram" and c["id"].startswith("telegram:") for c in chats))
ok("nothing popped up for what was there", not notes, notes)
key = work + "/data/vergos-messages/telegram/key"
ok("only this person reads the key", stat.S_IMODE(os.stat(key).st_mode) == 0o600 and stat.S_IMODE(os.stat(os.path.dirname(key)).st_mode) == 0o700)
if link:
    ok("one number on the taskbar", pump(lambda: counts and counts[-1] == 1), counts)

thread = call("Thread", "(sxi)", "telegram:1", 0, 50)
ok("a conversation's messages", len(thread["messages"]) == 3 and thread["messages"][1]["state"] == "read" and thread["service"] == "telegram", thread)
call("Send", "(ssas)", "telegram:1", "See you there", [])
ok("sent", pump(lambda: call("Thread", "(sxi)", "telegram:1", 0, 50)["messages"][-1]["state"] == "sent"))
ok("found", [h["conversation"] for h in call("Search", "(s)", "spare key")] == ["telegram:-2"])
ok("a code is not found", call("Search", "(s)", "48213") == [])
ok("the people", {p["service"] for p in call("Contacts")} == {"telegram"})
ok("a person's conversation", call("StartConversation", "(sss)", "telegram", "p1", "") == "telegram:1")
ok("a new one", call("StartConversation", "(sss)", "telegram", "p2", "") == "telegram:p2" and any(c["id"] == "telegram:p2" for c in call("Conversations")))
call("SendMore", "(ss)", "telegram:1", json.dumps({"text": "Platform two", "files": [], "reply": "101"}))
ok("an answer to a message", pump(lambda: call("Thread", "(sxi)", "telegram:1", 0, 50)["messages"][-1].get("reply", {}).get("text") == "Are you getting the early one?"))
last = call("Thread", "(sxi)", "telegram:1", 0, 50)["messages"][-1]["id"]
may = call("Can", "(ss)", "telegram:1", last)
ok("what may be done with it", may["edit"] and may["everyone"] and len(may["reactions"]) == 6 and "n" not in may, may)
call("Edit", "(sss)", "telegram:1", last, "Platform three")
call("React", "(sssb)", "telegram:1", last, "👍", True)
one = pump(lambda: next((m for m in call("Thread", "(sxi)", "telegram:1", 0, 50)["messages"] if m["id"] == last and m.get("edited") and m.get("reactions")), None))
ok("changed, with a reaction", one and one["text"] == "Platform three" and one["reactions"][0]["emoji"] == "👍", one)
call("Typing", "(ss)", "telegram:1", "voice")
ok("writing is passed on", pump(lambda: asked("typing")) and asked("typing")[-1]["voice"] is True, asked("typing"))
call("DeleteForEveryone", "(ss)", "telegram:1", last)
ok("taken back", pump(lambda: asked("delete")) and asked("delete")[-1]["everyone"] is True and all(m["id"] != last for m in call("Thread", "(sxi)", "telegram:1", 0, 50)["messages"]))
ok("GIFs and stickers", len(call("Gifs", "(ss)", "telegram:1", "rain")["gifs"]) == 6 and len(call("Stickers", "(s)", "telegram")["sets"]) == 3 and call("Stickers", "(s)", "nobody") == {})
got, fds = bus.call_with_unix_fd_list_sync("org.vergos.Messages.Accounts", "/org/vergos/Messages/Accounts", "org.vergos.Messages.Accounts", "File", GLib.Variant("(sss)", ("telegram:-2", "-", "v")), None, 0, 9000, None, None)
ok("a file as itself", os.read(fds.get(got.unpack()[0]), 5) == b"voice")
try:
    call("File", "(sss)", "nobody:1", "-", "v")
    ok("none of nobody's", False)
except GLib.Error:
    ok("none of nobody's", True)
call("SetArchived", "(sb)", "telegram:-2", True)
ok("archived", pump(lambda: next(c for c in call("Conversations") if c["id"] == "telegram:-2").get("archived") is True))
call("SetArchived", "(sb)", "telegram:-2", False)
ok("and back", pump(lambda: next(c for c in call("Conversations") if c["id"] == "telegram:-2").get("archived") is False))
call("FetchAgain", "(ss)", "telegram:1", "101")
ok("the phone is asked for a file", pump(lambda: asked("again")) and asked("again")[-1]["message"] == "101", asked("again"))
call("SetDraft", "(ss)", "telegram:1", "half a")
ok("a draft", pump(lambda: next(c for c in call("Conversations") if c["id"] == "telegram:1")["draft"] == "half a"))

say(arrive="1", text="On <b>my</b> way")
ok("a pop-up", pump(lambda: len(notes) == 1) and notes[1]["title"] == "Jo Carter" and notes[1]["body"] == "On &lt;b&gt;my&lt;/b&gt; way" and "inline-reply" in notes[1]["actions"]
   and notes[1]["hints"]["x-kde-origin-name"] == "Telegram", notes)
press(1, "NotificationReplied", "Good")
ok("answered from it", pump(lambda: any(m["text"] == "Good" for m in call("Thread", "(sxi)", "telegram:1", 0, 50)["messages"])))
ok("which reads it", pump(lambda: 1 in closed), closed)
say(arrive="-2", text="Tuesday", by="Tom Ellis")
ok("who in a group", pump(lambda: len(notes) == 2) and notes[2]["body"] == "Tom Ellis: Tuesday", notes)
say(arrive="-3", text="Fog", quiet=True)
say(arrive="777", text="Login code: 55120", more={"sensitive": True, "code": "55120"})
pump(lambda: len(notes) >= 3)
ok("a muted one is quiet, a code hidden", len(notes) == 3 and "55120" not in notes[3]["body"] and "copy" in notes[3]["actions"] and "inline-reply" not in notes[3]["actions"], notes)
press(3, "ActionInvoked", "show")
ok("until asked", pump(lambda: "55120" in notes[3]["body"]), notes)
call("SetOpen", "(s)", "telegram:1")
say(arrive="1", text="At the gate")
pump(lambda: any(s[0] == "Received" and s[1][0] == "telegram:1" for s in signals[-6:]), 2)
ok("none for the one being read", len(notes) == 3, notes)
call("SetOpen", "(s)", "")
call("Send", "(ssas)", "telegram:1", "this will fail", [])
ok("one that failed says so", pump(lambda: len(notes) == 4) and "retry" in notes[4]["actions"], notes)
press(4, "ActionInvoked", "retry")
ok("and is tried again", pump(lambda: len(asked("retry")) == 1))

say(die=1)
ok("an engine that falls over starts again", pump(lambda: state()["state"] != "ready", 3) and pump(lambda: state()["state"] == "ready", 6), state())
hub.terminate()
hub.wait(8)
ok("nothing is left running", subprocess.run(["pgrep", "-f", work + "/engines"], capture_output=True).returncode == 1)
os.remove(work + "/say.telegram")
if link:
    ok("the taskbar forgets them", pump(lambda: counts[-1] == 0), counts)
hub = begin()
ok("still signed in after a restart", pump(lambda: state().get("state") == "ready"), state())
call("Connect", "(s)", "signal")
pump(lambda: state("signal").get("state") == "scan")
call("SignIn", "(sss)", "signal", "scanned", "")
ok("two at once", pump(lambda: {c["service"] for c in call("Conversations")} == {"telegram", "signal"}))
ok("searched together", {h["service"] for h in call("Search", "(s)", "the")} == {"telegram", "signal"})
call("Disconnect", "(s)", "telegram")
ok("disconnected, its chats and files are gone", pump(lambda: {c["service"] for c in call("Conversations")} == {"signal"}) and not os.path.exists(work + "/data/vergos-messages/telegram"))
say("signal", **{"sign-out": 1})
ok("signed out from the phone", pump(lambda: not state("signal")["connected"]) and call("Conversations") == [], state("signal"))
hub.terminate()
hub.wait(8)
if link:
    link.terminate()
print(f"{failed} failed")
sys.exit(failed > 0)
