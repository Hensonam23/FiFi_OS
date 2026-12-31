# FiFi OS

FiFi OS is a Linux desktop for gaming, everyday work and local AI. The
`linux-desktop` branch is the active x86-64 PC and laptop beta. FiFi builds
its own Wayland compositor, window manager, desktop panels, terminal, file
manager, editor, Settings and other native apps. XWayland supports X11 apps.

**V1 desktop beta.** Each source commit advances [VERSION](VERSION). A
single test update can include several commits. Use `fifi version` to check
the running build, channel and boot state. The desktop reads the version from
the booted image. A downloaded update becomes the displayed version after
the system boots into it. The full commit ID identifies the exact build. Back up important files before installing a beta or changing disks.

## Using the desktop

| Area | What to expect |
| --- | --- |
| Windows | Maximize leaves space for the top bar. Fullscreen hides both panels. LibreOffice can use FiFi window controls. Steam and LibreWolf draw their own. |
| Taskbar | Right-click for window actions and Pin or Unpin. Open windows share their pinned icon. Choose **Open another** for an additional window. |
| Top bar | Network, battery, volume and clock open controls. CPU and memory open System. General, Build, Research and Play select persistent profiles. |
| Input and audio | Independent libinput mouse and touchpad controls, a hardware cursor where supported, PipeWire and ALSA audio, volume and mute keys. |
| Terminal | Ordinary output and streaming AI replies wrap at spaces and reflow with window and font size. A word wider than the grid can span lines. Alternate-screen apps retain their fixed columns. |
| Apps | The launcher searches installed apps. The App Store searches 124 curated entries in the signed OS image. Browser Setup and the Store share browser installations. |
| Graphics | DRM/KMS display, GPU composition and vblank page flips with a software fallback. Native apps can submit changed regions and reuse unchanged textures. |
| Gaming | Steam runs in a user namespace. On the hybrid test laptop the Intel GPU drives the desktop and Play prefers NVIDIA for games. Individual games and drivers need testing. |
| Local AI | AI Chat and the terminal share a local model and can reopen saved conversations. Web searches require approval. See [Built-in AI](#built-in-ai). |

General balances power and responsiveness. Build requests CPU performance.
Research also requests a high GPU preference and prioritizes memory residency.
Play requests a shorter frame interval, disables idle display blanking and
frees the resident AI server's GPU allocation after any active reply. The
[profile definitions](fifi/shared/system_profile.h) show the requested
settings. Hardware and driver support determine which take effect.

## What we have tested

Development hardware includes a Lenovo Legion with an i9-14900HX, 32 GiB RAM,
Intel graphics and an RTX 4070 Laptop GPU. Results from this machine do not
establish compatibility with every PC.

- [Graphics tests](docs/GRAPHICS_VALIDATION.md) cover desktop CPU load,
  compositing and presentation. A game benchmark is still needed.
- [Media tests](docs/BROWSER_VALIDATION.md) distinguish local video playback
  from intermittent YouTube failures. A muted six-minute clip kept decoding
  while the old build blanked the display. The new fallback detects sustained
  updates in visible browsers, players and fullscreen surfaces. Other animations
  can also keep the display awake. Paused video and idle wake need a laptop retest.
- [AI tests](docs/AI_VALIDATION.md) cover local response speed and client behavior.
  `fifi-health` checks selected services, devices and logs. It cannot measure
  game speed, verify sustained playback or establish that the PC is secure.

## Updating

FiFi updates in place using two boot slots. Applications, settings, models and
user documents live on persistent storage under `/fifi-data`.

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

- **Apps** come from the catalog embedded in the signed OS image. GitHub, Codeberg and
  GitLab SHA-256 metadata is checked before an AppImage is installed. Offline
  USB bundles carry matching hash sidecars.
- **Native FiFi packages** use a strict signed manifest plus a verified payload
  hash. Publisher keys are added explicitly with `fifi pkg trust`. Installation
  stays unprivileged and packages appear in the App Store's Installed view.
- **AI models** are checked against their Hugging Face Git LFS SHA-256 object
  IDs before activation.
- **The OS** downloads a matching kernel, initramfs, and Ed25519-signed manifest from GitHub Releases. The signature and both SHA-256 hashes must pass before the inactive A/B slot is written. Boot selection changes only after the complete pair is durable.
- Update checks, downloads, and prompts run as the normal desktop user. A fixed
  root-broker action copies the staged files into root-owned snapshots and
  repeats the signature, checksum, and gzip checks before writing a boot slot.
- A pending slot is confirmed only after the desktop compositor is ready. The
  normal boot menu shows one **FiFi OS** choice. Its internal A/B slots are
  selected automatically so a failed update returns to the previous working
  system. Safe graphics and manual recovery live under **Advanced options**,
  and `update rollback` remains available from the terminal.
- `fifi version` and `update --check` report a staged OS update even offline.
  Reboot once to try it. The updater protects the previous slot until
  confirmation or rollback. Reinstalling a build after a failed boot gives
  it one fresh attempt.
- Existing installations migrate their matching EFI GRUB menu automatically on the first hardened boot. The old menu is retained as `grub.cfg.before-ab-migration`. Unrelated EFI partitions are never rewritten.
- `app-update` updates apps only.
- A bootable USB includes **Update Installed FiFi OS**: select it once and FiFi
  installs the verified boot pair, powers off safely, then completes migrations
  and application updates automatically on the next normal boot.

### Moving an existing laptop onto the test channel

The updater installed on older FiFi images only understands USB updates. Use
the bootable FiFi USB's **Update Installed FiFi OS** entry once. This avoids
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
make linux-ai-test        # conversations, approvals, documents, search and model updates
make linux-presentation-test # GPU, window, playback and input checks
make linux-release-test   # publisher integrity and no-mutation preflight tests
make linux-test-update    # real kernel + test-channel initramfs + release package
make linux-test-usb       # also produce the hardware-test ISO
make linux-publish-test-check # verify assets and remote commit without publishing
make linux-publish-test   # publish update assets and optional ISO
```

The publishing commands refuse a dirty working tree and independently verify
the manifest signature, artifact hashes, gzip image, and remote commit. Verify
locally first, commit and push the reviewed `linux-desktop` changes, rebuild
with `make linux-test-update`, run `make linux-publish-test-check`, and only then
publish the fixed `linux-desktop-test` prerelease. Running `make linux-test-usb`
first also includes the optional live hardware-test and recovery ISO. The ISO is
attached only when its generated provenance matches the exact signed boot pair.
The publisher ignores stale images.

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

The immediate goal is a reliable Linux desktop release. The
[desktop backlog](docs/DESKTOP_POLISH_BACKLOG.md) tracks hardware reports,
UI issues and the checks needed to close them.

### Working foundations

- [x] Run the desktop as an ordinary user with fixed privileged operations for installation, updates, hardware controls and power.
- [x] Verify signed OS updates, confirm a successful desktop boot and test A/B fallback in a disposable UEFI machine.
- [x] Share native app transport, font drawing, themes and configuration. See the [desktop API](docs/LINUX_DESKTOP_API.md) and [native app SDK](docs/NATIVE_APP_SDK.md).
- [x] Support independent pointer speeds, terminal resize and reflow, window controls, taskbar grouping and workload profiles.
- [x] Cache GPU textures, present through synchronized page flips and support relative pointers and pointer constraints.
- [x] Add local conversation recovery, approved searches, document editing and model file checks.

### Before a stable desktop release

- [ ] Reproduce the reported freeze and verify sleep, wake, lock, brightness, Wi-Fi rescans, font scrolling, external mouse and touchpad under load.
- [ ] Repeat full-length YouTube playback in the normal profile. Check windowed and fullscreen playback past idle timeout, pause, minimize and resume.
- [ ] Check the AI Chat titlebar and scrolling on the installed desktop. Test response quality and latency in both clients under load.
- [ ] Check Steam dialogs and the in-game overlay on both graphics profiles. Verify audio and frame pacing in native and Proton games.
- [ ] Check the expanded Store catalog on fresh and upgraded systems. Verify installs and launches across all categories.
- [ ] Import graphics buffers without CPU copies and enable fullscreen direct scanout where supported. Verify the fallback and measure frame times.
- [ ] Expand Intel, NVIDIA and AMD hardware coverage. Verify installation, recovery, encryption choices and security defaults on clean systems.
- [ ] Review release artifacts for secrets and development keys, then publish a stable release after the hardware checks pass.

### After desktop stability

Resume [bare-metal development](https://github.com/Hensonam23/FiFi_OS/tree/bare-metal)
in small, independently tested steps. Keep Linux maintenance and releases
independent of that experimental kernel.

---

## Building

```sh
# First time: clone linux-zen and apply FiFi kernel config
make linux-setup

# Build the kernel
make linux-kernel

# Build the compositor and initramfs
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
fifi version    # identify the running and staged OS builds
update          # check for and apply an OS update from the selected channel
fifi upgrade    # check for and apply both app and OS updates
update usb      # offline fallback from a plugged-in FiFi USB
```

## Security and privacy

The compositor and apps normally run as the desktop user. A broker handles
specific system operations. The beta includes firewall and AppArmor controls.
Disk protection depends on the installation. Check encryption before relying
on it. Review remote access, app permissions and downloads on each machine.
Update checks, software downloads, searches and network commands contact
external services.

## Built-in AI

Install a model with `fifi-ai-install`. Open **FiFi AI** for writing and
research, `fifi-ai` for terminal chat or `fifi-agent` for programming and
computer tasks. The llama.cpp server listens on loopback. Both clients
stream answers locally without a cloud account. On supported hardware the
server prefers Vulkan and can fall back to CPU. Play reserves the GPU for
games, so replies may take longer.

### Keep or resume a conversation

Chat and Agent each reopen their most recent saved conversation. Both can
open an older conversation by ID. Only recent exchanges go to the model.
Long turns may be excerpted while the full saved text stays accessible.

| Command | Result |
| --- | --- |
| `/chats`, `/chats 20` | List saved conversations or the next page. |
| `/resume ID` | Open a saved conversation in this client. |
| `/history`, `/history 20` | Read the latest 20 turns or the preceding page. |
| `/new`, `/reset` | Start a fresh saved conversation and keep the previous one. |
| `/private` | Switch to a temporary conversation. Use `/new` to start saving again. |
| `/delete` | Confirm deletion of the current saved conversation. |
| `/calc (3 + 2) * 4` | Calculate locally in Chat or the terminal without asking the model. Use decimal numbers, parentheses and `+ - * /`. |
| `/calc -p 1 10793 / 360` | Round the final answer to one decimal place (30.0). Precision can be 0 through 9. |

FiFi commits questions, checkpoints streaming replies and marks incomplete
answers. An interruption can lose the last unsaved words. Reopening a chat
does not replay commands or grant permissions. The history helper compresses
individual messages before encrypting them with AES-256-GCM in a local SQLite
database. New databases have a 64 MiB limit. When full, remove old chats to
resume saving. Conversation IDs, counts and timestamps are visible in the database.

The database and its key live in the owner-only folder `~/.fifi-memory`.
Back up the two together. Anyone with desktop-user access or a copy of that
folder can read the messages. Protect the disk and backups. Temporary chat
does not hide activity from terminal scrollback, files you save or online services.

### Search and documents

- Type `/search site:kernel.org scheduler` or `search the web for ...`.
  Review the exact query and approve with **Y**. DuckDuckGo receives the
  query and sees the network address. The search helper sends no transcript
  or attachment. It returns up to four snippets and URLs. It does not open
  linked pages. Check citations before relying on an answer.
- In the **AI Chat window**, `/save Notes.md` saves the last answer to
  `~/Documents` without overwriting an existing file. Use `/open Notes.md`
  to attach a text file of up to 4 KiB. Ask for the complete edited text,
  review it, then use `/replace` and confirm. FiFi keeps a `.bak` copy and
  refuses to overwrite an existing backup. Use `/detach` to stop attaching it.
  Supported formats are TXT, Markdown, CSV and TSV. Saved documents are ordinary
  files outside encrypted history. Image generation is unavailable.

### Terminal permissions

Use `fifi-agent --capabilities` to see available tools. The agent can propose
commands and write user-owned code. `/run COMMAND` submits an exact,
noninteractive shell line under the current permissions. Installed tools,
timeouts and normal filesystem permissions still apply. Changes to the
installed OS go through the signed update process.

| Agent command | Behavior |
| --- | --- |
| `/permissions chat` | Disable shell commands. |
| `/permissions confirm` | Ask before every command. |
| `/permissions ask` | Allow basic inspections and prompt for changes. This is the default. |
| `/permissions auto` | Allow desktop-user commands after opt-in. Some actions still require confirmation. |

Commands can change files and send data over the network. Classification
uses heuristics. Review proposed commands with
`confirm` when working with sensitive data. Restored conversation text and
web results cannot approve a command. The agent can offer a supported system
action after a denied Wi-Fi scan. It has no general root access. `/last`
shows recent command output and `/retry` retries a failed reply. After an
action the retry asks only for an explanation. Declining a command or its
retry ends that turn immediately. The terminal records the cancellation
itself. It also checks the syntax of proposed shell commands before offering
to run them. A syntactically valid command can still damage files.

### Model updates

Local models have fixed training knowledge. Search can supply current evidence.
Two minutes after an installed desktop starts, FiFi checks the selected model
file on Hugging Face if a week has passed since the last successful check.
Automatic checks skip Play and laptops detected on battery. The provider sees
the model request and network address. A replacement may be several gigabytes.
FiFi checks available space, verifies the published SHA-256 and tests a short
local reply before switching files. The next model start uses the replacement.
The current model family, settings and conversation database stay in place.
The publisher may never revise that particular file. Use `fifi-ai-install` to
select a different model.

```sh
fifi-ai-update --check     # check the selected file without replacing it
fifi-ai-update --update    # check and apply a verified replacement
fifi-ai-update --off       # disable automatic checks
fifi-ai-update --on        # allow automatic checks at startup
fifi-ai-update --rollback  # restore the previous copy and pause automatic updates
```

## License

MIT
