#!/bin/sh
# FiFi App Store — install an app.
# Resolves the latest .AppImage asset for a GitHub repo, downloads it to
# /fifi-data/apps/, makes it executable, and registers a desktop icon that
# launches it (via the existing desktop-shortcut system, fifi-desktop.conf).
#
# Usage: appstore-install.sh <source> <AppName>
#   <source>: owner/repo (GitHub) | codeberg:<owner/repo> |
#             gitlab:<url-encoded-project> |
#             url:<direct-AppImage-url> | file:<local-AppImage-path>
# Writes progress markers to <apps>/<AppName>.status: resolving|downloading|done|error
#
# FIFI_APPS_DIR / FIFI_DESKTOP_CONF override the target paths — the disk
# installer uses this to install onto the freshly-formatted data partition.
set -e
repo="$1"
name="$2"
[ -n "$repo" ] && [ -n "$name" ] || { echo "usage: appstore-install.sh <source> <AppName>" >&2; exit 2; }
case "$name" in .|..|*[!a-zA-Z0-9_.+-]*) echo "Invalid app name" >&2; exit 2;; esac
. "${FIFI_VERIFY_LIB:-/usr/share/fifi/verified-download.sh}"

APPS="${FIFI_APPS_DIR:-/fifi-data/apps}"
DESKTOP_CONF="${FIFI_DESKTOP_CONF:-/fifi-data/fifi-desktop.conf}"
mkdir -p "$APPS"
# Serialize installs so two requests cannot switch the same program or
# consume the same free space at once.
exec 9< "$APPS"
flock -x 9
if [ "${FIFI_UPDATE_ONLY:-0}" = 1 ] && [ ! -f "$APPS/$name.AppImage" ]; then
    echo "appstore-install: $name is no longer installed" >&2
    exit 1
fi
. "$(dirname "$0")/appimage-layout.sh"
status="$APPS/$name.status"
echo resolving > "$status"

# Budget for the measured archive plus unpacked files, rounded up.
case "$name" in
    LibreWolf) required_mib=1024;;
    LibreOffice) required_mib=2048;;
    *) required_mib=0;;
esac
# The download and expanded files coexist. Allow headroom for the desktop.
# On a live boot the target may be rootfs, which BusyBox df cannot resolve.
if [ "$required_mib" -gt 0 ] && ! stat -f -c '%a %S' "$APPS" 2>/dev/null |
    awk -v need="$required_mib" 'NF==2 {ok=($1*$2 >= need*1048576)} END {exit !ok}'; then
    echo error > "$status"
    echo "appstore-install: $name needs $required_mib MiB free to download and unpack safely" >&2
    exit 1
fi

# Search recent releases for the newest x86_64 asset. A repository may
# publish multiple products, with the newest release targeting another OS.
srcfile=""
expected_sha=""
allpairs=""
allurls=""
proj=""
case "$repo" in
file:*)
    # Offline bundles carry the hash beside each AppImage.
    srcfile="${repo#file:}"
    [ -f "$srcfile" ] || { echo error > "$status"; echo "no such file: $srcfile" >&2; exit 1; }
    expected_sha="$(awk 'NF {print $1; exit}' "$srcfile.sha256" 2>/dev/null || true)"
    allurls="file"
    ;;
url:*)
    echo error > "$status"
    echo "direct URL has no authenticated digest; install refused" >&2
    exit 1
    ;;
codeberg:*)
    allpairs="$(fifi_codeberg_appimage_pair "${repo#codeberg:}" || true)"
    ;;
gitlab:*)
    proj="${repo#gitlab:}"
    rel=$(curl -sL --max-time 30 "https://gitlab.com/api/v4/projects/$proj/releases?per_page=10" || true)
    allurls=$(printf '%s' "$rel" | grep -oE '"url":"[^"]*\.AppImage"' \
              | sed 's/^"url":"//;s/"$//')
    ;;
*)
    rel=$(curl -q --proto '=https' --proto-redir '=https' -fsSL --max-time 30 "https://api.github.com/repos/$repo/releases?per_page=30" || true)
    allpairs="$(printf '%s' "$rel" | fifi_github_appimage_pairs || true)"
    ;;
esac
if [ -n "${allpairs:-}" ]; then
    pair="$(fifi_pick_x86_64_pair "$allpairs")"
    url="${pair%|*}"
    expected_sha="${pair##*|}"
else
    # Prefer x86_64/amd64/linux; else any AppImage.
    url=$(printf '%s\n' "${allurls:-}" | grep -iE 'x86_64|amd64|linux' | head -1)
    [ -n "$url" ] || url=$(printf '%s\n' "${allurls:-}" | grep -viE 'arm|aarch|i386|i686' | head -1)
    [ -n "$url" ] || url=$(printf '%s\n' "${allurls:-}" | head -1)
fi

if [ -z "$url" ]; then echo error > "$status"; echo "no .AppImage asset for $repo" >&2; exit 1; fi
if [ -z "$expected_sha" ] && [ -n "${proj:-}" ]; then
    expected_sha="$(fifi_gitlab_package_sha256 "$proj" "$url" || true)"
