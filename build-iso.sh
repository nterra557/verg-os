#!/bin/bash
# Builds the VERGOS ISO into ./out using the builder container.
# --incremental reuses the last build (see build/incremental.sh).
# VERGOS_CACHE names the volume or directory kept between builds.
# VERGOS_WORK names the scratch volume: one per worktree, so a build never
# wipes another worktree's work.
#
# --packages builds only the packages this checkout changed from main
# (committed or not), never all of them by accident: a full package build
# takes every core for many minutes, and with several sessions at once it froze
# the PC. VERGOS_ONLY="a b" names them instead; VERGOS_ALL=1 builds everything
# (publishing with --full, and CI).
# Patched Debian rebuilds and the compiler cache are shared by every build on
# the PC (vergos-rebuilds, vergos-ccache), so a new worktree starts warm.
# VERGOS_REBUILDS names another volume or directory for the rebuilds (CI's).
# VERGOS_REBUILDS_FROM=https://deb.vergos.example first fills it with the rebuilds
# already published there (tools/fetch-rebuilds.sh), so they aren't compiled;
# --fetch-rebuilds does only that and reports what a build would compile.
# VERGOS_BUILD_MEMORY caps one build (10g by default): a build that needs more
# fails on its own instead of freezing every other build and VM.
#
# Builds on one PC take turns; VERGOS_BUILD_SLOTS lets that many run at once
# (one by default). VERGOS_PUBLISH=1 marks a publish, which has a slot of its
# own and so never waits behind a development build.
set -euo pipefail
cd "$(dirname "$0")"
. tools/game-lib.sh

# A worktree made from Windows records its git directory as a Windows path
# (gitdir: C:/...), which git under WSL cannot follow. Without git the patch
# counts below come out empty and the build misses the rebuild cache and
# compiles LibreOffice and the patched KDE libraries again for an hour.
if ! git rev-parse --git-dir >/dev/null 2>&1 && [ -f .git ] && command -v wslpath >/dev/null; then
    gitdir=$(sed -n 's/^gitdir: //p' .git | tr -d '\r')
    GIT_DIR=$(wslpath -u "$gitdir") GIT_WORK_TREE=$PWD
    export GIT_DIR GIT_WORK_TREE
fi
git rev-parse --git-dir >/dev/null 2>&1 || { echo "git cannot read this checkout, so the build would miss the rebuild cache." >&2; exit 1; }

if [ "${1:-}" = --packages ] && [ -z "${VERGOS_ONLY+set}" ] && [ "${VERGOS_ALL:-}" != 1 ]; then
    base=$(git merge-base HEAD origin/main 2>/dev/null || git merge-base HEAD main)
    # branding/ is copied into vergos-branding when it builds, and Settings'
    # list of pages into vergos-help.
    VERGOS_ONLY=$({ git diff --name-only "$base" -- packages branding; git ls-files --others --exclude-standard -- packages branding; } |
        awk -F/ '$NF == "Pages.js" { print "vergos-help" } $1 == "branding" { print "vergos-branding"; next } NF > 2 { print $2 }' | sort -u | tr '\n' ' ')
    VERGOS_ONLY=${VERGOS_ONLY% }
    export VERGOS_ONLY
    if [ -z "$VERGOS_ONLY" ]; then
        echo "No VERGOS package differs from main here, so there is nothing to build."
        echo "Name packages with VERGOS_ONLY=\"vergos-mail ...\", or set VERGOS_ALL=1 for every package."
        exit 0
    fi
    echo "Building only what changed from main: $VERGOS_ONLY"
fi
if [ "${VERGOS_ALL:-}" = 1 ]; then unset VERGOS_ONLY; fi

