# FiFi OS

FiFi OS is a custom operating system for gaming, security, privacy, and everyday use. The whole desktop is its own: the window manager, taskbar, terminal, file browser, text editor, and settings are all built by hand. It runs on the Linux kernel so it works on real hardware and can play games, but everything you see and use is FiFi's own, not another desktop made to look different.

---

## What it is

FiFi OS lets Linux handle the hard, invisible parts (graphics cards, USB devices, sound, networking, and storage) so FiFi can focus on the part you actually use: the desktop. The result:

- Boots straight into the FiFi desktop with no login screen
- Runs Steam and Proton games
- Works on any x86-64 machine (NVIDIA, AMD, Intel)
- Live USB so you can try it without installing anything
- Has a built-in installer to write itself to disk
- Built for privacy: no telemetry, no tracking, minimal network exposure
- Built for security: hardened defaults, encrypted storage, offensive and defensive tools included

---

## Architecture

```
+------------------------------------------------------+
|                     FiFi Desktop                     |
|  Taskbar / Windows / File Browser / Terminal / Apps  |
+------------------------------------------------------+
|              FiFi Compositor (Wayland)               |
|   Hand-rolled Wayland server, software-composited    |
|     XWayland for X11 apps, own X window manager      |
|   Input via evdev, PTY terminal with a real shell    |
+------------------------------------------------------+
|                  Linux Kernel (zen)                  |
|   GPU drivers / Audio / USB / Networking / Storage   |
+------------------------------------------------------+
```

The FiFi compositor is a native, static C program that takes exclusive control of the display. No GNOME, no KDE, no desktop environment underneath. It is its own Wayland compositor and its own X window manager (for XWayland apps), drawing every pixel of the desktop itself and handling all input.

---

## What works today

| Feature | Status |
|---|---|
| GUI compositor: window manager, z-order, drag/resize, rounded corners | **Working** |
| Searchable app launcher (kickoff): live filter over built-in + installed apps, real icons | **Working** |
| Taskbar favorites: built-in + pinned apps as icons, drag-to-reorder, persist, running indicators | **Working** |
| App Store: install / launch / update / uninstall / search, Installed tab, live catalog | **Working** |
| App runtime: downloaded AppImages/apps launch via one unified launcher; real logos everywhere | **Working** |
| Desktop icons: drag to reposition (persisted), right-click menu, Properties, double-click to open | **Working** |
| Window controls: native Wayland LibreOffice gets FiFi minimize/maximize/close; LibreWolf and Steam keep their own controls | **Working on the laptop** |
| X11 apps via XWayland: built-in X window manager presents apps as titled FiFi windows, no black X-root border | **Working** |
| Update and power commands: updates plus `reboot` / `poweroff` work from the non-root terminal through fixed root-broker actions | **Working** |
| Wallpapers: smooth aurora plus 6 presets (Northern, Nebula, Dusk, Ocean, Spring, Ember), and 2K/4K image backgrounds with Fill/Fit/Stretch/Center | **Working** |
| System tray: battery (laptop-only, charge + charging bolt), volume, network, clock | **Working** |
| Tray hover tooltips: battery time-remaining, network IP, volume, memory, full date | **Working** |
| Clock calendar popup: month nav arrows + month/year picker, today highlighted | **Working** |
| Theme system: 16 accent presets, wallpapers, full-screen gradient | **Working** |
| File browser: list/grid view, sidebar, search, operations, crisp resize | **Working** |
| Text viewer/editor: syntax highlight, edit mode, undo | **Working** |
| Settings panel: theme, clock, audio, gaming, network, VPN | **Working** |
| PTY terminal: real shell in a FiFi window, multiple instances, full UTF-8 | **Working** |
| Pointer input: dedicated event-driven mouse/touchpad thread and hardware cursor remain responsive independently of rendering, apps, terminal output, and hotplug work | **Working** |
| DRM/KMS display: direct GPU, no polling lag | **Working** |
| Desktop GPU access: Intel Mesa OpenGL/Vulkan available to Steam, Proton, and apps without root | **Working** |
| Audio: ALSA + PipeWire volume and routing | **Working** |
| Gamepad: evdev HID input routed to focused IPC app | **Working** |
| Gaming mode: CPU governor switch, uncapped frame rate | **Working** |
| WiFi: auto-connect, Intel, Qualcomm ath11k, and Realtek RTL8922AE firmware bundled | **Working** |
| Security Center: firewall, privacy mode, active connections | **Working** |
| DNS over HTTPS: system-wide encrypted DNS, toggle in Security Center | **Working** |
| VPN: WireGuard built in, one-click connect from Settings | **Working** |
| Tor mode: SOCKS5 proxy, bootstrap status in Security Center | **Working** |
| Network tools: scanner, port scan, packet capture, password tester | **Working** |
| Intrusion detection: log monitor, process integrity, listener scan | **Working** |
| AppArmor: compositor and security apps run with MAC profiles | **Working** |
| Encrypted storage: LUKS2 support, status shown in Security Center | **Working** |
| Built-in offline AI: local llama.cpp model, terminal chat + agent, no internet | **Working** |
| Keyboard shortcuts: Alt+Tab, Ctrl+W, Win+L, Win+D, window snap | **Working** |
| Secure Boot: USB flashing signs EFI binaries, cert exported for enrollment | **Working** |
| In-OS installer: disk wizard, whole-disk and partition modes, GRUB dual-boot | **Working** |
| OS update: plain `update` from stable/test channels, verified staging, USB fallback, rollback | **Working** |

