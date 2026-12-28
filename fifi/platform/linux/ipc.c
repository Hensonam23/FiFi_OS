/* FiFi compositor IPC — Unix socket server.
 * Apps connect to FIFI_SOCK, register a window, push pixel frames,
 * and receive key/mouse input events from the compositor.
 *
 * Protocol: fixed 8-byte header + variable payload.
 *   [uint32_t type][uint32_t payload_len][payload...]
 * Message types and payload layouts: see the IPC_* defines below. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>    /* strcasecmp() */
#include <stdint.h>
#include <stdbool.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>   /* chmod() for owner-only IPC socket */
#include <time.h>

#include "console.h"
#include "gui.h"
#include "gpu.h"
#include "../../shared/ipc.h"

__attribute__((weak)) void gui_toast_extern(const char *msg, uint32_t col);
__attribute__((weak)) void gui_snap_focused(int zone);

#define FIFI_SOCK     "/tmp/fifi-compositor.sock"
#define IPC_MAX_APPS  8

typedef struct {
    int      fd;
    bool     active;
    bool     minimized;    /* window is hidden (task button remains, process alive) */
    uint32_t win_id;    /* ID returned from gui_app_create_window() — 0 if not yet created */
    uint32_t z_order;   /* higher = on top; raised on focus */
    uint32_t win_x, win_y, win_w, win_h;   /* current display position/size */
    uint32_t frame_w, frame_h;             /* native frame size the app renders at */
    uint32_t *frame_buf; /* native frame pixels (frame_w × frame_h) */
    uint32_t *disp_buf;  /* NULL = use frame_buf directly; else = scaled win_w×win_h copy */
    uint64_t content_serial; /* unique across reconnects that reuse a client slot */
    uint64_t instance_id;
    bool     snapped;
    bool     maximized;    /* fully maximized (zone 3) — top status bar auto-hides */
    uint32_t pre_snap_x, pre_snap_y, pre_snap_w, pre_snap_h;
    char     title[64];
    char     app_id[64];    /* executable identity from the authenticated peer */
    /* partial-read state */
    uint8_t  hdr[IPC_HDR_SZ];
    int      hdr_got;
    uint8_t *payload;
    uint32_t pld_len;
    uint32_t pld_got;
} ipc_client_t;

static int          g_srv_fd      = -1;
static ipc_client_t g_clients[IPC_MAX_APPS];
static uint64_t g_content_serial;
static uint64_t g_instance_serial;
static int          g_focused_idx = -1;  /* which client has keyboard focus */
/* gui_next_z defined in gui.c -- shared counter so IPC and built-in windows compare correctly */
extern uint32_t gui_next_z(void);
static bool         g_ipc_needs_redraw = false;  /* set when a window closes; cleared by gui_on_tick */
static bool         g_press_consumed   = false;  /* titlebar press eaten by drag/double-click */

/* Suppress app mouse forwarding for the WHOLE press that a titlebar action
 * consumed (apps edge-detect from button state, so skipping only the press
 * event would just delay the phantom click to the next motion event).
 * Cleared when the button is released. */
bool ipc_press_suppressed(bool lbtn_down) {
    if (!lbtn_down) { g_press_consumed = false; return false; }
    return g_press_consumed;
}
/* Cascading spawn position: new windows offset by 28px from each other */
static uint32_t     g_cascade_x   = 0;
static uint32_t     g_cascade_y   = 0;

/* ── Toast notification state ────────────────────────────────────────────── */
#define NOTIFY_DURATION_S 3
static char    g_notify_text[80] = {0};
static time_t  g_notify_expire   = 0;   /* monotonic time when notification ends */

/* ── Shared clipboard ────────────────────────────────────────────────────── */
#define CLIP_MAX 4096
static char g_clipboard[CLIP_MAX] = {0};

/* Raise a window to the top of the z-stack */
static void ipc_raise(int i) {
    g_clients[i].z_order = gui_next_z();
}

/* ── Window drag state ────────────────────────────────────────────────────── */
#define IPC_DRAG_STRIP   24   /* top N pixels of an IPC window act as drag handle */
#define IPC_CLOSE_BTN_SZ 18   /* close button square size (in the drag strip) */
#define IPC_SNAP_ZONE    40   /* px from screen edge that activates snap */
#define IPC_RESIZE_MARGIN 10  /* px at right/bottom edge that act as resize handle */
#define IPC_MIN_WIN_W    200
#define IPC_MIN_WIN_H    150
static int   g_drag_idx   = -1;   /* which client is being dragged */
static int32_t g_drag_ox  = 0;    /* cursor offset within window at drag start */
static int32_t g_drag_oy  = 0;
static int   g_snap_preview = 0;  /* 0=none, 1=left, 2=right, 3=max */
/* Resize state */
static int   g_resize_idx = -1;
static int32_t g_resize_mx0 = 0, g_resize_my0 = 0;
static uint32_t g_resize_w0 = 0, g_resize_h0 = 0;
static uint32_t g_resize_x0 = 0, g_resize_y0 = 0;  /* window pos at resize start */
static bool  g_resize_do_w = false, g_resize_do_h = false;
static bool  g_resize_do_left = false, g_resize_do_top = false;
/* File drag-and-drop state */
#define IPC_DRAG_FILE_MAX 1024
static bool  g_file_drag      = false;
static char  g_file_drag_path[IPC_DRAG_FILE_MAX] = {0};
static int   g_file_drag_src  = -1;   /* source client index */
static int32_t g_file_drag_mx = 0, g_file_drag_my = 0;  /* last cursor pos during drag */

static void ipc_send(ipc_client_t *c, uint32_t type, const void *data, uint32_t len);  /* fwd */

/* Nearest-neighbour scale src (sw×sh) into dst (dw×dh) */
static void scale_buf(const uint32_t *src, uint32_t sw, uint32_t sh,
                      uint32_t *dst, uint32_t dw, uint32_t dh) {
    for (uint32_t y = 0; y < dh; y++) {
        uint32_t sy = y * sh / dh;
        const uint32_t *srow = src + sy * sw;
        uint32_t       *drow = dst + y  * dw;
        for (uint32_t x = 0; x < dw; x++)
            drow[x] = srow[x * sw / dw];
    }
}

/* Apply a snap zone to client i (1=left half, 2=right half, 3=maximize) */
static void ipc_apply_snap(int i, int zone) {
    ipc_client_t *c = &g_clients[i];
    /* Snap within the desktop work area (shared struts) so an IPC app window
     * never overlaps the panel, whichever edge it's on. */
    extern uint64_t desk_left(void); extern uint64_t desk_top(void);
    extern uint64_t desk_availw(void); extern uint64_t desk_avail(void);
    extern uint64_t desk_bot(void); extern bool statusbar_bottom(void);
    extern bool g_theme_statusbar_on(void);
    uint32_t dl = (uint32_t)desk_left(),  dt = (uint32_t)desk_top();
    uint32_t dw = (uint32_t)desk_availw(), dh = (uint32_t)desk_avail();
    /* When a top status bar is present it auto-hides on maximize, so a maximized
     * window fills from the very top edge (y=0) down to the dock. */
    bool top_bar = g_theme_statusbar_on() && !statusbar_bottom();
    uint32_t maxtop = top_bar ? 0u : dt;
    uint32_t maxh   = (uint32_t)desk_bot() - maxtop;

    if (!c->snapped) {
        c->pre_snap_x = c->win_x;
        c->pre_snap_y = c->win_y;
        c->pre_snap_w = c->win_w;
        c->pre_snap_h = c->win_h;
    }
    c->maximized = false;
    switch (zone) {
    case 1:  /* left half */
        c->win_x = dl;          c->win_y = dt; c->win_w = dw / 2;      c->win_h = dh;
        break;
    case 2:  /* right half */
        c->win_x = dl + dw / 2; c->win_y = dt; c->win_w = dw - dw / 2; c->win_h = dh;
        break;
    case 3:  /* maximize — fill to the top edge, bar auto-hides */
        c->win_x = dl;          c->win_y = maxtop; c->win_w = dw;      c->win_h = maxh;
        c->maximized = true;
        break;
    }
    c->snapped = true;

    /* Allocate or reallocate scaled display buffer */
    free(c->disp_buf);
    c->disp_buf = malloc((size_t)c->win_w * c->win_h * 4);
    if (c->disp_buf && c->frame_buf)
        scale_buf(c->frame_buf, c->frame_w, c->frame_h, c->disp_buf, c->win_w, c->win_h);
    c->content_serial = ++g_content_serial;

    g_ipc_needs_redraw = true;
    /* Notify app of new size */
    uint16_t rsz[2] = { (uint16_t)c->win_w, (uint16_t)c->win_h };
    ipc_send(c, IPC_WIN_RESIZE, rsz, sizeof(rsz));
}

