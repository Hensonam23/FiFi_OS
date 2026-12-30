# Local AI validation

Tested December 21, 2026 on the Lenovo Legion: i9-14900HX, 32 GiB RAM,
RTX 4070 Laptop GPU with 8 GiB VRAM, NVIDIA 615.78.08. Apps run as UID 1000.
The existing Qwen2.5 14B GGUF model was retained without requantization.

The pinned runtime revision is recorded by `scripts/build-llama.sh` and is
packaged in `/usr/share/fifi/llama-build-info`, with dependency licenses.
Vulkan selects the NVIDIA device ahead of integrated graphics. Systems without
usable hardware Vulkan retain a CPU path. The server binds only to loopback;
readiness requires a successful HTTP response with status `ok`.

## December 30 installed desktop checks

On V1.063 during fullscreen playback, a warm agent review ran `fifi-health`
and reported the 17 checks and their limits in 7.36 seconds. A short
follow-up in a new conversation took 1.54 seconds. These are individual
trials. The model also rounded 10,793 / 360 incorrectly and claimed a
calculation after the command was declined. V1.064 ends canceled turns
locally. V1.065 adds `/calc -p 1 10793 / 360` in both clients. This
returns 30.0 without model inference. Free-form replies can still contain
incorrect arithmetic.

On V1.059, the terminal agent answered a short project-name prompt in
18 seconds including startup. The second session recovered the name in
two seconds with the local server warm. Both used the installed Qwen2.5
14B model and temporary history. AI Chat opened that conversation with
`/resume 1`, answered from its context, and displayed all three exchanges
after reopening. These are individual trials, not average response times.

The V1.058 fix keeps the private directory locked until the SQLite
connection closes, including journal creation and removal. A test checks
the lock at transaction boundaries. Ten stress runs of 200 complete
turns with 16 workers each passed. The test still rejects non-private
journal files and covers recovery from an interrupted write.

## December 29 local assistant checks

On the same laptop running V1.042, candidate clients ran as the desktop
user against isolated test history. Closing and reopening the terminal
agent recovered a test project name. The database and key were owner-only.
Both clients retrieved numbered kernel documentation results through an
approved search. Chat created and reopened a Markdown file, refused a duplicate
save and preserved the original during a confirmed edit. The selected 14B
model matched the catalog hash and answered the local validation prompt.

The automated suite exercises interrupted SQLite writes, draft recovery,
concurrent saves, altered records, long messages, search cancellation,
command confirmation, Chat titlebar drawing and model rollback. Replacement
tests use simulated model files. A physical power cut, an upstream replacement
and post-update performance under gaming load remain untested.

## Short generation comparison

All requests used context 4096, one slot, seed 1, temperature 0, 64 predicted
tokens, ignore EOS, no prompt cache, and the prompt:

> Explain how a graphics card helps a desktop computer run smoothly.

| Runtime | Threads | Generation tokens/second |
| --- | ---: | ---: |
| Previous CPU server | 16 | 6.12 |
| Vulkan, default 768 MiB reserve, direct server | 8 | 10.74 |
| Vulkan, same defaults through fifi-ai-serve | 8 | 11.73 |

This measures short-answer generation, with runtime and thread changes as well
as offload. It is not an isolated GPU speedup measurement. Prompt processing,
long contexts, concurrent application load and model size affect total latency.
The default fit used about 6.8 GiB of NVIDIA memory for this model.

## Workload policy

Verified on the actual laptop using the protected launcher and server:

- Play starts the resident server on the CPU and records that device/profile.
- Leaving Play retires that CPU server; the next request starts on Vulkan.
- Switching back to Play while a real GPU request is active lets its answer
  finish, then terminates the idle server and releases its VRAM. Total NVIDIA
  memory fell to about 238 MiB, including other desktop processes.

Automated tests check device selection and override/fallback, loading versus
ready responses, busy requests, Play transitions, and stale PID/start-time
protection. Profile changes run through an unprivileged helper and serialize
with model startup. Standalone `fifi-ai` CLI sessions are not managed resident
servers and keep their device until exit.