# One cache for every build on this PC: the Debian packages VERGOS patches
# (Calamares, KDE libraries) take many minutes to compile and are kept there by
# recipe, so a cache per worktree compiled them again for every agent. A path
# (CI's directory) is still honoured.
cache=${VERGOS_CACHE:-vergos-cache}
case "$cache" in
    /*|./*|[A-Za-z]:*) ;;
    *) [ "$cache" = vergos-cache ] || echo "Using the shared vergos-cache volume, not $cache"; cache=vergos-cache ;;
esac

docker build -t vergos-builder build
mkdir -p out

# How many commits changed each set of patches VERGOS applies to a Debian
# package, for the +vergosN version of the rebuild (vergos_suffix in
# build/build.sh). Counted here because the builder has no git.
patch_counts=
for dir in build/patches/*/; do
    n=$(git rev-list --count HEAD -- "$dir") || { echo "Could not count the commits in $dir" >&2; exit 1; }
    patch_counts="$patch_counts $(basename "$dir")=$n"
done

# A volume name passes as it is; a directory is mounted by its full path.
rebuilds=${VERGOS_REBUILDS:-vergos-rebuilds}
case "$rebuilds" in
    /*|./*) mkdir -p "$rebuilds" && rebuilds=$(cd "$rebuilds" && pwd) ;;
esac
if [ "${1:-}" = --fetch-rebuilds ] || [ -n "${VERGOS_REBUILDS_FROM:-}" ]; then
    docker run --rm \
        -e VERGOS_PATCH_COUNTS="$patch_counts" \
        -e VERGOS_REBUILDS_FROM \
        -e VERGOS_REBUILDS_PRUNE \
        -e GITHUB_ACTIONS \
        -v "$PWD":/src:ro \
        -v "$rebuilds":/rebuilds \
        vergos-builder bash /src/tools/fetch-rebuilds.sh
    if [ "${1:-}" = --fetch-rebuilds ]; then exit 0; fi
fi

# Never --privileged: that hands the container this PC's own devices, screens
# and disks included, and the right to restart it. Compiling needs nothing.
# An image needs to mount things inside its own root filesystem, which is
# what SYS_ADMIN is for; its /dev is still the container's own.
rights=()
if [ "${1:-}" != --packages ]; then
    rights=(--cap-add SYS_ADMIN --security-opt apparmor=unconfined)
fi
# A game started while this builds gets the processor: nice doesn't reach a
# container, so the build is held to a few cores until the game closes.
name=vergos-build-$$
cores=$(nproc)
(
    slow=
    while sleep 5; do
        if game_running; then
            [ -n "$slow" ] || { docker update --cpus 3 "$name" >/dev/null 2>&1 && slow=1; }
        elif [ -n "$slow" ]; then
            docker update --cpus "$cores" "$name" >/dev/null 2>&1 && slow=
        fi
    done
) &
watcher=$!
trap 'kill "$watcher" 2>/dev/null || true' EXIT
# What tells Telegram which app Messages is. It is kept off this repository;
# a build without it makes a package that says Telegram is unavailable.
if [ -z "${WILD_CHAT_API_ID:-}" ] && [ -r "$HOME/.secrets/vergos-telegram.env" ]; then
    set -a; . "$HOME/.secrets/vergos-telegram.env"; set +a
fi
export WILD_CHAT_API_ID WILD_CHAT_API_HASH
docker run --rm --name "$name" ${rights[@]+"${rights[@]}"} \
    --memory "${VERGOS_BUILD_MEMORY:-10g}" --memory-swap "${VERGOS_BUILD_MEMORY:-10g}" \
    -e VERGOS_REVISION="${VERGOS_REVISION:-}" \
    -e VERGOS_PATCH_COUNTS="$patch_counts" \
    -e VERGOS_ONLY \
    -e WILD_CHAT_API_ID \
    -e WILD_CHAT_API_HASH \
    -e VERGOS_PUBLISH \
    -e VERGOS_PACKAGES_FROM \
    -e VERGOS_PACKAGES_CHANNEL \
    -e VERGOS_BUILD_SLOTS     -e VERGOS_UPDATES_KEY \
    -e VERGOS_SIGNING_KEY \
    -e VERGOS_CHECKOUT="$PWD" \
    -v "$PWD":/src:ro \
    -v "$PWD/out":/out \
    -v "${VERGOS_WORK:-vergos-work}":/work \
    -v "$cache":/cache \
    -v "$rebuilds":/rebuilds \
    -v vergos-ccache:/ccache \
    vergos-builder bash /src/build/build.sh "$@"
