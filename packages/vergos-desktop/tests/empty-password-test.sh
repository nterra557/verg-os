#!/bin/sh
# Checks which empty passwords files/empty-password turns down uncounted,
# against made-up shadow entries.

set -eu

here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

cat > "$tmp/shadow" <<'EOF'
blank::20000:0:99999:7:::
normal:$y$j9T$salt$hash:20000:0:99999:7:::
locked:!$y$j9T$salt$hash:20000:0:99999:7:::
EOF
cat > "$tmp/getent" <<EOF
#!/bin/sh
grep "^\$2:" "$tmp/shadow"
EOF
chmod +x "$tmp/getent"
sed "s|^PATH=|PATH=$tmp:|" "$here/../files/empty-password" > "$tmp/empty-password"

# expect <0 or 1> <service> <user> <password>
expect() {
    got=0
    printf '%s\0' "$4" | PAM_SERVICE=$2 PAM_USER=$3 sh "$tmp/empty-password" || got=1
    [ "$got" = "$1" ] || { echo "empty-password: $2 for $3 gave $got, not $1" >&2; exit 1; }
}

expect 0 sddm normal ''
expect 0 sddm locked ''
expect 1 sddm blank ''
expect 1 sddm normal typed
expect 1 sddm nobody-here ''
expect 1 sddm '' ''
expect 1 sddm ../normal ''
for service in sudo polkit-1 kde login sshd; do
    expect 1 "$service" normal ''
done