## Terminal agent checks, December 22

The V1.029 agent changes were exercised inside the laptop's actual terminal as
UID 1000 before packaging:

- Ran `fifi-health` and reported its actual 16 OK, zero warnings and zero failures.
- Created a unique scratch file in the user's home after confirmation, read its
  exact contents, then removed only that file after confirmation.
- Started Calculator detached, checked `pidof fifi-calc`, and reported the real
  running process. The application remained open after the command completed.
- A fresh terminal started in `/fifi-data/home` with the correct desktop UID.
- An already-open agent recovered after switching General to Play, restarted
  inference on the CPU, and used `id -u` to verify UID 1000. NVIDIA allocation
  returned to 2 MiB. The Play cold turn took about 68 seconds; cached processing
  was faster. CPU responsiveness still needs work.

The same desktop-user command runner also completed a protected Wi-Fi scan via
the existing broker without disconnecting the laptop. This verified access to
that fixed operation; it was a direct executor test, not a model-planned task.

The agent now uses the local server's chat template, reports startup/errors and
real command status, and exposes `--capabilities` without loading a model. It
keeps normal desktop-user file access and the existing fixed admin-broker
operations. Standard CPU/storage tools and a PATH app launcher are included.
The command runner caps captured output and runtime rather than restricting the
size of legitimate files or Vulkan allocations. Tests check Unicode/control
output, normal large-file writes, command failures, incomplete model responses,
confirmations, timeout and cancellation of child processes.
The server receives the system instructions once per request, and a fixture
checks that the CLI fallback retains the user's original task and device policy.

These are specific task checks, not proof that every model-generated command is
correct. Context management, structured tool calls, persistent task history and
more interaction polish remain in the desktop backlog. `/reset` starts a fresh
conversation when needed.

## V1.036 candidate, December 27–28

The same laptop, driver and Qwen2.5 14B model were used. An earlier long
agent request timed out after printing many AppArmor audit events. Prompt
processing alone took 128.6 seconds for 832 tokens in a server log. The slow
path was reproducible with an isolated request using 64 uncached prompt
tokens and eight generated tokens at temperature zero.

| Backend | Wall time for that short request |
| --- | ---: |
| Original NVIDIA Vulkan settings | 60.67 s and 59.98 s |
| CPU | 3.72 s |
| NVIDIA Vulkan with cooperative matrix 2 disabled | 2.65 s |

The modified GPU path also processed a 1,900-token prompt plus eight reply
tokens in 5.39 seconds. The runtime selects `GGML_VK_DISABLE_COOPMAT2=1` for
NVIDIA Vulkan, leaving Play on CPU. Repeat this comparison when changing
drivers, hardware or the bundled backend.

The installed OS was V1.032. These candidate clients ran in a separate
desktop-user session against a warm local server in General. The agent
replay allowed only a small set of inspections. Elapsed time includes the
SSH connection for the first terminal request.

| Client and task | First answer text | Complete |
| --- | ---: | ---: |
| Terminal review with health check and coding questions | 1.15 s | 16.47 s |
| AI Chat short question | 1.09 s | 2.39 s |
| AI Chat follow-up | 0.40 s | 2.18 s |

The agent reported 16 checks passing, answered a follow-up rating question
and returned a small Python function and assertion in chat-only mode. The
rating is a subjective model response. Advice about performance still needs
independent measurement. The AI Chat harness used the production request
and event code without a window. Visible rendering and cold-start latency
on the installed update remain to be checked.

`make linux-ai-test` checks fragmented Unicode replies, permission changes,
approval and rejection of a broker retry using a fixture, command timeout
and cancellation. An interrupted response, token limit or late HTTP failure
must never release a command. A retry after a successful write can only ask
for the answer. The CLI fallback lacks a reliable stop reason and runs in
answers-only mode. Shell approval modes do not provide network isolation.
