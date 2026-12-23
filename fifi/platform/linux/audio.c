/* ALSA audio backend — volume control via raw control ioctls.
 * No library dependency; works in the static binary.
 * Opens /dev/snd/controlC0, enumerates mixer elements, finds the first
 * INTEGER "Playback Volume" element, and reads/writes it. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <signal.h>
#include <stdarg.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <sound/asound.h>

#include "hda.h"

static int    g_ctl_fd    = -1;
static int    g_pcm_card  = -1;  /* card index that owns the volume control / PCM output */
static bool   g_ready     = false;
static int    g_vol       = 50;

static struct snd_ctl_elem_id g_vol_id;
static long   g_vol_min   = 0;
static long   g_vol_max   = 100;
static int    g_vol_count = 2;

static bool g_muted;
static int g_unmuted_volume = 50;
static struct snd_ctl_elem_value g_mute_volume_before;
static bool g_mute_volume_captured;
#define MAX_MUTE_SWITCHES 64
static struct {
    struct snd_ctl_elem_id id;
    unsigned int count;
    struct snd_ctl_elem_value before;
    bool captured;
} g_mute_switches[MAX_MUTE_SWITCHES];
static int g_mute_switch_count;

static void restore_mute_switches(void) {
    for (int i = 0; i < g_mute_switch_count; i++) {
        if (g_mute_switches[i].captured)
            ioctl(g_ctl_fd, SNDRV_CTL_IOCTL_ELEM_WRITE, &g_mute_switches[i].before);
        g_mute_switches[i].captured = false;
    }
}

