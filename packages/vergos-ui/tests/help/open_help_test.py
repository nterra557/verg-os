#!/usr/bin/env python3
"""Which page open-help opens, with the Help app and without it."""
import os
import pathlib
import subprocess
import tempfile

script = (pathlib.Path(__file__).parents[2] / "data/open-help").read_text()
folder = pathlib.Path(tempfile.mkdtemp())
for name in ("vergos-help", "xdg-open"):
    (folder / name).write_text(f'#!/bin/sh\necho {name} "$@"\n')
    (folder / name).chmod(0o755)
desktop = folder / "org.vergos.help.desktop"
(folder / "open-help").write_text(script.replace("/usr/share/applications/org.vergos.help.desktop", str(desktop)))


def opens(argument, language="en_GB"):
    env = {"PATH": f"{folder}:{os.environ['PATH']}", "LANGUAGE": language}
    return subprocess.run(["sh", folder / "open-help", *([argument] if argument is not None else [])], env=env, capture_output=True, text=True).stdout.strip()


site = "xdg-open https://help.vergos.example/"
assert opens(None) == site
assert opens("using/mail") == site + "using/mail/"
assert opens("using/mail/", "de_DE:en") == site + "de/using/mail/"
assert opens("using/calendar#reminders", "pt_BR") == site + "pt-br/using/calendar/#reminders"
assert opens("page:power", "fr") == site + "fr/"
desktop.touch()
assert opens(None) == "vergos-help"
assert opens("https://help.vergos.example/using/calendar/#reminders") == "vergos-help using/calendar#reminders"
assert opens("getting-started/quick-guide/") == "vergos-help getting-started/quick-guide"
assert opens("page:power") == "vergos-help --topic page:power"
print("ok")
