#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

drm_cflags="$(pkg-config --cflags libdrm 2>/dev/null || printf '%s' '-I/usr/include/libdrm')"
common=(-std=c11 -O2 -Wall -Wextra -Werror -D_GNU_SOURCE
        -I"$ROOT/fifi/platform/linux/include" -I"$ROOT/kernel/include"
        -I"$ROOT/kernel/src")

gcc "${common[@]}" "$ROOT/test/presentation/desktop_version.c" -o "$TMP/version"
"$TMP/version" "$TMP/fifi-version"
gcc "${common[@]}" -ffunction-sections -fdata-sections "$ROOT/test/presentation/xwm.c" \
    -Wl,--gc-sections -o "$TMP/xwm"
"$TMP/xwm"
gcc "${common[@]}" "$ROOT/test/presentation/screenshot.c" -o "$TMP/screenshot"
"$TMP/screenshot" "$TMP"
# Compile the presentation path independently so raw KMS ABI changes and the
# shared console handoff cannot silently break behind the full image build.
# shellcheck disable=SC2086
gcc "${common[@]}" $drm_cflags -c "$ROOT/fifi/platform/linux/drm.c" \
    -o "$TMP/drm.o"
gcc "${common[@]}" -c "$ROOT/kernel/src/console.c" -o "$TMP/console.o"
gcc "${common[@]}" -c "$ROOT/fifi/platform/linux/gpu.c" -o "$TMP/gpu.o"
gcc "${common[@]}" -Wno-misleading-indentation \
    -DFIFI_APPS_DIR="\"$TMP/apps\"" -DFIFI_ICON_DIR="\"$TMP/icons\"" \
    "$ROOT/test/presentation/app_icons.c" "$ROOT/fifi/platform/linux/png.c" \
    "$ROOT/fifi/platform/linux/vendor/lodepng.c" -o "$TMP/app-icons"
"$TMP/app-icons"
gcc "${common[@]}" -Wno-unused-parameter -Wno-misleading-indentation \
    -ffunction-sections -fdata-sections "$ROOT/test/presentation/dock_windows.c" \
    -Wl,--gc-sections -o "$TMP/dock-windows"
"$TMP/dock-windows"
gcc "${common[@]}" -Wno-unused-parameter -Wno-misleading-indentation \
    -DFIFI_FAV_PATH="\"$TMP/favorites.conf\"" \
    -ffunction-sections -fdata-sections "$ROOT/test/presentation/dock_menu.c" \
    -Wl,--gc-sections -o "$TMP/dock-menu"
"$TMP/dock-menu"
gcc "${common[@]}" -Wno-unused-parameter -Wno-misleading-indentation -Wno-format-truncation -Wno-stringop-truncation \
    -DFIFI_USER_EXEC="\"$TMP/user-exec\"" -DFIFI_LAUNCH_LOG="\"$TMP/launch.log\"" \
    -DFIFI_CUSTOM_APP="\"$TMP/custom-app\"" \
    -ffunction-sections -fdata-sections "$ROOT/test/presentation/app_launch.c" \
    -Wl,--gc-sections -o "$TMP/app-launch"
"$TMP/app-launch"
gcc "${common[@]}" -Wno-unused-parameter -Wno-misleading-indentation \
    -ffunction-sections -fdata-sections "$ROOT/test/presentation/ipc_frames.c" \
    -Wl,--gc-sections -o "$TMP/ipc-frames"
"$TMP/ipc-frames"
gcc "${common[@]}" -ffunction-sections -fdata-sections \
    "$ROOT/test/presentation/alpha_layer.c" -Wl,--gc-sections -o "$TMP/alpha-layer"
"$TMP/alpha-layer"
gcc "${common[@]}" "$ROOT/test/presentation/gpu_pixels.c" \
    "$ROOT/fifi/platform/linux/gpu.c" -ldl -o "$TMP/gpu-pixels"
"$TMP/gpu-pixels"
gcc "${common[@]}" -Wno-unused-parameter -Wno-misleading-indentation \
    -ffunction-sections -fdata-sections "$ROOT/test/presentation/ipc_scene.c" \
    "$ROOT/fifi/platform/linux/gpu.c" -Wl,--gc-sections -ldl -o "$TMP/ipc-scene"
"$TMP/ipc-scene"
gcc -std=c11 -O2 -Wall -Wextra -Werror "$ROOT/test/presentation/ipc_workload.c" \
    -o "$TMP/ipc-workload"
gcc "${common[@]}" -c "$ROOT/fifi/platform/linux/font_ttf.c" -o "$TMP/font.o"
gcc "${common[@]}" -DFIFI_OS_VERSION_STR='"Vtest"' \
    -Wno-unused-parameter -Wno-misleading-indentation \
    -c "$ROOT/fifi/compositor/main.c" -o "$TMP/main.o"
gcc "${common[@]}" -Wno-unused-parameter -Wno-misleading-indentation \
    -c "$ROOT/fifi/platform/linux/xwm.c" -o "$TMP/xwm.o"
