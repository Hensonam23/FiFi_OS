/* Exercise the production Wayland dispatcher and titlebar input path without
 * a GPU. This covers LibreOffice's KDE decoration handshake and real actions,
 * including independent windows sharing a client connection. */
#include <assert.h>
#include "../../fifi/platform/linux/wayland.c"

bool gpu_active(void) { return false; }
void console_gpu_flush_layer(void) {}
void gpu_draw_patched(uintptr_t key, uint64_t serial, const uint32_t *pixels,
                     int w, int h, int x, int y, bool opaque, gpu_patch_t patch) {
    (void)patch;
    (void)key; (void)serial; (void)pixels; (void)w; (void)h; (void)x; (void)y; (void)opaque;
}
static int painted_x, painted_y;
void console_paste_rect(const uint32_t *p, uint64_t x, uint64_t y, uint64_t w, uint64_t h) {
    (void)p; (void)w; (void)h; painted_x = (int)x; painted_y = (int)y;
}
void console_paste_rect_blend(const uint32_t *p, uint64_t x, uint64_t y, uint64_t w, uint64_t h) {
    console_paste_rect(p, x, y, w, h);
}
void console_fill_rect(uint64_t x, uint64_t y, uint64_t w, uint64_t h, uint32_t c) {
    (void)x; (void)y; (void)w; (void)h; (void)c;
}
void console_fill_vgrad(uint64_t x, uint64_t y, uint64_t w, uint64_t h, uint32_t a, uint32_t b) {
    (void)x; (void)y; (void)w; (void)h; (void)a; (void)b;
}
void console_render_glyph_prop_fg_cp(uint64_t x, uint64_t y, uint32_t cp, uint32_t fg) {
    (void)x; (void)y; (void)cp; (void)fg;
}
uint32_t console_glyph_advance_cp(uint32_t cp) { (void)cp; return 8; }
uint32_t console_font_width(void) { return 8; }
uint32_t gui_theme_accent(void) { return 0x4080ff; }

uint64_t desk_left(void) { return 0; }
static uint64_t top_inset = 76;
uint64_t desk_top(void) { return top_inset; }
uint64_t desk_right(void) { return 1920; }
uint64_t desk_bot(void) { return 1032; }
uint64_t desk_availw(void) { return 1920; }
uint64_t desk_avail(void) { return desk_bot() - desk_top(); }
uint32_t console_font_height(void) { return 20; }
void gui_wl_raise(void) {}
void mouse_warp(int32_t x, int32_t y) { (void)x; (void)y; }
void mouse_get_state(int32_t *x, int32_t *y, bool *l, bool *r) {
    *x = *y = 0; *l = *r = false;
}
void drm_cursor_move(int32_t x, int32_t y) { (void)x; (void)y; }
void drm_cursor_set_visible(bool v) { (void)v; }
static int x_window_count;
static xwm_rect_t xrect = {0, 0, 1920, 1080};
int xwm_visible_rects(xwm_rect_t *r) {
    if (r) *r = xrect;
    return x_window_count;
}
void gpu_clip(int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; }
void gpu_unclip(void) {}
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

