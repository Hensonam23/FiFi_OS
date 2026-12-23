/* Exercise the production Wayland dispatcher and titlebar input path without
 * a GPU. This covers LibreOffice's KDE decoration handshake and real actions,
 * including independent windows sharing a client connection. */
#include <assert.h>
#include "../../fifi/platform/linux/wayland.c"

bool gpu_active(void) { return false; }
void console_gpu_flush_layer(void) {}
void gpu_draw_pixels(uintptr_t key, uint64_t serial, const uint32_t *pixels,
                     int w, int h, int x, int y, bool opaque) {
    (void)key; (void)serial; (void)pixels; (void)w; (void)h; (void)x; (void)y; (void)opaque;
}

uint64_t desk_left(void) { return 0; }
uint64_t desk_top(void) { return 76; }
uint64_t desk_maxtop(void) { return 0; }
uint64_t desk_right(void) { return 1920; }
uint64_t desk_bot(void) { return 1032; }
uint64_t desk_availw(void) { return 1920; }
uint64_t desk_avail(void) { return 956; }
uint32_t console_font_height(void) { return 20; }
void gui_wl_raise(void) {}
void mouse_warp(int32_t x, int32_t y) { (void)x; (void)y; }
void mouse_get_state(int32_t *x, int32_t *y, bool *l, bool *r) {
    *x = *y = 0; *l = *r = false;
}
void drm_cursor_move(int32_t x, int32_t y) { (void)x; (void)y; }
void drm_cursor_set_visible(bool v) { (void)v; }
int xwm_x_window_count(void) { return 0; }
void xwm_close_main(void) { assert(!"native close must not kill an X client"); }
void xwm_close(uint32_t w) { (void)w; assert(!"not an X11 window"); }
void xwm_configure(uint32_t w, int32_t x, int32_t y, int32_t a, int32_t b) {
    (void)w; (void)x; (void)y; (void)a; (void)b;
}
void xwm_set_focus(uint32_t w) { (void)w; }
void xwm_activate(uint32_t w) { (void)w; }

static wl_surface_t *window(wl_client_t *c, uint32_t id, uint32_t z) {
    wl_surface_t *s = calloc(1, sizeof *s);
    assert(s);
    s->surface_id = id; s->xdg_surface_id = id + 1;
    s->xdg_toplevel_id = id + 2;
    s->x = 200; s->y = 200; s->w = s->own_w = 1000;
    s->h = s->own_h = 600; s->mapped = true; s->z = z;
    s->own_pix = calloc(1920 * 1080, sizeof(uint32_t));
    assert(s->own_pix);
    wl_new_obj(c, id, OBJ_SURFACE, s);
    wl_new_obj(c, id + 1, OBJ_XDG_SURFACE, NULL);
    wl_new_obj(c, id + 2, OBJ_XDG_TOPLEVEL, NULL);
    return s;
}

static void request(wl_client_t *c, uint32_t id, uint16_t op,
                    const uint32_t *args, uint32_t count) {
    wl_handle_msg(c, id, op, (const uint8_t *)args, count * 4);
}

static bool event(wl_client_t *c, uint32_t id, uint16_t op, uint32_t first_arg) {
    for (int off = 0; off + 8 <= c->send_used; ) {
        uint32_t object, header, value = 0;
        memcpy(&object, c->send + off, 4);
        memcpy(&header, c->send + off + 4, 4);
        uint32_t size = header >> 16;
        assert(size >= 8 && off + (int)size <= c->send_used);
        if (size >= 12) memcpy(&value, c->send + off + 8, 4);
        if (object == id && (header & 0xffff) == op && value == first_arg)
            return true;
        off += (int)size;
    }
    return false;
}

static void click(int x, int y) {
    wayland_send_mouse(x, y, 0, 0, 0, 0, 0);
    wayland_send_mouse(x, y, 1, 0, 0, 0, 0);
    wayland_send_mouse(x, y, 0, 0, 0, 0, 0);
}

