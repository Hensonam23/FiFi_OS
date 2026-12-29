#!/bin/sh
# FiFi App Store — uninstall an app installed by appstore-install.sh.
# Kills any running instance, deletes the AppImage + its extracted dir, icon,
# launcher, and status file, and removes its desktop-icon line.
#
# Usage: appstore-uninstall.sh <AppName>
# Writes progress to /fifi-data/apps/<AppName>.status: removing|gone|error
set -e
name="$1"
[ -n "$name" ] || { echo "usage: appstore-uninstall.sh <AppName>" >&2; exit 2; }

APPS="${FIFI_APPS_DIR:-/fifi-data/apps}"
case "$name" in .|..|*[!a-zA-Z0-9_.+-]*) echo "Invalid app name" >&2; exit 2;; esac
exec 9< "$APPS"
flock -x 9
status="$APPS/$name.status"
echo removing > "$status"

# Kill any running processes launched from this app's extracted dir.
needle="$APPS/$name.d/"
for c in /proc/[0-9]*/cmdline; do
    pid=${c#/proc/}; pid=${pid%/cmdline}
    # Match an actual executable under this app, never an unrelated command
    # line that happens to mention one of its files.
    exe=$(readlink "/proc/$pid/exe" 2>/dev/null) || continue
    case "$exe" in
        "$needle"*|"$APPS/$name.AppImage") kill -9 "$pid" 2>/dev/null || true ;;
    esac
done

# Remove files.
rm -f  "$APPS/$name.AppImage" "$APPS/$name.png" "$APPS/$name.sh"
rm -rf "$APPS/$name.d"
rm -f "$APPS/$name.src" "$APPS/$name.url" "$APPS/$name.sha256" "$APPS/$name.update"

# Strip the desktop-icon line(s) referencing this app (launcher or AppImage path).
conf="${FIFI_DESKTOP_CONF:-/fifi-data/fifi-desktop.conf}"
if [ -f "$conf" ]; then
    # /fifi-data is root-owned. The desktop user can write the existing
    # settings file, but cannot create or rename files in its parent.
    [ ! -L "$conf" ] || exit 1
    tmp=$(mktemp "$APPS/.desktop.XXXXXX")
    trap 'rm -f "$tmp"' EXIT
    awk -F '\t' -v base="icon=/fifi-data/apps/$name" \
        '$1 != base ".sh" && $1 != base ".AppImage"' "$conf" > "$tmp"
    cat "$tmp" > "$conf"
fi

rm -f "$status"
echo "appstore-uninstall: removed $name"
