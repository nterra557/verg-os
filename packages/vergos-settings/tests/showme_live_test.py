#!/usr/bin/env python3
"""Goes through Help's showme.json in a running Settings: every page is opened
and the ring has to land on the row that was named.

    vergos-settings & python3 showme_live_test.py [SHOWME.json]

Needs a session bus and a display, and Settings in English. A PC without a
piece of hardware has fewer rows, so the ones that aren't there are listed for
someone to look at. tools/check-showme.py checks the names without a display.
"""
import json
import subprocess
import sys
import time


def settings(method, *arguments):
    done = subprocess.run(["gdbus", "call", "--session", "-d", "org.vergos.Settings", "-o", "/Settings",
                           "-m", "org.vergos.Settings." + method, *arguments], capture_output=True, text=True)
    return done.stdout.strip()[2:-3]


path = sys.argv[1] if len(sys.argv) > 1 else "/usr/share/vergos-help/showme.json"
with open(path, encoding="utf-8") as source:
    entries = {topic: e for topic, e in json.load(source).items() if "page" in e}
missed = 0
for topic, entry in entries.items():
    settings("showPage", "home" if entry["page"] != "home" else "system")
    settings("showTopicActivated", entry["page"], topic, "")
    until = time.time() + 7
    seen = ""
    names = [entry["setting"], entry.get("or")]
    while time.time() < until and seen not in names:
        time.sleep(0.1)
        seen = settings("showing")
    if seen not in names:
        missed += 1
        print("%s: %s has no \"%s\"%s" % (topic, entry["page"], entry["setting"], ", but " + seen if seen else ""))
print("%d of %d found" % (len(entries) - missed, len(entries)))
sys.exit(missed > 0)
