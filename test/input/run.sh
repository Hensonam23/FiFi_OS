#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"

echo "[test-input] libinput APIs are called only for compatible event types"
grep -Fq 'bool is_pointer = type == LIBINPUT_EVENT_POINTER_MOTION' \
    "$ROOT/fifi/platform/linux/input.c"
grep -Fq 'libinput_event_pointer_get_scroll_value_v120(' \
    "$ROOT/fifi/platform/linux/input.c"
grep -Fq 'dup2(nullfd, STDERR_FILENO)' \
    "$ROOT/fifi/platform/linux/fifi-wifi-ctl.c"
grep -Fq '"-p", "/var/run/wpa_supplicant"' \
    "$ROOT/fifi/platform/linux/fifi-wifi-ctl.c"
grep -Fq 'if (pointer_ci >= 0 && !g_wl_clients[pointer_ci].pointer_id)' \
    "$ROOT/fifi/platform/linux/wayland.c"
grep -Fq 'replacement pointer receives a fresh' \
    "$ROOT/fifi/platform/linux/wayland.c"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

gcc -std=c11 -O2 -D_GNU_SOURCE -ffunction-sections -fdata-sections \
    -I"$ROOT/fifi/platform/linux/include" -I"$ROOT/kernel/include" \
    $(pkg-config --cflags libinput) "$ROOT/test/input/mute-key.c" \
    -Wl,--gc-sections -o "$TMP/mute-key"
gcc -std=c11 -O2 -D_GNU_SOURCE -ffunction-sections -fdata-sections \
    -I"$ROOT/fifi/platform/linux/include" -I"$ROOT/kernel/include" \
    -I"$ROOT/kernel/src" "$ROOT/test/input/gui-click.c" \
    -Wl,--gc-sections -o "$TMP/gui-click"
gcc -std=c11 -O2 -D_GNU_SOURCE -ffunction-sections -fdata-sections \
    -I"$ROOT/fifi/platform/linux/include" -I"$ROOT/kernel/include" \
    $(pkg-config --cflags libinput) "$ROOT/test/input/pointer-buttons.c" \
    -Wl,--gc-sections -o "$TMP/pointer-buttons"
"$TMP/pointer-buttons"
"$TMP/gui-click"
"$TMP/mute-key"
gcc -std=c11 -O2 -D_GNU_SOURCE -ffunction-sections -fdata-sections \
    -I"$ROOT/kernel/include" "$ROOT/test/input/audio-mute.c" \
    -Wl,--gc-sections -lm -o "$TMP/audio-mute"
"$TMP/audio-mute"

cat > "$TMP/touchpad-axis.c" <<'EOF'
#include "fifi/platform/linux/include/touchpad_axis.h"

int main(void) {
    touchpad_axis_state_t axes;
    touchpad_axis_reset(&axes);
    touchpad_axis_set_x(&axes, 100);
    touchpad_axis_set_y(&axes, 200);

    /* A later evdev batch may report only X; Y must remain available. */
    touchpad_axis_set_x(&axes, 125);
    if (axes.x[0] != 125 || axes.y[0] != 200) return 1;

    /* MT_SLOT persists until Linux reports another slot selection. */
    touchpad_axis_select_slot(&axes, 1);
    touchpad_axis_set_x(&axes, 300);
    touchpad_axis_set_y(&axes, 400);
    touchpad_axis_set_x(&axes, 325);
    if (axes.x[1] != 325 || axes.y[1] != 400 || axes.current_slot != 1) return 2;

    touchpad_axis_reset(&axes);
    if (axes.x[0] != -1 || axes.y[0] != -1 || axes.x[1] != -1 ||
        axes.y[1] != -1 || axes.current_slot != 0) return 3;
    return 0;
}
EOF

gcc -std=c11 -Wall -Wextra -Werror -I"$ROOT" \
    "$TMP/touchpad-axis.c" -o "$TMP/touchpad-axis"
"$TMP/touchpad-axis"
grep -Fq 'touchpad_axis_state_t axes' "$ROOT/fifi/platform/linux/input.c"
grep -Fq 'touchpad_axis_select_slot(&dev->axes, cur_slot)' \
    "$ROOT/fifi/platform/linux/input.c"
