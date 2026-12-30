#!/usr/bin/env bash
# Package existing Linux desktop boot artifacts for a stable/test update release.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CHANNEL="${1:-test}"
BUILD_DIR="${FIFI_BUILD_DIR:-$ROOT/build-linux}"
OUT="${2:-$BUILD_DIR/update-$CHANNEL}"
SIGNING_KEY="${FIFI_RELEASE_SIGNING_KEY:-$HOME/.config/fifi-os/release-signing-key.pem}"
PUBLIC_KEY="${FIFI_RELEASE_PUBLIC_KEY:-$ROOT/security/release-signing-public.pem}"

case "$CHANNEL" in
    stable|test) ;;
    *)
        echo "usage: $0 [stable|test] [output-directory]" >&2
        exit 2
        ;;
esac

KERNEL="$BUILD_DIR/bzImage"
INITRAMFS="$BUILD_DIR/initramfs.cpio.gz"
for artifact in "$KERNEL" "$INITRAMFS"; do
    [[ -s "$artifact" ]] || {
        echo "[package-update] missing artifact: $artifact" >&2
        echo "Build first with: make linux-kernel linux-initrd" >&2
        exit 1
    }
done

BUILD_ID="${FIFI_BUILD_ID:-$(git -C "$ROOT" rev-parse HEAD)}"
[[ "$BUILD_ID" =~ ^[A-Za-z0-9._-]+$ ]] || {
    echo "[package-update] invalid build identifier: $BUILD_ID" >&2
    exit 1
}
OS_VERSION="$(tr -d '\r\n' < "$ROOT/VERSION")"
[[ "$OS_VERSION" =~ ^1\.[0-9]{3,}$ ]] || {
    echo "[package-update] invalid VERSION: $OS_VERSION" >&2
    exit 1
}

mkdir -p "$OUT"
rm -f "$OUT/fifi-bootstrap-update"
cp "$KERNEL" "$OUT/bzImage"
cp "$INITRAMFS" "$OUT/initramfs.cpio.gz"

kernel_sha="$(sha256sum "$OUT/bzImage" | awk '{print $1}')"
initramfs_sha="$(sha256sum "$OUT/initramfs.cpio.gz" | awk '{print $1}')"

{
    printf 'format=1\n'
    printf 'channel=%s\n' "$CHANNEL"
    printf 'version=V%s\n' "$OS_VERSION"
    printf 'build=%s\n' "$BUILD_ID"
    printf 'kernel_sha256=%s\n' "$kernel_sha"
    printf 'initramfs_sha256=%s\n' "$initramfs_sha"
} > "$OUT/fifi-update.manifest"

bash "$ROOT/scripts/check-image-version.sh" "$OUT/initramfs.cpio.gz" "$OS_VERSION" "$BUILD_ID" "$CHANNEL"

[[ -f "$SIGNING_KEY" ]] || {
    echo "[package-update] missing release signing key: $SIGNING_KEY" >&2
    echo "Set FIFI_RELEASE_SIGNING_KEY to the protected Ed25519 private key." >&2
    exit 1
}
openssl pkeyutl -sign -rawin -inkey "$SIGNING_KEY" \
    -in "$OUT/fifi-update.manifest" \
    -out "$OUT/fifi-update.manifest.sig"
openssl pkeyutl -verify -pubin \
    -inkey "$PUBLIC_KEY" -rawin \
    -in "$OUT/fifi-update.manifest" \
    -sigfile "$OUT/fifi-update.manifest.sig" >/dev/null

echo "[package-update] ready: $OUT"
echo "[package-update] build: $BUILD_ID"
echo "[package-update] version: V$OS_VERSION"
echo "[package-update] channel: $CHANNEL"
echo "[package-update] manifest signature verified"
