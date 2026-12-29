#!/bin/sh
# Separate broker requests run concurrently. Hold the same lock from the
# pending check through publication so they cannot race on the boot pair.
fifi_lock_update() {
    # PID 1 creates the private directory before starting the desktop.
    exec 9<"${FIFI_UPDATE_LOCK:-/run/fifi-update}" || return 1
    if [ "${1:-}" = wait ]; then
        flock 9
        return
    fi
    flock -n 9 || {
        echo "An OS update or rollback is already in progress." >&2
        return 1
    }
}

# Public build identifiers are read by the desktop. The broker's private umask
# still applies to boot files, downloaded snapshots and all other state.
fifi_stage_build_id() (
    case "$2" in ''|*[!A-Za-z0-9._-]*) return 1 ;; esac
    tmp=$(mktemp "$1.XXXXXX") || return 1
    if printf '%s\n' "$2" > "$tmp" && chmod 0644 "$tmp"; then
        printf '%s\n' "$tmp"
    else
        rm -f "$tmp"
        return 1
    fi
)

fifi_write_build_id() (
    tmp=$(fifi_stage_build_id "$1" "$2") || return 1
    mv -fT "$tmp" "$1" || { rm -f "$tmp"; return 1; }
)
