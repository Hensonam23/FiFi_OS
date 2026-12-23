#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
. "$ROOT/initramfs/root/usr/share/fifi/app-icons.sh"
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$TMP/root/usr/share/icons/hicolor/128x128/apps"
printf '[Desktop Entry]\nName=LibreOffice\nIcon=libreoffice-startcenter\n[Desktop Action Math]\nIcon=libreoffice-math\n' > "$TMP/root/startcenter.desktop"
printf '\211PNG\r\n\032\nsmall suite icon' > "$TMP/root/libreoffice-startcenter.png"
printf '\211PNG\r\n\032\nlarge suite icon' > "$TMP/root/usr/share/icons/hicolor/128x128/apps/libreoffice-startcenter.png"
dd if=/dev/zero of="$TMP/root/libreoffice-math.png" bs=1024 count=10 2>/dev/null
ln -s libreoffice-startcenter.png "$TMP/root/.DirIcon"
want="$TMP/root/usr/share/icons/hicolor/128x128/apps/libreoffice-startcenter.png"
[ "$(fifi_app_icon_path "$TMP/root")" = "$want" ]
rm "$want"
[ "$(fifi_app_icon_path "$TMP/root")" = "$TMP/root/libreoffice-startcenter.png" ]
rm "$TMP/root/startcenter.desktop"
[ "$(fifi_app_icon_path "$TMP/root")" = "$TMP/root/libreoffice-startcenter.png" ]
rm "$TMP/root/libreoffice-startcenter.png"
ln -s /etc/passwd "$TMP/root/libreoffice-startcenter.png"
if fifi_app_icon_path "$TMP/root"; then echo 'Icon escaped the app directory' >&2; exit 1; fi
echo '[icon-test] desktop identity and matching resolution beat unrelated larger icons'
