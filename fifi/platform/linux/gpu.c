/* EGL/GBM composition, with runtime loading so machines without accelerated
 * graphics retain the same software KMS path. The display GPU composes windows;
 * application render offload to a discrete GPU remains an independent choice. */
#include "gpu.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <gbm.h>
#include <drm/drm.h>
#include <drm/drm_mode.h>
#include <dlfcn.h>
#include <sys/ioctl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EGL_FUNCS(X) \
 X(eglGetProcAddress) X(eglInitialize) X(eglBindAPI) X(eglChooseConfig) \
 X(eglGetConfigAttrib) X(eglCreateContext) X(eglCreateWindowSurface) \
 X(eglCreatePbufferSurface) X(eglMakeCurrent) X(eglSwapInterval) X(eglSwapBuffers)
#define GBM_FUNCS(X) \
 X(gbm_create_device) X(gbm_surface_create) X(gbm_surface_lock_front_buffer) \
 X(gbm_surface_release_buffer) X(gbm_bo_get_handle) X(gbm_bo_get_stride) \
 X(gbm_bo_get_modifier) X(gbm_bo_get_user_data) X(gbm_bo_set_user_data)
#define GL_FUNCS(X) \
 X(glGetString) X(glGetError) X(glCreateShader) X(glShaderSource) \
 X(glCompileShader) X(glGetShaderiv) X(glGetShaderInfoLog) X(glCreateProgram) \
 X(glAttachShader) X(glBindAttribLocation) X(glLinkProgram) X(glGetProgramiv) \
 X(glDeleteShader) X(glUseProgram) X(glGetUniformLocation) X(glUniform1i) \
 X(glGenTextures) X(glDeleteTextures) X(glBindTexture) X(glTexParameteri) \
 X(glTexImage2D) X(glTexSubImage2D) X(glViewport) X(glClearColor) X(glClear) \
 X(glEnable) X(glDisable) X(glScissor) X(glBlendFunc) X(glVertexAttribPointer) \
 X(glEnableVertexAttribArray) X(glDrawArrays) X(glReadPixels)
#define DECLARE(fn) static __typeof__(&fn) p_##fn;
EGL_FUNCS(DECLARE)
GBM_FUNCS(DECLARE)
GL_FUNCS(DECLARE)
#undef DECLARE

static bool active;
static int kms_fd, screen_w, screen_h;
static EGLDisplay display;
static EGLSurface target;
static struct gbm_surface *swapchain;
static struct gbm_bo *front, *pending;
static GLuint program, layer_tex, background_tex;
static GLint opaque_uniform;
static uint64_t frame;
enum { CACHE_SIZE = 96 };
#define CACHE_BYTES (256u * 1024u * 1024u)
typedef struct {
    uintptr_t key;
    uint64_t serial, used;
    GLuint texture;
    int width, height;
} texture_t;
static texture_t textures[CACHE_SIZE];
static size_t cached_bytes;

static GLuint shader(GLenum type, const char *source) {
    GLuint s = p_glCreateShader(type);
    p_glShaderSource(s, 1, &source, NULL);
    p_glCompileShader(s);
    GLint ok = 0;
    p_glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        p_glGetShaderInfoLog(s, sizeof log, NULL, log);
        fprintf(stderr, "[gpu] shader: %s\n", log);
        p_glDeleteShader(s);
        return 0;
    }
    return s;
}