bool hda_init(void) {
    /* Scan all cards until we find one with a usable volume element.
     * Card 0 is often HDMI (no master volume) — the analog headphone
     * jack lives on a higher-numbered card on many laptops. */
    static const char *preferred[] = {
        "Master Playback Volume",
        "PCM Playback Volume",
        "Speaker Playback Volume",
        "Headphone Playback Volume",
        "DAC Playback Volume",
        NULL,
    };

    struct snd_ctl_elem_id *ids = NULL;
    int found_idx = -1;
    struct snd_ctl_elem_list list;

    for (int card = 0; card < 8; card++) {
        char p[32];
        snprintf(p, sizeof(p), "/dev/snd/controlC%d", card);
        int fd = open(p, O_RDWR);
        if (fd < 0) continue;
        fprintf(stderr, "[audio] trying %s\n", p);

        /* ── Enumerate all mixer elements on this card ───────────── */
        memset(&list, 0, sizeof(list));
        if (ioctl(fd, SNDRV_CTL_IOCTL_ELEM_LIST, &list) < 0 || list.count == 0) {
            close(fd); continue;
        }
        unsigned int total = list.count;
        ids = calloc(total, sizeof(*ids));
        if (!ids) { close(fd); continue; }
        list.space = total;
        list.pids  = ids;
        if (ioctl(fd, SNDRV_CTL_IOCTL_ELEM_LIST, &list) < 0) {
            free(ids); ids = NULL; close(fd); continue;
        }

        /* ── Find volume element: preferred names first, then any "Volume" ── */
        found_idx = -1;
        for (int pi = 0; preferred[pi] && found_idx < 0; pi++) {
            for (unsigned int i = 0; i < list.used; i++) {
                if (strcmp((char *)ids[i].name, preferred[pi]) == 0) {
                    found_idx = (int)i; break;
                }
            }
        }
        if (found_idx < 0) {
            for (unsigned int i = 0; i < list.used; i++) {
                if (ids[i].iface == SNDRV_CTL_ELEM_IFACE_MIXER &&
                    strstr((char *)ids[i].name, "Volume")) {
                    found_idx = (int)i; break;
                }
            }
        }

        if (found_idx >= 0) {
            g_ctl_fd   = fd;
            g_pcm_card = card;
            fprintf(stderr, "[audio] card %d: found volume element '%s'\n",
                    card, (char *)ids[found_idx].name);
            break;
        }
        fprintf(stderr, "[audio] card %d: no volume element, trying next\n", card);
        free(ids); ids = NULL;
        close(fd);
    }

    if (g_ctl_fd < 0 || found_idx < 0) {
        if (ids) free(ids);
        fprintf(stderr, "[audio] no card with volume control found\n");
        return false;
    }

    /* ── Get info (type, min, max, count) ────────────────────────────── */
    struct snd_ctl_elem_info info = {0};
    info.id = ids[found_idx];
    if (ioctl(g_ctl_fd, SNDRV_CTL_IOCTL_ELEM_INFO, &info) < 0) {
        fprintf(stderr, "[audio] ELEM_INFO failed\n");
        free(ids); ids = NULL; goto fail;
    }
    if (info.type != SNDRV_CTL_ELEM_TYPE_INTEGER) {
        fprintf(stderr, "[audio] volume element is not INTEGER type\n");
        free(ids); ids = NULL; goto fail;
    }

    g_vol_id    = ids[found_idx];
    g_vol_min   = info.value.integer.min;
    g_vol_max   = info.value.integer.max;
    g_vol_count = (int)info.count;

    /* Unmute all Playback Switch elements (speaker, headphone, master, etc.) */
    for (unsigned int i = 0; i < list.used; i++) {
        if (!strstr((char *)ids[i].name, "Playback Switch")) continue;
        struct snd_ctl_elem_info si = {0};
        si.id = ids[i];
        if (ioctl(g_ctl_fd, SNDRV_CTL_IOCTL_ELEM_INFO, &si) < 0) continue;
        if (si.type != SNDRV_CTL_ELEM_TYPE_BOOLEAN) continue;
        if (si.count > 0 && si.count <= 128 && g_mute_switch_count < MAX_MUTE_SWITCHES) {
            g_mute_switches[g_mute_switch_count].id = ids[i];
            g_mute_switches[g_mute_switch_count++].count = si.count;
        }
        struct snd_ctl_elem_value sv = {0};
        sv.id = ids[i];
        if (ioctl(g_ctl_fd, SNDRV_CTL_IOCTL_ELEM_READ, &sv) < 0) continue;
        int cnt = (int)si.count < 128 ? (int)si.count : 128;
        bool any_off = false;
        for (int j = 0; j < cnt; j++)
            if (!sv.value.integer.value[j]) { any_off = true; break; }
        if (any_off) {
            for (int j = 0; j < cnt; j++) sv.value.integer.value[j] = 1;
            if (ioctl(g_ctl_fd, SNDRV_CTL_IOCTL_ELEM_WRITE, &sv) == 0)
                fprintf(stderr, "[audio] unmuted '%s'\n", (char *)ids[i].name);
        }
    }

    free(ids); ids = NULL;

    fprintf(stderr, "[audio] '%s' range=%ld..%ld channels=%d\n",
            (char *)g_vol_id.name, g_vol_min, g_vol_max, g_vol_count);

    /* ── Read current value ───────────────────────────────────────────── */
    struct snd_ctl_elem_value ev = {0};
    ev.id = g_vol_id;
    if (ioctl(g_ctl_fd, SNDRV_CTL_IOCTL_ELEM_READ, &ev) == 0) {
        long range = g_vol_max - g_vol_min;
        if (range > 0)
            g_vol = (int)((ev.value.integer.value[0] - g_vol_min) * 100 / range);
    }
    fprintf(stderr, "[audio] current volume: %d%%\n", g_vol);

    g_ready = true;

    /* If ALSA mixer is at 0, set it to 70% so audio is audible by default */
    if (g_vol == 0) {
        hda_set_volume(70);
        fprintf(stderr, "[audio] mixer was 0%% — reset to 70%%\n");
    }

    return true;

fail:
    if (ids) { free(ids); ids = NULL; }
    if (g_ctl_fd >= 0) { close(g_ctl_fd); g_ctl_fd = -1; }
    return false;
}

bool hda_is_ready(void) { return g_ready; }
int  hda_get_volume(void) { return g_vol; }

/* Re-read the live hardware volume into g_vol. The Settings app changes the ALSA
 * mixer through its own ioctls, so without this the taskbar's cached g_vol would
 * never reflect a volume change made in Settings. Called on a throttle. */
void hda_refresh_volume(void) {
    if (!g_ready || g_ctl_fd < 0) return;
    struct snd_ctl_elem_value ev = {0};
    ev.id = g_vol_id;
    if (ioctl(g_ctl_fd, SNDRV_CTL_IOCTL_ELEM_READ, &ev) == 0) {
        if (g_muted) {
            if (ev.value.integer.value[0] == g_vol_min) return;
            /* Settings writes this mixer directly. A new nonzero level is an
             * explicit volume adjustment and restores playback switches too. */
            restore_mute_switches();
            g_muted = false;
        }
        long range = g_vol_max - g_vol_min;
        if (range > 0) g_vol = (int)((ev.value.integer.value[0] - g_vol_min) * 100 / range);
    }
}

