#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

APPS="$TMP/apps"
BIN="$TMP/bin"
FIXTURES="$TMP/fixtures"
mkdir -p "$APPS" "$BIN" "$FIXTURES"

cat > "$FIXTURES/Test.AppImage" <<'EOF'
#!/bin/sh
[ "${1:-}" = --appimage-extract ] || exit 1
mkdir -p squashfs-root
case "${FIFI_TEST_EXTRACT:-ok}" in
    partial) touch squashfs-root/partial; exit 1;;
    missing) exit 0;;
    appdir) mv squashfs-root AppDir; ln -s ./AppDir squashfs-root;;
    outside) rmdir squashfs-root; ln -s "$FIFI_TEST_FIXTURES" squashfs-root; exit 0;;
    nested) rmdir squashfs-root; ln -s "$FIFI_TEST_FIXTURES" AppDir; ln -s ./AppDir squashfs-root; exit 0;;
    bad_launcher) ln -s "$FIFI_TEST_FIXTURES/AppRun" squashfs-root/AppRun; exit 0;;
    partial_appdir) mv squashfs-root AppDir; ln -s ./AppDir squashfs-root; exit 0;;
esac
printf '%s\n' "${FIFI_TEST_VERSION:-old}" > squashfs-root/AppRun
chmod +x squashfs-root/AppRun
EOF
chmod +x "$FIXTURES/Test.AppImage"
sha="$(sha256sum "$FIXTURES/Test.AppImage" | awk '{print $1}')"

cat > "$FIXTURES/github.json" <<EOF
{"assets":[{"name":"Test-x86_64.AppImage","digest":"sha256:$sha","browser_download_url":"https://github.test/Test-x86_64.AppImage"}]}
EOF
cat > "$FIXTURES/huggingface.json" <<EOF
{"siblings":[{"rfilename":"model.gguf","lfs":{"sha256":"$sha","size":70}}]}
EOF
cat > "$FIXTURES/codeberg.json" <<EOF
{"assets":[{"name":"Test-linux-x86_64-appimage.AppImage","browser_download_url":"https://downloads.test/Test-linux-x86_64-appimage.AppImage"},{"name":"Test-linux-x86_64-appimage.AppImage.sha256sum","browser_download_url":"https://downloads.test/Test-linux-x86_64-appimage.AppImage.sha256sum"}]}
EOF
printf '%s  Test-linux-x86_64-appimage.AppImage\n' "$sha" > "$FIXTURES/codeberg.sha256sum"

cat > "$BIN/curl" <<'EOF'
#!/bin/sh
out=""
url=""
while [ "$#" -gt 0 ]; do
    case "$1" in
        -o) shift; out="$1" ;;
        --max-time|--retry|--retry-delay) shift ;;
        -*) ;;
        *) url="$1" ;;
    esac
    shift
