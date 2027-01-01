#!/bin/bash
# Brings the guides this package ships up to a commit of the vergos-help repo,
# the one place they are written. Run it on the development PC: the repo is
# private, so a build can't fetch from it.
#
#   update-guides.sh [COMMIT]   its main branch when no commit is given
#   update-guides.sh --check    says when guides changed since the pinned one
#
# Writes guides.tar.xz and guides.pin; commit both. A new section needs its
# phrasings in data/phrasings.txt before the package builds again.
set -euo pipefail
cd "$(dirname "$0")/.."
repo=${VERGOS_HELP_REPO:-https://github.com/vergos/vergos-help}
pinned=$(sed -n 's/^GUIDES_COMMIT := //p' guides.pin 2>/dev/null || true)

if [ "${1:-}" = --check ]; then
    latest=$(git ls-remote "$repo" refs/heads/main | cut -f1)
    if [ -z "$latest" ]; then
        echo "WARNING: could not ask $repo whether the guides in Help are current" >&2
        exit 1
    elif [ "$latest" != "$pinned" ]; then
        echo "WARNING: Help ships the guides as of ${pinned:0:7}, and vergos-help is at ${latest:0:7}." >&2
        echo "         packages/vergos-help/tools/update-guides.sh brings them up to date." >&2
        exit 1
    fi
    exit 0
fi

commit=${1:-$(git ls-remote "$repo" refs/heads/main | cut -f1)}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
git init -q "$work"
git -C "$work" fetch -q --depth 1 "$repo" "$commit"
commit=$(git -C "$work" rev-parse FETCH_HEAD)
git -C "$work" archive --format=tar FETCH_HEAD src/content/docs | xz -9e -T1 > guides.tar.xz
cat > guides.pin <<EOF
# Written by tools/update-guides.sh
GUIDES_COMMIT := $commit
GUIDES_SHA256 := $(sha256sum guides.tar.xz | cut -d' ' -f1)
EOF
echo "Guides from ${commit:0:7}"
