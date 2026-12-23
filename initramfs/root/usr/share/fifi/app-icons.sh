# Select the publisher's application identity, not the largest unrelated PNG.
fifi_icon_is_png() {
    [ "$(head -c 8 "$1" | od -An -tx1 | tr -d ' \n')" = 89504e470d0a1a0a ]
}

fifi_icon_candidate() (
    resolved=$(readlink -f "$2") || exit 1
    case "$resolved" in "$1"/*) ;; *) exit 1;; esac
    [ -f "$resolved" ] && fifi_icon_is_png "$resolved" || exit 1
    printf '%s\n' "$resolved"
)

fifi_app_icon_path() (
    root=$(readlink -f "$1") || exit 1
    [ -d "$root" ] || exit 1
    icon_id=""
    for desktop in "$root"/*.desktop; do
        [ -f "$desktop" ] || continue
        icon_id=$(awk '/^\[/{entry=($0=="[Desktop Entry]")} entry && /^Icon=/{sub(/^Icon=/, "");sub(/\r$/, "");print;exit}' "$desktop")
        case "$icon_id" in ''|*[!A-Za-z0-9_.-]*) icon_id="";; *) break;; esac
    done
    if [ -z "$icon_id" ] && [ -L "$root/.DirIcon" ]; then
        target=$(readlink "$root/.DirIcon")
        icon_id=${target##*/}; icon_id=${icon_id%.png}
        case "$icon_id" in ''|*[!A-Za-z0-9_.-]*) icon_id="";; esac
    fi
    if [ -n "$icon_id" ]; then
        for size in 512 256 128 96 64 48 32; do
            path="$root/usr/share/icons/hicolor/${size}x${size}/apps/$icon_id.png"
            fifi_icon_candidate "$root" "$path" && exit 0
        done
        fifi_icon_candidate "$root" "$root/$icon_id.png" && exit 0
    fi
    fifi_icon_candidate "$root" "$root/.DirIcon" && exit 0
    exit 1
)
