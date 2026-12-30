#!/usr/bin/env bash
set -euo pipefail
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
mkdir -p "$stage/bin" "$stage/etc"
printf 'FiFi OS V%s\0' "${4:-$2}" > "$stage/bin/fifi-compositor"
chmod 755 "$stage/bin/fifi-compositor"
printf 'FiFi OS linux-desktop V%s (build %.12s, test channel)\n' "$2" "$3" > "$stage/etc/fifi-version"
printf '%s\n' "$3" > "$stage/etc/fifi-build-id"
printf 'test\n' > "$stage/etc/fifi-update-channel"
(cd "$stage" && find . | cpio --quiet -H newc -o | gzip) > "$1"
