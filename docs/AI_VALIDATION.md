# Local AI validation

Tested December 21, 2026 on the Lenovo Legion: i9-14900HX, 32 GiB RAM,
RTX 4070 Laptop GPU with 8 GiB VRAM, NVIDIA 615.78.08. Apps run as UID 1000.
The existing Qwen2.5 14B GGUF model was retained without requantization.

The pinned runtime revision is recorded by `scripts/build-llama.sh` and is
packaged in `/usr/share/fifi/llama-build-info`, with dependency licenses.
Vulkan selects the NVIDIA device ahead of integrated graphics. Systems without
usable hardware Vulkan retain a CPU path. The server binds only to loopback;
readiness requires a successful HTTP response with status `ok`.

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