---

## Current state

**V1 beta series.** The build phases (Linux foundation, compositor, shell/terminal, display/gaming, security/privacy, full system) are all complete, followed by a full-codebase audit and optimization pass. The desktop runs on real hardware with DRM/KMS display, ALSA + PipeWire audio, XWayland for X11 apps (Steam, LibreOffice, browsers), WiFi through one wpa_supplicant control path, and a full security suite. Every published source commit advances the tracked V1.xxx version while the full commit hash remains the exact update identity.

Recent work:

- **Fonts, media, GPU, and Steam.** System fonts now live on the standard sandbox-visible path, with a shared user-font bridge for containerized apps, so Google and LibreOffice render complete text. The shared app runtime includes FFmpeg AAC/H.264 media codecs. Desktop apps can use the Intel Mesa render node and Vulkan without root, while LibreWolf keeps a targeted software fallback for its incompatible dmabuf surface. Steam receives a private PID namespace and procfs, so its current runtime passes the user-namespace check and detects the Intel GPU.
- **Game launch audio.** Steam forwards launch arguments and FiFi's PipeWire/Pulse socket into its runtime, so native games and Proton titles inherit working desktop audio instead of falling back to a silent ALSA device.
- **Fullscreen X11 games.** SDL and Unity games that use override-redirect fullscreen windows now keep XWayland visible instead of running behind the desktop.
- **Hybrid NVIDIA gaming.** FiFi builds NVIDIA's open modules against its exact kernel, bundles matching 64-bit and 32-bit GL/Vulkan userspace, and leaves Intel in charge of the desktop. The Play profile sends Steam games to the discrete GPU while other profiles allow the RTX GPU to runtime-suspend.
- **Maximized windows.** The top bar keeps its desktop layout above maximized windows. Fullscreen games and videos take the entire display. Leaving fullscreen restores the space between the panels.
- **Application dock.** Opening a pinned app keeps its existing icon. Click to focus, minimize or restore, or cycle through multiple windows. Right-click for window actions, pinning and **Open another**. Other apps use their own cached icons, including Steam, LibreWolf, and LibreOffice. Hover shows the window title; clicking still focuses or restores that window. Native app identities and installed desktop metadata keep icons stable when a page, document, or terminal title changes. The same window hit regions serve horizontal and vertical docks.
- **LibreOffice window controls.** Native Wayland LibreOffice now gets the server-drawn frame it requests, with working minimize, maximize/restore, and close. Decoration negotiation preserves the selected window size and keeps the titlebar clear of the top panel. Minimizing one document leaves other windows visible; its taskbar button restores it. Close preserves LibreOffice's unsaved-document prompt. LibreWolf keeps its own controls and Steam keeps its own chrome.
- **Speaker mute key.** The dedicated media key toggles hardware playback mute, restores the previous volume and channel-switch states, and ignores held-key repeats. Volume adjustments unmute playback; the toggle stays out of application and terminal input.
- **YouTube playback compatibility.** LibreWolf uses a temporary fingerprint-resistance exception only for YouTube and its embedded-player domains while Mozilla bug 2101361 remains open. Global fingerprint resistance and content-blocking choices are preserved. IANA timezone data keeps browser time handling consistent with the desktop's existing Pacific clock. See [browser validation](docs/BROWSER_VALIDATION.md).
- **Native-window efficiency and browser input.** The V1.033 rendering prototype
  retains idle native app frames and reuses their GPU textures. A laptop test
  reduced compositor idle work from 54.1% to 3.3% of one core; continuous updates
  still need optimization. Nested browser panels and invisible XWayland roots
  now have matching drawing/input behavior. See [validation](docs/GRAPHICS_VALIDATION.md).