int main(void) {
    g_w = 1920; g_h = 1080;
    wl_client_t *office = &g_wl_clients[0], *browser = &g_wl_clients[1];
    office->active = browser->active = true;
    office->fd = browser->fd = -1;
    wl_surface_t *main = window(office, 20, 3);
    wl_surface_t *other_document = window(office, 30, 1);
    wl_surface_t *web = window(browser, 20, 2); /* IDs are per connection. */
    /* Ctrl+Q may remove focus before Ctrl is released. Reopening a browser
     * must not turn a plain K or click into a Ctrl shortcut. Tracking while
     * unfocused must not deliver private keystrokes to the old client. */
    office->keyboard_id = 700; g_kbd_ci = 0; g_kbd_sid = 20;
    wayland_send_key(29, 1);
    assert(g_kbd_depressed == 4);
    office->send_used = 0; g_kbd_ci = -1; g_kbd_sid = 0;
    wayland_track_key_state(29, 0);
    wayland_track_key_state(37, 1);
    wayland_track_key_state(37, 0);
    assert(g_kbd_depressed == 0 && office->send_used == 0);
    g_kbd_ci = 0; g_kbd_sid = 20;
    wayland_send_key(37, 1);
    uint32_t modifiers;
    memcpy(&modifiers, office->send + 12, 4);
    assert(modifiers == 0);
    wayland_send_key(37, 0);
    office->send_used = 0; office->keyboard_id = 0;
    g_kbd_ci = -1; g_kbd_sid = 0;
    assert(!wayland_fullscreen_visible());
    web->fullscreen = true;
    assert(!wayland_fullscreen_visible()); /* a window above the video */
    web->z = 4;
    assert(wayland_fullscreen_visible());
    web->minimized = true; assert(!wayland_fullscreen_visible());
    web->minimized = false;
    web->mapped = false; assert(!wayland_fullscreen_visible());
    web->mapped = true;
    web->pending_destroy = true; assert(!wayland_fullscreen_visible());
    web->pending_destroy = false;
    g_wl_minimized = true; assert(!wayland_fullscreen_visible());
    g_wl_minimized = false;
    assert(wayland_fullscreen_visible());
    web->fullscreen = false; web->z = 2;
    wl_surface_t *content = calloc(1, sizeof *content);
    assert(content);
    content->surface_id = 100; content->is_subsurface = true;
    content->parent_surface_id = main->surface_id;
    wl_new_obj(office, 100, OBJ_SURFACE, content);
    wl_new_obj(office, 10, OBJ_KDE_DECO_MGR, NULL);
    uint32_t create[] = { 50, main->surface_id };
    request(office, 10, 0, create, 2);
    assert(main->ssd && event(office, 50, 0, 2));
    uint32_t server = 2, client = 1;
    request(office, 50, 1, &client, 1);
    assert(!main->ssd && event(office, 50, 0, 1));
    request(office, 50, 1, &server, 1);
    assert(main->ssd && main->w == 1000 && main->h == 600);
    assert(!web->ssd && ssd_decorated(main));

    /* A second configure during decoration negotiation keeps the size selected
     * before the first buffer. This previously expanded to the entire output. */
    main->w = main->h = 0;
    send_toplevel_configure(office, main, 900, 500, 0, 0);
    request(office, 50, 1, &server, 1);
    assert(main->w == 900 && main->h == 500);

    click(1148, 184);  /* maximize */
    assert(main->maximized && main->x == 0 && main->y == SSD_TITLE_H);
    assert(main->w == 1920 && main->h == 1000);
    main->own_w = main->w; main->own_h = main->h; /* client's resized commit */
    click(1868, 16);   /* restore */
    assert(!main->maximized && main->x == 200 && main->y == 200);
    assert(main->w == 1000 && main->h == 600);
    main->own_w = main->w; main->own_h = main->h;

    click(1116, 184);  /* minimize */
    assert(main->minimized && !g_wl_minimized);
    assert(content->minimized);
    assert(!web->minimized && !other_document->minimized);
    assert(wayland_toplevel_count() == 3);
    wayland_toplevel_activate(0);
    assert(!main->minimized && !web->minimized && !other_document->minimized);
    assert(!content->minimized);
    request(office, main->xdg_toplevel_id, XDG_TOPLEVEL_SET_MINIMIZED, NULL, 0);
    assert(main->minimized && !web->minimized);
    wayland_toplevel_activate(0);

    office->send_used = 0;
    click(1180, 184);  /* close: ask the client, leaving its save flow in charge */
    assert(event(office, main->xdg_toplevel_id, XDG_TOPLEVEL_CLOSE, 0));
    assert(main->mapped && office->active);

    /* xdg-decoration clients can also select server/client frames. */
    wl_new_obj(office, 51, OBJ_TL_DECO, main);
    main->deco_id = 51;
    request(office, 51, ZXDG_TL_DECO_SET_MODE, &client, 1);
    assert(!main->ssd);
    request(office, 51, ZXDG_TL_DECO_SET_MODE, &server, 1);
    assert(main->ssd && event(office, 51, ZXDG_TL_DECO_CONFIGURE, 2));

    assert(wayland_scene_changed());
    assert(!wayland_scene_changed()); /* unchanged page keeps its scanout */
    const uint32_t app_id_request[] = { 6, 0x61657473u, 0x0000006du }; /* "steam" */
    request(office, main->xdg_toplevel_id, XDG_TOPLEVEL_SET_APP_ID, app_id_request, 3);
    char app_id[16];
    assert(wayland_toplevel_app_id(0,app_id,sizeof app_id));
    assert(!strcmp(app_id,"steam"));
    assert(wayland_scene_changed());
    main->x++;
    assert(wayland_scene_changed());
    assert(!wayland_scene_changed());
    main->content_serial++;
    assert(wayland_scene_changed()); /* same-size buffer, new content */
    main->minimized = true;
    assert(wayland_scene_changed());
    main->minimized = false;
    assert(wayland_scene_changed());
    strcpy(main->title, "changed document");
    assert(wayland_scene_changed());
    main->mapped = false;
    assert(wayland_scene_changed()); /* clear the vacated footprint */
    assert(!wayland_scene_changed());
    /* Independent connections deliberately reuse the same numeric object IDs.
     * Parent lookup and pointer routing must stay within their own connection. */
    wl_client_t *isolated = &g_wl_clients[2];
    isolated->active = true; isolated->fd = -1;
    wl_surface_t *own = window(isolated, 20, 4);
    own->x = 1200; own->y = 300;
    wl_surface_t *sub = calloc(1, sizeof *sub);
    assert(sub);
    sub->surface_id = 100; sub->is_subsurface = true;
    sub->parent_surface_id = 20; sub->sub_x = 7; sub->sub_y = 11;
    wl_new_obj(isolated, 100, OBJ_SURFACE, sub);
    assert(surface_parent(sub) == own);
    int32_t ox, oy; uint32_t target;
    surface_screen_origin(sub, &ox, &oy);
    assert(ox == 1207 && oy == 311);
    assert(surface_input_target(2, sub, 100, &target) == own && target == 20);
    main->is_popup = true;
    assert(!surface_in_popup_tree(sub));
    main->is_popup = false;

    /* Invalid buffer IDs cannot borrow another connection's pixels/releases. */
    uint32_t source_pixel = 0xff00ff00;
    wl_shm_buf_t source = {.data = &source_pixel, .width = 1, .height = 1,
                          .stride = 4, .size = 4, .fd = -1};
    wl_new_obj(office, 500, OBJ_BUFFER, &source);
    office->send_used = isolated->send_used = 0;
    uint64_t serial = own->content_serial;
    uint32_t attach[] = {500, 0, 0};
    request(isolated, 20, WL_SURFACE_ATTACH, attach, 3);
    request(isolated, 20, WL_SURFACE_COMMIT, NULL, 0);
    assert(own->content_serial == serial && own->own_pix[0] == 0);
    assert(office->send_used == 0 && isolated->send_used == 0);
    request(isolated, 999, WL_SURFACE_ATTACH, attach, 3);
    request(isolated, 999, WL_SURFACE_COMMIT, NULL, 0);
    assert(office->send_used == 0 && isolated->send_used == 0);
    wl_new_obj(isolated, 501, OBJ_BUFFER, &source);
    attach[0] = 501;
    request(isolated, 20, WL_SURFACE_ATTACH, attach, 3);
    request(isolated, 20, WL_SURFACE_COMMIT, NULL, 0);
    assert(own->content_serial != serial && own->own_pix[0] == source_pixel);
    assert(event(isolated, 501, WL_BUFFER_RELEASE, 0) && office->send_used == 0);

    wl_new_obj(isolated, 900, OBJ_XDG_WM_BASE, NULL);
    uint32_t foreign[] = {902, 30}; /* 30 exists only in the office connection. */
    uint32_t old_xdg = other_document->xdg_surface_id;
    request(isolated, 900, XDG_WM_BASE_GET_XDG_SURFACE, foreign, 2);
    assert(other_document->xdg_surface_id == old_xdg);
    puts("[window-controls-test] colliding client IDs preserve parent, input and buffer ownership");
    puts("[window-controls-test] decorations, resize, minimize, restore, close and modifier release passed");
    return 0;
}