echo "[input-test] persistent touchpad axes and MT slots passed"

cat > "$TMP/touchpad-motion.c" <<'EOF'
#include "fifi/platform/linux/include/touchpad_motion.h"

int main(void) {
    touchpad_motion_state_t motion;
    int32_t dx, dy;
    touchpad_motion_reset(&motion);

    /* First contact is an anchor, never a cursor jump. */
    if (touchpad_motion_update(&motion, 1000, 500, 4000, 1000, 0, 0,
                               2000, 1000, &dx, &dy)) return 1;

    /* Equal normalized X/Y movement must cover the same fraction of each
     * screen axis even when the hardware ranges differ. Motion is immediate. */
    if (!touchpad_motion_update(&motion, 1040, 510, 4000, 1000, 0, 0,
                                2000, 1000, &dx, &dy)) return 2;
    if (dx != 30 || dy != 15) return 3;

    /* Slow subpixel motion accumulates instead of being rounded away. */
    touchpad_motion_reset(&motion);
    touchpad_motion_update(&motion, 0, 0, 4000, 4000, 0, 0,
                           1000, 1000, &dx, &dy);
    for (int i = 1; i <= 3; ++i) {
        if (touchpad_motion_update(&motion, i, 0, 4000, 4000, 0, 0,
                                   1000, 1000, &dx, &dy)) return 4;
    }
    if (!touchpad_motion_update(&motion, 4, 0, 4000, 4000, 0, 0,
                                1000, 1000, &dx, &dy) || dx != 1) return 5;

    /* A contact discontinuity re-anchors without crossing the screen. */
    if (touchpad_motion_update(&motion, 1000, 1000, 4000, 4000, 0, 0,
                               1000, 1000, &dx, &dy)) return 6;
    if (touchpad_motion_update(&motion, 1001, 1001, 4000, 4000, 0, 0,
                               1000, 1000, &dx, &dy)) return 7;

    /* Hardware-declared fuzz suppresses stationary chatter without averaging
     * genuine movement across later frames. */
    touchpad_motion_reset(&motion);
    touchpad_motion_update(&motion, 100, 100, 1000, 1000, 3, 3,
                           1000, 1000, &dx, &dy);
    if (touchpad_motion_update(&motion, 102, 98, 1000, 1000, 3, 3,
                               1000, 1000, &dx, &dy)) return 8;
    if (!touchpad_motion_update(&motion, 108, 100, 1000, 1000, 3, 3,
                                1000, 1000, &dx, &dy) || dx != 6 || dy != 0)
        return 9;
    return 0;
}
EOF

gcc -std=c11 -Wall -Wextra -Werror -I"$ROOT" \
    "$TMP/touchpad-motion.c" -o "$TMP/touchpad-motion"
"$TMP/touchpad-motion"
grep -Fq '#include "touchpad_motion.h"' "$ROOT/fifi/platform/linux/input.c"
grep -Fq 'dev->x_max - dev->x_min + 1' "$ROOT/fifi/platform/linux/input.c"
grep -Fq 'dev->x_fuzz, dev->y_fuzz' "$ROOT/fifi/platform/linux/input.c"
grep -Fq 'input_has_rel_companion(phys)' \
    "$ROOT/fifi/platform/linux/input.c"
! grep -Fq 'ema_x_q8' "$ROOT/fifi/platform/linux/input.c"
echo "[input-test] touchpad motion is immediate and axis-correct"

cat > "$TMP/event-handoff.c" <<'EOF'
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include "fifi/compositor/event_handoff.h"

static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
static fifi_event_handoff_t handoff = FIFI_EVENT_HANDOFF_INIT;
static atomic_bool processed = ATOMIC_VAR_INIT(false);

static void *event_thread(void *unused) {
    (void)unused;
    fifi_event_handoff_request(&handoff);
    pthread_mutex_lock(&mx);
    fifi_event_handoff_acquired(&handoff);
    atomic_store_explicit(&processed, true, memory_order_release);
    pthread_mutex_unlock(&mx);
    return NULL;
}