/* Restore a snapped window to its pre-snap dimensions */
static void ipc_unsnap(int i) {
    ipc_client_t *c = &g_clients[i];
    if (!c->snapped) return;
    c->win_x = c->pre_snap_x;
    c->win_y = c->pre_snap_y;
    c->win_w = c->pre_snap_w;
    c->win_h = c->pre_snap_h;
    c->snapped = false;
    c->maximized = false;
    /* If restored size differs from frame, keep scaling via disp_buf */
    if (c->win_w != c->frame_w || c->win_h != c->frame_h) {
        free(c->disp_buf);
        c->disp_buf = malloc((size_t)c->win_w * c->win_h * 4);
        if (c->disp_buf && c->frame_buf)
            scale_buf(c->frame_buf, c->frame_w, c->frame_h,
                      c->disp_buf, c->win_w, c->win_h);
    } else {
        free(c->disp_buf); c->disp_buf = NULL;
    }
    c->content_serial = ++g_content_serial;
    g_ipc_needs_redraw = true;
    uint16_t rsz[2] = { (uint16_t)c->win_w, (uint16_t)c->win_h };
    ipc_send(c, IPC_WIN_RESIZE, rsz, sizeof(rsz));
}

/* True when any live, non-minimized IPC app window is maximized. Used by the
 * kernel-side any_window_maximized() to auto-hide the top status bar. */
bool ipc_any_maximized(void) {
    for (int i = 0; i < IPC_MAX_APPS; i++)
        if (g_clients[i].active && g_clients[i].maximized && !g_clients[i].minimized)
            return true;
    return false;
}

/* ── Send a message to an app ────────────────────────────────────────────── */
static void ipc_send(ipc_client_t *c, uint32_t type, const void *data, uint32_t len) {
    if (c->fd < 0) return;
    uint8_t hdr[IPC_HDR_SZ];
    memcpy(hdr,     &type, 4);
    memcpy(hdr + 4, &len,  4);
    /* Best-effort writes — if they fail the app disconnected */
    if (write(c->fd, hdr, IPC_HDR_SZ) < 0) return;
    if (len > 0 && data) write(c->fd, data, len);
}

static void ipc_disconnect_client(ipc_client_t *c);  /* forward decl */

/* ── Dispatch a fully-received message from an app ──────────────────────── */
static void ipc_dispatch(ipc_client_t *c, uint32_t type,
                         const uint8_t *pld, uint32_t pld_len) {
    switch (type) {
    case IPC_APP_CONNECT: {
        if (pld_len < 4) break;
        uint16_t req_w, req_h;
        memcpy(&req_w, pld,     2);
        memcpy(&req_h, pld + 2, 2);
        if (pld_len > 4)
            snprintf(c->title, sizeof(c->title), "%.*s", (int)(pld_len - 4), pld + 4);
        else
            snprintf(c->title, sizeof(c->title), "App");

        /* Clamp window size and reject overflow-prone dimensions */
        if (req_w > 1920) req_w = 1920;
        if (req_h > 1080) req_h = 1080;
        if (req_w == 0 || req_h == 0) break;
        if ((uint64_t)req_w * req_h > (64u * 1024u * 1024u / 4u)) break;
        c->instance_id = ++g_instance_serial;

        /* Assign initial z-order */
        c->z_order = gui_next_z();

        /* Center the window using actual framebuffer dimensions */
        uint32_t fb_w = (uint32_t)console_fb_width();
        uint32_t fb_h = (uint32_t)console_fb_height();
        if (fb_w == 0) fb_w = 1920;
        if (fb_h == 0) fb_h = 1080;
        c->win_w   = req_w; c->frame_w = req_w;
        c->win_h   = req_h; c->frame_h = req_h;
        /* Centered base, with a cascade offset so each new IPC window steps down-right
         * instead of piling on the exact same spot. */
        uint32_t tb_h = 28u;
        uint32_t cx0 = (fb_w > req_w) ? (fb_w - req_w) / 2u : 0;
        uint32_t cy0 = (fb_h > tb_h + req_h) ? tb_h + (fb_h - tb_h - req_h) / 2u : tb_h;
        c->win_x = cx0 + g_cascade_x;
        c->win_y = cy0 + g_cascade_y;
        uint32_t max_x = fb_w > req_w ? fb_w - req_w : 0;
        uint32_t max_y = (fb_h > tb_h + req_h) ? fb_h - tb_h - req_h : 0;
        if (c->win_x + req_w > fb_w) c->win_x = max_x;
        if (c->win_y + req_h + tb_h > fb_h) c->win_y = max_y;
        g_cascade_x = (g_cascade_x + 28u > 168u) ? 0u : g_cascade_x + 28u;
        g_cascade_y = (g_cascade_y + 28u > 168u) ? 0u : g_cascade_y + 28u;
        c->snapped = false;

        fprintf(stderr, "[ipc] app '%s' connected, window %ux%u at (%u,%u)\n",
                c->title, c->win_w, c->win_h, c->win_x, c->win_y);

        /* Allocate native frame buffer */
        free(c->frame_buf); free(c->disp_buf); c->disp_buf = NULL;
        c->frame_buf = calloc(c->frame_w * c->frame_h, 4);
        c->content_serial = ++g_content_serial;

        /* A newly launched native window owns the keyboard across layers. */
        __attribute__((weak)) void wayland_clear_kbd_focus(void);
        if (wayland_clear_kbd_focus) wayland_clear_kbd_focus();
        g_focused_idx = (int)(c - g_clients);

        /* Reply with window info */
        uint32_t resp[5] = {
            c->win_id, c->win_x, c->win_y, c->win_w, c->win_h
        };
        ipc_send(c, IPC_WIN_CREATED, resp, sizeof(resp));
        break;
    }
    case IPC_APP_FRAME: {
        /* {uint32_t x, y, w, h} + pixel data */
        if (pld_len < 16) break;
        uint32_t fx, fy, fw, fh;
        memcpy(&fx, pld,      4);
        memcpy(&fy, pld + 4,  4);
        memcpy(&fw, pld + 8,  4);
        memcpy(&fh, pld + 12, 4);
        /* Overflow-safe size check: reject unreasonable dimensions */
        if (fw == 0 || fh == 0 || fw > 8192 || fh > 8192) break;
        uint64_t pixel_bytes = (uint64_t)fw * fh * 4u;
        if (pixel_bytes > (64u * 1024u * 1024u)) break;   /* max 64 MB frame */
        uint32_t expected = 16u + (uint32_t)pixel_bytes;
        if (pld_len < expected) break;

        /* Allow apps to dynamically resize their frame (full-frame update only) */
        if (fx == 0 && fy == 0 && (fw != c->frame_w || fh != c->frame_h)) {
            uint32_t *nb = calloc(fw * fh, 4);
            if (nb) {
                free(c->frame_buf);
                c->frame_buf = nb;
                c->content_serial = ++g_content_serial;
                c->frame_w = fw;
                c->frame_h = fh;
                if (!c->snapped) {
                    /* App sent corrected size — window now matches, drop the scaled disp_buf.
                     * The window may have SHRUNK or moved (top/left resize), so the area it
                     * vacated must be repainted with whatever is behind it. Request a GUI
                     * full-redraw instead of filling the old rect black (the old code left a
                     * black box wherever the desktop/another window should now show). */
                    c->win_w = fw; c->win_h = fh;
                    free(c->disp_buf); c->disp_buf = NULL;
                    g_ipc_needs_redraw = true;
                } else {
                    /* Snapped: reallocate disp_buf at snap dimensions */
                    free(c->disp_buf);
                    c->disp_buf = calloc(c->win_w * c->win_h, 4);
                }
            }
        }

        /* Update native frame_buf. Bounds check in 64-bit so a hostile fx/fy
         * near UINT32_MAX cannot wrap fx+fw to a small value that passes the
         * test and then aims the memcpy far past the frame buffer. */
        if (!c->minimized && c->frame_buf &&
            (uint64_t)fx + fw <= c->frame_w && (uint64_t)fy + fh <= c->frame_h) {
            const uint32_t *src = (const uint32_t *)(pld + 16);
            for (uint32_t row = 0; row < fh; row++)
                memcpy(c->frame_buf + (fy + row) * c->frame_w + fx,
                       src + row * fw, fw * 4);
            /* If disp_buf exists (snapped or user-resized), keep it in sync */
            if (c->disp_buf)
                scale_buf(c->frame_buf, c->frame_w, c->frame_h,
                          c->disp_buf, c->win_w, c->win_h);
            c->content_serial = ++g_content_serial;
        }
        break;
    }
    case IPC_APP_TITLE: {
        if (pld_len == 0) break;
        snprintf(c->title, sizeof(c->title), "%.*s", (int)pld_len, pld);
        fprintf(stderr, "[ipc] app title: %s\n", c->title);
        break;
    }
    case IPC_APP_CLOSE:
        ipc_disconnect_client(c);
        break;
    case IPC_NOTIFY: {
        if (pld_len > 0) {
            uint32_t len = pld_len < (uint32_t)(sizeof(g_notify_text) - 1)
                         ? pld_len : (uint32_t)(sizeof(g_notify_text) - 1);
            memcpy(g_notify_text, pld, len);
            g_notify_text[len] = '\0';
            g_notify_expire = time(NULL) + NOTIFY_DURATION_S;
            fprintf(stderr, "[ipc] notify: %s\n", g_notify_text);
        }
        break;
    }
    case IPC_CLIP_SET: {
        if (pld_len > 0) {
            uint32_t len = pld_len < (uint32_t)(CLIP_MAX - 1) ? pld_len : (uint32_t)(CLIP_MAX - 1);
            memcpy(g_clipboard, pld, len);
            g_clipboard[len] = '\0';
            fprintf(stderr, "[ipc] clipboard set (%u bytes)\n", len);
        }
        break;
    }
    case IPC_CLIP_GET: {
        uint32_t len = (uint32_t)strlen(g_clipboard);
        ipc_send(c, IPC_CLIP_DATA, g_clipboard, len);
        break;
    }
    case IPC_OPEN_FILE: {
        if (pld_len > 0 && pld_len < 512) {
            char path[512];
            memcpy(path, pld, pld_len);
            path[pld_len] = '\0';
            const char *ext = strrchr(path, '.');
            bool use_editor = false, use_image = false;
            if (ext) {
                static const char *editable[] = {
                    ".txt", ".md", ".c", ".h", ".sh", ".cfg", ".conf",
                    ".ini", ".json", ".xml", ".py", ".lua", ".log", NULL
                };
                static const char *images[] = {
                    ".bmp", ".ppm", ".pgm", ".png", ".jpg", ".jpeg", NULL
                };
                for (int ei = 0; editable[ei]; ei++) {
                    if (strcasecmp(ext, editable[ei]) == 0) { use_editor = true; break; }
                }
                for (int ii = 0; images[ii]; ii++) {
                    if (strcasecmp(ext, images[ii]) == 0) { use_image = true; break; }
                }
            }
            extern void gui_spawn_app_with_arg(const char *path, const char *arg);
            if (use_image) {
                gui_spawn_app_with_arg("/bin/fifi-imageviewer", path);
            } else if (use_editor) {
                gui_spawn_app_with_arg("/bin/fifi-editor", path);
            } else {
                extern void gui_open_in_viewer(const char *path);
                gui_open_in_viewer(path);
            }
        }
        break;
    }
    case IPC_SET_WALLPAPER: {
        if (pld_len > 0 && pld_len < 512) {
            char path[512];
            memcpy(path, pld, pld_len);
            path[pld_len] = '\0';
            extern void gui_set_wallpaper_image(const char *path);
            gui_set_wallpaper_image(path);
        }
        break;
    }
    case IPC_ADD_DESK_ICON: {
        if (pld_len > 1 && pld_len < 512) {
            char buf[512];
            memcpy(buf, pld, pld_len);
            buf[pld_len] = '\0';
            /* payload: path\0label (label is optional, defaults to basename) */
            const char *ipath = buf;
            const char *ilabel = NULL;
            size_t plen = strlen(ipath);
            if (plen + 1 < pld_len) ilabel = buf + plen + 1;
            extern void gui_add_desktop_icon(const char *path, const char *label);
            gui_add_desktop_icon(ipath, ilabel);
        }
        break;
    }
    case IPC_SYSTEM_PROFILE: {
        if (pld_len == 1u && pld[0] < 4u) {
            extern void system_profile_set(int profile);
            system_profile_set((int)pld[0]);
            g_ipc_needs_redraw = true;
        }
        break;
    }
    case IPC_DRAG_START: {
        if (pld_len > 0 && pld_len < IPC_DRAG_FILE_MAX) {
            memcpy(g_file_drag_path, pld, pld_len);
            g_file_drag_path[pld_len] = '\0';
            g_file_drag = true;
            g_file_drag_src = (int)(c - g_clients);
            fprintf(stderr, "[ipc] drag start: %s\n", g_file_drag_path);
        }
        break;
    }
    default:
        break;
    }
}

