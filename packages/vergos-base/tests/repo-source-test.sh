#!/bin/sh
# The placeholder repository URL must not become an enabled apt source.
set -eu
cd "$(dirname "$0")/.."
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

sh files/apt/install-repo.sh files/apt/vergos-repo.url "$work/placeholder"
if [ -e "$work/placeholder/etc/apt/sources.list.d/vergos.sources" ]; then
    echo "placeholder URL installed vergos.sources" >&2
    exit 1
fi
grep -q 'Pin: origin deb.wildos.io' "$work/placeholder/etc/apt/preferences.d/vergos.pref"
if grep -q 'packages.vergos.example' "$work/placeholder/etc/apt/preferences.d/vergos.pref"; then
    echo "placeholder host was pinned" >&2
    exit 1
fi

printf '%s\n' 'https://packages.vergos.test/debian' > "$work/real.url"
sh files/apt/install-repo.sh "$work/real.url" "$work/real"
grep -q '^URIs: https://packages.vergos.test/debian$' "$work/real/etc/apt/sources.list.d/vergos.sources"
grep -q '^Pin: origin packages.vergos.test$' "$work/real/etc/apt/preferences.d/vergos.pref"
