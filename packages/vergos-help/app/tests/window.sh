#!/bin/bash
# Runs window-test in a home folder and on buses of its own, once with the
# stand-in for the search service and once with nobody answering. For a
# container that has vergos-ui, never a desktop someone is using.
#
#   tests/window.sh <build folder>
set -u
build=$(realpath "$1")
export HOME=$(mktemp -d) XDG_RUNTIME_DIR=$(mktemp -d) LANG=C.UTF-8 LANGUAGE=en
export QT_QPA_PLATFORM=${QT_QPA_PLATFORM:-offscreen} QT_FORCE_STDERR_LOGGING=1
chmod 700 "$XDG_RUNTIME_DIR"
# What Help starts is written down instead of opened.
mkdir "$HOME/bin"
printf '#!/bin/sh\necho "vergos-settings $*" >>"$HOME/ran"\n' >"$HOME/bin/vergos-settings"
chmod +x "$HOME/bin/vergos-settings"
export PATH=$HOME/bin:$PATH
failed=0
for WHAT in search alone; do
    export WHAT
    echo "== $WHAT"
    dbus-run-session -- bash -c '
        if [ $WHAT = search ]; then "$0"/search-stand-in & sleep 1; fi
        "$0"/window-test' "$build" || failed=1
done
exit $failed