/* Common teardown: close socket, release memory, clear focus/drag state */
static void ipc_free_client(ipc_client_t *c) {
    if (c->fd >= 0) { close(c->fd); c->fd = -1; }
    c->active = false;
    if (c->payload)   { free(c->payload);   c->payload   = NULL; }
    if (c->frame_buf) { free(c->frame_buf); c->frame_buf = NULL; }
    if (c->disp_buf)  { free(c->disp_buf);  c->disp_buf  = NULL; }
    c->snapped = false;
    int i = (int)(c - g_clients);
    if (g_focused_idx == i) g_focused_idx = -1;
    if (g_drag_idx    == i) g_drag_idx    = -1;
    g_ipc_needs_redraw = true;
}

/* Disconnect a client cleanly (socket EOF/error or IPC_APP_CLOSE) */
static void ipc_disconnect_client(ipc_client_t *c) {
    if (!c->active) return;
    fprintf(stderr, "[ipc] app '%s' disconnected\n", c->title);
    ipc_free_client(c);
}

/* ── Read available data from one client ─────────────────────────────────── */
static void ipc_read_client(ipc_client_t *c) {
    /* A fullscreen frame spans many socket reads. Drain available chunks in
     * this turn instead of waiting for another poll/render cycle per chunk.
     * Bound work so a continuously writing client cannot starve input. */
    size_t budget = 16u * 1024u * 1024u;
    while (budget) {
        /* Phase 1: fill header */
        if (c->hdr_got < IPC_HDR_SZ) {
            size_t want = IPC_HDR_SZ - c->hdr_got;
            if (want > budget) want = budget;
            ssize_t n = read(c->fd, c->hdr + c->hdr_got, want);
            if (n <= 0) {
                if (n < 0 && errno == EINTR) continue;
                if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) {
                    /* Disconnected */
                    ipc_disconnect_client(c);
                }
                return;
            }
            c->hdr_got += (int)n;
            budget -= (size_t)n;
            if (c->hdr_got < IPC_HDR_SZ) continue;

            /* Parse header */
            memcpy(&c->pld_len, c->hdr + 4, 4);
            if (c->pld_len > FIFI_IPC_MAX_PAYLOAD) {
                /* Absurd payload — drop client */
                ipc_disconnect_client(c);
                return;
            }
            c->pld_got = 0;
            if (c->pld_len > 0) {
                free(c->payload);
                c->payload = malloc(c->pld_len);
                if (!c->payload) {
                    ipc_disconnect_client(c);
                    return;
                }
            }
        }

        /* Phase 2: fill payload */
        if (c->pld_len > 0 && c->pld_got < c->pld_len) {
            size_t want = c->pld_len - c->pld_got;
            if (want > budget) want = budget;
            if (!want) return;
            ssize_t n = read(c->fd, c->payload + c->pld_got, want);
            if (n <= 0) {
                if (n < 0 && errno == EINTR) continue;
                if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK))
                    ipc_disconnect_client(c);
                return;
            }
            c->pld_got += (uint32_t)n;
            budget -= (size_t)n;
            if (c->pld_got < c->pld_len) continue;
        }

        /* Full message received */
        uint32_t type;
        memcpy(&type, c->hdr, 4);
        ipc_dispatch(c, type, c->payload, c->pld_len);
        if (!c->active) return;   /* dispatch disconnected the client */

        /* Reset for next message */
        c->hdr_got = 0;
        c->pld_len = 0;
        c->pld_got = 0;
        free(c->payload);
        c->payload = NULL;
    }
}

/* ── Public API ──────────────────────────────────────────────────────────── */

void ipc_init(void) {
    unlink(FIFI_SOCK);

    g_srv_fd = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (g_srv_fd < 0) {
        fprintf(stderr, "[ipc] socket failed: %d\n", errno);
        return;
    }

    struct sockaddr_un addr = {0};
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, FIFI_SOCK, sizeof(addr.sun_path) - 1);

    if (bind(g_srv_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0 ||
        listen(g_srv_fd, IPC_MAX_APPS) < 0) {
        fprintf(stderr, "[ipc] bind/listen failed: %d\n", errno);
        close(g_srv_fd);
        g_srv_fd = -1;
        return;
    }
    /* The compositor remains privileged while ordinary apps run as the single
     * desktop uid. Restrict the socket to root + the FiFi desktop group. */
    chown(FIFI_SOCK, 0, 1000);
    chmod(FIFI_SOCK, 0660);

    for (int i = 0; i < IPC_MAX_APPS; i++) {
        g_clients[i].fd     = -1;
        g_clients[i].active = false;
    }

    fprintf(stderr, "[ipc] listening on %s\n", FIFI_SOCK);
}

/* Call this every compositor tick — accepts new connections, reads messages. */
void ipc_poll(void) {
    if (g_srv_fd < 0) return;

    /* Accept new connections — only allow same-UID processes */
    for (;;) {
        int fd = accept4(g_srv_fd, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (fd < 0) break;

        struct ucred cr;
        socklen_t cr_len = sizeof(cr);
        if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cr, &cr_len) != 0 ||
            (cr.uid != 0 && cr.uid != 1000)) {
            fprintf(stderr, "[ipc] rejected connection from uid %d\n", cr.uid);
            close(fd);
            continue;
        }

        bool accepted = false;
        for (int i = 0; i < IPC_MAX_APPS; i++) {
            if (!g_clients[i].active) {
                memset(&g_clients[i], 0, sizeof(g_clients[i]));
                g_clients[i].fd     = fd;
                g_clients[i].active = true;
                char link[64], executable[512];
                snprintf(link,sizeof link,"/proc/%ld/exe",(long)cr.pid);
                ssize_t n=readlink(link,executable,sizeof executable-1);
                if(n>0) {
                    executable[n]=0;
                    const char *base=strrchr(executable,'/');
                    snprintf(g_clients[i].app_id,sizeof g_clients[i].app_id,"%.63s",base?base+1:executable);
                }
                fprintf(stderr, "[ipc] new app client (slot %d)\n", i);
                accepted = true;
                break;
            }
        }
        if (!accepted) {
            fprintf(stderr, "[ipc] max clients — refusing connection\n");
            close(fd);
        }
    }

    /* Read from all active clients */
    for (int i = 0; i < IPC_MAX_APPS; i++) {
        if (g_clients[i].active && g_clients[i].fd >= 0)
            ipc_read_client(&g_clients[i]);
    }
}

