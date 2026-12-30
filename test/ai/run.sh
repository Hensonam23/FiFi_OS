#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
TMP="$(mktemp -d)"
test_pid=""; policy_pid=""
cleanup() {
    [[ -z "$policy_pid" ]] || kill "$policy_pid" 2>/dev/null || true
    [[ -z "$test_pid" ]] || kill "$test_pid" 2>/dev/null || true
    rm -rf "$TMP"
}
trap cleanup EXIT
AI_DIR="$TMP"; AI_PROFILE="$TMP/profile"; BASE=http://127.0.0.1:8080
export AI_TEST_DEVICES="$TMP/devices"
cat > "$TMP/runtime" <<'SH'
#!/bin/sh
cat "$AI_TEST_DEVICES"
SH
chmod 755 "$TMP/runtime"
printf 'general\n' > "$AI_PROFILE"
printf 'Available devices:\n  Vulkan0: Intel Graphics\n  Vulkan1: NVIDIA RTX (8192 MiB)\n' > "$AI_TEST_DEVICES"
. "$ROOT/initramfs/root/usr/share/fifi/ai-runtime.sh"
select_backend() (
    unset GGML_VK_DISABLE_COOPMAT2
    ai_select_device "$TMP/runtime"
    printf '%s:%s\n' "$DEVICE" "${GGML_VK_DISABLE_COOPMAT2:-default}"
)
[[ "$(select_backend)" = Vulkan1:1 ]]
FIFI_AI_DEVICE=Vulkan0; export FIFI_AI_DEVICE
[[ "$(select_backend)" = Vulkan0:default ]]
printf 'play\n' > "$AI_PROFILE"
[[ "$(select_backend)" = none:default ]]
printf 'general\n' > "$AI_PROFILE"
FIFI_AI_DEVICE=none
[[ "$(select_backend)" = none:default ]]
unset FIFI_AI_DEVICE
printf 'Available devices:\n  Vulkan0: llvmpipe (software)\n' > "$AI_TEST_DEVICES"
[[ "$(select_backend)" = none:default ]]

curl() {
    case "$*" in
        */health*) cat "$TMP/health";;
        */slots*) cat "$TMP/slots";;
        *) return 1;;
    esac
}
printf '{"status":"loading model"}\n' > "$TMP/health"
if ai_ready; then echo 'A loading model was reported ready' >&2; exit 1; fi
printf '{"status": "ok"}\n' > "$TMP/health"
ai_ready

cp "$(command -v sleep)" "$TMP/llama-server"
start_fake() {
    "$TMP/llama-server" 30 & test_pid=$!
    local start
    start="$(awk '{print $22}' "/proc/$test_pid/stat")"
    printf '%s %s %s %s\n' "$test_pid" "$start" "$1" "$2" > "$AI_DIR/server.state"
}
printf 'play\n' > "$AI_PROFILE"
printf '[{"is_processing":true}]\n' > "$TMP/slots"
start_fake Vulkan1 general
ai_read_state
ai_apply_profile & policy_pid=$!
sleep 0.2
kill -0 "$test_pid"  # A running answer must finish before VRAM is released.
printf '[{"is_processing":false}]\n' > "$TMP/slots"
wait "$policy_pid"; policy_pid=""
if wait "$test_pid"; then echo 'GPU server was not released' >&2; exit 1; fi
test_pid=""

start_fake none play
ai_apply_profile
kill -0 "$test_pid"  # CPU inference remains available in Play.
printf 'general\n' > "$AI_PROFILE"
ai_apply_profile
if wait "$test_pid"; then echo 'Play CPU server was not retired' >&2; exit 1; fi
test_pid=""

start_fake Vulkan1 general
printf '%s 0 Vulkan1 general\n' "$test_pid" > "$AI_DIR/server.state"
printf 'play\n' > "$AI_PROFILE"
ai_apply_profile
kill -0 "$test_pid"  # A stale PID/start-time pair must never be signalled.
kill "$test_pid"; wait "$test_pid" || true; test_pid=""
sh -n "$ROOT/initramfs/root/usr/bin/fifi-ai-serve" \
      "$ROOT/initramfs/root/usr/bin/fifi-ai" \
      "$ROOT/initramfs/root/usr/share/fifi/ai-runtime.sh"
echo '[ai-test] GPU selection, readiness, active requests, Play policy and PID reuse checks PASS'

gcc -std=c11 -O2 -Wall -Wextra -Werror "$ROOT/fifi/platform/linux/fifi-memory.c" \
    -lsqlite3 -lcrypto -lz -o "$TMP/memory"
gcc -std=c11 -O2 -Wall -Wextra -Werror "$ROOT/fifi/platform/linux/fifi-memory.c" \
    "$ROOT/test/ai/history-lock.c" -Wl,--wrap=sqlite3_exec -lsqlite3 -lcrypto -lz -o "$TMP/locked-memory"
mkdir "$TMP/lock-home"
HOME="$TMP/lock-home" "$TMP/locked-memory" latest chat > /dev/null
printf 'test' | HOME="$TMP/lock-home" "$TMP/locked-memory" begin 1 > /dev/null
gcc -std=c11 -O2 -Wall -Wextra -Werror -I/usr/include/libxml2 \
    "$ROOT/test/ai/search.c" -lcurl -lxml2 -o "$TMP/search"
"$TMP/search" > "$TMP/results"
printf '[1] Getting & started\nhttps://docs.example/index\nStep one\n' | cmp - "$TMP/results"
python3 "$ROOT/test/ai/history.py" "$TMP/memory"
export FIFI_TEST_MEMORY="$TMP/memory"
bash "$ROOT/test/ai/agent-support.sh"
gcc -std=c11 -O2 -Wall -Wextra -Werror -Wno-unused-parameter \
    "$ROOT/test/ai/chat.c" -o "$TMP/chat"
HOME="$TMP" "$TMP/chat"
bash "$ROOT/test/ai/model-update.sh"