- **Desktop GPU composition.** EGL/GBM now blends Wayland windows on the display GPU and presents GPU buffers through vblank-synchronized KMS flips. Textures and the desktop background remain cached between updates; software chrome stays in the correct stacking order. The Intel-driven laptop reduced compositor CPU use from 42.4% to 21.9% of one core in a repeatable 2400x1400, 60 Hz animated-window test. Unchanged scenes still retain their completed frame. Machines without suitable acceleration keep the software renderer. Client dmabuf copies and fullscreen direct scanout remain to be removed; this is not a game-FPS measurement. See [graphics validation](docs/GRAPHICS_VALIDATION.md).
- **App updates.** The App Store unpacks a replacement before switching programs and preserves neighboring data such as the browser profile. The disk installer downloads selected apps for extraction on first launch. Regular boots respect the installed selection.
- **Update from the terminal.** Plain `update` now applies an in-place OS update from the selected stable or test channel. `fifi update` remains the check-only command and `fifi upgrade` applies app and OS updates together. An `xdg-open` shim lets apps open links in the browser (this also fixed LibreOffice's Download button).
- **One managed browser copy.** Browser Setup and App Store now share the same LibreWolf/Firefox installation and verified update metadata; older Browser Setup copies migrate automatically, and LibreWolf updates come from its current Codeberg releases.
- **Desktop visuals.** A smooth, seam-free aurora wallpaper plus six more presets, and 2K/4K image backgrounds with fit modes. Desktop icons open on double-click. The Files window re-renders crisply when resized.
- **Audit + optimization.** Correctness fixes (integer-overflow heap writes, use-after-free, resource leaks) and cleanup across the compositor and every app.

Earlier milestones include the full app ecosystem (searchable launcher, App Store, unified launcher, draggable desktop shortcuts), the UTF-8 terminal rewrite, the security feature set (DoH, WireGuard, Tor, scanners, IDS, AppArmor, LUKS2), the window-manager overhaul (clean stacking, multi-window, edge/corner resize), the offline AI assistant, the in-OS installer, and Secure Boot USB signing.

---

## Updating

FiFi updates in place. It does not repartition or reinstall the machine, and
everything under `/fifi-data` is preserved.

```sh
update                 # download and apply from the selected channel (asks first)
update -y              # apply without prompting
update --check         # check without changing anything
update test            # select the test channel and update
update stable          # return to stable and update
update channel         # show the selected channel
update rollback        # swap back to the previous kernel + initramfs
update usb             # offline update from a plugged-in FiFi USB

fifi update            # check app and OS updates without changing anything
fifi upgrade           # apply app and OS updates together
fifi version           # show the installed OS version
fifi pkg list          # list signed native FiFi packages
```

- **Apps** come from the catalog embedded in the signed OS image. GitHub and
  GitLab SHA-256 metadata is checked before an AppImage is installed; offline
  USB bundles carry matching hash sidecars.
- **Native FiFi packages** use a strict signed manifest plus a verified payload
  hash. Publisher keys are added explicitly with `fifi pkg trust`; installation
  stays unprivileged and packages appear in the App Store's Installed view.
- **AI models** are checked against their Hugging Face Git LFS SHA-256 object
  IDs before activation.
- **The OS** downloads a matching kernel, initramfs, and Ed25519-signed manifest from GitHub Releases. The signature and both SHA-256 hashes must pass before the inactive A/B slot is written. Boot selection changes only after the complete pair is durable.
- Update checks, downloads, and prompts run as the normal desktop user. A fixed
  root-broker action copies the staged files into root-owned snapshots and
  repeats the signature, checksum, and gzip checks before writing a boot slot.
- A pending slot is confirmed only after the desktop compositor is ready. The
  normal boot menu shows one **FiFi OS** choice; its internal A/B slots are
  selected automatically so a failed update returns to the previous working
  system. Safe graphics and manual recovery live under **Advanced options**,
  and `update rollback` remains available from the terminal.
- `fifi version` and `update --check` report a staged OS update even offline.
  Reboot once to try it. The updater protects the previous slot until
  confirmation or rollback. Reinstalling a build after a failed boot gives
  it one fresh attempt.
- Existing installations migrate their matching EFI GRUB menu automatically on the first hardened boot. The old menu is retained as `grub.cfg.before-ab-migration`; unrelated EFI partitions are never rewritten.
- `app-update` updates apps only.
- A bootable USB includes **Update Installed FiFi OS**: select it once and FiFi
  installs the verified boot pair, powers off safely, then completes migrations
  and application updates automatically on the next normal boot.

### Moving an existing laptop onto the test channel

The updater installed on older FiFi images only understands USB updates. Use
the bootable FiFi USB's **Update Installed FiFi OS** entry once; this avoids
downloading and executing an updater that the old image cannot authenticate.
Applications, settings, models, and user files remain untouched. Future updates
are simply:

```sh
update
```

The test ISO remains an optional recovery and live hardware-test path, not a
requirement for updating an existing installation.

### Developer verification and publishing

```sh
make linux-update-test    # simulated install, corruption, no-op, and rollback tests
make linux-package-test   # native package signatures, hashes, trust, install, SDK
make linux-settings-test  # Wi-Fi paths, scan parsing, and every Settings control
make linux-release-test   # publisher integrity and no-mutation preflight tests
make linux-test-update    # real kernel + test-channel initramfs + release package
make linux-test-usb       # also produce the hardware-test ISO
make linux-publish-test-check # verify assets and remote commit without publishing
make linux-publish-test   # publish update assets (+ ISO when built); never commits/pushes
```

The publishing commands refuse a dirty working tree and independently verify
the manifest signature, artifact hashes, gzip image, and remote commit. Verify
locally first, commit and push the reviewed `linux-desktop` changes, rebuild
with `make linux-test-update`, run `make linux-publish-test-check`, and only then
publish the fixed `linux-desktop-test` prerelease. Running `make linux-test-usb`
first also includes the optional live hardware-test and recovery ISO. The ISO is
attached only when its generated provenance matches the exact signed boot pair;
an older ISO is ignored rather than being mislabeled as the current build.

### Remote access

SSH is disabled by default and no authorization key is included in FiFi OS.
To opt in on a specific installation, put one Ed25519 public key in
`fifi-owner-authorized-key.pub` at the root of a FiFi USB, insert it, then use
Settings > Security > Remote > Enable. FiFi validates and copies that public
key into protected persistent storage and starts Dropbear immediately with
password authentication and port forwarding disabled. Disable removes the
authorization and stops Dropbear immediately. The private key never leaves the
owner's computer.
When an older installation first boots a hardened image, FiFi automatically
removes its historical development key while preserving different owner-added
keys. The pre-migration file is retained as
`authorized_keys.before-ssh-hardening`, but is never used for authentication.

---

## Roadmap

The current [desktop polish and hardware follow-up](docs/DESKTOP_POLISH_BACKLOG.md) records observed problems, redesign work, and checks still needed on real hardware.

**Active development:** The Linux version is the sole focus for the foreseeable future. FiFi OS first ships as a polished, reliable Linux-based desktop/laptop system; future ARM64, tablet, phone, and headless profiles also use Linux. Embedded and automotive are out of scope.

**Long-term direction:** Bare-metal remains a future project, not an active parallel track. Work on it resumes only after the Linux version is mature and reliably shipping; Linux development will not be delayed to maintain bare-metal parity in the meantime.

**Near-term priority:** **Desktop v1.0 is the sole goal.** Everything past it (ARM64, tablet, and phone) waits until Desktop v1.0 ships. The on-device AI ("Machine Spirit") stays a desktop/laptop feature and is designed as a cleanly-removable module, so mobile builds omit the local model entirely (a battery cannot run llama.cpp locally).

### The Linux plan

What was built at each stage, and what still has to happen for v1.0 and beyond. Timelines are active-effort ranges (steady part-time work with AI help). Hardware-gated items are marked with an hourglass.

#### Phase 1: Linux Foundation (done)

- [x] Minimal linux-zen kernel config (x86-64, DRM, evdev, virtio)
- [x] Custom initramfs: busybox userland, FiFi init script as PID 1
- [x] FiFi banner at boot
- [x] QEMU test target: `make linux-run`

#### Phase 2: FiFi Compositor (done)

- [x] `/dev/fb0` framebuffer backend
- [x] Port `gui.c` to compile as Linux userspace (platform stub headers)
- [x] Input via evdev keyboard plus libinput mouse/touchpad handling, with raw fallback
- [x] Software cursor with save/restore
- [x] Double-buffered rendering (backbuffer to dirty-row flip at 250 Hz)
- [x] Full FiFi desktop: taskbar, window manager, launcher, theme system
- [x] VFS mapped to `/fifi-data/` on real POSIX filesystem
- [x] RTC via `localtime()`, uptime via `CLOCK_MONOTONIC`
- [x] Reproducibly packaged compositor runtime dependencies and libinput quirks

#### Phase 3: Shell and Terminal (done)

- [x] PTY-based terminal: real shell (busybox sh) running in a FiFi window
- [x] Keyboard routed to PTY when terminal is focused, to GUI otherwise
- [x] F-key shortcuts always reach the GUI regardless of terminal focus
- [x] PTY window size calculated from font metrics and terminal geometry
- [x] SDL2 native runner: smooth VSync-locked display for development (no QEMU needed)
- [x] IPC socket server: compositor listens on `/tmp/fifi-compositor.sock`
- [x] App protocol: connect, register window, push pixel frames, receive input events
- [x] File browser as standalone IPC process (PSF font, dir nav, mouse and keyboard)
- [x] Settings panel as standalone IPC process (system info, volume and pointer controls)

#### Phase 4: Display and Gaming (done)

- [x] DRM/KMS upgrade: compositor talks to GPU directly via `/dev/dri/card0`
- [x] virtio-gpu-pci: explicit per-frame flush instead of poll timer (QEMU smooth display)
- [x] Dirty-row tracking: only copies changed rows to GPU
- [x] ALSA volume control: volume slider in FiFi taskbar controls real system audio
- [x] ALSA test tone: test button plays a real sine wave at current volume via PCM ioctls
- [x] Gamepad input: evdev HID events detected, normalized, routed to focused IPC app
- [x] Workload profiles: General, Build, Research, and Play switch CPU/GPU/memory, compositor latency, and idle policy from the top bar or Settings
- [x] FPS counter: live frame rate shown in taskbar tray when gaming mode is active
- [x] Gamepad visualizer app: shows live button/axis state
- [x] Launcher spawns apps: FiFi, Files, Settings, Gamepad launchable from taskbar
- [x] IPC window drag: grab any IPC app window by its title bar to move it
- [x] CPU frequency in Settings: reads from sysfs, shown in System Information panel
- [x] Gamepad status in Settings: shows Connected/None in Gaming section
- [x] IPC window close button: red X in top-right of each app window
- [x] IPC window z-ordering: click-to-front with repaint, topmost window wins hit-test
- [x] IPC taskbar buttons reuse existing pins for matching windows
- [x] IPC window minimize: hide window, restore via taskbar button click
- [x] F-key pass-through: F1-F4 always reach GUI even when IPC app has keyboard focus
- [x] Screen blanking: display goes black after 5 minutes idle, any input wakes it
- [x] PipeWire audio: game audio routing, multi-app mixing (PulseAudio-compatible)
- [x] XWayland: run X11 apps (Steam, browsers) inside a FiFi window
- [x] Steam installed in image, launches in a FiFi window
- [x] Proton configured and tested (fifi-proton panel shows versions, Vulkan detected)
- [x] FPS mouse capture: relative motion, pointer lock/confinement, and Super+Esc emergency release

#### Phase 5: Security and Privacy (done)

- [x] Keyboard shortcuts: Alt+Tab, Ctrl+W, F11/F12 volume, Win+L lock, Win+D show desktop, window snap
- [x] Numpad keys: all numpad digits and operators work in terminal and apps
- [x] Screen lock: Win+L locks the screen, password required to unlock
- [x] Firewall toggle: nftables on/off switch in Settings
- [x] Security Center app: firewall status, privacy mode (71 telemetry domains blocked), port scanner, active connections
- [x] Context menus: right-click desktop and file browser, scale with font size
- [x] Toast notifications: volume, lock, snap, show desktop, and other system actions
- [x] Window layering: overlapping windows stack cleanly, no bleed from windows behind
- [x] Terminal in the stack: terminal is a normal window, comes to front when clicked
- [x] Multiple terminals: open extra terminal windows from the start menu, each independent
- [x] Window resize: drag any edge or corner, terminal resizes cleanly with no artifacts
- [x] Mouse wheel: routes to whichever window is on top at the cursor
- [x] DNS over HTTPS: system-wide encrypted DNS via dnscrypt-proxy, toggle in Security Center
- [x] VPN integration: WireGuard built in, connect/disconnect from Settings and Security Center
- [x] Tor mode: toggle in Security Center, SOCKS5 on port 9050, bootstrap status shown
- [x] Network scanner: detect live hosts on local subnet (nmap -sn)
- [x] Port scanner: nmap service/version scan on any target
- [x] Packet capture: tcpdump-based capture in Security Center
- [x] Password strength tester: masked input, color-coded score
- [x] Intrusion detection: log monitor, process integrity check, unexpected listener detection
- [x] AppArmor: kernel built with MAC support, compositor and security center run in complain mode
- [x] Encrypted storage: cryptsetup/LUKS2 bundled, status shown in Security Center
- [x] Secure Boot status: EFI variable read and shown in Security Center
- [x] Automatic updates: version shown in Security Center with update link
- [x] WiFi Manager: scan, select, and connect to networks from a start-menu app
- [x] Secure Boot USB signing: EFI binaries signed on flash, cert exported to USB root for BIOS enrollment

#### Phase 6: Full System (done)

- [x] In-OS installer: disk wizard, whole-disk and partition modes, dual-boot alongside Windows
- [x] OS update command: plain `update` applies the selected stable/test channel in place
- [x] Verified update staging: signed manifest, inactive A/B slot, rollback, and USB fallback
- [x] Terminal UTF-8: multi-byte sequences decoded correctly, OSC and alternate screen handled
- [x] Bluetooth: dbus + bluetoothd autostart at boot, pairing via `bt`/bluetoothctl, A2DP audio via PipeWire bluez5
- [x] Browser: LibreWolf in a FiFi window (chrome-text rendering and typing fixed)
- [x] LibreOffice: installed by default during installation
- [x] Desktop shortcuts, image viewer, draggable desktop icons
- [x] Font system: Settings gets a dropdown where each font name renders in its own font as a preview
- [x] Desktop themes: optional theme system with selectable styles
- [x] Built-in AI assistant: local model (llama.cpp), no internet required, completely offline; `ai`/`fifi-ai` chat, `fifi-agent` agentic mode, resident llama-server via `fifi-ai-serve`
- [x] AI chat app: windowed "FiFi AI" GUI client for the offline model, in the launcher
- [x] Unified Settings: single tabbed hub (Personalize, Wi-Fi, Network, System, Power, Security, About) with theme controls, battery state, backlight brightness, and guarded suspend; `fifi-settings <tab>` deep-links
- [x] Modernized desktop: accent-themed titlebars/dock/launcher/menus, rounded corners, glass, centered dock
- [x] Live trial through the "Try FiFi OS (Live)" boot entry. Automatic LibreWolf and LibreOffice downloads depend on available temporary storage.
- [x] Full-codebase audit + optimization pass: correctness bugs fixed (integer-overflow heap writes, use-after-free, resource leaks), dead code and redundant comments removed, across the compositor and every app

Phases 1 through 6 put the project at **Beta 1.0**. The phases below are what remain.

#### Phase 7: Harden and make it testable (next; blocks v1.0)

- [x] Strip the dev SSH key from release images; keep SSH owner-opt-in
- [x] Non-root desktop identity; ordinary apps and browser content sandboxes restored
- [x] Privilege brokers for hardware/admin actions: Security Center, Wi-Fi, Settings, App Store, browser setup, updater, installer, reboot, and power off run without root
- [x] Run Steam as namespace-root mapped to the non-root desktop identity
- [x] Verify signatures/hashes on every download (apps, AI models, OS updates)
- [x] Run the compositor under a PID 1 supervisor with automatic restart on crash
- [x] A/B OS updates: inactive-slot writes, boot confirmation, rollback, installed-GRUB migration, and two-boot EFI fallback gate
- [x] Screenshot-diff test harness + QEMU boot self-test wired into CI

#### Phase 8: Consolidate the Linux desktop platform

- [x] Extract duplicated Linux desktop code (GUI toolkit, IPC protocol, config/theme formats, app framework) into versioned shared modules
  - [x] Centralize and version the compositor/application IPC message contract
  - [x] Share theme identifiers, palettes, and font-size choices across the compositor and Settings
  - [x] Share the persisted theme configuration keys and defaults
  - [x] Move every native application onto the shared app-side IPC transport
    - [x] Centralize reliable writes, compositor registration, and frame uploads
    - [x] Migrate all sixteen native Linux applications
  - [x] Move native applications onto the shared bitmap UI foundation
    - [x] Extract the common PSF2 font, framebuffer, and text primitives
    - [x] Migrate Browser Setup and Installer from their forked drawing code
    - [x] Add shared PSF1 loading and migrate Calculator, System Monitor, Proton, and Network Monitor
    - [x] Migrate Wi-Fi, Security Center, Image Viewer, and Files drawing code
    - [x] Migrate AI Chat, App Store, Editor, Gamepad, Settings, and Terminal
- [x] Freeze and document the Linux desktop APIs so the compositor and applications stop drifting ([contract](docs/LINUX_DESKTOP_API.md))

#### Phase 9: Desktop/Laptop v1.0

- [ ] Desktop UX polish and settings parity
  - [x] Turn the top-bar labels into persisted General, Build, Research, and Play system profiles
  - [x] Make the FiFi menu, network, battery, volume, and clock controls interactive
  - [x] Make CPU and memory indicators open System, and battery open dedicated Power settings
  - [x] Add real laptop brightness control and confirmation-gated suspend
  - [x] Prevent proportional desktop fonts from overlapping adjacent characters
  - [x] Reflow terminal output on resize and make offline health checks FiFi-aware
  - [x] Make root and desktop power commands work with the custom init
  - [x] Restore native Wayland LibreOffice window buttons and test resize, minimize/restore, and unsaved-document close on the laptop
  - [x] Give taskbar icons a right-click menu with explicit Close and persistent Pin/Unpin
  - [x] Group open and minimized native and Wayland windows under their existing taskbar pin
  - [ ] Complete the remaining settings and real-hardware behavior audit
- [x] Smooth pointer and touchpad input on the real laptop
  - [x] Preserve unchanged evdev axes and multitouch slots across poll batches
  - [x] Prevent slow compositor frames from starving all pointer input
  - [x] Move the cursor independently of slow software-rendered frames
  - [x] Remove lagging touchpad averaging and scale each hardware axis correctly
  - [x] Use standard libinput device handling with duplicate touchpad interfaces excluded
  - [x] Add independent, live mouse and touchpad speed controls
  - [x] Re-test the laptop and tune acceleration/smoothing from hardware feedback
- [x] App framework/SDK and a verifying package manager ([developer guide](docs/NATIVE_APP_SDK.md))
- [ ] Gaming presentation rework
  - [x] Double-buffer KMS scanout and present frames with vblank-synchronized page flips
  - [x] Avoid recomposing unchanged Wayland scenes and measure idle CPU use on the laptop
  - [x] Compose Wayland windows on the display GPU with cached textures and GPU-backed KMS scanout
  - [ ] Import client GPU buffers without CPU copies and add fullscreen direct scanout
- [x] Pointer-constraints and relative-pointer protocols (required for FPS mouselook)
- [ ] Ship Desktop/Laptop v1.0, the first real release (checklist below)

#### v1.0 release checklist

- [ ] Boots on any x86-64 machine without configuration
- [ ] Full desktop: browser, terminal, file manager, text editor, settings, system monitor
- [ ] Steam and Proton gaming on NVIDIA and AMD hardware (NVIDIA RTX render offload works; AMD remains to be tested)
- [ ] USB installer: one click to install to disk
- [ ] Default encrypted, default private, default hardened
- [ ] Public release at GitHub Releases

#### Beyond v1.0

Goals in the order they unlock, each defined by the milestone that proves it. Mobile work happens on its own branch when it starts, so the desktop track stays stable.

- [ ] **ARM64.** Goal: FiFi Desktop running on a Raspberry Pi CM5 driving an external display. Cross-compile the compositor and apps for aarch64, swap Intel/Mesa for the CM5's VideoCore VII (Mesa V3D), move the boot chain to u-boot/UEFI + device tree. Hourglass, gated by CM5 stock.
- [ ] **FiFi Tablet.** Goal: a CM5 + touchscreen + battery handheld running FiFi. Needs a platform-neutral touch/gesture model, a DPI-aware touch-sized responsive toolkit, an on-screen keyboard, real power management and suspend/resume, rotation, notifications, and non-root per-app isolation.
- [ ] **FiFi Phone.** Goal: FiFi making calls and sending texts on real hardware, proven on a repairable phone (PinePhone Pro / Fairphone) first, then the custom CM5 carrier from the hardware plan below. Needs cellular modem integration, a phone/SMS framework, call audio routing, and the sensor stack. No built-in AI on the phone; mobile builds omit the local model.
- [ ] **Future bare-metal project.** Goal: eventually build the from-scratch kernel into a complete FiFi platform. This is intentionally deferred until the Linux version is mature, polished, and reliably shipping; it is not part of the current Linux roadmap or release gates.

A technical assessment of the longer-term platform plan lives in [`docs/PLATFORM_REVIEW.md`](docs/PLATFORM_REVIEW.md). Its bare-metal findings describe future work, while the root roadmap defines current Linux priorities. The intended next-generation desktop shell design is in [`docs/design/`](docs/design/).

---

## Building

```sh
# First time: clone linux-zen and apply FiFi kernel config (about 1GB, takes a few minutes)
make linux-setup

# Build the kernel (about 15 min first time, fast after)
make linux-kernel

# Build the compositor and initramfs (about 5 seconds)
make linux-initrd

# Run in QEMU - full FiFi desktop, DRM/KMS display
make linux-run

# Serial debug mode
make linux-rundbg

# Headless boot, non-root app, and screenshot stability gate
make linux-qemu-test

# Two-boot UEFI/GRUB automatic fallback gate
make linux-boot-fallback-test

# Native SDL2 window (smooth VSync, no QEMU needed)
make sdl-build
make sdl-run

# Flash to USB (single EFI partition, Secure Boot signed, verified write)
sudo bash scripts/flash-linux-usb.sh /dev/sdX
```

### On the machine

```sh
setup           # first boot: clone the FiFi OS source into persistent storage
update          # check for and apply an OS update from the selected channel
fifi upgrade    # check for and apply both app and OS updates
update usb      # offline fallback from a plugged-in FiFi USB
```

Anything installed in `/fifi-data` and the source repo are untouched by updates.

---

## Security and Privacy

FiFi OS is built with three equal priorities: gaming performance, security, and privacy.

**Privacy:**
- No telemetry, ever. Nothing phones home by default.
- DNS encrypted by default. No plain-text DNS leaks.
- Camera and microphone off unless an app explicitly requests and you approve.
- No crash reports, no analytics, no usage data collected anywhere.

**Security:**
- Full disk encryption available. Your data is locked without your key.
- App sandboxing (per-app isolation is being hardened toward v1.0).
- OS updates from a signed source into an inactive A/B slot; new installations automatically fall back after an unconfirmed boot.
- Signed boot chain. Nobody can swap your kernel without you knowing.

**Offensive and defensive tools (legal use only):**
- Network scanner, port scanner, packet capture: for testing your own network or learning how things work.
- Password strength tester, vulnerability scanner: find problems before someone else does.
- Log monitor, intrusion detection, process integrity checker: know when something is wrong.
- These tools are included for legitimate security work and education, not for attacking systems you do not own.

---

## Built-in AI

FiFi runs the selected language model locally with llama.cpp. No cloud
account is required. Use AI Chat or `fifi-ai` for conversation, or open
`fifi-agent` in a terminal to work with files, launch apps and inspect the
computer. AI Chat and the terminal agent share the resident model and show
text as it arrives. Play keeps its GPU available for games.

Type `/permissions` in the agent to see the current mode and change it for
this session.

| Command | What the agent can do |
| --- | --- |
| `/permissions chat` | Answer without running shell commands |
| `/permissions confirm` | Ask before every command |
| `/permissions ask` | Run basic inspections and ask before other commands. This is the default |
| `/permissions auto` | Run desktop-user commands, including writes, after enabling this mode. Some commands still prompt |

Inference uses the local machine. Shell commands have the desktop user's
access to files and the network. Command checks are heuristics. Use `chat`
to disable commands or `confirm` to review each one. The agent has no general
root access. For a denied Wi-Fi scan it can offer the supported system
service action and wait for approval.

`fifi-agent --capabilities` reports the user, home directory, available tools
and system service. `/last` shows the most recent bounded command output.
`/retry` resumes an interrupted reply. After an action it only requests the
answer so the action cannot run twice. `/reset` clears the conversation.
The standalone fallback only answers questions if the server cannot start.

The pinned llama.cpp runtime uses Vulkan when a hardware device is available,
preferring a discrete NVIDIA GPU on hybrid laptops. It fits the installed model
into available VRAM while reserving 768 MiB, keeps the same model and context,
and falls back to CPU inference if GPU startup fails. Selecting Play waits for
an active resident-server answer to finish, then releases its GPU memory;
subsequent resident requests use the CPU until another profile is selected.
Standalone CLI sessions keep their chosen device until they exit.

On the RTX 4070 laptop, turning off one slow NVIDIA Vulkan operation reduced
a short, uncached Qwen2.5 14B test from about 60 seconds to 2.65 seconds.
Long answers still take time to generate. See
[validation details](docs/AI_VALIDATION.md).

---

## The two versions

There are two FiFi OS kernels developed together. The version described here runs on the Linux kernel and is the daily driver for everyday use and gaming, where the active work happens. The second runs on its own kernel written entirely from scratch with no Linux underneath: a longer-term, multi-year effort that catches up to the Linux version subsystem by subsystem behind shared APIs, and eventually becomes the production kernel. Linux always ships; bare metal always wins in the end.

---

## License

MIT