/* Close-button hit box for client c: top-right corner of drag strip */
/* Button hit boxes mirror the chrome layout in ipc_draw_overlays: each button is
 * 24px wide, packed from the right edge (close, then maximize, then minimize), and
 * spans the full 24px title-bar height — identical to built-in windows. */
#define IPC_BTN_W   24u
#define IPC_TITLE_H 24u
static inline bool close_btn_hit(const ipc_client_t *c, int32_t mx, int32_t my) {
    uint32_t bx = c->win_x + c->win_w - IPC_BTN_W;
    return (uint32_t)mx >= bx && (uint32_t)mx < bx + IPC_BTN_W &&
           (uint32_t)my >= c->win_y && (uint32_t)my < c->win_y + IPC_TITLE_H;
}
static inline bool max_btn_hit(const ipc_client_t *c, int32_t mx, int32_t my) {
    if (c->win_w < IPC_BTN_W * 3u + 16u) return false;
    uint32_t bx = c->win_x + c->win_w - IPC_BTN_W * 2u;
    return (uint32_t)mx >= bx && (uint32_t)mx < bx + IPC_BTN_W &&
           (uint32_t)my >= c->win_y && (uint32_t)my < c->win_y + IPC_TITLE_H;
}
static inline bool min_btn_hit(const ipc_client_t *c, int32_t mx, int32_t my) {
    if (c->win_w < IPC_BTN_W * 3u + 16u) return false;
    uint32_t bx = c->win_x + c->win_w - IPC_BTN_W * 3u;
    return (uint32_t)mx >= bx && (uint32_t)mx < bx + IPC_BTN_W &&
           (uint32_t)my >= c->win_y && (uint32_t)my < c->win_y + IPC_TITLE_H;
}

/* Kill a client (close button / Alt+F4) */
static void ipc_kill_client(int i) {
    ipc_client_t *c = &g_clients[i];
    if (!c->active) return;
    fprintf(stderr, "[ipc] closed '%s' via close button\n", c->title);
    ipc_free_client(c);
}

/* Check if click lands on any window's close, minimize, or maximize button. */
bool ipc_try_close_at(int32_t mx, int32_t my) {
    /* Only check buttons on the topmost window at (mx,my) so windows behind
     * others cannot intercept clicks via invisible buttons. */
    int best_i = -1;
    uint32_t best_z = 0;
    for (int i = 0; i < IPC_MAX_APPS; i++) {
        ipc_client_t *c = &g_clients[i];
        if (!c->active || c->fd < 0 || c->win_w == 0 || c->minimized) continue;
        if ((uint32_t)mx >= c->win_x && (uint32_t)mx < c->win_x + c->win_w &&
            (uint32_t)my >= c->win_y && (uint32_t)my < c->win_y + c->win_h) {
            if (c->z_order > best_z) { best_z = c->z_order; best_i = i; }
        }
    }
    if (best_i < 0) return false;
    ipc_client_t *c = &g_clients[best_i];
    if (close_btn_hit(c, mx, my)) {
        ipc_kill_client(best_i);
        return true;
    }
    if (min_btn_hit(c, mx, my)) {
        c->minimized = true;
        if (g_focused_idx == best_i) g_focused_idx = -1;
        g_ipc_needs_redraw = true;
        fprintf(stderr, "[ipc] minimized '%s'\n", c->title);
        return true;
    }
    if (max_btn_hit(c, mx, my)) {
        if (c->snapped)
            ipc_unsnap(best_i);
        else
            ipc_apply_snap(best_i, 3);
        return true;
    }
    return false;
}

/* Blit every active IPC window's cached frame into the backbuffer.
 * Call this AFTER gui_on_tick() so IPC windows appear on top of the wallpaper. */
/* Check-and-clear flag: returns true if an IPC window closed since last call */
bool ipc_needs_redraw(void) {
    bool v = g_ipc_needs_redraw;
    g_ipc_needs_redraw = false;
    return v;
}

/* Partial socket reads and idle apps do not change the visible scene. Include
 * all window/chrome and transient overlay state so moving, hiding, closing or
 * updating a window still repaints its previous footprint immediately. */
bool ipc_scene_changed(void) {
    static uint64_t previous;
    uint64_t signature = UINT64_C(14695981039346656037);
#define IPC_SCENE(value) do { signature ^= (uint64_t)(value); \
    signature *= UINT64_C(1099511628211); } while (0)
    IPC_SCENE(g_focused_idx);
    for (int i = 0; i < IPC_MAX_APPS; i++) {
        ipc_client_t *c = &g_clients[i];
        if (!c->active || c->fd < 0 || !c->win_w || c->minimized || !c->frame_buf) continue;
        IPC_SCENE(i); IPC_SCENE(c->content_serial); IPC_SCENE(c->z_order);
        IPC_SCENE(c->win_x); IPC_SCENE(c->win_y);
        IPC_SCENE(c->win_w); IPC_SCENE(c->win_h);
        IPC_SCENE(c->frame_w); IPC_SCENE(c->frame_h);
        IPC_SCENE(c->snapped); IPC_SCENE(c->maximized);
        for (size_t j = 0; j < sizeof c->title && c->title[j]; j++)
            IPC_SCENE((unsigned char)c->title[j]);
    }
    IPC_SCENE(g_snap_preview); IPC_SCENE(g_drag_idx);
    IPC_SCENE(g_file_drag);
    if (g_file_drag) {
        IPC_SCENE(g_file_drag_mx); IPC_SCENE(g_file_drag_my);
        for (size_t j = 0; j < sizeof g_file_drag_path && g_file_drag_path[j]; j++)
            IPC_SCENE((unsigned char)g_file_drag_path[j]);
    }
    IPC_SCENE(g_notify_expire);
    for (size_t j = 0; j < sizeof g_notify_text && g_notify_text[j]; j++)
        IPC_SCENE((unsigned char)g_notify_text[j]);
#undef IPC_SCENE
    bool changed = signature != previous;
    previous = signature;
    return changed;
}

/* Draw one IPC window's chrome (title bar, buttons, title text, 1px border).
 * Drawn IDENTICALLY to built-in windows (kernel/src/gui.c win_draw_chrome) so IPC
 * apps look exactly like Terminal/Files/Settings: same title-bar colours, same button
 * positions (24px from the right), same x / + / _ glyphs.
 * Called from ipc_blit_all() right after each window's body so the whole window
 * (body + chrome) is painted as a unit in z-order — a higher window then fully
 * overpaints any lower window. */
