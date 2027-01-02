#!/bin/bash
# Generate the VERGOS apt signing key pair.
#
# Writes:
#   the private key to the path given (never commit this file)
#   the public key to packages/vergos-base/files/apt/vergos-archive-keyring.asc
#
#   tools/generate-vergos-signing-key.sh /secure/path/vergos-signing-key.asc
#
# Then put the private key in the GitHub Actions secret VERGOS_SIGNING_KEY
# and commit only the public keyring.
set -euo pipefail
cd "$(dirname "$0")/.."

out=${1:-}
if [ -z "$out" ]; then
    echo "usage: tools/generate-vergos-signing-key.sh <private-key-output.asc>" >&2
    exit 2
fi
if [ -e "$out" ]; then
    echo "refusing to overwrite $out" >&2
    exit 1
fi

command -v gpg >/dev/null || { echo "gpg is required" >&2; exit 1; }

workdir=$(mktemp -d)
trap 'rm -rf "$workdir"' EXIT
export GNUPGHOME=$workdir/gnupg
mkdir -m 700 "$GNUPGHOME"

cat > "$workdir/params" <<'EOF'
%echo Generating the VERGOS archive signing key
Key-Type: RSA
Key-Length: 4096
Key-Usage: sign
Subkey-Type: RSA
Subkey-Length: 4096
Subkey-Usage: sign
Name-Real: VERGOS Updates
Name-Email: updates@vergos.example
Expire-Date: 2y
%no-protection
%commit
%echo done
EOF

gpg --batch --generate-key "$workdir/params"
gpg --armor --export-secret-keys "VERGOS Updates <updates@vergos.example>" > "$out"
chmod 600 "$out"
mkdir -p packages/vergos-base/files/apt
gpg --armor --export "VERGOS Updates <updates@vergos.example>" \
    > packages/vergos-base/files/apt/vergos-archive-keyring.asc

echo "Private key written to $out (do not commit)."
echo "Public key written to packages/vergos-base/files/apt/vergos-archive-keyring.asc"
echo "Store the private key as the GitHub secret VERGOS_SIGNING_KEY."
