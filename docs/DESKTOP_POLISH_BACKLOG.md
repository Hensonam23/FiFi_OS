# Desktop polish and hardware follow-up

Updated December 30, 2026. The Lenovo Legion test laptop runs at
2560x1600, 240 Hz. The V1.050 image had a compositor labeled V1.044.
V1.051 reads the booted version and checks the packaged binary against
the manifest before signing or publishing. Both labels matched V1.057
on the upgraded laptop. The system reported 17 passing health checks.

## Reports to revisit

- **Steam popup.** The V1.050 startup dialog painted correctly over a
  black desktop-sized X root. The client and Steam menu then rendered.
  V1.054 clips the root to visible windows and honors stacking requests.
  V1.059 displayed the Steam splash over the wallpaper, then rendered the
  store and client menu. Check the separate updater, overlay and offload.
- **Store coverage.** V1.052 expands the signed list from 13 to 124 apps.
  The former live community index had wider coverage without the current
  download checks. Release metadata resolved for the 123 GitHub entries
  and LibreWolf on Codeberg. LocalSend and QOwnNotes passed isolated
  installation checks. The V1.057 laptop showed 124 entries. Typing
  a lowercase q filtered the list and kept the window open. Verify
  launches and upgrades across categories.
- **Screenshot numbering.** V1.055 reserves a fresh name on disk and
  reports failed writes. The regression test restarts the counter with
  an earlier image and a conflicting symlink in place.
- **AI Chat titlebar overlaps the first row.** The new client reserves the
  compositor title strip and redraws its header after scrolling messages.
  The V1.057 laptop displayed the entire header in floating and maximized
  windows with a temporary profile. Check narrow windows and long replies.
- **Office window buttons.** A trace on V1.057 showed Writer maximizing
  before it requested its titlebar. V1.059 recalculates the work area on
  late decoration requests. On the laptop, Writer restored, maximized,
  minimized, reopened from the dock and prompted before closing a test
  document. V1.060 maps module IDs to LibreOffice. V1.061 positions
  dialogs over their parent. Retest with additional GTK apps.
- **Display blanks over muted video.** See [playback evidence](BROWSER_VALIDATION.md).
  V1.057 passed six minutes fullscreen. Pause and minimize separately. Confirm
  the timeout resumes and a manual lock stays locked. Check animation-heavy
  pages for unnecessary wake time.

## Fix first

- Finish the reported freeze investigation and video pause/idle/wake checks.
  Prior-boot logs did not record a compositor crash; do not mark this resolved.
- Verify pinned Terminal and LibreWolf launches, right-click actions, keyboard
  focus and pin persistence on the installed build. Compare maximize, fullscreen
  and restore with both native and Wayland windows.
- Repeat the [AI measurements](AI_VALIDATION.md) after boot with a cold model,
  then under gaming load. Check the visible AI Chat window and terminal as
  replies wrap, scroll and finish. Test approval prompts on the laptop.
- Keep model recommendations grounded in actual measurements. The agent can
  still suggest changing shell settings for slow inference and overstate what a
  passing health check establishes.

| Priority | Finding and evidence | Required result | Validation |
| --- | --- | --- | --- |
| P1 | YouTube playback failed again at 48 seconds in the normal persistent profile. Previous successful playback did not establish a lasting fix. | Repeated full-length playback across browser restarts, with the user's privacy settings retained. | Capture the player failure and media state; repeat with standard filter updates and blocking enabled. Keep this open until the cause is established. |
| P1 | Short clicks could disappear from application state polling, or be handled twice by the shell's live-state/deferred-click paths. Large native window frames also waited through a poll/render cycle after each partial socket read. | Preserve ordered button edges and process each shell press once; drain available frame data with a bounded work budget. | V1.030 adds regression tests and real-laptop short-click checks. Continue measuring visible response times under video/AI load; do not equate event delivery with smooth presentation. |
| P1 | The remaining settings/hardware audit is still open in README. Previous font-picker and Wi-Fi failures need repeated real-hardware checks. | Every visible control has a working action, visible pending/error state, and a measured response time. | Cold/open/scroll font picker while video/AI runs; repeated Wi-Fi scans; reconnect; brightness; suspend/resume; audio device changes. |
| P1 | The 14B model's first CPU turn in Play took about 68 seconds; cached processing was faster. Actual terminal/profile-switch test. | Preserve gaming GPU availability while making helper latency clear and reducing avoidable prompt/startup work. | Measure cold and warm requests in each profile; evaluate shorter prompts or an optional lighter model without silently replacing the selected model. |

## Redesign or extend