static void buffer_damage_test(void) {
    wl_client_t *c=&g_wl_clients[3];
    c->active=true;
    wl_surface_t *win=calloc(1,sizeof *win);
    assert(win);
    win->surface_id=14;
    wl_new_obj(c,14,OBJ_SURFACE,win);
    wl_shm_buf_t *pool=calloc(1,sizeof *pool);
    assert(pool);
    track_buf(pool);
    pool->fd=memfd_create("shm-test",MFD_CLOEXEC);
    pool->size=8192;
    assert(pool->fd>=0 && !ftruncate(pool->fd,pool->size));
    wl_new_obj(c,13,OBJ_SHM_POOL,pool);
    uint32_t pixels[15]={1,2,3,4,0,5,6,7,8,0,9,10,11,12,0};
    assert(pwrite(pool->fd,pixels,sizeof pixels,4108)==sizeof pixels);
    request(c,13,WL_SHM_POOL_CREATE_BUFFER,(uint32_t[]){15,4108,4,3,20,0},6);
    uint32_t attach[]={15,0,0};
    request(c,14,WL_SURFACE_ATTACH,attach,3);
    request(c,14,WL_SURFACE_DAMAGE_BUFFER,(uint32_t[]){1,1,1,1},4);
    request(c,14,WL_SURFACE_COMMIT,NULL,0);
    assert(win->own_pix && win->own_pix[11]==12 && win->own_pix[4]==5 && !win->patch.base);
    uint64_t base=win->content_serial;
    for(int i=0;i<15;i++) pixels[i]+=100;
    assert(pwrite(pool->fd,pixels,sizeof pixels,4108)==sizeof pixels);
    request(c,14,WL_SURFACE_DAMAGE_BUFFER,(uint32_t[]){1,1,1,1},4);
    request(c,14,WL_SURFACE_DAMAGE,(uint32_t[]){2,1,1,1},4);
    request(c,14,WL_SURFACE_ATTACH,attach,3);
    request(c,14,WL_SURFACE_COMMIT,NULL,0);
    assert(win->patch.base==base && win->patch.w==2 && win->patch.h==1);
    assert(win->own_pix[4]==5 && win->own_pix[5]==106 && win->own_pix[6]==107 && win->own_pix[7]==8);
    request(c,14,WL_SURFACE_ATTACH,attach,3);
    request(c,14,WL_SURFACE_DAMAGE_BUFFER,(uint32_t[]){2,1,INT_MAX,INT_MAX},4);
    request(c,14,WL_SURFACE_COMMIT,NULL,0);
    assert(win->patch.w==2 && win->patch.h==2 && win->own_pix[11]==112);
    request(c,14,WL_SURFACE_ATTACH,attach,3);
    request(c,14,WL_SURFACE_SET_BUFFER_SCALE,(uint32_t[]){2},1);
    request(c,14,WL_SURFACE_DAMAGE,(uint32_t[]){1,1,1,1},4);
    request(c,14,WL_SURFACE_COMMIT,NULL,0);
    assert(!win->patch.base && win->own_pix[0]==101);
    wl_delete_obj(c,15); wl_delete_obj(c,13); wl_delete_obj(c,14);
    memset(c,0,sizeof *c);
    puts("[wayland] packed popup offsets, stride, merged damage and full fallback PASS");
}

/* Split a real wl_shm.create_pool in two. The other client completes
 * its request first, with the same object numbers and different pixels. */
static void send_pool_part(int socket, unsigned char marker, int bytes) {
    int fd = memfd_create("pool-test", MFD_CLOEXEC);
    assert(fd >= 0 && !ftruncate(fd,4096) && write(fd,&marker,1) == 1);
    uint32_t msg[] = { 9, 16u << 16 | WL_SHM_CREATE_POOL, 10, 4096 };
    struct iovec v = { msg, (size_t)bytes };
    union { struct cmsghdr hdr; char data[CMSG_SPACE(sizeof(int))]; } control = {0};
    struct msghdr h = { .msg_iov=&v, .msg_iovlen=1,
        .msg_control=control.data, .msg_controllen=sizeof control.data };
    struct cmsghdr *cm = CMSG_FIRSTHDR(&h);
    cm->cmsg_level=SOL_SOCKET; cm->cmsg_type=SCM_RIGHTS; cm->cmsg_len=CMSG_LEN(sizeof fd);
    memcpy(CMSG_DATA(cm), &fd, sizeof fd);
    assert(sendmsg(socket, &h, 0) == bytes);
    close(fd);
}