static void ipc_draw_chrome(ipc_client_t *c) {
    uint64_t fw = console_font_width();
    uint64_t fh = console_font_height();
    if (c->win_w < (uint32_t)(IPC_CLOSE_BTN_SZ + 6)) return;

    bool focused = (g_focused_idx == (int)(c - g_clients));

    const uint32_t TITLE_H   = 24u;
    const uint32_t BTN_W     = 24u;
    const uint32_t C_TITLEFG = 0xFFe8eeffu;
    /* FiFi Breeze: same gradient + colors as win_draw_chrome() */
    uint32_t grad_top = focused ? 0x00324a72u : 0x00202836u;
    uint32_t grad_bot = focused ? 0x001e2c48u : 0x00161c26u;

    uint32_t cls_x = c->win_x + c->win_w - BTN_W;
    uint32_t max_x = cls_x - BTN_W;
    uint32_t min_x = max_x - BTN_W;
    uint32_t gy    = (uint32_t)c->win_y + (TITLE_H > fh ? (uint32_t)((TITLE_H - fh) / 2u) : 0u);

    /* Title bar gradient + top highlight hairline + bottom separator */
    console_fill_vgrad(c->win_x, c->win_y, c->win_w, TITLE_H, grad_top, grad_bot);
    console_fill_rect(c->win_x, c->win_y, c->win_w, 1u,
                      focused ? 0x00466492u : 0x002a3446u);
    console_fill_rect(c->win_x, c->win_y + TITLE_H - 1u, c->win_w, 1u, 0x0010192au);

    /* Title text: centered if it fits before the buttons, else left-aligned + clipped.
     * text_end is computed in 64-bit (min_x wraps in uint32 for windows < 72px wide). */
    if (fw > 0 && fh > 0) {
        size_t tlen = 0; while (tlen < sizeof(c->title) && c->title[tlen]) tlen++;
        uint64_t right    = (uint64_t)c->win_x + c->win_w;
        uint64_t text_end = right > (uint64_t)BTN_W * 3u + 4u
                          ? right - (uint64_t)BTN_W * 3u - 4u : 0u;
        uint64_t avail  = (text_end > c->win_x + 8u) ? text_end - (c->win_x + 8u) : 0u;
        uint64_t tw = 0u;
        size_t fit = 0u;
        while (fit < tlen) {
            uint64_t next = tw + console_glyph_advance_cp((unsigned char)c->title[fit]);
            if (next > avail) break;
            tw = next;
            fit++;
        }
        uint64_t tx;
        if (fit == tlen)
            tx = c->win_x + (c->win_w - tw) / 2u;   /* centered */
        else
            tx = c->win_x + 8u;                                       /* left, will clip */
        for (size_t j = 0; j < fit && tx < text_end; j++) {
            uint32_t cp = (unsigned char)c->title[j];
            console_render_glyph_prop_fg_cp(tx, gy, cp, C_TITLEFG);
            tx += console_glyph_advance_cp(cp);
        }
    }

    /* Buttons: conventional flat symbols (minimize / maximize / close), NOT
     * macOS traffic-light circles. Drawn from rectangles so no font glyph is
     * needed; matches gui_window.c chrome_buttons(). */
    uint64_t cyc = c->win_y + TITLE_H / 2u;
    uint32_t gc  = focused ? 0x00cbd6e6u : 0x00808c9cu;
    if (c->win_w >= BTN_W * 3u + 16u) {
        uint64_t mcx = min_x + BTN_W / 2u;                 /* minimize: bottom bar */
        console_fill_rect(mcx - 5u, cyc + 4u, 10u, 2u, gc);
        uint64_t xcx = max_x + BTN_W / 2u, sq = 9u;        /* maximize: square outline */
        uint64_t x0 = xcx - sq / 2u, y0 = cyc - sq / 2u;
        console_fill_rect(x0, y0, sq, 1u, gc);
        console_fill_rect(x0, y0 + sq - 1u, sq, 1u, gc);
        console_fill_rect(x0, y0, 1u, sq, gc);
        console_fill_rect(x0 + sq - 1u, y0, 1u, sq, gc);
    }
    uint64_t ccx = cls_x + BTN_W / 2u;                     /* close: X */
    for (uint64_t k = 0; k < 9u; k++) {
        console_fill_rect(ccx - 4u + k, cyc - 4u + k, 2u, 2u, gc);
        console_fill_rect(ccx - 4u + k, cyc + 4u - k, 2u, 2u, gc);
    }

    /* 1px window border — neutral frame, matches built-ins */
    uint32_t br_col = focused ? 0x00283a58u : 0x001d2634u;
    console_fill_rect(c->win_x,                 c->win_y,                 c->win_w, 1u, br_col);
    console_fill_rect(c->win_x,                 c->win_y + c->win_h - 1u, c->win_w, 1u, br_col);
    console_fill_rect(c->win_x,                 c->win_y,                 1u, c->win_h, br_col);
    console_fill_rect(c->win_x + c->win_w - 1u, c->win_y,                 1u, c->win_h, br_col);
    /* Focus ring, one pixel outside */
    if (focused) {
        uint32_t ring = 0x002b4d80u;
        if (c->win_y > 0)
            console_fill_rect(c->win_x > 0 ? c->win_x - 1u : 0u, c->win_y - 1u,
                              c->win_w + 2u, 1u, ring);
        console_fill_rect(c->win_x > 0 ? c->win_x - 1u : 0u, c->win_y + c->win_h,
                          c->win_w + 2u, 1u, ring);
        if (c->win_x > 0)
            console_fill_rect(c->win_x - 1u, c->win_y, 1u, c->win_h, ring);
        console_fill_rect(c->win_x + c->win_w, c->win_y, 1u, c->win_h, ring);
    }
}

/* Paint visible windows in ascending z-order, each as a unit (body THEN its own
 * chrome) so a higher-z window fully overpaints every lower window — body AND
 * chrome. (Two-pass body-then-chrome drawing let a lower window's title bar
 * bleed over a higher window's body.) If use_floor, windows with
 * z_order <= z_floor are skipped. */
static void ipc_paint_zsorted(bool use_floor, uint32_t z_floor) {
    int order[IPC_MAX_APPS];
    int n = 0;
    for (int i = 0; i < IPC_MAX_APPS; i++) {
        ipc_client_t *c = &g_clients[i];
        if (!c->active || c->fd < 0 || c->win_w == 0 || c->minimized || !c->frame_buf) continue;
        if (use_floor && c->z_order <= z_floor) continue;
        order[n++] = i;
    }
    /* Insertion sort by z_order ascending (lowest z blitted first, highest last = on top) */
    for (int a = 1; a < n; a++) {
        int key = order[a];
        int b = a - 1;
        while (b >= 0 && g_clients[order[b]].z_order > g_clients[key].z_order) {
            order[b + 1] = order[b];
            b--;
        }
        order[b + 1] = key;
    }
    for (int j = 0; j < n; j++) {
        ipc_client_t *c = &g_clients[order[j]];
        if (gpu_active()) {
            console_gpu_flush_layer();
            gpu_draw_pixels((uintptr_t)c, c->content_serial,
                            c->disp_buf ? c->disp_buf : c->frame_buf,
                            c->disp_buf ? (int)c->win_w : (int)c->frame_w,
                            c->disp_buf ? (int)c->win_h : (int)c->frame_h,
                            (int)c->win_x, (int)c->win_y, true);
        } else if (c->disp_buf)
            console_paste_rect(c->disp_buf, c->win_x, c->win_y, c->win_w, c->win_h);
        else
            console_paste_rect(c->frame_buf, c->win_x, c->win_y, c->frame_w, c->frame_h);
        ipc_draw_chrome(c);
    }
}

void ipc_blit_all(void) {
    ipc_paint_zsorted(false, 0);
}

/* Re-blit any IPC window that was raised ABOVE the Wayland layer, so a focused
 * IPC window (e.g. the App Store) visually sits on top of Wayland/XWayland
 * windows. Without this, ipc_blit_all() paints IPC windows first and
 * wayland_blit_surfaces() always overpaints them, so the App Store could never
 * come to the front even though the cross-layer input routing in main.c already
 * treats it as topmost. An IPC window counts as "above Wayland" when its
 * z_order exceeds the Wayland layer's shared raise value (gui_wl_z()). Called
 * from main.c right after wayland_blit_surfaces(), before the panels repaint. */
void ipc_overdraw_top(void) {
    extern uint32_t gui_wl_z(void);
    ipc_paint_zsorted(true, gui_wl_z());
}

/* Draw transient overlays that must sit above ALL windows: currently just the snap
 * preview while dragging. Per-window chrome is drawn by ipc_draw_chrome() inside
 * ipc_blit_all() so each window is painted (body + chrome) as a unit in z-order.
 * Called every tick from main.c after ipc_blit_all(). */
void ipc_draw_overlays(void) {
    /* ── Snap preview overlay while dragging ─────────────────────────────── */
    if (g_snap_preview && g_drag_idx >= 0) {
        uint32_t fb_w  = (uint32_t)console_fb_width();
        uint32_t fb_h  = (uint32_t)console_fb_height();
        uint32_t tb_h  = 32u;
        uint32_t vis_h = fb_h > tb_h ? fb_h - tb_h : fb_h;
        uint32_t px = 0, py = 0, pw = fb_w, ph = vis_h;
        if (g_snap_preview == 1) { pw = fb_w / 2; }
        else if (g_snap_preview == 2) { px = fb_w / 2; pw = fb_w - fb_w / 2; }
        /* Semi-transparent blue overlay: draw a 4-px border */
        uint32_t ov = 0x603878d8u;  /* semi-transparent blue */
        console_fill_rect(px,          py,          pw, 4u,  ov);
        console_fill_rect(px,          py + ph - 4u, pw, 4u,  ov);
        console_fill_rect(px,          py,          4u,  ph, ov);
        console_fill_rect(px + pw - 4u, py,          4u,  ph, ov);
    }
}

/* Check if mouse is over any IPC window; if so, give it focus. Returns true if hit.
 * Iterates in reverse z-order (topmost window wins), raises the hit window to front,
 * and starts a drag if the click is in the top IPC_DRAG_STRIP pixels. */
bool ipc_hit_test(int32_t mx, int32_t my) {
    /* Find the topmost (highest z_order) window under the cursor */
    int best_i = -1;
    uint32_t best_z = 0;
    for (int i = 0; i < IPC_MAX_APPS; i++) {
        ipc_client_t *c = &g_clients[i];
        if (!c->active || c->fd < 0 || c->win_w == 0 || c->minimized) continue;
        if ((uint32_t)mx >= c->win_x && (uint32_t)mx < c->win_x + c->win_w &&
            (uint32_t)my >= c->win_y && (uint32_t)my < c->win_y + c->win_h) {
            if (c->z_order > best_z) {
                best_z = c->z_order;
                best_i = i;
            }
        }
    }
    if (best_i < 0) return false;

    if (g_focused_idx != best_i) {
        g_focused_idx = best_i;
        fprintf(stderr, "[ipc] focus → '%s'\n", g_clients[best_i].title);
    }
    /* Raise to top of z-stack and request a fresh frame so it paints over siblings */
    ipc_raise(best_i);
    ipc_send(&g_clients[best_i], IPC_INVALIDATE, NULL, 0);

    /* Start drag if click is in the top drag strip (but NOT on close/minimize button) */
    if (g_drag_idx < 0 &&
        (uint32_t)my < g_clients[best_i].win_y + IPC_DRAG_STRIP &&
        !close_btn_hit(&g_clients[best_i], mx, my) &&
        !min_btn_hit(&g_clients[best_i], mx, my) &&
        !max_btn_hit(&g_clients[best_i], mx, my)) {
        /* Double-click on the titlebar toggles maximize/restore (like the
         * built-in windows) instead of starting a drag. */
        static struct timespec s_dc_ts;
        static int s_dc_idx = -1;
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        long ms = (now.tv_sec - s_dc_ts.tv_sec) * 1000L +
                  (now.tv_nsec - s_dc_ts.tv_nsec) / 1000000L;
        bool dbl = (s_dc_idx == best_i && ms > 0 && ms < 400);
        s_dc_ts = now; s_dc_idx = best_i;
        g_press_consumed = true;   /* titlebar press: never a content click */
        if (dbl) {
            if (g_clients[best_i].snapped) ipc_unsnap(best_i);
            else                           ipc_apply_snap(best_i, 3);
            g_ipc_needs_redraw = true;
            return true;
        }
        /* If snapped, unsnap first so we drag the native-size window */
        if (g_clients[best_i].snapped) ipc_unsnap(best_i);
        g_drag_idx = best_i;
        g_drag_ox  = mx - (int32_t)g_clients[best_i].win_x;
        g_drag_oy  = my - (int32_t)g_clients[best_i].win_y;
        g_snap_preview = 0;
    }
    return true;
}