fi
printf '%s\n' "$expected_sha" | grep -Eq '^[0-9a-fA-F]{64}$' || {
    echo error > "$status"
    echo "no trusted SHA-256 digest for $repo; install refused" >&2
    exit 1
}

dest="$APPS/$name.AppImage"
was_installed=0
[ -f "$dest" ] && was_installed=1   # update/reinstall, not a first install
ext="$APPS/$name.d"
program=$(fifi_app_tree "$ext") && [ ! -L "$dest" ] && [ ! -d "$dest" ] || {
    echo error > "$status"; echo "Unexpected app storage path" >&2; exit 1
}
stage=$(mktemp -d "$APPS/.install.XXXXXXXX") || { echo error > "$status"; exit 1; }
cleanup_install() {
    rc=$?
    trap - EXIT
    if [ -d "$stage/previous" ]; then
        if [ -e "$program" ] || ! mv -T "$stage/previous" "$program"; then
            echo "appstore-install: previous app kept in $stage/previous" >&2
            echo error > "$status"
            exit 1
        fi
    fi
    rm -rf "$stage"
    if [ "$rc" -ne 0 ]; then echo error > "$status"; fi
    exit "$rc"
}
trap cleanup_install EXIT
trap 'exit 1' INT TERM HUP
echo downloading > "$status"
image="$stage/$name.AppImage"
if [ -n "$srcfile" ]; then
    cp "$srcfile" "$image"
else
    curl -q --proto '=https' --proto-redir '=https' -fsSL --max-time 1800 "$url" -o "$image"
fi
fifi_verify_sha256 "$image" "$expected_sha" || {
    echo "SHA-256 mismatch for $name; install refused" >&2
    exit 1
}
chmod +x "$image"

# A new disk install has no previous version and is extracted on first launch.
# For the desktop, validate a fresh extraction before moving the old program.
# Browser profiles and other app data are siblings of squashfs-root.
if [ "${FIFI_DEFER_EXTRACTION:-0}" = 1 ] && [ "$was_installed" = 0 ] &&
   [ ! -e "$ext/squashfs-root" ]; then
    mv "$image" "$dest"
else
    echo extracting > "$status"
    USER_EXEC="${FIFI_USER_EXEC:-/bin/fifi-user-exec}"
    [ -x "$USER_EXEC" ] || { echo "Privilege-drop launcher missing" >&2; exit 1; }
    ( cd "$stage" && "$USER_EXEC" "./$name.AppImage" --appimage-extract 9<&- >/dev/null )
    extracted=$(fifi_extracted_app "$stage") || {
        echo "AppImage extraction did not produce a safe launcher" >&2; exit 1
    }
    mkdir -p "$ext"
    if [ -d "$program" ]; then
        mv -T "$program" "$stage/previous"
    fi
    mv -T "$extracted" "$program"
    if ! mv -T "$image" "$dest"; then
        mv -T "$program" "$extracted"
        exit 1
    fi
    rm -rf "$stage/previous"
fi

# Record the source spec + resolved URL for update checking, and clear any
# pending-update marker (we just installed the latest we could resolve).
printf '%s' "$repo" > "$APPS/$name.src"
printf '%s' "$url"  > "$APPS/$name.url"
printf '%s\n' "$expected_sha" > "$APPS/$name.sha256"
rm -f "$APPS/$name.update"

# Respect the root desktop entry's Icon identity and its matching high-resolution
# variants. File size cannot distinguish a suite icon from Writer/Math/etc.
icon_png="$APPS/$name.png"
# The helper is bundled beside this script in both the image and source tree.
. "$(dirname "$0")/app-icons.sh"
if best=$(fifi_app_icon_path "$ext/squashfs-root"); then
    cmp -s "$best" "$icon_png" || cp "$best" "$icon_png" 2>/dev/null || true
fi

# Per-app launcher: everything runs through fifi-run (shared runtime, uniform
# env), and the desktop-icon system only needs a plain executable path.
# Paths inside the launcher are the FINAL runtime paths (/fifi-data/...), even
# when installing onto a mounted target partition.
launcher="$APPS/$name.sh"
printf '#!/bin/sh\nexec /usr/share/fifi/fifi-run "/fifi-data/apps/%s.AppImage" "$@"\n' "$name" > "$launcher"
chmod +x "$launcher"

# Register a desktop icon (path<TAB>label; read by gui_desktop_load) — but only
# on a FIRST install. Updates/reinstalls never re-add it, so removing an icon
# from the desktop is a decision that sticks. The app always stays available
# in the launcher and the App Store's Installed tab regardless.
if [ "$was_installed" = 0 ]; then
    touch "$DESKTOP_CONF"
    if ! awk -F '\t' -v icon="icon=/fifi-data/apps/$name.sh" \
        '$1 == icon {found=1} END {exit !found}' "$DESKTOP_CONF"; then
        printf 'icon=%s\t%s\n' "/fifi-data/apps/$name.sh" "$name" >> "$DESKTOP_CONF"
    fi
fi

echo done > "$status"
echo "appstore-install: $name -> $dest"