static void descriptor_test(void) {
    int a[2], b[2];
    assert(!socketpair(AF_UNIX, SOCK_STREAM, 0, a));
    assert(!socketpair(AF_UNIX, SOCK_STREAM, 0, b));
    wl_client_t *x = &g_wl_clients[6], *y = &g_wl_clients[7];
    x->active = y->active = true;
    x->fd = a[0]; y->fd = b[0];
    wl_new_obj(x,9,OBJ_SHM,NULL);
    wl_new_obj(y,9,OBJ_SHM,NULL);
    send_pool_part(a[1], 42, 8);
    wl_client_recv(x);
    assert(x->fd_count == 1 && x->recv_used == 8);
    send_pool_part(b[1], 73, 16);
    wl_client_recv(y);
    uint32_t tail[] = {10,4096};
    assert(write(a[1],tail,8) == 8);
    wl_client_recv(x);
    wl_shm_buf_t *px=wl_find_obj(x,10)->data, *py=wl_find_obj(y,10)->data;
    assert(*(unsigned char *)px->data == 42 && *(unsigned char *)py->data == 73);
    assert(fcntl(px->fd,F_GETFD) & FD_CLOEXEC);
    assert(!x->fd_count && !y->fd_count);
    send_pool_part(a[1], 85, 8); wl_client_recv(x);
    int pending=x->pending_fds[x->fd_head];
    close(a[1]); close(b[1]);
    wl_client_recv(x); wl_client_recv(y);
    assert(!x->active && !y->active && !x->fd_count && !x->n_objs);
    assert(fcntl(pending,F_GETFD) == -1 && errno == EBADF);
    memset(x,0,sizeof *x); memset(y,0,sizeof *y);
    puts("[wayland] simultaneous split buffer requests, descriptor ownership and cleanup PASS");
}

static void lifecycle_test(void) {
    wl_client_t *c = &g_wl_clients[6], *other = &g_wl_clients[7];
    c->active = other->active = true;
    c->fd = other->fd = -1;
    wl_new_obj(c, 2, OBJ_COMPOSITOR, NULL);
    for (uint32_t i = 0; i < 2048; ++i) {
        uint32_t sid = 100 + 3 * i, a = sid + 1, b = sid + 2;
        c->send_used = 0;
        request(c, 2, WL_COMPOSITOR_CREATE_SURFACE, &sid, 1);
        assert(wl_find_obj(c, sid));
        request(c, sid, WL_SURFACE_FRAME, &a, 1);
        request(c, sid, WL_SURFACE_FRAME, &b, 1);
        if (i % 2 == 0) request(c, sid, WL_SURFACE_COMMIT, NULL, 0);
        request(c, sid, WL_SURFACE_DESTROY, NULL, 0);
        assert(!wl_find_obj(c, sid) && !wl_find_obj(c, a) && !wl_find_obj(c, b));
        assert(event(c, 1, WL_DISPLAY_DELETE_ID, sid));
        assert(event(c, 1, WL_DISPLAY_DELETE_ID, a) && event(c, 1, WL_DISPLAY_DELETE_ID, b));
        assert(c->send_used == (i % 2 == 0 ? 60 : 36));
    }
    assert(c->n_objs <= 4);
    wl_surface_t *p = window(c, 77, 1);
    request(other, 77, WL_SURFACE_DESTROY, NULL, 0);
    assert(p->mapped && !p->pending_destroy);
    c->send_used = 0;
    g_kbd_ci = 6; g_kbd_sid = 77;
    request(c, 77, WL_SURFACE_DESTROY, NULL, 0);
    assert(!wl_find_obj(c, 77) && g_kbd_ci == -1);
    memset(c, 0, sizeof *c);
    memset(other, 0, sizeof *other);
    puts("[wayland] 2048 surface lifetimes, callbacks and disconnected object IDs PASS");
}

static void dialog_test(void) {
    wl_client_t *c = &g_wl_clients[5];
    c->active = true; c->fd = -1;
    wl_surface_t *p = window(c, 71, 2), *d = window(c, 81, 3);
    d->own_w = 400; d->own_h = 150;
    uint32_t id = p->xdg_toplevel_id;
    request(c, d->xdg_toplevel_id, XDG_TOPLEVEL_SET_PARENT, &id, 1);
    assert(dialog_parent(d) == p);
    request(c, id, XDG_TOPLEVEL_SET_PARENT, &d->xdg_toplevel_id, 1);
    assert(!dialog_parent(p));
    place_dialog(d);
    assert(d->x == 500 && d->y == 425);
    p->x = 1490; p->y = -380;
    d->ssd = true;
    place_dialog(d);
    assert(d->x == 1520 && d->y == 76 + SSD_TITLE_H);
    g_kbd_ci = 5; g_kbd_sid = d->surface_id;
    request(c, d->xdg_toplevel_id, XDG_TOPLEVEL_DESTROY, NULL, 0);
    assert(g_kbd_sid == p->surface_id && !d->mapped);
    g_kbd_ci = -1; g_kbd_sid = 0;
    d = window(c, 81, 3);
    request(c, d->xdg_toplevel_id, XDG_TOPLEVEL_SET_PARENT, &id, 1);
    assert(dialog_parent(d) == p);
    window(c, 71, 2); /* parent ID reused */
    assert(!dialog_parent(d));
    wl_delete_obj(c, 71); wl_delete_obj(c, 81);
    memset(c, 0, sizeof *c);
    puts("[window-controls-test] dialog positioning, parent focus and reused IDs PASS");
}