static void bind_texture(GLuint texture) {
    p_glBindTexture(GL_TEXTURE_2D, texture);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

bool gpu_init(int fd, int width, int height) {
    const char *setting = getenv("FIFI_RENDERER");
    if (setting && !strcmp(setting, "software")) return false;
    kms_fd = fd; screen_w = width; screen_h = height;
    if (width <= 0 || height <= 0) return false;
    void *egl = dlopen("libEGL.so.1", RTLD_NOW | RTLD_LOCAL);
    void *gbm = dlopen("libgbm.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!egl || (fd >= 0 && !gbm)) goto fail;
#define LOAD_EGL(fn) if (!(p_##fn = dlsym(egl, #fn))) goto fail;
    EGL_FUNCS(LOAD_EGL)
#undef LOAD_EGL
#define LOAD_GBM(fn) if (!(p_##fn = dlsym(gbm, #fn))) goto fail;
    if (fd >= 0) { GBM_FUNCS(LOAD_GBM) }
#undef LOAD_GBM
    PFNEGLGETPLATFORMDISPLAYEXTPROC get_platform =
        (PFNEGLGETPLATFORMDISPLAYEXTPROC)p_eglGetProcAddress("eglGetPlatformDisplayEXT");
    if (!get_platform) goto fail;
    struct gbm_device *device = fd >= 0 ? p_gbm_create_device(fd) : NULL;
    if (fd >= 0 && !device) goto fail;
    display = get_platform(fd >= 0 ? EGL_PLATFORM_GBM_KHR : EGL_PLATFORM_SURFACELESS_MESA,
                           device, NULL);
    if (display == EGL_NO_DISPLAY || !p_eglInitialize(display, NULL, NULL) ||
        !p_eglBindAPI(EGL_OPENGL_ES_API)) goto fail;
    EGLint attrs[] = { EGL_SURFACE_TYPE, fd >= 0 ? EGL_WINDOW_BIT : EGL_PBUFFER_BIT,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8,
        EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 0, EGL_NONE };
    EGLConfig configs[64], config = NULL;
    EGLint count = 0;
    if (!p_eglChooseConfig(display, attrs, configs, 64, &count)) goto fail;
    for (int i = 0; i < count; i++) {
        EGLint visual = 0;
        p_eglGetConfigAttrib(display, configs[i], EGL_NATIVE_VISUAL_ID, &visual);
        if (fd < 0 || (uint32_t)visual == GBM_FORMAT_XRGB8888) {
            config = configs[i]; break;
        }
    }
    if (!config) goto fail;
    EGLint ctx_attrs[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    EGLContext context = p_eglCreateContext(display, config, EGL_NO_CONTEXT, ctx_attrs);
    if (context == EGL_NO_CONTEXT) goto fail;
    if (fd >= 0) {
        swapchain = p_gbm_surface_create(device, width, height, GBM_FORMAT_XRGB8888,
                                         GBM_BO_USE_SCANOUT | GBM_BO_USE_RENDERING);
        if (!swapchain) goto fail;
        target = p_eglCreateWindowSurface(display, config,
                                          (EGLNativeWindowType)swapchain, NULL);
    } else {
        EGLint size[] = { EGL_WIDTH, width, EGL_HEIGHT, height, EGL_NONE };
        target = p_eglCreatePbufferSurface(display, config, size);
    }
    if (target == EGL_NO_SURFACE ||
        !p_eglMakeCurrent(display, target, target, context)) goto fail;
    p_eglSwapInterval(display, 0);
#define LOAD_GL(fn) if (!(p_##fn = (__typeof__(p_##fn))p_eglGetProcAddress(#fn))) goto fail;
    GL_FUNCS(LOAD_GL)
#undef LOAD_GL
    const char *renderer = (const char *)p_glGetString(GL_RENDERER);
    /* A software EGL driver adds overhead over the existing CPU renderer. */
    if (fd >= 0 && (!renderer || strstr(renderer, "llvmpipe") ||
                    strstr(renderer, "softpipe"))) goto fail;
    const char *vs = "attribute vec2 position; attribute vec2 uv; varying vec2 texcoord;"
                     "void main(){gl_Position=vec4(position,0.,1.);texcoord=uv;}";
    /* CPU pixels are little-endian BGRA. Upload as RGBA and swizzle in the
     * shader, avoiding a full CPU conversion. Wayland and chrome use premultiplied alpha. */
    const char *fs = "precision mediump float; varying vec2 texcoord;"
                     "uniform sampler2D image; uniform bool opaque;"
                     "void main(){vec4 c=texture2D(image,texcoord).bgra;"
                     "gl_FragColor=vec4(c.rgb,opaque?1.:c.a);}";
    GLuint vert = shader(GL_VERTEX_SHADER, vs), frag = shader(GL_FRAGMENT_SHADER, fs);
    if (!vert || !frag) goto fail;
    program = p_glCreateProgram();
    p_glAttachShader(program, vert); p_glAttachShader(program, frag);
    p_glBindAttribLocation(program, 0, "position");
    p_glBindAttribLocation(program, 1, "uv");
    p_glLinkProgram(program);
    p_glDeleteShader(vert); p_glDeleteShader(frag);
    GLint linked = 0;
    p_glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (!linked) goto fail;
    p_glUseProgram(program);
    p_glUniform1i(p_glGetUniformLocation(program, "image"), 0);
    opaque_uniform = p_glGetUniformLocation(program, "opaque");
    p_glGenTextures(1, &layer_tex);
    bind_texture(layer_tex);
    p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0,
                   GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    p_glGenTextures(1, &background_tex);
    bind_texture(background_tex);
    p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0,
                   GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    active = p_glGetError() == GL_NO_ERROR;
    if (!active) goto fail;
    fprintf(stderr, "[gpu] EGL composition enabled: %s (%dx%d)\n", renderer, width, height);
    return true;
fail:
    /* Keep partially initialized resources until process exit. In particular,
     * never destroy a GBM buffer which KMS might still be scanning out. */
    fprintf(stderr, "[gpu] acceleration unavailable; retaining software KMS\n");
    active = false;
    return false;
}

bool gpu_active(void) { return active; }
void gpu_disable(void) {
    if (active) fprintf(stderr, "[gpu] presentation failed; restoring software KMS\n");
    active = false;
}

static void draw(GLuint texture, float x, float y, float w, float h,
                  float u1, float v0, float v1, bool opaque) {
    float l = x * 2.f / screen_w - 1.f, r = (x + w) * 2.f / screen_w - 1.f;
    float t = 1.f - y * 2.f / screen_h, b = 1.f - (y + h) * 2.f / screen_h;
    const GLfloat vertices[] = { l,t,0,v0, l,b,0,v1, r,t,u1,v0, r,b,u1,v1 };
    p_glBindTexture(GL_TEXTURE_2D, texture);
    p_glUniform1i(opaque_uniform, opaque);
    p_glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(GLfloat), vertices);
    p_glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(GLfloat), vertices + 2);
    p_glEnableVertexAttribArray(0); p_glEnableVertexAttribArray(1);
    p_glEnable(GL_BLEND);
    p_glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    p_glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void gpu_begin(void) {
    if (!active) return;
    frame++;
    p_glViewport(0, 0, screen_w, screen_h);
    p_glClearColor(0, 0, 0, 1);
    p_glClear(GL_COLOR_BUFFER_BIT);
}

void gpu_draw_background(const uint32_t *pixels, bool update) {
    if (!active) return;
    p_glBindTexture(GL_TEXTURE_2D, background_tex);
    if (update)
        p_glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, screen_w, screen_h,
                          GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    draw(background_tex, 0, 0, screen_w, screen_h, 1, 0, 1, true);
}

static void evict(texture_t *t) {
    if (!t->texture) return;
    cached_bytes -= (size_t)t->width * t->height * 4;
    p_glDeleteTextures(1, &t->texture);
    memset(t, 0, sizeof(*t));
}

void gpu_draw_pixels(uintptr_t key, uint64_t serial, const uint32_t *pixels,
                     int width, int height, int x, int y, bool opaque) {
    gpu_draw_patched(key, serial, pixels, width, height, x, y, opaque, (gpu_patch_t){0});
}

void gpu_draw_patched(uintptr_t key, uint64_t serial, const uint32_t *pixels,
                      int width, int height, int x, int y, bool opaque, gpu_patch_t patch) {
    if (!active || !pixels || width <= 0 || height <= 0) return;
    texture_t *t = NULL, *oldest = &textures[0];
    for (int i = 0; i < CACHE_SIZE; i++) {
        if (textures[i].texture && textures[i].key == key) { t = &textures[i]; break; }
        if (textures[i].used < oldest->used) oldest = &textures[i];
    }
    if (!t) { t = oldest; evict(t); t->key = key; }
    if (t->width != width || t->height != height) evict(t);
    size_t bytes = (size_t)width * height * 4;
    if (bytes > CACHE_BYTES) { gpu_disable(); return; }
    if (!t->texture) {
        while (cached_bytes + bytes > CACHE_BYTES) {
            oldest = NULL;
            for (int i = 0; i < CACHE_SIZE; i++)
                if (&textures[i] != t && textures[i].texture &&
                    (!oldest || textures[i].used < oldest->used)) oldest = &textures[i];
            if (!oldest) break;
            evict(oldest);
        }
        p_glGenTextures(1, &t->texture);
        bind_texture(t->texture);
        p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0,
                       GL_RGBA, GL_UNSIGNED_BYTE, pixels);
        t->key = key; t->width = width; t->height = height; t->serial = serial;
        cached_bytes += bytes;
    } else if (t->serial != serial) {
        p_glBindTexture(GL_TEXTURE_2D, t->texture);
        /* GLES2 lacks a portable unpack row-length parameter. For small
         * rectangles upload the changed spans. Otherwise send one band. */
        if (!patch.base || t->serial != patch.base || patch.x < 0 || patch.y < 0 ||
            patch.w <= 0 || patch.h <= 0 || patch.x > width - patch.w ||
            patch.y > height - patch.h)
            patch = (gpu_patch_t){0, 0, 0, width, height};
        if (patch.h <= 48 && patch.w < width / 2) {
            for (int row = patch.y; row < patch.y + patch.h; ++row)
                p_glTexSubImage2D(GL_TEXTURE_2D, 0, patch.x, row, patch.w, 1,
                                  GL_RGBA, GL_UNSIGNED_BYTE, pixels + row * width + patch.x);
        } else {
            p_glTexSubImage2D(GL_TEXTURE_2D, 0, 0, patch.y, width, patch.h,
                              GL_RGBA, GL_UNSIGNED_BYTE, pixels + patch.y * width);
        }
        t->serial = serial;
    }
    t->used = frame;
    draw(t->texture, x, y, width, height, 1, 0, 1, opaque);
}

void gpu_clip(int x, int y, int width, int height) {
    if (!active) return;
    p_glEnable(GL_SCISSOR_TEST);
    p_glScissor(x, screen_h - y - height, width, height);
}

void gpu_unclip(void) {
    if (active) p_glDisable(GL_SCISSOR_TEST);
}

void gpu_draw_layer(const uint32_t *pixels, int pitch32, int y0, int y1) {
    if (!active || !pixels || pitch32 != screen_w) return;
    if (y0 < 0) y0 = 0;
    if (y1 > screen_h) y1 = screen_h;
    if (y0 >= y1) return;
    p_glBindTexture(GL_TEXTURE_2D, layer_tex);
    p_glTexSubImage2D(GL_TEXTURE_2D, 0, 0, y0, screen_w, y1 - y0,
                      GL_RGBA, GL_UNSIGNED_BYTE, pixels + (size_t)y0 * pitch32);
    draw(layer_tex, 0, y0, screen_w, y1 - y0, 1,
          (float)y0 / screen_h, (float)y1 / screen_h, false);
}

bool gpu_read_rgba(unsigned char *rgba) {
    if (!active || !rgba) return false;
    p_glReadPixels(0, 0, screen_w, screen_h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    size_t row = (size_t)screen_w * 4;
    unsigned char *tmp = malloc(row);
    if (!tmp) return false;
    for (int y = 0; y < screen_h / 2; y++) {
        unsigned char *a = rgba + (size_t)y * row;
        unsigned char *b = rgba + (size_t)(screen_h - 1 - y) * row;
        memcpy(tmp, a, row); memcpy(a, b, row); memcpy(b, tmp, row);
    }
    free(tmp);
    return p_glGetError() == GL_NO_ERROR;
}

static void destroy_fb(struct gbm_bo *bo, void *data) {
    (void)bo;
    uint32_t id = (uint32_t)(uintptr_t)data;
    ioctl(kms_fd, DRM_IOCTL_MODE_RMFB, &id);
}

uint32_t gpu_finish(void) {
    if (!active || p_glGetError() != GL_NO_ERROR ||
        !p_eglSwapBuffers(display, target)) { gpu_disable(); return 0; }
    if (kms_fd < 0) return 0;
    pending = p_gbm_surface_lock_front_buffer(swapchain);
    if (!pending) { gpu_disable(); return 0; }
    uint32_t id = (uint32_t)(uintptr_t)p_gbm_bo_get_user_data(pending);
    if (!id) {
        struct drm_mode_fb_cmd2 fb = { .width = screen_w, .height = screen_h,
                                       .pixel_format = GBM_FORMAT_XRGB8888 };
        fb.handles[0] = p_gbm_bo_get_handle(pending).u32;
        fb.pitches[0] = p_gbm_bo_get_stride(pending);
        uint64_t modifier = p_gbm_bo_get_modifier(pending);
        if (modifier != UINT64_MAX && modifier != 0) {
            fb.flags = DRM_MODE_FB_MODIFIERS;
            fb.modifier[0] = modifier;
        }
        if (ioctl(kms_fd, DRM_IOCTL_MODE_ADDFB2, &fb) < 0) {
            p_gbm_surface_release_buffer(swapchain, pending); pending = NULL;
            gpu_disable(); return 0;
        }
        id = fb.fb_id;
        p_gbm_bo_set_user_data(pending, (void *)(uintptr_t)id, destroy_fb);
    }
    return id;
}

void gpu_presented(bool success) {
    if (!success) { gpu_disable(); return; }
    /* A completed vblank flip is the point where the old front buffer may be
     * reused. Never release it merely because the next frame was submitted. */
    if (front) p_gbm_surface_release_buffer(swapchain, front);
    front = pending; pending = NULL;
}