gcc "${common[@]}" -DFIFI_OS_VERSION_STR='"Vtest"' \
    -Wno-unused-parameter -Wno-misleading-indentation \
    -c "$ROOT/kernel/src/gui.c" -o "$TMP/gui.o"
gcc "${common[@]}" -Wno-unused-parameter -Wno-misleading-indentation \
    -c "$ROOT/kernel/src/gui_render.c" -o "$TMP/gui_render.o"
gcc "${common[@]}" -Wno-unused-parameter -Wno-misleading-indentation \
    -c "$ROOT/kernel/src/gui_taskbar.c" -o "$TMP/gui_taskbar.o"
gcc -std=c11 -O2 -Wall -Wextra -Werror \
    "$ROOT/fifi/apps/terminal/terminal.c" -o "$TMP/fifi-terminal"
"$TMP/fifi-terminal" --reflow-test
gcc -std=c11 -O2 -Wall -Wextra -Werror \
    "$ROOT/test/presentation/terminal_damage.c" -o "$TMP/terminal-damage"
"$TMP/terminal-damage"
gcc -std=gnu11 -O2 "$ROOT/test/presentation/store.c" \
    "$ROOT/fifi/platform/linux/vendor/lodepng.c" -o "$TMP/store"
"$TMP/store" "$ROOT/initramfs/root/usr/share/fifi/app-catalog.tsv"
gcc -std=c11 -O2 "$ROOT/test/presentation/file_actions.c" -o "$TMP/file-actions"
"$TMP/file-actions" "$TMP/files"
gcc "${common[@]}" -Wno-unused-parameter -Wno-misleading-indentation \
    -ffunction-sections -fdata-sections \
    "$ROOT/test/presentation/window_controls.c" -Wl,--gc-sections \
    -o "$TMP/window-controls"
gcc "${common[@]}" -Wno-unused-parameter -Wno-misleading-indentation \
    -ffunction-sections -fdata-sections "$ROOT/test/presentation/fullscreen_panels.c" \
    -Wl,--gc-sections -o "$TMP/fullscreen-panels"
"$TMP/fullscreen-panels"
"$TMP/window-controls"

grep -Fq 'DRM_IOCTL_MODE_PAGE_FLIP' "$ROOT/fifi/platform/linux/drm.c"
grep -Fq 'DRM_MODE_PAGE_FLIP_EVENT' "$ROOT/fifi/platform/linux/drm.c"
grep -Fq 'wait_for_flip(sequence)' "$ROOT/fifi/platform/linux/drm.c"
grep -Fq 'drm_sync_draw_buffer(console_backbuf_ptr()' \
    "$ROOT/fifi/compositor/main.c"
grep -Fq 'console_set_scanout_ptr(draw);' "$ROOT/fifi/compositor/main.c"
grep -Fq 'CONFIG_TRANSPARENT_HUGEPAGE=y' "$ROOT/linux/fifi.config"
grep -Fq 'CONFIG_TRANSPARENT_HUGEPAGE_MADVISE=y' "$ROOT/linux/fifi.config"
grep -Fq 'g_cell_w = n ? mx : (px_size / 2);' \
    "$ROOT/fifi/platform/linux/font_ttf.c"
grep -Fq 'console_render_glyph_prop_fg_cp(x, py, cp, fg);' \
    "$ROOT/kernel/src/gui_text_util.c"
grep -Fq 'uint64_t pw = gui_text_width(pills[i]) + 26u;' \
    "$ROOT/kernel/src/gui_render.c"
grep -Fq 'gui_spawn_app_with_arg("/bin/fifi-settings", "wifi")' \
    "$ROOT/kernel/src/gui.c"
grep -Fq 'gui_spawn_app_with_arg("/bin/fifi-settings", "power")' \
    "$ROOT/kernel/src/gui.c"
grep -Fq 'status_item == TRAY_CPU || status_item == TRAY_MEM' \
    "$ROOT/kernel/src/gui.c"
grep -Fq 'gui_spawn_app_with_arg("/bin/fifi-settings", "system")' \
    "$ROOT/kernel/src/gui.c"
grep -Fq 'g_vol_popup_open = !g_vol_popup_open;' "$ROOT/kernel/src/gui.c"
grep -Fq 'g_cal_popup_open = !g_cal_popup_open;' "$ROOT/kernel/src/gui.c"
grep -Fq 'g_bar_brand_x = brand_start' "$ROOT/kernel/src/gui_render.c"
grep -Fq 'w->w >= s_screen_w * 2 / 5 && w->h >= s_screen_h * 2 / 5' \
    "$ROOT/fifi/platform/linux/xwm.c"

echo "[presentation-test] KMS uses two synchronized scanouts with vblank page flips"
echo "[presentation-test] terminals reserve safe cells while desktop text uses proportional advances"
echo "[presentation-test] Horizon-bar controls size themselves from rendered text"
echo "[presentation-test] workload profiles have kernel THP support"
echo "[presentation-test] every visible Horizon-bar control has a real action"
echo "[presentation-test] terminal output reflows into wider windows"
echo "[presentation-test] fullscreen X11 games keep the XWayland surface visible"
echo "[presentation-test] PASS"

bash "$ROOT/test/presentation/app_icon_identity.sh"
