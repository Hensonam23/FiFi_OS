#!/usr/bin/env bash
# Check the files actually packed into the image before signing or publishing.
set -euo pipefail
image="$(realpath "$1")"
version="$2"
build="$3"
channel="$4"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
gzip -dc "$image" | cpio --quiet -id --no-absolute-filenames --no-preserve-owner \
    etc/fifi-version etc/fifi-build-id etc/fifi-update-channel bin/fifi-compositor
short="${build:0:12}"
if [[ "$build" == *-dirty ]]; then short="$short-dirty"; fi
[[ -x bin/fifi-compositor && -s etc/fifi-build-id && -s etc/fifi-update-channel && -s etc/fifi-version ]] || {
    echo "Missing desktop or version files in boot image" >&2
    exit 1
}
if [[ "$(cat etc/fifi-build-id)" != "$build" ||
      "$(cat etc/fifi-update-channel)" != "$channel" ||
      "$(cat etc/fifi-version)" != "FiFi OS linux-desktop V$version (build $short, $channel channel)" ]] ||
   ! grep -aFxq "FiFi OS V$version" < <(LC_ALL=C tr '\000' '\n' < bin/fifi-compositor); then
    echo "Refusing image with inconsistent desktop version, build ID or update channel (expected V$version $build $channel)" >&2
    exit 1
fi
echo "[image] desktop, version, build and channel agree on V$version $build $channel"
