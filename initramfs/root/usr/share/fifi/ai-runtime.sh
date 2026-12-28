# Shared local-AI policy, sourced after dropping to the desktop user.
AI_DIR=${AI_DIR:-/fifi-data/ai}
AI_PROFILE=${AI_PROFILE:-/fifi-data/system-profile}
BASE=${BASE:-http://127.0.0.1:8080}

ai_ready() {
    curl -q --noproxy '*' -fsS -m 1 "$BASE/health" 2>/dev/null |
        grep -Eq '"status"[[:space:]]*:[[:space:]]*"ok"'
}

ai_select_device() {
    DEVICE=none
    if [ "$(cat "$AI_PROFILE" 2>/dev/null)" = play ] ||
       [ "${FIFI_AI_DEVICE:-auto}" = none ]; then
        return 0
    fi
    ai_devices=$(DISPLAY=${DISPLAY:-:0} XDG_RUNTIME_DIR=${XDG_RUNTIME_DIR:-/tmp} "$1" --list-devices 2>/dev/null || true)
    if [ "${FIFI_AI_DEVICE:-auto}" != auto ]; then
        ai_device=$(printf '%s\n' "$ai_devices" | awk -v id="$FIFI_AI_DEVICE:" '$1==id {sub(/:$/, "", $1); print $1; exit}')
    else
        ai_device=$(printf '%s\n' "$ai_devices" | awk '/^[[:space:]]*Vulkan[0-9]+:/ && /NVIDIA/ {sub(/:$/, "", $1); print $1; exit}')
        [ -n "$ai_device" ] || ai_device=$(printf '%s\n' "$ai_devices" | awk '/^[[:space:]]*Vulkan[0-9]+:/ && !/llvmpipe|lavapipe|software/ {sub(/:$/, "", $1); print $1; exit}')
    fi
    DEVICE=${ai_device:-none}
    # With NVIDIA 615 and the bundled Vulkan backend, cooperative matrix 2
    # took ~60 s per prompt batch on the RTX 4070. Keep GPU offload and
    # the regular matrix kernels. Never apply this to Intel or CPU inference.
    if printf '%s\n' "$ai_devices" | awk -v id="$DEVICE:" '
        $1 == id && /NVIDIA/ {found=1} END {exit !found}'; then
        export GGML_VK_DISABLE_COOPMAT2=1
    fi
}

# Compatibility for an older terminal that is still running during an update.
ai_choose_device() (
    ai_select_device "$1"
    echo "$DEVICE"
)

ai_read_state() {
    [ -r "$AI_DIR/server.state" ] || return 1
    IFS=' ' read -r AI_SERVER_PID AI_SERVER_START AI_SERVER_DEVICE AI_SERVER_PROFILE ai_extra < "$AI_DIR/server.state" || return 1
    case "$AI_SERVER_PID:$AI_SERVER_START" in *[!0-9:]*|:*|*:) return 1;; esac
    [ "$AI_SERVER_PID" -gt 1 ] && [ -z "$ai_extra" ] || return 1
    [ -r "/proc/$AI_SERVER_PID/stat" ] || return 1
    [ "$(awk '{print $22}' "/proc/$AI_SERVER_PID/stat" 2>/dev/null)" = "$AI_SERVER_START" ] || return 1
    [ "$(awk '/^Uid:/{print $2}' "/proc/$AI_SERVER_PID/status" 2>/dev/null)" = "$(id -u)" ] || return 1
    case "$(readlink "/proc/$AI_SERVER_PID/exe" 2>/dev/null)" in */llama-server|*/llama-server\ \(deleted\)) ;; *) return 1;; esac
    return 0
}

ai_apply_profile() {
    # Wait for an active answer, then release the resident model's VRAM. A
    # subsequent AI request starts on the CPU while Play remains selected.
    while :; do
        ai_read_state || return 0
        if [ "$(cat "$AI_PROFILE" 2>/dev/null)" = play ]; then
            [ "$AI_SERVER_DEVICE" != none ] || return 0
        else
            [ "$AI_SERVER_PROFILE" = play ] || return 0
        fi
        ai_slots=$(curl -q --noproxy '*' -fsS -m 2 "$BASE/slots" 2>/dev/null || true)
        if printf '%s' "$ai_slots" | grep -q '"is_processing"' &&
           ! printf '%s' "$ai_slots" | grep -Eq '"is_processing"[[:space:]]*:[[:space:]]*true'; then
            ai_pid=$AI_SERVER_PID; ai_start=$AI_SERVER_START
            ai_read_state && [ "$AI_SERVER_PID:$AI_SERVER_START" = "$ai_pid:$ai_start" ] || return 0
            kill -TERM "$ai_pid" 2>/dev/null || true
            ai_wait=0
            while ai_read_state && [ "$AI_SERVER_PID:$AI_SERVER_START" = "$ai_pid:$ai_start" ] && [ "$ai_wait" -lt 40 ]; do
                sleep 0.1; ai_wait=$((ai_wait+1))
            done
            return 0
        fi
        sleep 1
    done
}
