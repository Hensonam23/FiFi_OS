#include <assert.h>
#include <stdio.h>
#include "../../kernel/src/console.c"

static int uploads;
void gpu_draw_layer(const uint32_t *p, int pitch, int y0, int y1) {
    assert(pitch == 4 && y0 == 0 && y1 == 2);
    assert(p[0] == 0xff112233);
    assert((p[1] >> 24) == 128);
    assert((p[1] & 0xff0000) == 0x7f0000);
    uploads++;
}
int main(void) {
    uint32_t pixels[8] = {0};
    g_back = pixels; con.w = con.pitch32 = 4; con.h = 2;
    console_gpu_layer(true);
    console_fill_rect(0, 0, 1, 2, 0x112233);
    console_blend_rect(1, 0, 1, 1, 0xff0000, 128);
    /* Antialiased glyph coverage must accumulate alpha on a transparent layer. */
    assert(cons_blend(0, 0x00ffffff, 128) == 0x80808080);
    assert(cons_blend(0x80808080, 0, 128) == 0xc0404040);
    console_gpu_flush_layer();
    assert(uploads == 1 && !console_has_dirty());
    for (int i = 0; i < 8; i++) assert(pixels[i] == 0);
    console_gpu_layer(false);
    console_fill_rect(0, 0, 1, 1, 0x112233);
    assert(pixels[0] == 0x112233);
    puts("[gpu-test] software chrome alpha, coverage and fallback PASS");
}
