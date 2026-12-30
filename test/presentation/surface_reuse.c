/* Run as the desktop user on a test boot. Small offscreen objects only.
 * Exercise real libwayland ID reuse and two callbacks per commit. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <wayland-client.h>

static struct wl_compositor *compositor;
static unsigned callbacks;
static void global(void *ctx, struct wl_registry *registry, uint32_t name,
                   const char *iface, uint32_t version) {
    (void)ctx;
    if (!strcmp(iface, "wl_compositor") && version >= 1)
        compositor = wl_registry_bind(registry, name, &wl_compositor_interface, 1);
}
static void removed(void *ctx, struct wl_registry *registry, uint32_t name) {
    (void)ctx; (void)registry; (void)name;
}
static void completed(void *ctx, struct wl_callback *cb, uint32_t clock) {
    (void)ctx; (void)clock;
    ++callbacks;
    wl_callback_destroy(cb);
}
static const struct wl_callback_listener listener = { completed };
static const struct wl_registry_listener globals = { global, removed };

int main(void) {
    struct wl_display *display = wl_display_connect(NULL);
    assert(display);
    struct wl_registry *registry = wl_display_get_registry(display);
    assert(!wl_registry_add_listener(registry, &globals, NULL));
    assert(wl_display_roundtrip(display) >= 0 && compositor);
    uint32_t max_id = 0;
    for (unsigned i = 0; i < 2048; ++i) {
        struct wl_surface *s = wl_compositor_create_surface(compositor);
        assert(s);
        uint32_t id = wl_proxy_get_id((struct wl_proxy *)s);
        if (id > max_id) max_id = id;
        for (int j = 0; j < 2; ++j) {
            struct wl_callback *cb = wl_surface_frame(s);
            assert(cb && !wl_callback_add_listener(cb, &listener, NULL));
        }
        wl_surface_commit(s);
        wl_surface_destroy(s);
        if ((i + 1) % 16 == 0) {
            assert(wl_display_roundtrip(display) >= 0);
            if (callbacks != (i + 1) * 2 || max_id >= 128) {
                fprintf(stderr,"FAIL %u surfaces, %u callbacks, highest surface ID %u\n",
                        i + 1, callbacks, max_id);
                wl_display_disconnect(display);
                return 1;
            }
        }
    }
    wl_compositor_destroy(compositor);
    wl_registry_destroy(registry);
    wl_display_disconnect(display);
    printf("PASS 2048 surfaces, %u callbacks, highest surface ID %u\n",callbacks,max_id);
    return 0;
}
