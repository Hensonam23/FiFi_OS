# Graphics validation

## Repeated window creation and teardown

Run this probe as the desktop user with the Wayland session environment.
It creates 2,048 unmapped surfaces, requests two callbacks per commit and
checks that the compositor releases client IDs for reuse. Each round trip
covers 16 surfaces. This tests the display connection without opening or
closing any of the user's windows.

```sh
gcc -O2 -Wall -Wextra -Werror test/presentation/surface_reuse.c -o build-linux/surface-reuse -lwayland-client
XDG_RUNTIME_DIR=/tmp WAYLAND_DISPLAY=wayland-0 timeout 15 build-linux/surface-reuse
```

The presentation suite also interleaves two real socket pairs with
different shared memory files and identical object numbers. It checks
that each connection gets its own pixels, incomplete requests survive
short reads and unused descriptors close on disconnect.

## December 30 desktop checks

The V1.050 laptop showed an opaque black X desktop around Steam's
startup dialog. Its main window and drop-down menu rendered correctly.
V1.054 clips both drawing and mouse input to X windows. The presentation
suite covers clipping, full-screen games, stack-only placement, polite
window closure, blocked X writes and GPU texture updates. V1.053 uses
Wayland damage for partial uploads and falls back to full updates when
the cached texture is older than the patch base. The shared-memory path
still copies pixels. Direct scanout and game performance remain open.

## V1.033 native-window rendering prototype

Measured December 23, 2026 on the same Legion in General mode. The new
`test/presentation/ipc_workload.c` sends one 1920x1080 native frame, then either
stays idle or updates a 32x32 region at 60 Hz. Each run warms up for three
seconds and samples compositor CPU time for ten seconds. Browsers were closed
and each comparison used a fresh compositor. The baseline used V1.032 with the
nested-surface coordinate fix; the candidate added native scene retention and
cached GPU window bodies.

| Workload | Baseline, percent of one core | Rendering candidate, percent of one core |
| --- | ---: | ---: |
| Unchanged native window | 54.10 | 3.29 |
| Native region updates at 60 Hz | 55.51 | 49.52 |

These short, single-run measurements show about 94% less idle compositor work
and 11% less work with continuous updates. They do not measure game FPS,
whole-system power or AI response latency. Active rendering still needs smaller
texture uploads and cheaper chrome composition.

Native frames now have content serials that survive client-slot reuse safely.
The scene tracks geometry, focus, stacking, titles, hiding/removal and transient
overlays. Tests exercise real EGL pixels, XRGB opacity, same-size updates,
scaling, overlapping chrome, reused slots and software fallback. Actual Settings
maximize/font-picker clicks and previews worked with 20 ms presses.

Nested Wayland panels now use the same complete ancestor coordinates for
drawing and input. Empty XWayland root windows no longer take clicks while
invisible, and opaque X11 input coverage agrees with rendering. The window
control regression tests cover both empty and occupied XWayland states.

A December 25 report of a frozen screen remains under investigation. The next
boot passed 16 health checks; the saved prior log contained no recorded
compositor exit. This does not establish that the freeze is fixed.

## V1.017: EGL/GBM desktop composition

Tested on December 21, 2026, on the Lenovo Legion laptop: Intel RPL-S display
GPU, NVIDIA RTX 4070 Laptop GPU, 2560x1600 internal display at 240 Hz. General
profile, with the same 60 Hz client workload under both renderers.

`test/presentation/gpu_workload.c` submits 900 frames of a 2400x1400 ARGB window.
After two seconds of warmup, `/proc/<compositor>/stat` CPU ticks were sampled
over ten seconds (100 ticks/second). Both comparisons started with a fresh
compositor and no other application windows.

| Renderer | CPU ticks in ten seconds | Percent of one CPU core |
| --- | ---: | ---: |
| V1.016 software | 424 | 42.4% |
| EGL/GBM with cached background | 219 | 21.9% |

This is about 48% less compositor CPU time for this workload. It measures the
compositor, not whole-system power, input latency, game FPS, or AI speed.

The live log identified `Mesa Intel(R) Graphics (RPL-S)` as the renderer. NVIDIA
remained in its idle P8 state at about 1.6 W while the ordinary desktop was in
use. The RTX remains available for application render offload.

Verified directly on the laptop:

- Native Wayland LibreOffice titlebar: maximize, minimize, taskbar restore,
  unmaximize, and close from its start center.
- LibreWolf with Google: text, images, window stacking, and retained frames.
- Calendar popup transparency above the desktop.
- Lock screen covers application content; unlocking restores the desktop.
- Screenshots come from the composed GPU frame, with correct colors and orientation.

Automated checks exercise the actual EGL shaders on an offscreen target:
premultiplied alpha, BGRA conversion, negative-coordinate clipping, XRGB alpha,
texture reuse/update/resize, background reuse, and cache eviction. The software
alpha-layer test and window-control tests also run under ASan/UBSan.

The renderer loads EGL/GBM dynamically. Missing libraries, software-only EGL,
unsupported scanout, presentation failures, or loss of the hardware cursor
select the existing software KMS path. Buffer reuse follows completed page flips.
Texture storage is capped at 256 MiB plus the output and software-layer buffers.

Remaining work: client dmabufs still follow the existing CPU mapping/copy path;
application textures then upload when their content changes. Fullscreen client
direct scanout, tiled dmabuf import, and presentation-time frame callbacks are
separate follow-up work. LibreWolf retains its targeted software-rendering
workaround until GPU-buffer import supports its allocations.

## Multiple application connections

A normal-window playback check exposed colliding Wayland IDs when two separate
LibreWolf profiles were open. Subsurface parents now resolve through the
connection that owns the surface, including drawing, screen origins and input.
Buffer lookup/release and role assignment also stay within that connection;
disconnected clients no longer donate protocol objects to future connections.

The window-control regression test deliberately reuses surface and buffer IDs
across three connections. It checks parent selection, input coordinates, popup
ancestry, rejected foreign buffers/roles, and valid same-client commits/releases.
