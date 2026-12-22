# Graphics validation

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