int main(void) {
    pthread_t thread;
    pthread_mutex_lock(&mx); /* model a software render in progress */
    if (pthread_create(&thread, NULL, event_thread, NULL) != 0) return 1;
    while (!fifi_event_handoff_is_waiting(&handoff)) {}

    fifi_event_handoff_yield(&handoff, &mx);
    bool event_ran = atomic_load_explicit(&processed, memory_order_acquire);
    pthread_mutex_unlock(&mx);
    pthread_join(thread, NULL);
    return event_ran ? 0 : 2;
}
EOF

gcc -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -I"$ROOT" \
    "$TMP/event-handoff.c" -o "$TMP/event-handoff" -lpthread
"$TMP/event-handoff"

input_line="$(grep -n '^        input_poll_motion();' "$ROOT/fifi/compositor/main.c" | cut -d: -f1)"
ipc_line="$(grep -n '^        ipc_poll();' "$ROOT/fifi/compositor/main.c" | cut -d: -f1)"
test "$input_line" -lt "$ipc_line"
echo "[input-test] compositor yields to input and reads evdev first"

grep -Fq 'DRM_MODE_CURSOR_BO' "$ROOT/fifi/platform/linux/drm.c"
grep -Fq 'DRM_MODE_CURSOR_MOVE' "$ROOT/fifi/platform/linux/drm.c"
grep -Fq 'while (pthread_mutex_trylock(&g_mx) != 0)' \
    "$ROOT/fifi/compositor/main.c"
grep -Fq 'input_flush_deferred_clicks();' "$ROOT/fifi/compositor/main.c"
grep -Fq 'pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE)' \
    "$ROOT/fifi/platform/linux/input.c"
echo "[input-test] KMS cursor keeps draining input during slow frames"

grep -Fq 'pointer_thread_fn' "$ROOT/fifi/compositor/main.c"
grep -Fq 'input_get_pointer_fds(pointer_fds, 64)' \
    "$ROOT/fifi/compositor/main.c"
grep -Fq 'input_poll_controls();' "$ROOT/fifi/compositor/main.c"
grep -Fq 'input_poll_mode(false, true)' "$ROOT/fifi/platform/linux/input.c"
grep -Fq 'pthread_join(pointer_tid, NULL)' "$ROOT/fifi/compositor/main.c"
echo "[input-test] pointer evdev has an independent event-driven thread"

# Pointer readers must stop at each kernel report. Draining through several
# SYN_REPORT boundaries collapses a batched touchpad gesture into one jump and
# makes the hardware cursor visibly stall between those jumps.
test "$(grep -c 'if (ev.code == SYN_REPORT) break;' \
    "$ROOT/fifi/platform/linux/input.c")" -eq 2
test "$(grep -c 'ev.code == SYN_DROPPED' \
    "$ROOT/fifi/platform/linux/input.c")" -eq 2
grep -Fq 'touchpad_motion_reset(&dev->motion);' \
    "$ROOT/fifi/platform/linux/input.c"
echo "[input-test] every evdev motion report reaches the hardware cursor"

grep -Fq 'mouse_scroll_pending() ||' "$ROOT/fifi/compositor/main.c"
grep -Fq 'input_add_scroll(scroll);' "$ROOT/fifi/platform/linux/input.c"
grep -Fq 'bool mouse_scroll_pending(void)' "$ROOT/fifi/platform/linux/input.c"
echo "[input-test] stationary wheel input is accumulated and delivered immediately"

grep -Fq 'inotify_add_watch(g_hotplug_fd, "/dev/input"' \
    "$ROOT/fifi/platform/linux/input.c"
grep -Fq 'if (input_hotplug_pending())' "$ROOT/fifi/compositor/main.c"
! grep -Fq '_rescan_ticks' "$ROOT/fifi/compositor/main.c"
echo "[input-test] device rescans happen only after hotplug notifications"

grep -Fq 'rebuilt libinput context after device removal' \
    "$ROOT/fifi/platform/linux/input.c"
grep -Fq 'libinput_unref(old);' "$ROOT/fifi/platform/linux/input.c"
echo "[input-test] libinput hot-unplug drops stale queued device state"