/* Update drag position; returns true if a drag is active (caller should not send mouse events). */
bool ipc_drag_update(int32_t mx, int32_t my, bool lbtn) {
    if (g_drag_idx < 0) { g_snap_preview = 0; return false; }
    ipc_client_t *c = &g_clients[g_drag_idx];
    if (!c->active || c->fd < 0) { g_drag_idx = -1; g_snap_preview = 0; return false; }

    if (!lbtn) {
        /* Drag released — apply snap if near an edge */
        int snap = g_snap_preview;
        g_snap_preview = 0;
        g_drag_idx = -1;
        if (snap) ipc_apply_snap((int)(c - g_clients), snap);
        return false;
    }

    int32_t new_x = mx - g_drag_ox;
    int32_t new_y = my - g_drag_oy;
    uint32_t fb_h2 = (uint32_t)console_fb_height();
    uint32_t fb_w2 = (uint32_t)console_fb_width();
    uint32_t ipc_status_h = 20u;  /* STATUS_H: status bar at top */
    if (new_x < 0) new_x = 0;
    if (new_y < (int32_t)ipc_status_h) new_y = (int32_t)ipc_status_h;
    /* Clamp so window can't go fully off-screen right or bottom */
    uint32_t min_vis = (uint32_t)IPC_DRAG_STRIP;
    if (new_x + (int32_t)min_vis > (int32_t)fb_w2) new_x = (int32_t)fb_w2 - (int32_t)min_vis;
    if (new_y + (int32_t)min_vis > (int32_t)(fb_h2 - 32u)) new_y = (int32_t)(fb_h2 - 32u) - (int32_t)min_vis;
    if ((uint32_t)new_x != c->win_x || (uint32_t)new_y != c->win_y) {
        c->win_x = (uint32_t)new_x;
        c->win_y = (uint32_t)new_y;
        g_ipc_needs_redraw = true;
    }

    /* Determine snap preview zone from cursor position */
    int new_snap = 0;
    if (mx < IPC_SNAP_ZONE)                          new_snap = 1;  /* left half */
    else if (mx >= (int32_t)(fb_w2 - IPC_SNAP_ZONE)) new_snap = 2;  /* right half */
    else if (my < IPC_SNAP_ZONE)                     new_snap = 3;  /* maximize */
    g_snap_preview = new_snap;
    return true;
}

bool ipc_keyboard_active(void) {
    return g_focused_idx >= 0 &&
           g_clients[g_focused_idx].active &&
           g_clients[g_focused_idx].fd >= 0;
}

/* Returns the highest z_order across ALL active IPC windows. */
uint32_t ipc_topmost_z(void) {
    uint32_t best = 0;
    for (int i = 0; i < IPC_MAX_APPS; i++) {
        ipc_client_t *c = &g_clients[i];
        if (!c->active || c->fd < 0 || c->win_w == 0 || c->minimized) continue;
        if (c->z_order > best) best = c->z_order;
    }
    return best;
}

/* Returns the highest z_order of any IPC window that overlaps rect (rx,ry,rw,rh). */
uint32_t ipc_topmost_z_in_rect(uint32_t rx, uint32_t ry, uint32_t rw, uint32_t rh) {
    uint32_t best = 0;
    for (int i = 0; i < IPC_MAX_APPS; i++) {
        ipc_client_t *c = &g_clients[i];
        if (!c->active || c->fd < 0 || c->win_w == 0 || c->minimized) continue;
        /* AABB overlap test */
        if (c->win_x >= rx + rw || rx >= c->win_x + c->win_w) continue;
        if (c->win_y >= ry + rh || ry >= c->win_y + c->win_h) continue;
        if (c->z_order > best) best = c->z_order;
    }
    return best;
}

/* Returns the z_order of the focused IPC client, or 0 if none focused. */
uint32_t ipc_focused_global_z(void) {
    if (g_focused_idx < 0 || !g_clients[g_focused_idx].active ||
        g_clients[g_focused_idx].fd < 0) return 0;
    return g_clients[g_focused_idx].z_order;
}

/* Returns the highest z_order of any IPC window covering (mx,my), or 0 if none. */
uint32_t ipc_topmost_z_at(int32_t mx, int32_t my) {
    uint32_t best = 0;
    for (int i = 0; i < IPC_MAX_APPS; i++) {
        ipc_client_t *c = &g_clients[i];
        if (!c->active || c->fd < 0 || c->win_w == 0 || c->minimized) continue;
        if ((uint32_t)mx >= c->win_x && (uint32_t)mx < c->win_x + c->win_w &&
            (uint32_t)my >= c->win_y && (uint32_t)my < c->win_y + c->win_h) {
            if (c->z_order > best) best = c->z_order;
        }
    }
    return best;
}

/* Send a key event to the focused app */
void ipc_send_focused_key(uint8_t key) {
    if (!ipc_keyboard_active()) return;
    ipc_send(&g_clients[g_focused_idx], IPC_INPUT_KEY, &key, 1);
}

/* Send mouse event (absolute screen coords) to the focused app translated to
 * window-relative coords. payload: {int32_t rx, ry; uint8_t btns; int8_t scroll} */
void ipc_send_focused_mouse(int32_t mx, int32_t my, uint8_t btns) {
    if (!ipc_keyboard_active()) return;
    ipc_client_t *c = &g_clients[g_focused_idx];
    int32_t rx = mx - (int32_t)c->win_x;
    int32_t ry = my - (int32_t)c->win_y;
    extern int8_t mouse_consume_scroll(void);
    int8_t scroll = mouse_consume_scroll();
    uint8_t buf[10];
    memcpy(buf,     &rx,  4);
    memcpy(buf + 4, &ry,  4);
    buf[8] = btns;
    buf[9] = (uint8_t)scroll;
    ipc_send(c, IPC_INPUT_MOUSE, buf, sizeof(buf));
}

/* Returns true if mx,my is in any of the 8 resize zones of window c.
 * do_w/do_h = right/bottom edge; do_left/do_top = left/top edge. */
static bool resize_hit(const ipc_client_t *c, int32_t mx, int32_t my,
                       bool *do_w, bool *do_h) {
    int32_t rx = mx - (int32_t)c->win_x;
    int32_t ry = my - (int32_t)c->win_y;
    if (rx < 0 || ry < 0 || (uint32_t)rx >= c->win_w || (uint32_t)ry >= c->win_h)
        return false;
    bool near_right  = (uint32_t)rx >= c->win_w  - IPC_RESIZE_MARGIN;
    bool near_bottom = (uint32_t)ry >= c->win_h  - IPC_RESIZE_MARGIN;
    bool near_left   = (uint32_t)rx <  IPC_RESIZE_MARGIN;
    bool near_top    = (uint32_t)ry <  IPC_RESIZE_MARGIN;
    if (!near_right && !near_bottom && !near_left && !near_top) return false;
    *do_w = near_right || near_left;
    *do_h = near_bottom || near_top;
    return true;
}

/* Begin resize of window at mouse position mx, my -- supports all 8 edges/corners */
bool ipc_resize_begin(int32_t mx, int32_t my) {
    if (g_drag_idx >= 0 || g_resize_idx >= 0) return false;
    int best_i = -1;
    uint32_t best_z = 0;
    bool bdo_w = false, bdo_h = false;
    for (int i = 0; i < IPC_MAX_APPS; i++) {
        ipc_client_t *c = &g_clients[i];
        if (!c->active || c->fd < 0 || c->win_w == 0 || c->minimized || c->snapped) continue;
        bool dw = false, dh = false;
        if (resize_hit(c, mx, my, &dw, &dh) && c->z_order > best_z) {
            best_z = c->z_order; best_i = i; bdo_w = dw; bdo_h = dh;
        }
    }
    if (best_i < 0) return false;
    ipc_client_t *bc = &g_clients[best_i];
    int32_t rx = mx - (int32_t)bc->win_x;
    int32_t ry = my - (int32_t)bc->win_y;
    g_resize_idx   = best_i;
    g_resize_mx0   = mx;
    g_resize_my0   = my;
    g_resize_w0    = bc->win_w;
    g_resize_h0    = bc->win_h;
    g_resize_x0    = bc->win_x;
    g_resize_y0    = bc->win_y;
    g_resize_do_w    = bdo_w;
    g_resize_do_h    = bdo_h;
    g_resize_do_left = (uint32_t)rx < IPC_RESIZE_MARGIN;
    g_resize_do_top  = (uint32_t)ry < IPC_RESIZE_MARGIN;
    g_focused_idx = best_i;
    ipc_raise(best_i);
    return true;
}