- **Consistent scale and application chrome.** The shell, native terminal, GTK
  browser and LibreOffice use visibly different sizing. Audit font size, hit
  areas, titlebar buttons and mixed-DPI external displays; add a coherent
  scaling policy rather than separate font-size adjustments alone.
  Browser Page Info also has dark text on a dark background: the launcher's
  universal chrome text-color override needs narrower scope or a matching
  theme. V1.033 removes the universal color override and the Firefox Page Info
  check passed; dark LibreWolf auxiliary dialogs still need verification.
- **Window placement and session state.** New windows cluster over each other,
  and Terminal starts in a small default geometry. Specify sensible initial
  sizes, retained geometry/maximization, and recovery when a monitor disappears.
  Recheck initial keyboard focus after launching a Wayland app from the dock:
  Firefox reopened correctly, but Ctrl+Q did not reach it until window focus was
  restored. Use an explicit activation path instead of depending on pointer entry.
- **Dock organization.** V1.034 groups matching native and Wayland windows
  under each existing pin. Test the combined icon and keyboard focus after
  opening Terminal and LibreWolf on the next laptop boot. The menu and launcher
  on the previous laptop prototype predate grouping. Add a window picker for
  large groups and test overflow with a full favorites strip on narrow panels.
- **Top-bar details.** V1.035 reserves the top strip on maximize and returns
  to it after fullscreen. Regression tests cover panel geometry and hidden
  window controls. Review spacing, text baselines, scaling and tooltips on
  the laptop, including the transition from a fullscreen video.
- **Agent interaction.** V1.036 streams answers, bounds recent conversation
  history, and adds permission modes and failed-reply recovery. Expand approved
  retry beyond the supported Wi-Fi scan only for validated system operations.
  Evaluate structured tool calls and optional local task history with a clear
  deletion control. Keep the terminal's verified resize and reflow behavior.

## Hardware and performance work

- Native scene retention reduced the rendering prototype idle workload from
  54.1% to 3.3% of one core. Active native updates still used 49.5% of one core;
  add partial texture uploads and reduce repeated chrome composition.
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

- V1.037 addresses a pin-save failure reproduced on a 4 GiB live boot.
  The temporary root ran out of space during the automatic browser install.
  Trial downloads check the space left for the archive and unpacked app.
  A failed pin write restores the previous order. Update tests cover profile
  retention and failed extraction, including scratch installs of the laptop's
  LibreWolf and LibreOffice packages. Test a fresh disk installation and
  first launch separately.
- V1.036 QEMU testing verified a single Terminal pin through launch,
  minimize, restore, opening a second window and switching between windows.
  A maximized Terminal left the top bar and its volume control accessible.
- V1.034 adds a taskbar menu for native and Wayland windows: Restore/Minimize,
  Pin/Unpin and explicit Close. Right-clicking opens/dismisses the menu without
  executing a command. Calculator pinning, minimizing, restoring and closing
  passed on the laptop; its pin survived a compositor restart. Firefox pinning
  resolved its managed launcher and explicit Close respected the client path.
  Regression tests cover stale/reordered window instances, keyboard navigation,
  all panel edges and atomic favorites persistence. Full reboot persistence
  remains part of the installed-build check. All app-launch paths now use the
  desktop-user helper, including custom shortcuts and Network Monitor; if the
  helper is missing they fail without a root-execution fallback.
- Restart testing found Ctrl remained logically pressed after Ctrl+Q closed the
  browser before its key release was routed. V1.031 tracks modifier changes
  while Wayland lacks focus, without delivering those keystrokes to an old or
  hidden client. The regression test checks the next browser key has no stale
  Ctrl modifier. Full laptop restart/focus-transition checks remain required.
- V1.030 prototype: fullscreen YouTube hides both panels and their hit regions,
  including bottom-edge hover. A 20 ms click opened the player's settings;
  raising native Settings restored the dock. Stacking/minimize/close paths have
  regression coverage. Native X11 game fullscreen still needs hardware testing.
- V1.030 prototype: the tray has a persistent muted indicator and a direct
  Mute/Unmute popup button. Physical-key-code mute followed by popup unmute
  restored every tested raw gain and playback switch exactly on the laptop.
- Application icons follow the publisher's desktop-entry identity and matching
  PNG resolution. Existing AppImages repair their managed icon on next launch;
  the laptop's LibreOffice shortcut now uses the suite icon instead of Math.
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
- Earlier YouTube normal-window tests passed the previous 44-second failure point in
  the existing profile without clearing its cookies. The 10:34 postboot video
  reached its normal end with no media-decoder errors. V1.028 clean CI passed
  both the build/security and boot/fallback jobs. Playback subsequently regressed;
  the earlier completion is historical evidence, not a current stability claim.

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
