# Desktop polish and hardware follow-up

Updated December 22, 2026 after testing V1.028 on the Lenovo Legion at
2560x1600, 240 Hz. This is a work queue, not a list of completed features.

## Fix first

| Priority | Finding and evidence | Required result | Validation |
| --- | --- | --- | --- |
| P1 | Mute now works, including hardware switches and exact restore, and Aaron verified the physical key. The tray still shows the ordinary speaker mark and `0%` while muted. | Persistent, distinct muted state in the tray and volume popup, with a direct mute/unmute control. | Physical key, popup, Settings adjustment, and application focus all agree. |
| P1 | The remaining settings/hardware audit is still open in README. Previous font-picker and Wi-Fi failures need repeated real-hardware checks. | Every visible control has a working action, visible pending/error state, and a measured response time. | Cold/open/scroll font picker while video/AI runs; repeated Wi-Fi scans; reconnect; brightness; suspend/resume; audio device changes. |
| P1 | The 14B model's first CPU turn in Play took about 68 seconds; cached processing was faster. Actual terminal/profile-switch test. | Preserve gaming GPU availability while making helper latency clear and reducing avoidable prompt/startup work. | Measure cold and warm requests in each profile; evaluate shorter prompts or an optional lighter model without silently replacing the selected model. |

## Redesign or extend

- **Consistent scale and application chrome.** The shell, native terminal, GTK
  browser and LibreOffice use visibly different sizing. Audit font size, hit
  areas, titlebar buttons and mixed-DPI external displays; add a coherent
  scaling policy rather than separate font-size adjustments alone.
- **Window placement and session state.** New windows cluster over each other,
  and Terminal starts in a small default geometry. Specify sensible initial
  sizes, retained geometry/maximization, and recovery when a monitor disappears.
- **Dock organization.** Real application icons now work. Evaluate grouping
  multiple windows of one app, clearer running/focused markers and a useful
  window picker; retain reliable restore/minimize behavior and readable hover
  titles.
- **Top-bar details.** Actions exist and workload profiles are functional.
  Review spacing, text baseline alignment, scaling and tooltips as one system;
  avoid another isolated spacing adjustment without screenshots on the laptop.
- **Agent interaction.** The current batch adds progress, bounded execution,
  actual exit status and clearer permissions. Next add automatic context
  management, structured tool calls, and resumable task history. Keep the
  terminal's verified resize/reflow behavior.

## Hardware and performance work

- Import client GPU buffers without CPU copies, then fullscreen direct scanout.
  The current compositor already uses EGL/GBM, cached textures and KMS flips.
- Enable browser GPU rendering/video decode after its actual buffer formats are
  supported; LibreWolf currently retains its targeted software fallback.
- Test real Steam/Proton game rendering and frame pacing, rather than treating
  a running client or Vulkan device listing as a game-performance result.
- Audit remaining laptop media/brightness/microphone keys, display hotplug,
  suspend/resume, headphones, microphone, camera and Bluetooth peripherals.
- Establish keyboard focus/navigation, clipboard, drag/drop, input methods and
  optional accessibility coverage across native, Wayland and X11 applications.
  These are outstanding verification items, not confirmed failures.

## Verified milestones to preserve

- Hardware cursor and touchpad behavior previously confirmed smooth by Aaron.
- V1.028 installed in slot A and confirmed; warm restart through `/bin/reboot`
  reconnected successfully. BusyBox SSH's unqualified `reboot` bypasses that
  wrapper, so remote tests must use its absolute path.
- Postboot health: 16 OK, zero warnings/failures; AppArmor profiles loaded in
  complain mode. This does not establish enforcement or peripheral coverage.
- Mute toggles hardware playback switches; unmute restores raw gain and each
  channel switch exactly. Volume adjustments also restore playback.
- Separate browser instances draw their own content; LibreOffice has working
  window controls and real app icons appear in the dock.
- General starts the resident AI on NVIDIA; Play releases its GPU allocation
  after an active answer completes. The actual top-bar transition was tested.
- YouTube normal-window tests passed the previous 44-second failure point in
  the existing profile without clearing its cookies. The 10:34 postboot video
  reached its normal end with no media-decoder errors. V1.028 clean CI passed
  both the build/security and boot/fallback jobs.

Keep evidence and unfinished work current in `build-linux/SESSION_HANDOFF.md`.
Only move README roadmap checkboxes when the stated behavior has been tested.

## Current agent and terminal batch

The V1.029 changes were exercised inside the actual terminal before packaging. It
ran the real health check as UID 1000 and correctly summarized 16 OK, zero
warnings and zero failures. After an explicit confirmation it created a scratch
file in the user's home, read the exact contents back and reported them. The
access inventory confirms a writable home and the existing FiFi admin broker.
The batch also adds standard CPU/storage inspection tools and a PATH app-launcher
entry. Command execution bounds its output and time without imposing a file-size
limit on the user's work or Vulkan allocations. The scratch file was removed,
Calculator launched and stayed open, and a fresh terminal started in the user's
home as UID 1000. An open agent also recovered after a General-to-Play transition.
The baseline repeated answers and overbroad health summary were corrected by
using the model's chat template and checking real command status. Shell chains
and programmable tools now follow the selected confirmation mode. Further
validation and limitations are in [AI validation](AI_VALIDATION.md).