/* Update resize drag. Returns true while resize is active. */
bool ipc_resize_update(int32_t mx, int32_t my, bool lbtn) {
    if (g_resize_idx < 0) return false;
    if (!lbtn) {
        /* Commit resize: notify the app */
        ipc_client_t *c = &g_clients[g_resize_idx];
        if (c->active) {
            uint16_t rsz[2] = { (uint16_t)c->win_w, (uint16_t)c->win_h };
            ipc_send(c, IPC_WIN_RESIZE, rsz, sizeof(rsz));
        }
        g_resize_idx = -1;
        return false;
    }
    ipc_client_t *c = &g_clients[g_resize_idx];
    if (!c->active || c->fd < 0) { g_resize_idx = -1; return false; }

    int32_t dx = mx - g_resize_mx0;
    int32_t dy = my - g_resize_my0;
    uint32_t new_w = c->win_w, new_h = c->win_h;
    uint32_t new_x = c->win_x, new_y = c->win_y;
    if (g_resize_do_w && !g_resize_do_left) {
        int32_t w = (int32_t)g_resize_w0 + dx;
        new_w = w < IPC_MIN_WIN_W ? IPC_MIN_WIN_W : (uint32_t)w;
    }
    if (g_resize_do_w && g_resize_do_left) {
        int32_t w = (int32_t)g_resize_w0 - dx;
        new_w = w < IPC_MIN_WIN_W ? IPC_MIN_WIN_W : (uint32_t)w;
        new_x = (uint32_t)((int32_t)g_resize_x0 + (int32_t)g_resize_w0 - (int32_t)new_w);
    }
    if (g_resize_do_h && !g_resize_do_top) {
        int32_t h = (int32_t)g_resize_h0 + dy;
        new_h = h < IPC_MIN_WIN_H ? IPC_MIN_WIN_H : (uint32_t)h;
    }
    if (g_resize_do_h && g_resize_do_top) {
        int32_t h = (int32_t)g_resize_h0 - dy;
        new_h = h < IPC_MIN_WIN_H ? IPC_MIN_WIN_H : (uint32_t)h;
        new_y = (uint32_t)((int32_t)g_resize_y0 + (int32_t)g_resize_h0 - (int32_t)new_h);
    }
    if (new_x != c->win_x) c->win_x = new_x;
    if (new_y != c->win_y) c->win_y = new_y;
    if (new_w != c->win_w || new_h != c->win_h) {
        c->win_w = new_w;
        c->win_h = new_h;
        g_ipc_needs_redraw = true;
        /* Maintain a scaled disp_buf so the content fills the resized window */
        if (c->frame_buf) {
            free(c->disp_buf);
            c->disp_buf = malloc((size_t)c->win_w * c->win_h * 4);
            if (c->disp_buf)
                scale_buf(c->frame_buf, c->frame_w, c->frame_h,
                          c->disp_buf, c->win_w, c->win_h);
            c->content_serial = ++g_content_serial;
        }
    }
    return true;
}

/* Returns true if a resize is in progress (caller should suppress normal mouse routing) */
bool ipc_resize_active(void) { return g_resize_idx >= 0; }

/* Returns true if mx,my is in any IPC window resize zone (for cursor change hints) */
bool ipc_resize_zone_at(int32_t mx, int32_t my) {
    bool dw = false, dh = false;
    for (int i = 0; i < IPC_MAX_APPS; i++) {
        ipc_client_t *c = &g_clients[i];
        if (!c->active || c->fd < 0 || c->win_w == 0 || c->minimized || c->snapped) continue;
        if (resize_hit(c, mx, my, &dw, &dh)) return true;
    }
    return false;
}

/* Draw resize handle indicator on each snappable window corner */
void ipc_draw_resize_handles(void) {
    for (int i = 0; i < IPC_MAX_APPS; i++) {
        ipc_client_t *c = &g_clients[i];
        if (!c->active || c->fd < 0 || c->win_w == 0 || c->minimized || c->snapped) continue;
        bool foc = (g_focused_idx == i);
        /* Only the focused (topmost) window shows its resize grip — otherwise a
         * background window's grip is drawn as a final overlay and bleeds through
         * the window stacked on top of it. */
        if (!foc) continue;
        uint32_t hcol = 0xFF5090d0u;
        uint32_t hx = c->win_x + c->win_w - IPC_RESIZE_MARGIN;
        uint32_t hy = c->win_y + c->win_h - IPC_RESIZE_MARGIN;
        console_fill_rect(hx, hy, IPC_RESIZE_MARGIN, IPC_RESIZE_MARGIN, hcol);
        /* Diagonal lines for grip */
        for (int k = 3; k < IPC_RESIZE_MARGIN - 1; k += 3)
            console_fill_rect(hx + k, hy + IPC_RESIZE_MARGIN - 2, 1, 2, 0xFFc0d8f0u);
    }
}

/* Called every tick to update drag cursor position */
void ipc_file_drag_update(int32_t mx, int32_t my) {
    if (!g_file_drag) return;
    g_file_drag_mx = mx;
    g_file_drag_my = my;
}

/* True while a file drag is in progress */
bool ipc_file_drag_active(void) { return g_file_drag; }

/* Cancel the current file drag (e.g. on Esc) */
void ipc_file_drag_cancel(void) {
    if (!g_file_drag) return;
    g_file_drag = false;
    g_file_drag_path[0] = '\0';
    g_file_drag_src = -1;
}

/* Complete drag on mouse-up: dispatch to target IPC window or compositor viewer */
void ipc_file_drag_drop(int32_t mx, int32_t my) {
    if (!g_file_drag) return;
    /* Find topmost IPC window under cursor (excluding source) */
    int best_i = -1;
    uint32_t best_z = 0;
    for (int i = 0; i < IPC_MAX_APPS; i++) {
        ipc_client_t *c = &g_clients[i];
        if (!c->active || c->fd < 0 || c->win_w == 0 || c->minimized) continue;
        if (i == g_file_drag_src) continue;  /* skip source window */
        if ((uint32_t)mx >= c->win_x && (uint32_t)mx < c->win_x + c->win_w &&
            (uint32_t)my >= c->win_y && (uint32_t)my < c->win_y + c->win_h) {
            if (c->z_order > best_z) { best_z = c->z_order; best_i = i; }
        }
    }
    if (best_i >= 0) {
        /* Drop on an IPC window: send IPC_DROP_FILE */
        ipc_send(&g_clients[best_i], IPC_DROP_FILE,
                 g_file_drag_path, (uint32_t)strlen(g_file_drag_path));
        fprintf(stderr, "[ipc] drop '%s' → '%s'\n",
                g_file_drag_path, g_clients[best_i].title);
    } else {
        /* Drop on compositor area: open in built-in viewer */
        extern void gui_open_in_viewer(const char *path);
        gui_open_in_viewer(g_file_drag_path);
    }
    ipc_file_drag_cancel();
}

/* Draw a small drag icon following the cursor */
void ipc_draw_drag_overlay(void) {
    if (!g_file_drag) return;
    uint64_t fw = console_font_width();
    uint64_t fh = console_font_height();
    int32_t ox = g_file_drag_mx + 14;
    int32_t oy = g_file_drag_my + 4;
    /* Background chip */
    console_fill_rect((uint64_t)ox, (uint64_t)oy, 80u, fh + 4u, 0xFF1e3a6eu);
    console_fill_rect((uint64_t)ox, (uint64_t)oy, 80u, 1u, 0xFF5090d0u);
    console_fill_rect((uint64_t)ox, (uint64_t)oy + fh + 3u, 80u, 1u, 0xFF5090d0u);
    /* Filename text (basename) */
    const char *name = g_file_drag_path;
    const char *slash = strrchr(name, '/');
    if (slash) name = slash + 1;
    int max_ch = (int)(80u / fw) - 1;
    int nlen   = (int)strlen(name);
    if (nlen > max_ch) nlen = max_ch;
    for (int k = 0; k < nlen; k++) {
        uint64_t cx2 = (uint64_t)ox + 4u + (uint64_t)k * fw;
        console_render_glyph(cx2, (uint64_t)oy + 2u,
                             (unsigned char)name[k], 0xFFc8e0f8u, 0xFF1e3a6eu);
    }
}

/* Close the currently focused IPC window (Alt+F4) */
void ipc_close_focused(void) {
    if (g_focused_idx >= 0 && g_focused_idx < IPC_MAX_APPS)
        ipc_kill_client(g_focused_idx);
}

/* Clear IPC keyboard focus (compositor GUI reclaimed focus) */
void ipc_clear_focus(void) { g_focused_idx = -1; }

/* Cycle keyboard focus to the next active IPC window (Alt+Tab) */
void ipc_cycle_focus(void) {
    int count = 0;
    for (int i = 0; i < IPC_MAX_APPS; i++)
        if (g_clients[i].active && g_clients[i].fd >= 0 && !g_clients[i].minimized) count++;
    if (count == 0) { g_focused_idx = -1; return; }

    /* Start searching after current focused index (wrap around) */
    int start = (g_focused_idx >= 0) ? (g_focused_idx + 1) % IPC_MAX_APPS : 0;
    for (int n = 0; n < IPC_MAX_APPS; n++) {
        int i = (start + n) % IPC_MAX_APPS;
        ipc_client_t *c = &g_clients[i];
        if (!c->active || c->fd < 0 || c->minimized) continue;
        g_focused_idx = i;
        /* Bring to front by raising z_order above all others */
        uint32_t max_z = 0;
        for (int j = 0; j < IPC_MAX_APPS; j++)
            if (g_clients[j].active && g_clients[j].z_order > max_z)
                max_z = g_clients[j].z_order;
        c->z_order = max_z + 1;
        /* Send an IPC_INVALIDATE so the window redraws itself */
        ipc_send(c, IPC_INVALIDATE, NULL, 0);
        return;
    }
}

