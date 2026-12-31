/* Compare the composited result of terminal patches with a fresh repaint. */
#define main terminal_main
#include "../../fifi/apps/terminal/terminal.c"
#undef main
#include <assert.h>

static uint32_t screen[640 * 320];
static void feed(Tab *t, const char *s) {
    while (*s) tab_putc(t, (unsigned char)*s++);
}

static void row_is(Tab *t, int r, const char *s) {
    const char *expected = s;
    for (int c = 0; c < t->cols; c++) {
        uint32_t cp = *s ? (unsigned char)*s++ : ' ';
        if (t->cells[r][c].cp != cp)
            fprintf(stderr,"Expected '%s' on row %d, col %d got U+%04x\n", expected, r, c, t->cells[r][c].cp);
        assert(t->cells[r][c].cp == cp);
    }
    assert(!*s);
}

static void grid(Tab *t, int cols, int rows) {
    g_win_w = cols * g_font.advance + 14 + 2*PAD;
    g_win_h = rows * (g_font.height + 1) + CONTENT_Y + 2*PAD;
    tab_recalc_grid(t);
}

static void word_wrap(Tab *t) {
    t->cols = 12; t->rows = 5; t->pty = -1;
    tab_clear_all(t);
    feed(t, "FiFi> A \033[32mtest");
    row_is(t, 0, "FiFi> A test");
    feed(t, "ing\033[0m tool");
    row_is(t, 0, "FiFi> A");
    row_is(t, 1, "testing tool");
    assert(t->cells[1][0].fg == ANSI_NORMAL[2] && t->cells[1][9].fg == COL_FG_DEF);
    feed(t, " works.\r\nNext");
    row_is(t, 2, "works.");
    row_is(t, 3, "Next");
    grid(t, 32, 5);
    row_is(t, 0, "FiFi> A testing tool works.");
    row_is(t, 1, "Next");
    assert(t->cy == 1 && t->cx == 4);
    grid(t, 10, 5);
    row_is(t, 0, "FiFi> A");
    row_is(t, 1, "testing");
    row_is(t, 2, "tool");
    row_is(t, 3, "works.");
    row_is(t, 4, "Next");
    feed(t, " 123456789012345");
    row_is(t, 2, "Next");
    row_is(t, 3, "1234567890");
    row_is(t, 4, "12345");
    grid(t, 38, 5);
    row_is(t, 0, "FiFi> A testing tool works.");
    row_is(t, 1, "Next 123456789012345");
    assert(t->cx == 20 && t->cy == 1);
    grid(t, 10, 5);
    feed(t,"\033[2Jone   two  three\r\n123456 \xe7\x95\x8c\xe7\x95\x8c");
    row_is(t, 0, "one   two");
    row_is(t, 1, " three");
    row_is(t, 2, "123456");
    assert(t->cells[3][0].cp == 0x754c && !t->cells[3][1].cp &&
           t->cells[3][2].cp == 0x754c && !t->cells[3][3].cp);
    feed(t, "\033[?1049hhello world");
    row_is(t, 0, "hello worl");
    row_is(t, 1, "d");
    feed(t, "\033[?1049lhello world");
    row_is(t, 0, "hello");
    row_is(t, 1, "world");
    feed(t, "\b \bD\r\nhello 1234");
    row_is(t, 1, "worlD");
    row_is(t, 2, "hello 1234");
    feed(t, " \r\nnext line");
    row_is(t, 3, "next line");
    feed(t, "\033[3J1234567890 x");
    row_is(t, 1, "x");
    grid(t, 12, 5);
    row_is(t, 0, "1234567890 x");
    assert(t->wrap && t->cx == 11);
    feed(t, "yz");
    row_is(t, 1, "xyz");
    feed(t, "\033[2J\033[1;1Hhello seventy");
    row_is(t, 0, "hello sevent");
    row_is(t, 1, "y");
    feed(t, "\033[2J");
    for (int i = 0; i < SCROLLBACK + 50; ++i)
        feed(t, "scroll test\r\n");
    t->sb_off = SCROLLBACK;
    grid(t, 10, 5);
    assert(t->sb_n == SCROLLBACK && t->sb_off == SCROLLBACK);
    assert(t->cy == 4 && t->cx == 0);
    row_is(t, 2, "scroll");
    row_is(t, 3, "test");
    grid(t, 24, 5);
    row_is(t, 3, "scroll test");
    assert(t->cy == 4 && t->cx == 0);
    puts("[terminal-test] whole words, colors, wide glyphs, scrollback and resizing");
}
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
    word_wrap(t);
    memset(t, 0, sizeof *t);
    g_win_w = 640; g_win_h = 320;
    t->rows = 10; t->cols = 50; t->fg = COL_FG_DEF; t->bg = COL_BG_DEF;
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
    check(t, "\033[2JThis is a line that ends with a long colored \033[32mword", false);
    check(t, "wrap\033[0m test", false);
    row_is(t, 1, "wordwrap test");
    fifi_ui_font_destroy(&g_font);
    free(g_fb);
    puts("[terminal-test] partial frames match fresh repaints");
    return 0;
}
