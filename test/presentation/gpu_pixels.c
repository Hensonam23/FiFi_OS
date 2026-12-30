/* Exercise the actual EGL shaders and texture cache on an offscreen target. */
#include "gpu.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static void pixel(const unsigned char *rgba, int x, int y, int r, int g, int b) {
    const unsigned char *p = rgba + (y * 8 + x) * 4;
    assert(abs((int)p[0]-r) <= 1);
    assert(abs((int)p[1]-g) <= 1);
    assert(abs((int)p[2]-b) <= 1);
}

int main(void) {
    if (!gpu_init(-1, 8, 8)) return 77;
    unsigned char rgba[8*8*4];
    uint32_t background[64], window[4] = {0xffff0000,0xff00ff00,0xff0000ff,0xffffffff};
    for (int i = 0; i < 64; i++) background[i] = 0xff202020;
    gpu_begin();
    gpu_draw_background(background, true);
    assert(gpu_read_rgba(rgba)); pixel(rgba, 3, 5, 32, 32, 32);
    background[0] = 0xffffffff;
    gpu_begin(); gpu_draw_background(background, false);
    assert(gpu_read_rgba(rgba)); pixel(rgba, 0, 0, 32, 32, 32);
    background[0] = 0xff202020;
    gpu_begin();
    gpu_draw_layer(background, 8, 0, 8);
    gpu_draw_pixels(1, 1, window, 2, 2, 1, 2, false);
    /* Premultiplied half-transparent red over blue, then opaque chrome. */
    uint32_t alpha = 0x80800000;
    gpu_draw_pixels(2, 1, &alpha, 1, 1, 1, 3, false);
    assert(gpu_read_rgba(rgba));
    pixel(rgba, 1, 2, 255, 0, 0);
    pixel(rgba, 2, 2, 0, 255, 0);
    pixel(rgba, 1, 3, 128, 0, 127);
    pixel(rgba, 2, 3, 255, 255, 255);
    pixel(rgba, 0, 0, 32, 32, 32);
    gpu_begin(); gpu_draw_layer(background, 8, 0, 8);
    /* Reposition a cached texture; clip at a negative screen coordinate. */
    window[0] = 0xffffff00;
    gpu_draw_pixels(1, 1, window, 2, 2, -1, -1, false);
    assert(gpu_read_rgba(rgba));
    pixel(rgba, 0, 0, 255, 255, 255);
    gpu_draw_pixels(1, 2, window, 2, 2, 4, 4, false);
    assert(gpu_read_rgba(rgba)); pixel(rgba, 4, 4, 255, 255, 0);
    window[0] = 0xff00ff00; /* outside the patch, must stay yellow */
    window[3] = 0xffff0000;
    gpu_draw_patched(1, 3, window, 2, 2, 4, 4, false, (gpu_patch_t){2, 1, 1, 1, 1});
    assert(gpu_read_rgba(rgba)); pixel(rgba, 4, 4, 255, 255, 0);
    pixel(rgba, 5, 5, 255, 0, 0);
    /* A newer patch can arrive before its base was drawn. */
    gpu_draw_patched(1, 5, window, 2, 2, 4, 4, false, (gpu_patch_t){4, 1, 1, 1, 1});
    assert(gpu_read_rgba(rgba)); pixel(rgba, 4, 4, 0, 255, 0);
    /* XRGB alpha is ignored even if its byte is zero. */
    uint32_t xrgb = 0x0000ff00;
    gpu_draw_pixels(3, 1, &xrgb, 1, 1, 7, 7, true);
    assert(gpu_read_rgba(rgba)); pixel(rgba, 7, 7, 0, 255, 0);
    /* Clip an opaque X root to one pixel, then draw un-clipped again. */
    gpu_clip(3, 1, 1, 1);
    gpu_draw_pixels(1, 5, window, 2, 2, 3, 1, true);
    gpu_unclip();
    assert(gpu_read_rgba(rgba));
    pixel(rgba, 3, 1, 0, 255, 0);
    pixel(rgba, 4, 1, 32, 32, 32);
    pixel(rgba, 3, 2, 32, 32, 32);
    /* Reuse a surface pointer at a new size, and churn beyond cache capacity. */
    for (uintptr_t key = 1; key < 140; key++)
        gpu_draw_pixels(key, 3, &xrgb, 1, 1, 6, 6, true);
    assert(gpu_read_rgba(rgba)); pixel(rgba, 6, 6, 0, 255, 0);
    gpu_disable(); assert(!gpu_active());
    puts("[gpu-test] pixels, alpha, orientation, clipping, updates and cache eviction PASS");
    return 0;
}
