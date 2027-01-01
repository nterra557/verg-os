#!/usr/bin/python3
"""The service itself, on a bus of its own.

    service-test.py SERVICE DATA_DIR
"""
import json
import os
import subprocess
import sys
import time
import unittest

import gi
gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib  # noqa: E402

NAME, PATH = "org.vergos.Search1", "/org/vergos/Search1"
SERVICE, DATA = sys.argv.pop(1), sys.argv.pop(1)


class Search(unittest.TestCase):
    idle = 60

    def setUp(self):
        self.daemon = subprocess.Popen(["dbus-daemon", "--session", "--nofork", "--print-address"], stdout=subprocess.PIPE, text=True)
        self.address = self.daemon.stdout.readline().strip()
        self.bus = self.connect()
        self.service = subprocess.Popen([SERVICE], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=dict(
            os.environ, DBUS_SESSION_BUS_ADDRESS=self.address, VERGOS_SEARCH_DATA=DATA, VERGOS_SEARCH_IDLE=str(self.idle)))
        for _ in range(500):
            if self.owned():
                return
            time.sleep(0.01)
        self.fail("not on the bus")

    def tearDown(self):
        for process in (self.service, self.daemon):
            process.terminate()
            process.wait()
            process.stdout.close()

    def connect(self):
        return Gio.DBusConnection.new_for_address_sync(
            self.address, Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)

    def owned(self):
        return self.bus.call_sync("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "NameHasOwner",
                                  GLib.Variant("(s)", (NAME,)), None, 0, 5000, None).unpack()[0]

    def call(self, method, *args, bus=None, form=None):
        reply = (bus or self.bus).call_sync(NAME, PATH, NAME, method, GLib.Variant(form, args) if form else None, None, 0, 20000, None)
        return json.loads(reply.unpack()[0]) if reply.unpack() else None

    def find(self, question, language="en", missing=(), limit=6, bus=None):
        return self.call("Find", question, language, list(missing), limit, form="(ssasi)", bus=bus)

    def test_shape(self):
        answer = self.find("night light")
        self.assertIn(answer["level"], ("sure", "maybe"))
        self.assertLessEqual(len(answer["results"]), 6)
        for one in answer["results"]:
            self.assertEqual(set(one), {"id", "kind", "title", "where", "page", "pageTitle", "app", "article", "anchor", "steps", "cut", "show", "score"})
        titles = [r["title"].lower() for r in answer["results"]]
        self.assertEqual(len(titles), len(set(titles)))
        self.assertEqual(answer["results"][0]["page"], "nightlight")

    def test_missing_pages(self):
        for one in self.find("night light", missing=["nightlight"], limit=50)["results"]:
            self.assertNotEqual(one["page"], "nightlight")

    def test_nothing_asked(self):
        self.assertEqual(self.find("  "), {"level": "none", "results": []})

    def test_other_languages(self):
        for language, question in (("de_DE", "Papierkorb leeren"), ("ja", "ごみ箱"), ("ko_KR", "휴지통"), ("zh_CN", "回收站"), ("ru", "корзина")):
            answer = self.find(question, language)
            self.assertEqual(answer["level"], "maybe", question)
            self.assertTrue(any(r["article"] == "using/files" for r in answer["results"][:3]), question)
        self.assertNotEqual(self.find("night light", "xx")["level"], "sure")

    def test_topic(self):
        self.assertEqual(self.call("Topic", "page:power", "en", form="(ss)")["page"], "power")
        german = self.call("Topic", "apps/the-store#find-an-app", "de", form="(ss)")
        self.assertNotEqual(german["title"], "Find an app")
        # Not translated, so in English.
        self.assertEqual(self.call("Topic", "using/displays#night-light", "de", form="(ss)")["title"], "Night light")
        with self.assertRaises(GLib.Error):
            self.call("Topic", "using/nothing", "en", form="(ss)")

    def test_word_still_being_typed(self):
        for typed, wanted in (("wifi keep dro", "wi-fi-that-keeps-dropping"), ("can i run andr", "run-android-apps"), ("my screen is too yel", "night")):
            answer = self.find(typed)
            self.assertNotEqual(answer["level"], "none", typed)
            self.assertTrue(any(wanted in r["id"] for r in answer["results"][:3]), (typed, [r["id"] for r in answer["results"]]))

    def test_newer_takes_the_place_of_older(self):
        self.call("Warm")
        self.find("warm")
        typed = "how do i make everything on the screen a bit bigger"
        replies, loop = {}, GLib.MainLoop()

        def done(n):
            def finish(bus, result):
                try:
                    replies[n] = json.loads(bus.call_finish(result).unpack()[0])
                except GLib.Error as error:
                    replies[n] = Gio.DBusError.get_remote_error(error)
                if len(replies) == len(typed):
                    loop.quit()
            return finish
        for n in range(len(typed)):
            self.bus.call(NAME, PATH, NAME, "Find", GLib.Variant("(ssasi)", (typed[:n + 1], "en", [], 6)), None, 0, 20000, None, done(n))
        GLib.timeout_add_seconds(20, loop.quit)
        loop.run()
        self.assertIsInstance(replies[len(typed) - 1], dict)
        self.assertGreater(sum(r == "org.vergos.Search1.Error.Superseded" for r in replies.values()), len(typed) // 2)

    def test_callers_do_not_disturb_each_other(self):
        other, replies, loop = self.connect(), [], GLib.MainLoop()

        def finish(bus, result):
            replies.append(bus.call_finish(result))
            if len(replies) == 2:
                loop.quit()
        for bus in (self.bus, other):
            bus.call(NAME, PATH, NAME, "Find", GLib.Variant("(ssasi)", ("sound", "en", [], 6)), None, 0, 20000, None, finish)
        GLib.timeout_add_seconds(20, loop.quit)
        loop.run()
        self.assertEqual(len(replies), 2)

    def test_says_nothing(self):
        self.find("a very private question")
        self.find("x" * 100000)
        self.service.terminate()
        self.assertEqual(self.service.stdout.read(), b"")


class Idle(Search):
    idle = 1

    def test_leaves(self):
        self.find("sound")
        self.assertEqual(self.service.wait(10), 0)


for name in [n for n in dir(Search) if n.startswith("test_")]:
    setattr(Idle, name, None)

if __name__ == "__main__":
    unittest.main()