int main(void) {
    descriptor_test();
    lifecycle_test();
    dialog_test();
    buffer_damage_test();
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
    assert(!wayland_playback_active(900));
    for (unsigned t = 1000; t <= 3000; t += 100) note_frame(web, t);
    assert(wayland_playback_active(3200));
    assert(!wayland_playback_active(4800));
    web->minimized = true; assert(!wayland_fullscreen_visible());
    assert(!wayland_playback_active(3200));
    web->minimized = false;
    web->mapped = false; assert(!wayland_fullscreen_visible());
    web->mapped = true;
    web->pending_destroy = true; assert(!wayland_fullscreen_visible());
    web->pending_destroy = false;
    g_wl_minimized = true; assert(!wayland_fullscreen_visible());
    g_wl_minimized = false;
    assert(wayland_fullscreen_visible());
    web->fullscreen = false; web->z = 2;
    assert(!wayland_playback_active(3200));
    strcpy(web->app_id, "net.librewolf.LibreWolf");
    assert(wayland_playback_active(3200));
    assert(!wayland_playback_active(5000)); /* paused */
    web->app_id[0] = 0;
    /* Browser uses the same toplevel ID as Office, with its own decoration. */
    request(browser, web->xdg_toplevel_id, XDG_TOPLEVEL_SET_MAXIMIZED, NULL, 0);
    assert(web->maximized && web->y == 76 && web->h == 956 && !main->maximized);
    request(browser, web->xdg_toplevel_id, XDG_TOPLEVEL_SET_FULLSCREEN, NULL, 0);
    assert(web->fullscreen && web->y == 0 && web->h == 1080);
    top_inset = 0; wayland_work_area_changed();
    assert(web->fullscreen && web->h == 1080);
    top_inset = 76;
    request(browser, web->xdg_toplevel_id, XDG_TOPLEVEL_UNSET_FULLSCREEN, NULL, 0);
    assert(!web->fullscreen && web->y == 76 && web->h == 956);
    request(browser, web->xdg_toplevel_id, XDG_TOPLEVEL_UNSET_MAXIMIZED, NULL, 0);
    assert(!web->maximized && web->y == 200 && web->h == 600);
    wl_surface_t *content = calloc(1, sizeof *content);
    assert(content);
    content->surface_id = 100; content->is_subsurface = true;
    content->parent_surface_id = main->surface_id;
    wl_new_obj(office, 100, OBJ_SURFACE, content);
    wl_new_obj(office, 10, OBJ_KDE_DECO_MGR, NULL);
    uint32_t create[] = { 50, main->surface_id };
    /* Writer requests maximize BEFORE creating its KDE decoration. The
     * titlebar must have its own row even on that first maximized frame. */
    request(office, main->xdg_toplevel_id, XDG_TOPLEVEL_SET_MAXIMIZED, NULL, 0);
    assert(main->y == 76 && main->h == 956 && !main->ssd);
    request(office, 10, 0, create, 2);
    assert(main->y == 76 + SSD_TITLE_H && main->y + main->h == 1032);
    assert(main->ssd && event(office, 50, 0, 2));
    uint32_t server = 2, client = 1;
    request(office, 50, 1, &client, 1);
    assert(!main->ssd && event(office, 50, 0, 1));
    assert(main->y == 76 && main->h == 956);
    request(office, 50, 1, &server, 1);
    assert(main->y == 76 + SSD_TITLE_H && main->y + main->h == 1032);
    request(office, main->xdg_toplevel_id, XDG_TOPLEVEL_UNSET_MAXIMIZED, NULL, 0);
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
    assert(main->maximized && main->x == 0 && main->y == 76 + SSD_TITLE_H);
    assert(main->w == 1920 && main->y + main->h == 1032);
    top_inset = 0; wayland_work_area_changed();
    assert(main->y == SSD_TITLE_H && main->h == 1000);
    top_inset = 76; wayland_work_area_changed();
    assert(main->y == 76 + SSD_TITLE_H && main->y + main->h == 1032);
    request(office, main->xdg_toplevel_id, XDG_TOPLEVEL_SET_FULLSCREEN, NULL, 0);
    assert(!ssd_decorated(main) && main->y == 0 && main->h == 1080);
    request(office, main->xdg_toplevel_id, XDG_TOPLEVEL_UNSET_FULLSCREEN, NULL, 0);
    assert(ssd_decorated(main) && main->y == 76 + SSD_TITLE_H && main->y + main->h == 1032);
    main->own_w = main->w; main->own_h = main->h; /* client's resized commit */
    click(1868, 16); assert(main->maximized); /* top bar cannot restore */
    click(1868, 76 + 16); /* titlebar restore */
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
    bool has_focus = false;
    assert(wayland_toplevel_info(0, NULL, 0, &has_focus) && has_focus);
    wayland_clear_kbd_focus(); /* native app took the keyboard */
    assert(wayland_toplevel_info(0, NULL, 0, &has_focus) && !has_focus);
    wayland_toplevel_activate(0);
    assert(wayland_has_focus() && !main->minimized);
    wayland_toplevel_activate(0);
    assert(main->minimized && !wayland_has_focus());
    wayland_toplevel_activate(0);
    assert(!main->minimized && wayland_has_focus());
    request(office, main->xdg_toplevel_id, XDG_TOPLEVEL_SET_MINIMIZED, NULL, 0);
    assert(main->minimized && !web->minimized);
    wayland_toplevel_activate(0);

    office->send_used = 0;
    click(1180, 184);  /* close: ask the client, leaving its save flow in charge */
    assert(event(office, main->xdg_toplevel_id, XDG_TOPLEVEL_CLOSE, 0));
    assert(main->mapped && office->active);

    uint64_t selected = wayland_toplevel_token(0);
    assert(selected && selected != wayland_toplevel_token(1));
    office->send_used = 0;
    wayland_toplevel_close_token(selected);
    assert(event(office, main->xdg_toplevel_id, XDG_TOPLEVEL_CLOSE, 0));
    main->instance_id = 0; /* a destroyed/recreated surface has a new identity */
    assert(wayland_toplevel_token(0) != selected);
    office->send_used = 0;
    wayland_toplevel_close_token(selected);
    assert(!office->send_used); /* old menu cannot close its replacement */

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

    /* Browser panels can be grandchildren of transparent container surfaces.
     * Drawing, coverage and pointer routing must agree at every nesting depth. */
    wl_surface_t *panel = calloc(1, sizeof *panel);
    assert(panel);
    panel->surface_id = 110; panel->is_subsurface = true;
    panel->parent_surface_id = 100; panel->sub_x = -27; panel->sub_y = 19;
    panel->own_w = panel->own_h = 1; panel->mapped = true;
    uint32_t panel_pixel = 0xffffffff;
    panel->own_pix = &panel_pixel;
    wl_new_obj(isolated, 110, OBJ_SURFACE, panel);
    surface_screen_origin(panel, &ox, &oy);
    assert(ox == 1180 && oy == 330);
    blit_one_surface(2, panel);
    assert(painted_x == ox && painted_y == oy);
    assert(wayland_covers(ox, oy) && wl_surface_hit(panel, ox, oy));
    assert(surface_input_target(2, panel, 110, &target) == own && target == 20);
    sub->is_popup = true; sub->is_subsurface = false;
    sub->popup_x = 800; sub->popup_y = 90;
    blit_one_surface(2, panel);
    assert(painted_x == 773 && painted_y == 109);
    assert(wl_surface_hit(panel, 773, 109) && surface_in_popup_tree(panel));
    sub->is_popup = false; sub->is_subsurface = true;
    puts("[window-controls-test] nested panel drawing, coverage and input share coordinates");

    wl_new_obj(isolated, 950, OBJ_IDLE_INHIBIT_MGR, NULL);
    uint32_t inhibit[] = {951, 20};
    request(isolated, 950, 1, inhibit, 2);
    assert(wayland_idle_inhibited());
    request(isolated, 950, 0, NULL, 0); /* manager lifetime is independent */
    assert(wayland_idle_inhibited());
    own->minimized = true; assert(!wayland_idle_inhibited());
    own->minimized = false;
    own->mapped = false; assert(!wayland_idle_inhibited());
    own->mapped = true;
    own->pending_destroy = true; assert(!wayland_idle_inhibited());
    own->pending_destroy = false;
    g_wl_minimized = true; assert(!wayland_idle_inhibited());
    g_wl_minimized = false;
    own->x = 3000; assert(!wayland_idle_inhibited());
    own->x = 1200; assert(wayland_idle_inhibited());
    isolated->active = false; assert(!wayland_idle_inhibited());
    isolated->active = true;
    request(isolated, 951, 0, NULL, 0);
    assert(!wayland_idle_inhibited() && own->mapped);
    wl_new_obj(isolated, 950, OBJ_IDLE_INHIBIT_MGR, NULL);
    wl_surface_t *temporary = window(isolated, 120, 5);
    inhibit[0] = 952; inhibit[1] = 120;
    request(isolated, 950, 1, inhibit, 2);
    assert(wayland_idle_inhibited());
    wl_delete_obj(isolated, temporary->surface_id);
    assert(!wayland_idle_inhibited() && !wl_find_obj(isolated, 952)->data);
    temporary = window(isolated, 120, 5);
    assert(temporary->mapped && !wayland_idle_inhibited());
    wl_client_t *foreign_inhibitor = &g_wl_clients[3];
    foreign_inhibitor->active = true; foreign_inhibitor->fd = -1;
    wl_new_obj(foreign_inhibitor, 950, OBJ_IDLE_INHIBIT_MGR, NULL);
    inhibit[0] = 951; inhibit[1] = 30; /* exists only in the office client */
    request(foreign_inhibitor, 950, 1, inhibit, 2);
    assert(!wl_find_obj(foreign_inhibitor, 951) && !wayland_idle_inhibited());
    g_focus_ci = 2; g_focus_sid = own->surface_id;
    isolated->pointer_id = 770; isolated->send_used = 0;
    wayland_send_scroll(3);
    int32_t axis_value;
    memcpy(&axis_value, isolated->send + 16, sizeof axis_value);
    assert(axis_value == -45 * 256); /* coalesced notches keep their distance */
    wl_client_t *xclient = &g_wl_clients[4];
    xclient->active = true; xclient->fd = -1; xclient->pointer_id = 771;
    wl_surface_t *xroot = window(xclient, 3, 100);
    xroot->x = xroot->y = 0; xroot->own_w = 1920; xroot->own_h = 1080;
    xroot->is_xwl_root = xroot->force_opaque = true;
    own->force_opaque = true;
    assert(!wl_surface_hit(xroot, 1300, 400) && !wayland_covers(0, 0));
    click(1300, 400);
    assert(g_focus_ci == 2 && g_focus_sid == own->surface_id);
    x_window_count = 1;
    assert(wl_surface_hit(xroot, 1300, 400) && wayland_covers(0, 0));
    xrect = (xwm_rect_t){1200, 360, 120, 60};
    assert(wl_surface_hit(xroot, 1300, 400) && wayland_covers(1300, 400));
    assert(!wl_surface_hit(xroot, 1320, 400) && !wayland_covers(0, 0));
    assert(wayland_scene_changed());
    assert(!wayland_scene_changed());
    xrect.x += 5;
    assert(wayland_scene_changed());
    x_window_count = 0;
    puts("[window-controls-test] invisible XWayland roots cannot steal native browser input");
    puts("[window-controls-test] idle inhibitors follow surface visibility and safe lifetimes");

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
