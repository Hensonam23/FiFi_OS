/* Compare the composited result of terminal patches with a fresh repaint. */
#define main terminal_main
#include "../../fifi/apps/terminal/terminal.c"
#undef main
#include <assert.h>

static uint32_t screen[640 * 320];
static Damage check(Tab *t, const char *stream, bool full) {
    while (*stream) tab_putc(t, (unsigned char)*stream++);
    Damage d = render_content(t, full);
    assert(d.x >= 0 && d.y >= 0 && d.x + d.w <= g_win_w && d.y + d.h <= g_win_h);
    for (int y = d.y; y < d.y + d.h; y++) {
        int start = y * g_win_w + d.x;
        memcpy(screen + start, g_fb + start, d.w * sizeof(*screen));
    }
    render_content(t, true);
    assert(!memcmp(screen, g_fb, sizeof(screen)));
    return d;
}

int main(void) {
    Tab *t = &g_tabs[0];
    g_win_w = 640;
    g_win_h = 320;
    g_fb = calloc(1, sizeof(screen));
    assert(g_fb && fifi_ui_font_init_blank(&g_font, 256, 8, 16));
    t->rows = 10;
    t->cols = 50;
    t->fg = COL_FG_DEF;
    t->bg = COL_BG_DEF;
    check(t, "", true);
    Damage d = check(t, "a", false);
    assert(d.x == PAD && d.y == CONTENT_Y + PAD);
    assert(d.w == 2 * g_font.advance && d.h == g_font.height + 1);
    check(t, "bc\rZ", false);
    check(t, "\033[2;16H\033[41mX\033[0m", false);
    check(t, "\033[?25l", false);
    check(t, "\033[?25h\033[2J", false);
    for (int i = 0; i < 14; i++) check(t, "\r\ntext", false);
    t->sb_off = 2;
    check(t, "", true);
    t->sb_off = 0;
    check(t, "", true);
    check(t, "more", false);
    fifi_ui_font_destroy(&g_font);
    free(g_fb);
    puts("[terminal-test] partial frames match fresh repaints");
    return 0;
}
