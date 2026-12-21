/* Repeatable 60 Hz full-window workload for comparing compositor CPU time on
 * hardware. No user files are opened. Usage: gpu-workload [frame count]. */
#define _GNU_SOURCE
#include <wayland-client.h>
#include "../popup/xdg-shell-client.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

static struct wl_compositor *compositor;
static struct wl_shm *shm;
static struct xdg_wm_base *wm;
static int configured;
static void ping(void *d, struct xdg_wm_base *w, uint32_t serial) {
    (void)d; xdg_wm_base_pong(w, serial);
}
static const struct xdg_wm_base_listener wm_listener = { ping };
static void global(void *d, struct wl_registry *r, uint32_t id, const char *name, uint32_t v) {
    (void)d; (void)v;
    if (!strcmp(name, "wl_compositor"))
        compositor = wl_registry_bind(r, id, &wl_compositor_interface, 4);
    if (!strcmp(name, "wl_shm")) shm = wl_registry_bind(r, id, &wl_shm_interface, 1);
    if (!strcmp(name, "xdg_wm_base")) {
        wm = wl_registry_bind(r, id, &xdg_wm_base_interface, 1);
        xdg_wm_base_add_listener(wm, &wm_listener, NULL);
    }
}
static void removed(void *d, struct wl_registry *r, uint32_t id) { (void)d;(void)r;(void)id; }
static const struct wl_registry_listener registry_listener = { global, removed };
static void configure(void *d, struct xdg_surface *s, uint32_t serial) {
    (void)d; xdg_surface_ack_configure(s, serial); configured = 1;
}
static const struct xdg_surface_listener surface_listener = { configure };
static void released(void *data, struct wl_buffer *b) { (void)b; *(int *)data = 1; }
static const struct wl_buffer_listener buffer_listener = { released };

int main(int argc, char **argv) {
    int frames = argc > 1 ? atoi(argv[1]) : 600;
    const int width = 2400, height = 1400;
    size_t size = (size_t)width * height * 4;
    struct wl_display *display = wl_display_connect(NULL); assert(display);
    struct wl_registry *registry = wl_display_get_registry(display);
    wl_registry_add_listener(registry, &registry_listener, NULL);
    assert(wl_display_roundtrip(display) >= 0);
    assert(compositor && shm && wm);
    struct wl_surface *s = wl_compositor_create_surface(compositor);
    struct xdg_surface *xdg = xdg_wm_base_get_xdg_surface(wm, s);
    xdg_surface_add_listener(xdg, &surface_listener, NULL);
    struct xdg_toplevel *top = xdg_surface_get_toplevel(xdg);
    xdg_toplevel_set_title(top, "FiFi GPU performance test");
    wl_surface_commit(s);
    while (!configured) assert(wl_display_dispatch(display) >= 0);
    int fd = memfd_create("fifi-gpu-test", 0); assert(fd >= 0);
    assert(ftruncate(fd, size * 2) == 0);
    uint32_t *pixels = mmap(NULL, size * 2, PROT_READ|PROT_WRITE, MAP_SHARED, fd, 0);
    assert(pixels != MAP_FAILED);
    struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, size * 2);
    struct wl_buffer *buffers[2]; int available[2] = {1,1};
    for (int i = 0; i < 2; i++) {
        buffers[i] = wl_shm_pool_create_buffer(pool, size * i, width, height,
                                              width * 4, WL_SHM_FORMAT_ARGB8888);
        wl_buffer_add_listener(buffers[i], &buffer_listener, &available[i]);
    }
    wl_shm_pool_destroy(pool); close(fd);
    struct timespec deadline;
    clock_gettime(CLOCK_MONOTONIC, &deadline);
    for (int f = 0; f < frames; f++) {
        int i = f % 2;
        while (!available[i]) assert(wl_display_dispatch(display) >= 0);
        uint32_t *p = (uint32_t *)((char *)pixels + size * i);
        uint32_t color = 0xff003040u | ((f % 200 + 30) << 16);
        for (int n = 0; n < width * height; n++) p[n] = color;
        available[i] = 0;
        wl_surface_attach(s, buffers[i], 0, 0);
        wl_surface_damage(s, 0, 0, width, height);
        wl_surface_commit(s);
        assert(wl_display_roundtrip(display) >= 0);
        deadline.tv_nsec += 16666667;
        if (deadline.tv_nsec >= 1000000000L) { deadline.tv_sec++; deadline.tv_nsec -= 1000000000L; }
        clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &deadline, NULL);
    }
    xdg_toplevel_destroy(top); xdg_surface_destroy(xdg); wl_surface_destroy(s);
    wl_display_roundtrip(display); wl_display_disconnect(display);
    munmap(pixels, size * 2);
    puts("[gpu-workload] completed");
}
