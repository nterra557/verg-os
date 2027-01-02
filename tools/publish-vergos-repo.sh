#!/bin/bash
# Build a signed apt repository from .deb files and optionally upload it to R2.
#
#   tools/publish-vergos-repo.sh <deb-dir> <repo-dir>
#
# Environment:
#   VERGOS_SIGNING_KEY   ASCII-armoured private key (required to sign)
#   VERGOS_REPO_URL      documented base URL; defaults to the one-line file
#   R2_ACCOUNT_ID R2_ACCESS_KEY_ID R2_SECRET_ACCESS_KEY R2_BUCKET
#                        if all four are set, upload repo-dir to the bucket
set -euo pipefail
cd "$(dirname "$0")/.."

debs=${1:-}
repo=${2:-}
if [ -z "$debs" ] || [ -z "$repo" ]; then
    echo "usage: tools/publish-vergos-repo.sh <deb-dir> <repo-dir>" >&2
    exit 2
fi

url=$(tr -d '[:space:]' < packages/vergos-base/files/apt/vergos-repo.url)
url=${VERGOS_REPO_URL:-$url}

command -v reprepro >/dev/null || { echo "reprepro is required" >&2; exit 1; }
command -v gpg >/dev/null || { echo "gpg is required" >&2; exit 1; }

if [ -z "${VERGOS_SIGNING_KEY:-}" ]; then
    echo "VERGOS_SIGNING_KEY is empty; refusing to publish an unsigned repository" >&2
    exit 1
fi

gnupghome=$(mktemp -d)
trap 'rm -rf "$gnupghome"' EXIT
chmod 700 "$gnupghome"
export GNUPGHOME=$gnupghome
printf '%s\n' "$VERGOS_SIGNING_KEY" | gpg --batch --import
keyid=$(gpg --batch --list-secret-keys --with-colons | awk -F: '/^sec:/ {print $5; exit}')
[ -n "$keyid" ] || { echo "could not import VERGOS_SIGNING_KEY" >&2; exit 1; }

mkdir -p "$repo/conf" "$repo/incoming"
cat > "$repo/conf/distributions" <<EOF
Origin: VERGOS
Label: VERGOS
Codename: stable
Architectures: amd64
Components: main
Description: VERGOS packages
SignWith: $keyid
EOF
cat > "$repo/conf/options" <<EOF
verbose
basedir $repo
EOF

shopt -s nullglob
found=0
for deb in "$debs"/*.deb; do
    reprepro -b "$repo" --component main --section misc --priority optional includedeb stable "$deb"
    found=1
done
[ "$found" = 1 ] || { echo "no .deb files in $debs" >&2; exit 1; }

# A small notes file so Settings > Updates can still fetch release notes.
mkdir -p "$repo/notes"
if [ ! -f "$repo/notes.json" ]; then
    printf '{"notes":[]}\n' > "$repo/notes.json"
fi
printf '%s\n' "$url" > "$repo/repo.url"

if [ -n "${R2_ACCOUNT_ID:-}" ] && [ -n "${R2_ACCESS_KEY_ID:-}" ] \
    && [ -n "${R2_SECRET_ACCESS_KEY:-}" ] && [ -n "${R2_BUCKET:-}" ]; then
    command -v aws >/dev/null || { echo "aws CLI is required to upload to R2" >&2; exit 1; }
    export AWS_ACCESS_KEY_ID=$R2_ACCESS_KEY_ID
    export AWS_SECRET_ACCESS_KEY=$R2_SECRET_ACCESS_KEY
    export AWS_DEFAULT_REGION=auto
    endpoint="https://${R2_ACCOUNT_ID}.r2.cloudflarestorage.com"
    aws --endpoint-url "$endpoint" s3 sync "$repo" "s3://${R2_BUCKET}/debian" \
        --exclude 'conf/*' --exclude 'db/*' --exclude 'incoming/*'
    echo "Uploaded signed repository to s3://${R2_BUCKET}/debian"
else
    echo "R2 secrets are not all set; left the signed repository in $repo"
fi
