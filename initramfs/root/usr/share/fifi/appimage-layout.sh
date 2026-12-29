#!/bin/sh
# An AppImage may extract a real squashfs-root, or an AppDir alongside the
# compatibility link squashfs-root -> ./AppDir. Never move a link itself.
fifi_app_tree() (
    [ ! -L "$1" ] || exit 1
    root="$1/squashfs-root"
    if [ -L "$root" ]; then
        case "$(readlink "$root")" in
            AppDir|./AppDir) root="$1/AppDir" ;;
            *) exit 1 ;;
        esac
        [ ! -L "$root" ] || exit 1
    fi
    [ ! -e "$root" ] || [ -d "$root" ] || exit 1
    printf '%s\n' "$root"
)

# AppRun can itself be a relative link into the package. Its executable
# must stay inside the tree when the tree moves to the installed location.
fifi_extracted_app() (
    root=$(fifi_app_tree "$1") || exit 1
    canonical=$(readlink -f "$root") || exit 1
    launcher=$(readlink -f "$root/AppRun") || exit 1
    case "$launcher" in "$canonical"/*) ;; *) exit 1 ;; esac
    [ -f "$launcher" ] && [ -x "$launcher" ] || exit 1
    printf '%s\n' "$root"
)
