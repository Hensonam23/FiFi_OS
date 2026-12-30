#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
cd "$dir"
mkdir bin models
export FIFI_AI_DIR="$dir" PATH="$dir/bin:$PATH"
export FIFI_MODEL_CATALOG="$ROOT/initramfs/root/usr/share/fifi/ai-catalog.sh"
export FIFI_VERIFY_LIB="$dir/verify" REAL_VERIFY="$ROOT/initramfs/root/usr/share/fifi/verified-download.sh"
update="$ROOT/initramfs/root/usr/bin/fifi-ai-update"
cat >verify <<'EOF'
. "$REAL_VERIFY"
fifi_huggingface_lfs_sha256() {
    echo checked >> "$FIFI_AI_DIR/checks"
    sha256sum "$FIFI_AI_DIR/approved" | awk '{print $1}'
}
EOF
cat >bin/curl <<'EOF'
#!/bin/sh
set -eu
[ "$1" = -q ]
while [ "$1" != -o ]; do shift; done
cp "$FIFI_AI_DIR/incoming" "$2"
EOF
cat >bin/llama-cli <<'EOF'
#!/bin/sh
[ ! -f "$FIFI_AI_DIR/broken" ] || exit 1
echo READY
EOF
chmod +x bin/*
target=models/qwen2.5-14b.gguf
printf 'id=qwen2.5-14b\nfile=%s\n' "$target" >model.conf
echo 'permissions=confirm' >agent.conf
sha256sum agent.conf model.conf >settings.sha
echo original >"$target"
echo replacement >approved
echo wrong >incoming
"$update" --off
"$update" --auto
test ! -e checks
"$update" --on
test ! -e no-auto-update
"$update" --check | grep -q 'available'
if "$update" --update; then exit 1; fi
grep -qx original "$target"
cp approved incoming
touch broken
if "$update" --update; then exit 1; fi
grep -qx original "$target"
test ! -e "$target.previous"
rm broken
"$update" --update
cmp approved "$target"
grep -qx original "$target.previous"
rm incoming
"$update" --update | grep -q 'current'
cp checks before
"$update" --auto
cmp checks before
"$update" --rollback
grep -qx original "$target"
test -f no-auto-update
sha256sum -c settings.sha
echo '[ai-test] model verification, failed inference, settings, refresh and rollback PASS'