void ipc_snap_focused(int zone) {
    int idx = g_focused_idx;
    if (idx < 0 || idx >= IPC_MAX_APPS ||
        !g_clients[idx].active || g_clients[idx].fd < 0) {
        /* No FOCUSED IPC window: snap the topmost built-in window instead.
         * (Never grab an arbitrary unfocused IPC window — snapping a window
         * the user isn't working in reads as the wrong window moving.) */
        if (gui_snap_focused) gui_snap_focused(zone);
        return;
    }
    static const char *snap_labels[] = {"Snap restore","Snap left","Snap right","Snap max"};
    if (zone >= 0 && zone <= 3 && gui_toast_extern) gui_toast_extern(snap_labels[zone], 0x0060a0e0u);
    if (zone == 0) ipc_unsnap(idx);
    else           ipc_apply_snap(idx, zone);
}

/* Broadcast gamepad state to the focused app (called from main loop) */
void ipc_send_gamepad(uint16_t btns, int16_t lx, int16_t ly,
                      int16_t rx, int16_t ry, int16_t lt, int16_t rt) {
    if (!ipc_keyboard_active()) return;
    uint8_t buf[14];
    memcpy(buf,      &btns, 2);
    memcpy(buf + 2,  &lx,   2);
    memcpy(buf + 4,  &ly,   2);
    memcpy(buf + 6,  &rx,   2);
    memcpy(buf + 8,  &ry,   2);
    memcpy(buf + 10, &lt,   2);
    memcpy(buf + 12, &rt,   2);
    ipc_send(&g_clients[g_focused_idx], IPC_INPUT_GAMEPAD, buf, sizeof(buf));
}

/* Returns the IPC server fd for inclusion in the main poll set */
int ipc_server_fd(void) { return g_srv_fd; }

/* Draw active notification toast in bottom-right corner (above taskbar).
 * Returns true if it dirtied the backbuffer (caller should force flip). */
bool ipc_notify_draw(void) {
    uint64_t fb_w = console_fb_width();
    uint64_t fb_h = console_fb_height();
    uint64_t fh   = console_font_height();

#define NOTIFY_TASKBAR_H  32u
#define NOTIFY_PAD_X      10u
#define NOTIFY_PAD_Y      6u

    /* Use a saved position so we can clear it consistently */
    static uint64_t s_bx = 0, s_by = 0, s_bw = 0, s_bh = 0;

    if (g_notify_text[0] == '\0') return false;

    if (time(NULL) >= g_notify_expire) {
        /* Expired — clear the notification area with desktop background */
        if (s_bw > 0 && s_bh > 0) {
            console_fill_rect(s_bx, s_by, s_bw, s_bh, 0x001a1a2eu);
            s_bw = 0; s_bh = 0;
        }
        g_notify_text[0] = '\0';
        return true;  /* one more flip to clear */
    }

    /* Measure text */
    size_t tlen = strlen(g_notify_text);
    if (tlen > 60) tlen = 60;
    uint64_t tw = 0u;
    for (size_t i = 0; i < tlen; i++)
        tw += console_glyph_advance_cp((unsigned char)g_notify_text[i]);
    uint64_t bw = tw + NOTIFY_PAD_X * 2;
    uint64_t bh = fh + NOTIFY_PAD_Y * 2;

    /* Position: bottom-right, above taskbar */
    uint64_t bx = fb_w > bw + 8u ? fb_w - bw - 8u : 0u;
    uint64_t by = fb_h > NOTIFY_TASKBAR_H + bh + 8u
                ? fb_h - NOTIFY_TASKBAR_H - bh - 8u : 0u;

    s_bx = bx; s_by = by; s_bw = bw; s_bh = bh;

    /* Dark background with accent border */
    console_fill_rect(bx,           by,           bw, bh, 0xFF101828u);
    console_fill_rect(bx,           by,           bw, 2u, 0xFF3878d8u);
    console_fill_rect(bx,           by + bh - 2u, bw, 2u, 0xFF3878d8u);
    console_fill_rect(bx,           by,           2u, bh, 0xFF3878d8u);
    console_fill_rect(bx + bw - 2u, by,           2u, bh, 0xFF3878d8u);

    /* Text */
    uint64_t tx = bx + NOTIFY_PAD_X;
    uint64_t ty = by + NOTIFY_PAD_Y;
    for (size_t i = 0; i < tlen; i++) {
        uint32_t cp = (unsigned char)g_notify_text[i];
        console_render_glyph_prop_fg_cp(tx, ty, cp, 0xFFE0E8F0u);
        tx += console_glyph_advance_cp(cp);
    }
    return true;
}

/* ── Window list query API (called from gui.c taskbar) ──────────────────── */

int ipc_window_count(void) {
    int n = 0;
    for (int i = 0; i < IPC_MAX_APPS; i++)
        if (g_clients[i].active && g_clients[i].fd >= 0 && g_clients[i].win_w > 0) n++;
    return n;
}

bool ipc_window_app_id(int slot,char *id,int size) {
    if(!id || size<1) return false;
    for(int i=0;i<IPC_MAX_APPS;i++) {
        if(!g_clients[i].active || g_clients[i].fd<0 || !g_clients[i].win_w) continue;
        if(slot--!=0) continue;
        int n=0; while(n<size-1 && g_clients[i].app_id[n])n++;
        memcpy(id,g_clients[i].app_id,(size_t)n); id[n]=0; return true;
    }
    return false;
}

uint64_t ipc_window_token(int slot) {
    for (int i = 0; i < IPC_MAX_APPS; i++) {
        ipc_client_t *c = &g_clients[i];
        if (c->active && c->fd >= 0 && c->win_w && slot-- == 0) return c->instance_id;
    }
    return 0;
}
void ipc_window_close_token(uint64_t token) {
    if (!token) return;
    for (int i = 0; i < IPC_MAX_APPS; i++)
        if (g_clients[i].active && g_clients[i].instance_id == token) {
            ipc_kill_client(i); return;
        }
}

/* Fill title (truncated to title_max-1) and focused flag for the nth window.
 * Returns false if slot is out of range. A minimized window reports focused=false. */
bool ipc_window_info(int slot, char *title, int title_max, bool *focused) {
    int found = 0;
    for (int i = 0; i < IPC_MAX_APPS; i++) {
        if (!g_clients[i].active || g_clients[i].fd < 0 || g_clients[i].win_w == 0)
            continue;
        if (found == slot) {
            if (title && title_max > 0) {
                int len = (int)strlen(g_clients[i].title);
                if (len >= title_max) len = title_max - 1;
                memcpy(title, g_clients[i].title, (size_t)len);
                title[len] = '\0';
            }
            if (focused) *focused = (g_focused_idx == i && !g_clients[i].minimized);
            return true;
        }
        found++;
    }
    return false;
}

/* Toggle minimize or raise/focus the nth active IPC window */
void ipc_window_focus_slot(int slot) {
    int found = 0;
    for (int i = 0; i < IPC_MAX_APPS; i++) {
        if (!g_clients[i].active || g_clients[i].fd < 0 || g_clients[i].win_w == 0)
            continue;
        if (found == slot) {
            ipc_client_t *c = &g_clients[i];
            if (!c->minimized && g_focused_idx == i) {
                /* Already focused → minimize */
                c->minimized = true;
                g_focused_idx = -1;
                g_ipc_needs_redraw = true;
                fprintf(stderr, "[ipc] minimized '%s'\n", c->title);
            } else {
                /* Restore / raise */
                c->minimized = false;
                g_focused_idx = i;
                ipc_raise(i);
                ipc_send(c, IPC_INVALIDATE, NULL, 0);
                fprintf(stderr, "[ipc] restored '%s'\n", c->title);
            }
            return;
        }
        found++;
    }
}

void ipc_hide_all(void) {
    for (int i = 0; i < IPC_MAX_APPS; i++) {
        if (g_clients[i].active && g_clients[i].fd >= 0 && !g_clients[i].minimized)
            g_clients[i].minimized = true;
    }
    g_focused_idx = -1;
    g_ipc_needs_redraw = true;
}

void ipc_show_all(void) {
    for (int i = 0; i < IPC_MAX_APPS; i++) {
        if (g_clients[i].active && g_clients[i].fd >= 0 && g_clients[i].minimized) {
            g_clients[i].minimized = false;
            ipc_send(&g_clients[i], IPC_INVALIDATE, NULL, 0);
        }
    }
    g_ipc_needs_redraw = true;
}

void ipc_shutdown(void) {
    for (int i = 0; i < IPC_MAX_APPS; i++) {
        if (g_clients[i].fd >= 0) {
            close(g_clients[i].fd);
            free(g_clients[i].payload);
            free(g_clients[i].frame_buf);
            free(g_clients[i].disp_buf);
        }
    }
    if (g_srv_fd >= 0) {
        close(g_srv_fd);
        unlink(FIFI_SOCK);
        g_srv_fd = -1;
    }
}
