#!/usr/bin/env python3
"""Stands in for the search service (org.vergos.Search1) in tests.

    search_standin.py ANSWERS.json [LOG]

ANSWERS.json maps a question to what Find returns, with "*" for any other
one; a "wait" in it holds that answer back for so many milliseconds. What was
asked is written to LOG as JSON lines, for the test to read.
"""
import json
import sys

from gi.repository import Gio, GLib

XML = """<node><interface name="org.vergos.Search1">
<method name="Find"><arg type="s" direction="in"/><arg type="s" direction="in"/><arg type="as" direction="in"/><arg type="i" direction="in"/><arg type="s" direction="out"/></method>
<method name="Topic"><arg type="s" direction="in"/><arg type="s" direction="in"/><arg type="s" direction="out"/></method>
<method name="Warm"/>
</interface></node>"""
NONE = {"level": "none", "results": []}


def log(*entry):
    if len(sys.argv) > 2:
        with open(sys.argv[2], "a") as out:
            out.write(json.dumps(entry) + "\n")


def called(_bus, _sender, _path, _interface, method, arguments, invocation):
    with open(sys.argv[1]) as source:
        answers = json.load(source)
    log(method, *arguments.unpack())
    if method == "Warm":
        invocation.return_value(None)
        return
    if method == "Topic":
        found = [r for a in answers.values() for r in a["results"] if r["id"] == arguments.unpack()[0]]
        invocation.return_value(GLib.Variant("(s)", (json.dumps(found[0] if found else {}),)))
        return
    question, _language, missing, limit = arguments.unpack()
    answer = dict(answers.get(question.lower(), answers.get("*", NONE)))
    wait = answer.pop("wait", 0)
    answer["results"] = [r for r in answer["results"] if r.get("page") not in missing or not r.get("page")][:limit]
    reply = GLib.Variant("(s)", (json.dumps(answer),))
    GLib.timeout_add(wait, lambda: invocation.return_value(reply))


node = Gio.DBusNodeInfo.new_for_xml(XML)
Gio.bus_own_name(Gio.BusType.SESSION, "org.vergos.Search1", Gio.BusNameOwnerFlags.NONE,
                 lambda bus, _name: bus.register_object("/org/vergos/Search1", node.interfaces[0], called), None, lambda *_: sys.exit("no bus"))
GLib.MainLoop().run()