void hda_set_volume(int v) {
    if (g_muted) { restore_mute_switches(); g_muted = false; }
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    g_vol = v;

    if (!g_ready || g_ctl_fd < 0) return;

    long range = g_vol_max - g_vol_min;
    long raw   = g_vol_min + (long)v * range / 100;

    struct snd_ctl_elem_value ev = {0};
    ev.id = g_vol_id;
    int ch = g_vol_count < 128 ? g_vol_count : 128;
    for (int i = 0; i < ch; i++)
        ev.value.integer.value[i] = raw;

    ioctl(g_ctl_fd, SNDRV_CTL_IOCTL_ELEM_WRITE, &ev);
}

/* Mute every playback switch, preserving each channel's exact prior state.
 * Volume zero also covers devices that expose no hardware mute switch. */
bool hda_is_muted(void) { return g_muted; }

bool hda_toggle_mute(void) {
    if (g_muted) {
        hda_set_volume(g_unmuted_volume);
        if (g_mute_volume_captured)
            ioctl(g_ctl_fd, SNDRV_CTL_IOCTL_ELEM_WRITE, &g_mute_volume_before);
        return false;
    }
    hda_refresh_volume();
    g_unmuted_volume = g_vol;
    memset(&g_mute_volume_before, 0, sizeof g_mute_volume_before);
    g_mute_volume_before.id = g_vol_id;
    g_mute_volume_captured = g_ready &&
        ioctl(g_ctl_fd, SNDRV_CTL_IOCTL_ELEM_READ, &g_mute_volume_before) == 0;
    hda_set_volume(0);
    for (int i = 0; g_ready && i < g_mute_switch_count; i++) {
        struct snd_ctl_elem_value ev = {0};
        ev.id = g_mute_switches[i].id;
        if (ioctl(g_ctl_fd, SNDRV_CTL_IOCTL_ELEM_READ, &ev) < 0) continue;
        g_mute_switches[i].before = ev;
        g_mute_switches[i].captured = true;
        for (unsigned int j = 0; j < g_mute_switches[i].count; j++)
            ev.value.integer.value[j] = 0;
        ioctl(g_ctl_fd, SNDRV_CTL_IOCTL_ELEM_WRITE, &ev);
    }
    g_muted = true;
    return true;
}

/* ── Tone generation via ALSA PCM ioctls ────────────────────────────────────
 * Runs in a forked child so the GUI loop is never blocked.                   */

#define TONE_RATE      44100
#define TONE_CHANNELS  2
#define TONE_PERIOD    1024   /* frames per period */
#define TONE_PERIODS   4      /* periods per buffer */

#define MASK_IDX(p)     ((p) - SNDRV_PCM_HW_PARAM_FIRST_MASK)
#define INTERVAL_IDX(p) ((p) - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL)

static void params_any(struct snd_pcm_hw_params *p) {
    memset(p, 0, sizeof(*p));
    int nm = SNDRV_PCM_HW_PARAM_LAST_MASK - SNDRV_PCM_HW_PARAM_FIRST_MASK + 1;
    for (int i = 0; i < nm; i++)
        memset(p->masks[i].bits, 0xFF, sizeof(p->masks[i].bits));
    int ni = SNDRV_PCM_HW_PARAM_LAST_INTERVAL - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL + 1;
    for (int i = 0; i < ni; i++) {
        p->intervals[i].min = 0;
        p->intervals[i].max = UINT_MAX;
    }
    p->rmask = UINT_MAX;
}

static void mask_set_one(struct snd_mask *m, unsigned int val) {
    memset(m->bits, 0, sizeof(m->bits));
    m->bits[val / 32] = 1u << (val % 32);
}

static void interval_set(struct snd_interval *iv, unsigned int val) {
    iv->min = val; iv->max = val; iv->integer = 1; iv->empty = 0;
    iv->openmin = 0; iv->openmax = 0;
}

/* Raw write to stderr — safe in forked child (no stdio flushing needed). */
static void tone_log(const char *msg) {
    write(STDERR_FILENO, msg, strlen(msg));
}
static void tone_logf(const char *fmt, ...) {
    char buf[128];
    va_list ap; va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    write(STDERR_FILENO, buf, strlen(buf));
}

