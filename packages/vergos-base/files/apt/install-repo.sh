#!/bin/sh
# Write the installed apt source and pin from vergos-repo.url.
# A host under .example is a placeholder: the URL stays in
# the repository URL file, and the source is not installed, so an
# update check does not fail against a name that is not a repository.
set -eu

url_file=${1:?url file}
dest=${2:?package root}
url=$(tr -d '[:space:]' < "$url_file")
host=$(printf '%s\n' "$url" | sed -E 's|^[a-zA-Z][a-zA-Z0-9+.-]*://([^/]+).*|\1|')

install -d "$dest/etc/apt/sources.list.d" "$dest/etc/apt/preferences.d"

case "$host" in
    ""|example|*.example)
        rm -f "$dest/etc/apt/sources.list.d/vergos.sources"
        printf '%s\n' \
            '# The VERGOS repository stays off while vergos-repo.url is a placeholder.' \
            '# The previous distribution repository must never replace VERGOS packages.' \
            'Package: *' \
            'Pin: origin deb.wildos.io' \
            'Pin-Priority: -1' \
            > "$dest/etc/apt/preferences.d/vergos.pref"
        ;;
    *)
        printf '%s\n' \
            '# VERGOS packages. The URL comes from files/apt/vergos-repo.url.' \
            'Types: deb' \
            "URIs: $url" \
            'Suites: stable' \
            'Components: main' \
            'Architectures: amd64' \
            'Signed-By: /usr/share/keyrings/vergos-archive-keyring.asc' \
            > "$dest/etc/apt/sources.list.d/vergos.sources"
        printf '%s\n' \
            '# VERGOS packages win over Debian rebuilds of the same name.' \
            'Package: *' \
            "Pin: origin $host" \
            'Pin-Priority: 1001' \
            '' \
            '# The previous distribution repository must never replace VERGOS packages.' \
            'Package: *' \
            'Pin: origin deb.wildos.io' \
            'Pin-Priority: -1' \
            > "$dest/etc/apt/preferences.d/vergos.pref"
        ;;
esac
