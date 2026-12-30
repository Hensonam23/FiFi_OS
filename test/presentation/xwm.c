/* Use a socket pair to check actual X11 wire requests without starting X. */
#include <assert.h>
#include "../../fifi/platform/linux/xwm.c"

void wayland_x11_geometry(uint32_t id, int32_t x, int32_t y, int32_t w, int32_t h) {
    (void)id; (void)x; (void)y; (void)w; (void)h;
    assert(!"rootful X windows have no separate surface");
}

int main(void) {
    int pair[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, pair) == 0);
    X.fd = pair[0]; X.up = true;
    s_screen_w = 1600; s_screen_h = 900;
    xwm_rect_t r[XWM_MAX_WINS];
    X.wins[0] = (xwin_t){.window=1, .w=1, .h=1, .mapped=true};
    X.wins[1] = (xwin_t){.window=2, .x=-300, .w=240, .h=200, .mapped=true};
    X.wins[2] = (xwin_t){.window=3, .x=400, .y=60, .w=140, .h=90,
                        .mapped=true, .override_redirect=true};
    assert(!xwm_visible_rects(r));
    X.wins[1].x = -20;
    assert(xwm_visible_rects(r) == 2);
    assert(r[0].x == 0 && r[0].w == 220 && r[1].x == 400 && r[1].y == 60);
    uint8_t e[32] = { XE_ConfigureNotify };
    put32(e + 8, 3); put16(e + 16, 1570); put16(e + 18, 200);
    put16(e + 20, 140); put16(e + 22, 90);
    ev_configure_notify(e);
    assert(xwm_visible_rects(r) == 2 && r[1].w == 30 && r[1].y == 200);
    X.wins[3] = (xwin_t){.window=4, .w=1600, .h=900, .mapped=true, .override_redirect=true};
    assert(xwm_visible_rects(r) == 1 && r[0].w == 1600 && r[0].h == 900);
    X.wins[3].mapped = false;

    uint8_t buf[4096] = {0};
    e[0] = XE_ConfigureRequest; e[1] = 1; /* Below */
    put32(e + 12, 2); put16(e + 26, CFG_STACK | CFG_SIBLING);
    ev_configure_request(e);
    assert(read(pair[1], buf, sizeof buf) == 20);
    assert(buf[0] == X_ConfigureWindow && get16(buf+8) == (CFG_STACK | CFG_SIBLING));
    assert(get32(buf+12) == 2 && get32(buf+16) == 1);
    assert(X.wins[2].x == 1570);
    X.a_wm_delete = 55;
    xwm_close_main();
    assert(read(pair[1], buf, sizeof buf) == 44);
    assert(buf[0] == X_SendEvent && get32(buf+4) == 2 && get32(buf+24) == 55);
    /* Simulate a busy server and check that the desktop can return to its
     * event loop without spinning or sending a partial or reordered request. */
    alarm(3);
    while (write(pair[0], buf, sizeof buf) > 0) {}
    assert(errno == EAGAIN);
    assert(x_write("first", 5) && x_write("next", 4) && X.queued == 9);
    x_flush_pending();
    assert(X.queued == 9);
    while (read(pair[1], buf, sizeof buf) > 0) {}
    x_flush_pending();
    assert(!X.queued && read(pair[1], buf, sizeof buf) == 9);
    assert(!memcmp(buf, "firstnext", 9));
    close(pair[1]);
    assert(!x_write("stop", 4) && X.failed);
    close(pair[0]);
    puts("[xwm-test] clipping, stacking, polite close and stalled connections passed");
}