grep -Fq 'input_remove_touchpad_abs_fallback(phys)' \
    "$ROOT/fifi/platform/linux/input.c"
grep -Fq '[input] rescan: raw touchpad still skipped' \
    "$ROOT/fifi/platform/linux/input.c"
grep -Fq 'dev->is_touchpad = is_pointer && !is_direct;' \
    "$ROOT/fifi/platform/linux/input.c"
grep -Fq 'using kernel REL companion' "$ROOT/fifi/platform/linux/input.c"
echo "[input-test] kernel relative touchpad motion wins across rescans"

SEND_LOGS="$ROOT/initramfs/root/bin/send-logs"
grep -Fq "ip -4 addr show scope global" "$SEND_LOGS"
grep -Fq "tail -n 2000 /fifi-data/compositor.log" "$SEND_LOGS"
grep -Fq "cat /fifi-data/wifi-scan.log" "$SEND_LOGS"
grep -Fq "tail -n 500 /fifi-data/admin-broker.log" "$SEND_LOGS"
grep -Fq "nc -w 15" "$SEND_LOGS"
! grep -Fq "udhcpc" "$SEND_LOGS"
echo "[input-test] log transfer preserves the active Wi-Fi connection"

WIFI_DIAGNOSTICS="$ROOT/initramfs/root/bin/wifi-diagnostics"
test -x "$WIFI_DIAGNOSTICS"
grep -Fq 'fifi-admin wifi scan "$interface"' "$WIFI_DIAGNOSTICS"
grep -Fq 'cat /fifi-data/admin-broker.log' "$WIFI_DIAGNOSTICS"
grep -Fq "rtw89|iwlwifi|ath11k|brcm" "$WIFI_DIAGNOSTICS"
echo "[input-test] offline Wi-Fi diagnostics expose broker and scan failures"

grep -Fq '#include <libinput.h>' "$ROOT/fifi/platform/linux/input.c"
grep -Fq 'libinput_event_pointer_get_dx(pointer)' \
    "$ROOT/fifi/platform/linux/input.c"
grep -Fq 'LIBINPUT_CONFIG_ACCEL_PROFILE_FLAT' \
    "$ROOT/fifi/platform/linux/input.c"
grep -Fq 'LIBINPUT_CONFIG_ACCEL_PROFILE_ADAPTIVE' \
    "$ROOT/fifi/platform/linux/input.c"
grep -Fq 'libinput primary backend active' "$ROOT/fifi/platform/linux/input.c"
grep -Fq 'input_record_backend("libinput")' "$ROOT/fifi/platform/linux/input.c"
grep -Fq 'FIFI_SELFTEST FAIL input-backend=' "$ROOT/initramfs/root/init"
grep -Fq 'input=libinput' "$ROOT/initramfs/root/init"
grep -Fq 'poll_pointer && !g_libinput' "$ROOT/fifi/platform/linux/input.c"
grep -Fq 'input_path_is_kernel_touchpad_companion(path)' \
    "$ROOT/fifi/platform/linux/input.c"
grep -Fq 'pkg-config --libs libinput' "$ROOT/fifi/compositor/Makefile"
! grep -Fq '$(CC) -static $(OBJS)' "$ROOT/fifi/compositor/Makefile"
grep -Fq 'cp -a /usr/share/libinput' "$ROOT/scripts/build-initramfs.sh"
grep -Fq 'rm -f "$COMP_BIN"' "$ROOT/scripts/build-initramfs.sh"
grep -Fq 'ERROR: fifi-compositor build failed' "$ROOT/scripts/build-initramfs.sh"
grep -Fq 'ERROR: compositor has an unresolved runtime library' \
    "$ROOT/scripts/build-initramfs.sh"
grep -Fq 'cp -L "$UDEVD_BIN" "$STAGE/usr/lib/systemd/systemd-udevd"' \
    "$ROOT/scripts/build-initramfs.sh"
grep -Fq '"$STAGE/usr/lib/udev/rules.d"' "$ROOT/scripts/build-initramfs.sh"
grep -Fq '60-input-id.rules' "$ROOT/scripts/build-initramfs.sh"
grep -Fq 'systemd-udevd --daemon --resolve-names=never' \
    "$ROOT/initramfs/root/init"
