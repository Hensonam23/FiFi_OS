/* PNG loading for the FiFi compositor (desktop/app icons).
 * Thin wrapper around vendored lodepng; returns ARGB32 pixels (A in the high
 * byte) so callers can alpha-blend logos over the wallpaper. */
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "vendor/lodepng.h"

static uint32_t *to_argb(unsigned char *rgba, unsigned w, unsigned h,
                          uint32_t *out_w, uint32_t *out_h) {
    uint32_t *px = malloc((size_t)w * h * 4u);
    if (!px) { free(rgba); return NULL; }
    for (size_t i = 0, n = (size_t)w * h; i < n; i++) {
        unsigned char r = rgba[i*4+0], g = rgba[i*4+1], b = rgba[i*4+2], a = rgba[i*4+3];
        px[i] = ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
    }
    free(rgba);
    *out_w = (uint32_t)w;
    *out_h = (uint32_t)h;
    return px;
}

/* Decode a PNG file to malloc'd 0xAARRGGBB pixels. Returns NULL on failure. */
uint32_t *fifi_load_png(const char *path, uint32_t *out_w, uint32_t *out_h) {
    unsigned char *rgba = NULL;
    unsigned w = 0, h = 0;
    if (lodepng_decode32_file(&rgba, &w, &h, path) != 0 || !rgba || !w || !h) {
        free(rgba); return NULL;
    }
    return to_argb(rgba, w, h, out_w, out_h);
}

/* App icons are writable user data. Read a bounded snapshot and check its IHDR
 * before decoding, so changing a path cannot bypass the dimension limit. */
uint32_t *fifi_load_icon_png(const char *path, uint32_t *out_w, uint32_t *out_h) {
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    struct stat st;
    if (fstat(fileno(f), &st) || !S_ISREG(st.st_mode) || st.st_size < 24 ||
        st.st_size > 8*1024*1024) { fclose(f); return NULL; }
    size_t size = (size_t)st.st_size;
    unsigned char *data = malloc(size);
    if (!data) { fclose(f); return NULL; }
    size_t got = fread(data, 1, size, f); fclose(f);
    unsigned w = 0, h = 0;
    unsigned char *rgba = NULL;
    if (got == size && !memcmp(data, "\211PNG\r\n\032\n", 8) &&
        !memcmp(data+12, "IHDR", 4)) {
        for (int i = 16; i < 20; i++) w = (w<<8)|data[i];
        for (int i = 20; i < 24; i++) h = (h<<8)|data[i];
        if (w && h && w <= 2048 && h <= 2048 &&
            !lodepng_decode32(&rgba, &w, &h, data, size)) {
            free(data); return to_argb(rgba, w, h, out_w, out_h);
        }
    }
    free(rgba); free(data); return NULL;
}