static void play_tone_child(int freq_hz, int duration_ms) {
    tone_logf("[tone] child start: %dHz %dms card=%d\n",
              freq_hz, duration_ms, g_pcm_card);
    int pcm_fd = -1;
    char dev_path[48];

    /* Try the same card as the volume control first (device 0), then scan broadly */
    int card_order[8] = { g_pcm_card, 0, 1, 2, 3, -1, -1, -1 };
    for (int ci = 0; ci < 8 && pcm_fd < 0; ci++) {
        int card = card_order[ci];
        if (card < 0) continue;  /* skip sentinel (and g_pcm_card=-1 when init failed) */
        /* Skip duplicates */
        bool dup = false;
        for (int j = 0; j < ci; j++) if (card_order[j] == card) { dup = true; break; }
        if (dup) continue;
        for (int dev = 0; dev < 8 && pcm_fd < 0; dev++) {
            snprintf(dev_path, sizeof(dev_path), "/dev/snd/pcmC%dD%dp", card, dev);
            pcm_fd = open(dev_path, O_WRONLY | O_NONBLOCK);
            if (pcm_fd >= 0) {
                /* Re-open blocking — non-block was just to detect busy devices */
                int flags = fcntl(pcm_fd, F_GETFL);
                fcntl(pcm_fd, F_SETFL, flags & ~O_NONBLOCK);
            }
        }
    }
    if (pcm_fd < 0) { tone_log("[tone] no PCM device\n"); return; }
    tone_logf("[tone] opened %s\n", dev_path);

    /* ── Phase 1: constrain format/access/channels, let kernel refine ───── */
    struct snd_pcm_hw_params hp;
    params_any(&hp);
    mask_set_one(&hp.masks[MASK_IDX(SNDRV_PCM_HW_PARAM_ACCESS)],
                 SNDRV_PCM_ACCESS_RW_INTERLEAVED);
    mask_set_one(&hp.masks[MASK_IDX(SNDRV_PCM_HW_PARAM_FORMAT)],
                 SNDRV_PCM_FORMAT_S16_LE);
    interval_set(&hp.intervals[INTERVAL_IDX(SNDRV_PCM_HW_PARAM_CHANNELS)], 2);

    /* Try 44100 Hz; if refine rejects it, fall back to 48000 */
    unsigned int rate = 44100;
    interval_set(&hp.intervals[INTERVAL_IDX(SNDRV_PCM_HW_PARAM_RATE)], rate);
    if (ioctl(pcm_fd, SNDRV_PCM_IOCTL_HW_REFINE, &hp) < 0) {
        /* Try 48000 */
        rate = 48000;
        params_any(&hp);
        mask_set_one(&hp.masks[MASK_IDX(SNDRV_PCM_HW_PARAM_ACCESS)],
                     SNDRV_PCM_ACCESS_RW_INTERLEAVED);
        mask_set_one(&hp.masks[MASK_IDX(SNDRV_PCM_HW_PARAM_FORMAT)],
                     SNDRV_PCM_FORMAT_S16_LE);
        interval_set(&hp.intervals[INTERVAL_IDX(SNDRV_PCM_HW_PARAM_CHANNELS)], 2);
        interval_set(&hp.intervals[INTERVAL_IDX(SNDRV_PCM_HW_PARAM_RATE)], rate);
        if (ioctl(pcm_fd, SNDRV_PCM_IOCTL_HW_REFINE, &hp) < 0) {
            tone_log("[tone] HW_REFINE failed\n");
            close(pcm_fd); return;
        }
    }

    /* ── Phase 2: pick period/periods within the kernel's valid range ──────── */
    struct snd_interval *iv_ps =
        &hp.intervals[INTERVAL_IDX(SNDRV_PCM_HW_PARAM_PERIOD_SIZE)];
    unsigned int period = 1024;
    if (period < iv_ps->min) period = iv_ps->min;
    if (iv_ps->max > 0 && iv_ps->max != UINT_MAX && period > iv_ps->max)
        period = iv_ps->max;

    struct snd_interval *iv_pr =
        &hp.intervals[INTERVAL_IDX(SNDRV_PCM_HW_PARAM_PERIODS)];
    unsigned int periods = 4;
    if (periods < iv_pr->min) periods = iv_pr->min;
    if (iv_pr->max > 0 && iv_pr->max != UINT_MAX && periods > iv_pr->max)
        periods = iv_pr->max;

    interval_set(&hp.intervals[INTERVAL_IDX(SNDRV_PCM_HW_PARAM_PERIOD_SIZE)], period);
    interval_set(&hp.intervals[INTERVAL_IDX(SNDRV_PCM_HW_PARAM_PERIODS)], periods);
    interval_set(&hp.intervals[INTERVAL_IDX(SNDRV_PCM_HW_PARAM_RATE)], rate);

    /* BUFFER_SIZE must be a single value for HW_PARAMS — set it explicitly.
     * Without this the kernel rejects HW_PARAMS with EINVAL because the
     * interval is still 0..UINT_MAX from params_any(). */
    unsigned int buffer_size = period * periods;
    interval_set(&hp.intervals[INTERVAL_IDX(SNDRV_PCM_HW_PARAM_BUFFER_SIZE)],
                 buffer_size);

    /* BUFFER_BYTES is also needed by some drivers */
    unsigned int buffer_bytes = buffer_size * 2 * sizeof(int16_t); /* stereo S16_LE */
    interval_set(&hp.intervals[INTERVAL_IDX(SNDRV_PCM_HW_PARAM_BUFFER_BYTES)],
                 buffer_bytes);

    /* period_bytes = period * channels * sample_size */
    unsigned int period_bytes = period * 2 * sizeof(int16_t);
    interval_set(&hp.intervals[INTERVAL_IDX(SNDRV_PCM_HW_PARAM_PERIOD_BYTES)],
                 period_bytes);

    /* cmask: indicate which params we changed since last refine */
    hp.cmask = hp.rmask;
    hp.rmask = 0;  /* HW_PARAMS: 0 means apply as-is, not a new refine request */

    tone_logf("[tone] HW_PARAMS: rate=%u period=%u periods=%u buf=%u\n",
              rate, period, periods, buffer_size);

    if (ioctl(pcm_fd, SNDRV_PCM_IOCTL_HW_PARAMS, &hp) < 0) {
        tone_logf("[tone] HW_PARAMS failed: errno=%d\n", errno);
        close(pcm_fd); return;
    }

    /* Read back the actual period size the kernel chose */
    period = hp.intervals[INTERVAL_IDX(SNDRV_PCM_HW_PARAM_PERIOD_SIZE)].min;
    tone_logf("[tone] actual period=%u\n", period);

    if (ioctl(pcm_fd, SNDRV_PCM_IOCTL_PREPARE) < 0) {
        tone_logf("[tone] PREPARE failed: errno=%d\n", errno);
        close(pcm_fd); return;
    }

    /* ── Generate and write sine wave ───────────────────────────────────── */
    unsigned int buf_frames = period > 0 ? period : 1024;
    int16_t *buf = malloc(buf_frames * 2 * sizeof(int16_t));
    if (!buf) { close(pcm_fd); return; }

    uint64_t total_frames = (uint64_t)rate * (unsigned int)duration_ms / 1000;
    uint64_t written = 0;
    double   phase = 0.0;
    double   step  = 2.0 * M_PI * freq_hz / (double)rate;
    int      vol   = g_vol < 50 ? 50 : g_vol;
    float    scale = (float)vol / 100.0f * 24576.0f;
    tone_logf("[tone] playing %dHz %dms vol=%d\n", freq_hz, duration_ms, vol);

    while (written < total_frames) {
        uint64_t batch = total_frames - written;
        if (batch > buf_frames) batch = buf_frames;

        for (uint64_t i = 0; i < batch; i++) {
            int16_t s = (int16_t)(sinf((float)phase) * scale);
            buf[i * 2]     = s;
            buf[i * 2 + 1] = s;
            phase += step;
            if (phase >= 2.0 * M_PI) phase -= 2.0 * M_PI;
        }

        struct snd_xferi xferi = { .result = 0, .buf = buf, .frames = batch };
        if (ioctl(pcm_fd, SNDRV_PCM_IOCTL_WRITEI_FRAMES, &xferi) < 0) {
            if (errno == EPIPE) {
                ioctl(pcm_fd, SNDRV_PCM_IOCTL_PREPARE);
                continue;
            }
            tone_logf("[tone] WRITEI failed: errno=%d\n", errno);
            break;
        }
        written += (uint64_t)(xferi.result > 0 ? xferi.result : (snd_pcm_sframes_t)batch);
    }
    ioctl(pcm_fd, SNDRV_PCM_IOCTL_DRAIN);
    tone_log("[tone] done\n");
    free(buf);
    close(pcm_fd);
}

void hda_play_tone(int f, int d) {
    signal(SIGCHLD, SIG_IGN);
    pid_t pid = fork();
    if (pid == 0) {
        play_tone_child(f, d);
        _exit(0);
    }
}
void hda_stop(void) { }
void hda_poll(void) { }
