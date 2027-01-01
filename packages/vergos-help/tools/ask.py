#!/usr/bin/python3
"""Asks the real search service a list of questions and marks the answers.

    ask.py QUESTIONS.json [--service vergos-search --data SHARE_DIR]
           [--language en] [--missing PAGE,PAGE] [--top 3] [--quiet]

QUESTIONS.json is [{"ask": "...", "accept": ["fragment of a topic id", ...]}].
An answer is right when any fragment is in its id.

With --service it starts that program, answering from SHARE_DIR, on a bus of
its own, so nothing on this PC is touched and close misses keep their scores.
Without it, it asks the installed service.
"""
import argparse
import json
import os
import statistics
import subprocess
import sys
import time

import gi
gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib  # noqa: E402

NAME, PATH = "org.vergos.Search1", "/org/vergos/Search1"


def private_bus():
    daemon = subprocess.Popen(["dbus-daemon", "--session", "--nofork", "--print-address"],
                              stdout=subprocess.PIPE, text=True)
    return daemon, daemon.stdout.readline().strip()


def call(bus, method, args, reply):
    return bus.call_sync(NAME, PATH, NAME, method, args, GLib.VariantType(reply) if reply else None,
                         Gio.DBusCallFlags.NONE, 60000, None)


def memory(pid):
    lines = dict(line.split(":", 1) for line in open("/proc/%d/status" % pid) if ":" in line)
    return {k: int(lines[k].split()[0]) / 1024 for k in ("VmRSS", "RssAnon", "VmHWM")}


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("questions")
    p.add_argument("--service")
    p.add_argument("--data")
    p.add_argument("--language", default="en")
    p.add_argument("--missing", default="")
    p.add_argument("--top", type=int, default=3)
    p.add_argument("--quiet", action="store_true", help="only the totals")
    args = p.parse_args()
    questions = json.load(open(args.questions, encoding="utf-8"))
    missing = [m for m in args.missing.split(",") if m]

    started = []
    try:
        if args.service:
            daemon, address = private_bus()
            started.append(daemon)
            bus = Gio.DBusConnection.new_for_address_sync(
                address, Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)
            env = dict(os.environ, DBUS_SESSION_BUS_ADDRESS=address, VERGOS_SEARCH_KEEP_ALL="1")
            if args.data:
                env["VERGOS_SEARCH_DATA"] = os.path.abspath(args.data)
            begun = time.perf_counter()
            service = subprocess.Popen([args.service], env=env)
            started.insert(0, service)
            while not bus.call_sync("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "NameHasOwner",
                                    GLib.Variant("(s)", (NAME,)), None, Gio.DBusCallFlags.NONE, 5000, None).unpack()[0]:
                if service.poll() is not None or time.perf_counter() - begun > 30:
                    raise SystemExit("the service didn't start")
                time.sleep(0.001)
            on_bus = time.perf_counter()
        else:
            bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
            begun = on_bus = time.perf_counter()

        def ask(text):
            at = time.perf_counter()
            reply = call(bus, "Find", GLib.Variant("(ssasi)", (text, args.language, missing, max(args.top, 6))), "(s)")
            return json.loads(reply.unpack()[0]), (time.perf_counter() - at) * 1000

        # Not one of the questions, and not counted in their times.
        ask("hello")
        ready = time.perf_counter()

        first = near = 0
        times, levels = [], {}
        for q in questions:
            answer, took = ask(q["ask"])
            times.append(took)
            levels[answer["level"]] = levels.get(answer["level"], 0) + 1
            ids = [r["id"] for r in answer["results"]]
            places = [n for n, i in enumerate(ids) if any(a in i for a in q["accept"])]
            place = places[0] if places else None
            first += place == 0
            near += place is not None and place < args.top
            if place != 0 and not args.quiet:
                print("\n%s  \"%s\"  (%s)" % ("top %d" % args.top if place is not None and place < args.top else "MISS ",
                                              q["ask"], answer["level"]))
                print("      wanted %s%s" % (", ".join(q["accept"]), ", came %d" % (place + 1) if place is not None else ""))
                for r in answer["results"][:args.top]:
                    print("      %.3f  %s  (%s)" % (r["score"], r["id"], r["title"]))

        n = len(questions)
        print("\n%d questions: %d right first time (%d%%), %d in the top %d (%d%%)"
              % (n, first, 100 * first // max(n, 1), near, args.top, 100 * near // max(n, 1)))
        print("levels: " + ", ".join("%s %d" % (k, levels[k]) for k in ("sure", "maybe", "none") if k in levels))
        if times:
            print("time per question: median %.1f ms, worst %.1f ms" % (statistics.median(times), max(times)))
        print("cold start: on the bus after %.0f ms, first answer after %.0f ms"
              % ((on_bus - begun) * 1000, (ready - begun) * 1000))
        if args.service:
            m = memory(service.pid)
            print("memory: %.0f MB resident, %.0f MB of it the program's own, %.0f MB at the most"
                  % (m["VmRSS"], m["RssAnon"], m["VmHWM"]))
    finally:
        for process in started:
            process.terminate()
            process.wait()


if __name__ == "__main__":
    sys.exit(main())
