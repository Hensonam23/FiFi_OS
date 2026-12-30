#!/bin/sh
# FiFi App Store — update checker.
# For each installed app that recorded a source (<Name>.src) and installed URL
# (<Name>.url), re-resolve the latest x86_64 AppImage URL and compare. If it
# differs, an update is available → touch <Name>.update (containing the new URL);
# otherwise remove any stale <Name>.update. The App Store shows an Update button
# when <Name>.update exists.
#
# Usage: appstore-update-check.sh [AppName]   (no arg = check all installed apps)
APPS="${FIFI_APPS_DIR:-/fifi-data/apps}"
. "${FIFI_VERIFY_LIB:-/usr/share/fifi/verified-download.sh}"

# pick best x86_64 AppImage from a newline-separated URL list
pick() {
    u=$(printf '%s\n' "$1" | grep -iE 'x86_64|amd64|linux' | head -1)
    [ -n "$u" ] || u=$(printf '%s\n' "$1" | grep -viE 'arm|aarch|i386|i686' | head -1)
    [ -n "$u" ] || u=$(printf '%s\n' "$1" | head -1)
    printf '%s' "$u"
}

# resolve latest download URL for a source spec (same logic as appstore-install.sh)
resolve() {
    spec="$1"
    case "$spec" in
    url:*)
        return 1 ;;
    codeberg:*)
        fifi_codeberg_appimage_pair "${spec#codeberg:}" ;;
    gitlab:*)
        # LibreWolf moved its AppImage releases away from GitLab in June 2026.
        # Existing installations retain the historical source in <Name>.src,
        # so transparently migrate them when checking for an update.
        if [ "$spec" = "gitlab:librewolf-community%2Fbrowser%2Fappimage" ]; then
            fifi_codeberg_appimage_pair "librewolf/bsys6"
            return
        fi
        proj="${spec#gitlab:}"
        rel=$(curl -sL --max-time 30 "https://gitlab.com/api/v4/projects/$proj/releases?per_page=10")
        url="$(pick "$(printf '%s' "$rel" | grep -oE '"url":"[^"]*\.AppImage"' | sed 's/^"url":"//;s/"$//')")"
        sha="$(fifi_gitlab_package_sha256 "$proj" "$url")"
        [ -n "$url" ] && [ -n "$sha" ] && printf '%s|%s' "$url" "$sha" ;;
    *)
        rel=$(curl -q --proto '=https' --proto-redir '=https' -fsSL --max-time 30 "https://api.github.com/repos/$spec/releases?per_page=30")
        fifi_pick_x86_64_pair "$(printf '%s' "$rel" | fifi_github_appimage_pairs)" ;;
    esac
}

check_one() {
    n="$1"
    case "$n" in ''|.|..|*[!a-zA-Z0-9_.+-]*) return 1 ;; esac
    if [ ! -f "$APPS/$n.AppImage" ] || [ ! -f "$APPS/$n.src" ]; then
        rm -f "$APPS/$n.update"
        return 0
    fi
    cur=$(cat "$APPS/$n.url" 2>/dev/null)
    cur_sha=$(cat "$APPS/$n.sha256" 2>/dev/null)
    source_spec=$(cat "$APPS/$n.src")
    pair=$(resolve "$source_spec")
    # A removal may have finished while the network request was running.
    [ -f "$APPS/$n.AppImage" ] && [ -f "$APPS/$n.src" ] || return 0
    new="${pair%|*}"
    new_sha="${pair##*|}"
    # Resolution failed (offline / API error): keep any existing marker rather
    # than wrongly clearing a previously detected update.
    [ -n "$new" ] || return 0
    if [ "$source_spec" = "gitlab:librewolf-community%2Fbrowser%2Fappimage" ]; then
        printf '%s' 'codeberg:librewolf/bsys6' > "$APPS/$n.src"
    fi
    if [ "$new" != "$cur" ] || [ "$new_sha" != "$cur_sha" ]; then
        printf '%s|%s' "$new" "$new_sha" > "$APPS/$n.update"
        echo "update available: $n"
    else
        rm -f "$APPS/$n.update"
    fi
}

if [ -n "$1" ]; then
    check_one "$1"
else
    for f in "$APPS"/*.src; do
        [ -f "$f" ] || continue
        b=$(basename "$f" .src)
        check_one "$b"
    done
fi
echo "appstore-update-check: done"
