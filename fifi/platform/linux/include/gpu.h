#ifndef FIFI_GPU_H
#define FIFI_GPU_H
#include <stdbool.h>
#include <stdint.h>

/* All renderer calls belong to the render thread. A negative DRM fd creates
 * an offscreen target for the pixel tests; production always uses KMS. */
bool gpu_init(int drm_fd, int width, int height);
bool gpu_active(void);
void gpu_disable(void);
void gpu_begin(void);
void gpu_draw_background(const uint32_t *pixels, bool update);
void gpu_draw_pixels(uintptr_t key, uint64_t serial, const uint32_t *pixels,
                     int width, int height, int x, int y, bool opaque);
/* A patch is valid only on the matching cached version of the texture. */
typedef struct { uint64_t base; int x, y, w, h; } gpu_patch_t;
void gpu_draw_patched(uintptr_t key, uint64_t serial, const uint32_t *pixels,
                      int width, int height, int x, int y, bool opaque, gpu_patch_t patch);
void gpu_clip(int x, int y, int width, int height);
void gpu_unclip(void);
void gpu_draw_layer(const uint32_t *pixels, int pitch32, int y0, int y1);
bool gpu_read_rgba(unsigned char *rgba);
uint32_t gpu_finish(void);
void gpu_presented(bool success);

/* Software chrome is an alpha layer between GPU application surfaces. */
void console_gpu_layer(bool enabled);
void console_gpu_flush_layer(void);
void console_gpu_background(bool update);
#endif