grep -Fq 'udevadm trigger --subsystem-match=input' "$ROOT/initramfs/root/init"
grep -Fq 'grub libinput' "$ROOT/.github/workflows/linux-desktop.yml"
echo "[input-test] mouse and touchpad use packaged libinput with raw fallback"

grep -Fq 'FIFI_INPUT_KEY_MOUSE_SPEED "mouse_speed"' \
    "$ROOT/fifi/shared/theme.h"
grep -Fq 'FIFI_INPUT_KEY_TOUCHPAD_SPEED "touchpad_speed"' \
    "$ROOT/fifi/shared/theme.h"
grep -Fq 'tracked->is_touchpad ? g_touchpad_speed : g_mouse_speed' \
    "$ROOT/fifi/platform/linux/input.c"
grep -Fq 'libinput_device_config_accel_set_speed' \
    "$ROOT/fifi/platform/linux/input.c"
grep -Fq 'if (input_settings_reload) input_settings_reload();' \
    "$ROOT/kernel/src/gui.c"
grep -Fq 'st.st_mtim.tv_nsec == g_settings_mtime_nsec' \
    "$ROOT/kernel/src/gui.c"
grep -Fq 'draw_speed_slider(fb, "Mouse speed:"' \
    "$ROOT/fifi/apps/settings/settings.c"
grep -Fq 'draw_speed_slider(fb, "Touchpad speed:"' \
    "$ROOT/fifi/apps/settings/settings.c"
echo "[input-test] mouse and touchpad speeds persist and apply independently"

grep -Fq 'libinput_event_pointer_get_dx_unaccelerated(pointer)' \
    "$ROOT/fifi/platform/linux/input.c"
grep -Fq 'input_consume_relative_motion(&rel_dx, &rel_dy,' \
    "$ROOT/fifi/compositor/main.c"
grep -Fq '"zwp_relative_pointer_manager_v1", 1' \
    "$ROOT/fifi/platform/linux/wayland.c"
grep -Fq '"zwp_pointer_constraints_v1", 1' \
    "$ROOT/fifi/platform/linux/wayland.c"
grep -Fq 'ZWP_REL_POINTER_MOTION' "$ROOT/fifi/platform/linux/wayland.c"
grep -Fq 'ZWP_LOCKED_EVENT_LOCKED' "$ROOT/fifi/platform/linux/wayland.c"
grep -Fq 'ZWP_CONFINED_EVENT_CONFINED' "$ROOT/fifi/platform/linux/wayland.c"
grep -Fq 'wayland_pointer_locked() || wl_top' \
    "$ROOT/fifi/compositor/main.c"
grep -Fq 'drm_cursor_set_visible(!any_locked);' \
    "$ROOT/fifi/platform/linux/wayland.c"
echo "[input-test] Wayland games receive relative and constrained pointers"

grep -Fq 'g_pointer_unlock_requested = true;' \
    "$ROOT/fifi/platform/linux/input.c"
grep -Fq 'wayland_release_pointer_lock();' "$ROOT/fifi/compositor/main.c"
grep -Fq 'constraint->exhausted = true;' \
    "$ROOT/fifi/platform/linux/wayland.c"
grep -Fq 'pointer lock released by Super+Esc' \
    "$ROOT/fifi/platform/linux/wayland.c"
echo "[input-test] Super+Esc safely releases a stuck pointer lock"

! grep -Fq '2026-07-13' "$ROOT/initramfs/root/etc/fifi-version"
grep -Fq 'FIFI_BUILD_SHORT' "$ROOT/scripts/build-initramfs.sh"
grep -Fq '${FIFI_BUILD_ID}-dirty' "$ROOT/scripts/build-initramfs.sh"
grep -Fq 'Boot slot: %s' "$ROOT/initramfs/root/bin/fifi"
grep -Fq 'pending confirmation' "$ROOT/initramfs/root/bin/fifi"
grep -Fq 'update staged in inactive slot' "$ROOT/initramfs/root/bin/fifi"
echo "[input-test] installed version reports its exact build and A/B state"