done
case "$url" in
    *api.github.com*) src="$FIFI_TEST_FIXTURES/github.json" ;;
    *codeberg.org/api/v1/repos/*) src="$FIFI_TEST_FIXTURES/codeberg.json" ;;
    *huggingface.co/api/models/*) src="$FIFI_TEST_FIXTURES/huggingface.json" ;;
    *github.test/*) src="$FIFI_TEST_FIXTURES/Test.AppImage" ;;
    *downloads.test/*.sha256sum) src="$FIFI_TEST_FIXTURES/codeberg.sha256sum" ;;
    *downloads.test/*.AppImage) src="$FIFI_TEST_FIXTURES/Test.AppImage" ;;
    *) echo "mock curl: unexpected URL: $url" >&2; exit 22 ;;
esac
if [ -n "$out" ]; then cp "$src" "$out"; else cat "$src"; fi
EOF
chmod +x "$BIN/curl"
cat > "$BIN/fifi-user-exec" <<'EOF'
#!/bin/sh
exec "$@"
EOF
chmod +x "$BIN/fifi-user-exec"

export PATH="$BIN:$PATH"
export FIFI_TEST_FIXTURES="$FIXTURES"
export FIFI_APPS_DIR="$APPS"
export FIFI_DESKTOP_CONF="$TMP/desktop.conf"
export FIFI_VERIFY_LIB="$ROOT/initramfs/root/usr/share/fifi/verified-download.sh"
export FIFI_USER_EXEC="$BIN/fifi-user-exec"

echo "[test-download] GitHub asset digest permits a matching AppImage"
sh "$ROOT/initramfs/root/usr/share/fifi/appstore-install.sh" owner/repo Test
cmp "$FIXTURES/Test.AppImage" "$APPS/Test.AppImage"
grep -Fxq "$sha" "$APPS/Test.sha256"
grep -Fq 'exec /usr/share/fifi/fifi-run "/fifi-data/apps/Test.AppImage"' \
    "$APPS/Test.sh"

echo "[test-download] updates preserve profiles and reject partial extractions"
installer="$ROOT/initramfs/root/usr/share/fifi/appstore-install.sh"
mkdir -p "$APPS/Test.d/profile"
printf 'preserve me' > "$APPS/Test.d/profile/preferences"
cp "$FIXTURES/Test.AppImage" "$FIXTURES/AppRun"
for failure in partial missing outside nested bad_launcher partial_appdir; do
    if FIFI_TEST_EXTRACT="$failure" sh "$installer" owner/repo Test; then
        echo "incomplete extraction was accepted" >&2; exit 1
    fi
    grep -Fxq error "$APPS/Test.status"
    grep -Fxq old "$APPS/Test.d/squashfs-root/AppRun"
    grep -Fxq 'preserve me' "$APPS/Test.d/profile/preferences"
    cmp "$FIXTURES/Test.AppImage" "$APPS/Test.AppImage"
    [[ -z "$(find "$APPS" -name '.install.*' -print -quit)" ]]
done
FIFI_TEST_VERSION=new sh "$installer" owner/repo Test
grep -Fxq new "$APPS/Test.d/squashfs-root/AppRun"
grep -Fxq 'preserve me' "$APPS/Test.d/profile/preferences"
grep -Fxq done "$APPS/Test.status"
[[ "$(grep -c 'Test.sh' "$FIFI_DESKTOP_CONF")" = 1 ]]

echo "[test-download] AppDir releases and existing Steam-style links preserve user data"
FIFI_TEST_VERSION=appdir FIFI_TEST_EXTRACT=appdir sh "$installer" owner/repo Test
[[ ! -L "$APPS/Test.d/squashfs-root" ]]
grep -Fxq appdir "$APPS/Test.d/squashfs-root/AppRun"
mv "$APPS/Test.d/squashfs-root" "$APPS/Test.d/AppDir"
ln -s ./AppDir "$APPS/Test.d/squashfs-root"
FIFI_TEST_VERSION=updated FIFI_TEST_EXTRACT=appdir sh "$installer" owner/repo Test
grep -Fxq updated "$APPS/Test.d/squashfs-root/AppRun"
grep -Fxq 'preserve me' "$APPS/Test.d/profile/preferences"
readlink -f "$APPS/Test.d/squashfs-root" | grep -Fxq "$APPS/Test.d/AppDir"
ln -s "$FIXTURES" "$APPS/Linked.d"
if sh "$installer" owner/repo Linked; then exit 1; fi
[[ -x "$FIXTURES/AppRun" ]]

echo "[test-download] a fresh disk install can defer extraction to the desktop user"
FIFI_DEFER_EXTRACTION=1 FIFI_USER_EXEC="$TMP/missing" sh "$installer" owner/repo Deferred
[[ -x "$APPS/Deferred.AppImage" && -x "$APPS/Deferred.sh" && ! -e "$APPS/Deferred.d" ]]

echo "[test-download] trial apps respect the remaining filesystem budget"
mkdir -p "$TMP/live"
cat > "$BIN/stat" <<'EOF'
#!/bin/sh
[ "$*" = "-f -c %a %S $FIFI_APPS_DIR" ] || exit 1
printf '%s\n' "$FIFI_TEST_STAT"
EOF
chmod +x "$BIN/stat"
for app in LibreWolf LibreOffice; do
    for space in '69000 4096' invalid; do
        if FIFI_APPS_DIR="$TMP/live" FIFI_TEST_STAT="$space" sh "$installer" owner/repo "$app"; then exit 1; fi
        [[ ! -e "$TMP/live/$app.AppImage" ]]
        grep -Fxq error "$TMP/live/$app.status"
    done
    FIFI_APPS_DIR="$TMP/live" FIFI_TEST_STAT='800000 4096' sh "$installer" owner/repo "$app"
    [[ -x "$TMP/live/$app.d/squashfs-root/AppRun" ]]
done
rm "$BIN/stat"
echo "[test-download] Codeberg publisher digest permits a matching AppImage"
sh "$ROOT/initramfs/root/usr/share/fifi/appstore-install.sh" \
    codeberg:owner/repo Codeberg
cmp "$FIXTURES/Test.AppImage" "$APPS/Codeberg.AppImage"
grep -Fxq "$sha" "$APPS/Codeberg.sha256"

echo "[test-download] legacy LibreWolf sources migrate to Codeberg"
cp "$FIXTURES/Test.AppImage" "$APPS/LibreWolf.AppImage"
printf '%s' 'gitlab:librewolf-community%2Fbrowser%2Fappimage' \
    > "$APPS/LibreWolf.src"
printf '%s' 'https://gitlab.test/old.AppImage' > "$APPS/LibreWolf.url"
printf '%064d\n' 0 > "$APPS/LibreWolf.sha256"
sh "$ROOT/initramfs/root/usr/share/fifi/appstore-update-check.sh" LibreWolf
grep -Fxq 'codeberg:librewolf/bsys6' "$APPS/LibreWolf.src"
grep -Fq 'https://downloads.test/Test-linux-x86_64-appimage.AppImage|' \
    "$APPS/LibreWolf.update"

echo "[test-download] uninstalled apps stay removed even with leftover update metadata"
helpers="$ROOT/initramfs/root/usr/share/fifi"
sh "$installer" owner/repo Former
printf 'icon=/fifi-data/apps/Former.sh\tFormer\t1\t35\t45\nicon=/other.sh\tFormer\n' >> "$FIFI_DESKTOP_CONF"
touch "$APPS/Former.update"
# Preserve the writable config inode inside the root-owned data directory.
desktop_inode=$(stat -c %i "$FIFI_DESKTOP_CONF")
sh "$helpers/appstore-uninstall.sh" Former
[[ "$(stat -c %i "$FIFI_DESKTOP_CONF")" = "$desktop_inode" ]]
for suffix in src update sha256 url AppImage sh status d; do
    [[ ! -e "$APPS/Former.$suffix" ]]
done
if grep -Fq 'icon=/fifi-data/apps/Former.sh' "$FIFI_DESKTOP_CONF"; then exit 1; fi
grep -Fq 'icon=/other.sh' "$FIFI_DESKTOP_CONF"
printf 'owner/repo' > "$APPS/Former.src"
printf 'old' > "$APPS/Former.url"
touch "$APPS/Former.update"
sh "$helpers/appstore-update-check.sh" Former
[[ ! -e "$APPS/Former.update" ]]
if FIFI_UPDATE_ONLY=1 sh "$installer" owner/repo Former; then exit 1; fi
[[ ! -e "$APPS/Former.AppImage" ]]
if sh "$helpers/appstore-uninstall.sh" '../other'; then exit 1; fi
mkdir -p "$TMP/stale"
touch "$TMP/stale/Former.update"
FIFI_APPS_DIR="$TMP/stale" FIFI_APP_HELPERS="$helpers" \
    sh "$ROOT/initramfs/root/bin/app-update" -y
[[ ! -e "$TMP/stale/Former.update" && ! -e "$TMP/stale/Former.AppImage" ]]

echo "[test-download] Browser Setup migrates into the managed app library"
browser_data="$TMP/browser-data"
mkdir -p "$browser_data/browser" "$browser_data/apps"
cp "$FIXTURES/Test.AppImage" "$browser_data/browser/browser.AppImage"
printf '%s' librewolf > "$browser_data/browser/choice"
FIFI_DATA_ROOT="$browser_data" FIFI_APPS_DIR="$browser_data/apps" \
    sh "$ROOT/initramfs/root/usr/share/fifi/migrate-app-library.sh"
cmp "$FIXTURES/Test.AppImage" "$browser_data/apps/LibreWolf.AppImage"
grep -Fxq 'codeberg:librewolf/bsys6' "$browser_data/apps/LibreWolf.src"
grep -Fxq "$sha" "$browser_data/apps/LibreWolf.sha256"
grep -Fq '/fifi-data/apps/LibreWolf.AppImage' \
    "$browser_data/apps/LibreWolf.sh"
test ! -e "$browser_data/browser/browser.AppImage"

grep -Fq "fifi_codeberg_appimage_pair 'librewolf/bsys6'" \
    "$ROOT/initramfs/root/bin/fifi-download-browser.sh"
grep -Fq 'codeberg:librewolf/bsys6' "$ROOT/initramfs/root/init"
grep -Fq 'codeberg:librewolf/bsys6' \
    "$ROOT/initramfs/root/bin/fifi-install.sh"

echo "[test-download] a changed payload is rejected"
printf 'tampered\n' >> "$FIXTURES/Test.AppImage"
if sh "$ROOT/initramfs/root/usr/share/fifi/appstore-install.sh" owner/repo Tampered; then
    echo "tampered AppImage unexpectedly installed" >&2
    exit 1
fi
test ! -e "$APPS/Tampered.AppImage"

echo "[test-download] direct URLs without a digest are rejected"
if sh "$ROOT/initramfs/root/usr/share/fifi/appstore-install.sh" \
    url:https://example.test/Unknown.AppImage Unknown; then
    echo "unverified direct URL unexpectedly installed" >&2
    exit 1
fi

echo "[test-download] offline bundles require and verify sidecar hashes"
cp "$APPS/Test.AppImage" "$FIXTURES/Offline.AppImage"
offline_sha="$(sha256sum "$FIXTURES/Offline.AppImage" | awk '{print $1}')"
printf '%s  Offline.AppImage\n' "$offline_sha" \
    > "$FIXTURES/Offline.AppImage.sha256"
sh "$ROOT/initramfs/root/usr/share/fifi/appstore-install.sh" \
    "file:$FIXTURES/Offline.AppImage" Offline
grep -Fxq "$offline_sha" "$APPS/Offline.sha256"

echo "[test-download] Hugging Face LFS SHA-256 is resolved"
. "$FIFI_VERIFY_LIB"
resolved="$(fifi_huggingface_lfs_sha256 \
    'https://huggingface.co/owner/repo/resolve/main/model.gguf')"
test "$resolved" = "$sha"

echo "[test-download] App Store catalog comes from the signed image"
catalog_apps="$TMP/catalog-apps"
FIFI_APPS_DIR="$catalog_apps" \
FIFI_APP_CATALOG="$ROOT/initramfs/root/usr/share/fifi/app-catalog.tsv" \
    sh "$ROOT/initramfs/root/usr/share/fifi/appstore-sync.sh"
cmp "$ROOT/initramfs/root/usr/share/fifi/app-catalog.tsv" \
    "$catalog_apps/catalog.tsv"
! grep -Fq 'appimage.github.io' \
    "$ROOT/initramfs/root/usr/share/fifi/appstore-sync.sh"
! awk -F '\t' '$3 ~ /^url:/ {bad=1} END {exit bad}' \
    "$ROOT/initramfs/root/usr/share/fifi/app-catalog.tsv"

echo "[test-download] prefer stable x86-64 AppImages and accept lowercase extensions"
pair=$(fifi_pick_x86_64_pair "https://example.test/x86_64/editor-aarch64.AppImage|$sha
https://example.test/download/v1/editor-beta-x64.AppImage|$sha
https://example.test/download/v1/editor-debug-x64.AppImage|$sha
https://example.test/download/v1/editor-x64.appimage|$sha")
test "$pair" = "https://example.test/download/v1/editor-x64.appimage|$sha"
test -z "$(fifi_pick_x86_64_pair "https://example.test/x86_64/editor-arm64.AppImage|$sha")"
sed 's/\.AppImage/.appimage/g' "$FIXTURES/github.json" | fifi_github_appimage_pairs |
    grep -Fq "Test-x86_64.appimage|$sha"
echo "[test-download] PASS"
