/* Exercise native scene damage and the real GPU/software composition paths. */
#include <assert.h>
#include "../../kernel/src/console.c"
#include "../../fifi/platform/linux/ipc.c"

uint64_t desk_left(void) { return 0; }
static uint64_t top_inset = 12;
uint64_t desk_top(void) { return top_inset; }
uint64_t desk_bot(void) { return 128; }
uint64_t desk_availw(void) { return 256; }
uint64_t desk_avail(void) { return desk_bot()-desk_top(); }
uint32_t gui_next_z(void) { static uint32_t z; return ++z; }
uint32_t gui_wl_z(void) { return 1; }
void gui_spawn_app_with_arg(const char *p, const char *a) { (void)p; (void)a; }
void gui_open_in_viewer(const char *p) { (void)p; }
void gui_set_wallpaper_image(const char *p) { (void)p; }
void gui_add_desktop_icon(const char *p, const char *l) { (void)p; (void)l; }
void system_profile_set(int p) { (void)p; }
bool ttf_is_active(void) { return false; }
int ttf_baseline(void) { return 0; }
const uint8_t *ttf_glyph(uint32_t cp, int *w, int *h, int *x, int *y, int *a) {
    (void)cp; *w = *h = *x = *y = *a = 0; return NULL;
}

static uint32_t background[256 * 128], software[256 * 128];
static unsigned char rgba[256 * 128 * 4];
static void pixel(int x, int y, uint32_t expected) {
    const unsigned char *p = rgba + (y * 256 + x) * 4;
    if (p[0] != ((expected >> 16) & 255) || p[1] != ((expected >> 8) & 255) || p[2] != (expected & 255))
        fprintf(stderr, "pixel %d,%d: %02x%02x%02x expected %06x\n", x, y, p[0], p[1], p[2], expected);
    assert(p[0] == ((expected >> 16) & 255));
    assert(p[1] == ((expected >> 8) & 255));
    assert(p[2] == (expected & 255));
}
static void render(void) {
    gpu_begin(); gpu_draw_background(background, true);
    console_gpu_layer(true);
    ipc_blit_all(); console_gpu_flush_layer();
    assert(gpu_read_rgba(rgba));
    console_gpu_layer(false);
}
static void frame(ipc_client_t *c, uint32_t x, uint32_t y, uint32_t color) {
    const uint32_t region[] = {x, y, 1, 1, color};
    ipc_dispatch(c, IPC_APP_FRAME, (const uint8_t *)region, sizeof region);
}

int main(void) {
    con.w = con.pitch32 = 256; con.h = 128; g_back = software;
    int pair[2]; assert(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
    assert(IPC_MAX_APPS >= 16);
    const int last = IPC_MAX_APPS - 1;
    ipc_client_t *a = &g_clients[0], *b = &g_clients[last];
    a->active = true; a->fd = pair[0];
    const uint16_t dimensions[] = {120, 80};
    ipc_dispatch(a, IPC_APP_CONNECT, (const uint8_t *)dimensions, sizeof dimensions);
    a->win_x = 10; a->win_y = 10;
    for (int i = 0; i < 120 * 80; i++) a->frame_buf[i] = 0x00ff0000;
    assert(ipc_scene_changed() && !ipc_scene_changed());
    a->pld_got++; assert(!ipc_scene_changed()); /* incomplete transport data */
    frame(a, 40, 40, 0x0000ff00);
    assert(ipc_scene_changed() && !ipc_scene_changed());
    uint64_t serial = a->content_serial;
    frame(a, UINT32_MAX, 40, 0);
    assert(a->content_serial == serial && !ipc_scene_changed());
    a->win_x++; assert(ipc_scene_changed());
    a->win_x--; assert(ipc_scene_changed());
    g_focused_idx = -1; assert(ipc_scene_changed());
    a->minimized = true; assert(ipc_scene_changed());
    frame(a, 40, 40, 0); assert(a->content_serial == serial);
    a->minimized = false; assert(ipc_scene_changed());
    strcpy(a->title, "renamed"); assert(ipc_scene_changed());
    a->title[0] = 0;
    g_file_drag = true; assert(ipc_scene_changed());
    g_file_drag_mx++; assert(ipc_scene_changed());
    g_file_drag = false; assert(ipc_scene_changed());
    strcpy(g_notify_text, "notice"); assert(ipc_scene_changed());
    g_notify_text[0] = 0; assert(ipc_scene_changed());

    if (!gpu_init(-1, 256, 128)) return 77;
    render(); pixel(50, 50, 0x00ff00); pixel(60, 60, 0xff0000);
    frame(a, 40, 40, 0x000000ff);
    render(); pixel(50, 50, 0x0000ff); /* same-size texture refresh */
    b->active = true; b->fd = pair[1];
    ipc_dispatch(b, IPC_APP_CONNECT, (const uint8_t *)dimensions, sizeof dimensions);
    b->win_x = 45; b->win_y = 45;
    for (int i = 0; i < 120 * 80; i++) b->frame_buf[i] = 0x0000ff00;
    g_focused_idx = -1;
    render(); pixel(45, 55, 0x1d2634); /* higher chrome covers lower body */
    pixel(70, 80, 0x00ff00); pixel(20, 50, 0xff0000);
    /* Two patches arrived between renders. The second alone is insufficient. */
    frame(b, 33, 40, 0x000000ff);
    frame(b, 35, 40, 0x00ff0000);
    render(); pixel(78, 85, 0x0000ff); pixel(80, 85, 0xff0000);
    /* A client-side alpha byte of zero is still opaque native XRGB. */
    b->minimized = true; render(); pixel(70, 80, 0xff0000);
    b->minimized = false;
    ipc_apply_snap(last, 3);
    assert(b->win_y == desk_top() && b->win_h == desk_avail());
    assert(!ipc_topmost_z_at(200, 11) && ipc_topmost_z_at(200, 12));
    render(); pixel(200, 6, 0);
    top_inset = 0; ipc_work_area_changed();
    assert(b->win_y == 0 && b->win_h == 128);
    top_inset = 12; ipc_work_area_changed();
    assert(b->win_y == 12 && b->win_h == 116);
    ipc_unsnap(last);
    assert(b->win_x == 45 && b->win_y == 45);
    /* Scaling updates the cached body and preserves window stacking. */
    ipc_apply_snap(last, 1); render(); pixel(70, 80, 0x00ff00);
    ipc_unsnap(last); render(); pixel(70, 80, 0x00ff00);
    serial = b->content_serial;
    ipc_free_client(b); assert(ipc_scene_changed());
    int replacement[2]; assert(socketpair(AF_UNIX, SOCK_STREAM, 0, replacement) == 0);
    b->active = true; b->fd = replacement[0];
    ipc_dispatch(b, IPC_APP_CONNECT, (const uint8_t *)dimensions, sizeof dimensions);
    assert(b->content_serial > serial); /* reused GPU cache key, fresh content */
    b->win_x = 45; b->win_y = 45;
    for (int i = 0; i < 120 * 80; i++) b->frame_buf[i] = 0x000000ff;
    g_focused_idx = -1;
    render(); pixel(70, 80, 0x0000ff);
    gpu_disable();
    memset(software, 0, sizeof software);
    ipc_blit_all(); assert(software[80 * 256 + 70] == 0x000000ff);
    assert(software[50 * 256 + 20] == 0x00ff0000);
    ipc_free_client(b); ipc_free_client(a); close(replacement[1]);
    assert(ipc_scene_changed() && !ipc_scene_changed());
    puts("[ipc-scene-test] retained scenes, updates, scaling, stacking, slot reuse and GPU/software pixels PASS");
}
