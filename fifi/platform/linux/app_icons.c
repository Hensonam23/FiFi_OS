/* Resolve window identities against installed app icons. Titles are a fallback;
 * xdg app IDs and desktop-file identities survive document/page title changes. */
#include "app_icons.h"
#include <ctype.h>
#include <dirent.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#ifndef FIFI_APPS_DIR
#define FIFI_APPS_DIR "/fifi-data/apps"
#endif
#ifndef FIFI_ICON_DIR
#define FIFI_ICON_DIR "/usr/share/fifi/icons"
#endif
extern uint32_t *fifi_load_icon_png(const char *, uint32_t *, uint32_t *);
enum { MAX_APPS = 256, MAX_ALIASES = 8, THUMB = 128 };
typedef struct {
    char stem[64], path[256], launch[256], alias[MAX_ALIASES][128];
    int aliases;
    uint32_t *pixels, width, height;
    struct timespec mtime;
    off_t bytes;
    bool tried, seen;
} app_t;
static app_t apps[MAX_APPS];
static int count;
static time_t last_scan;

static void canonical(const char *s, char *out, size_t cap) {
    size_t n = 0;
    for (; s && *s && n + 1 < cap; s++)
        if ((*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9')) out[n++] = *s;
        else if (*s >= 'A' && *s <= 'Z') out[n++] = (char)(*s + ('a'-'A'));
    out[n] = 0;
}
static void alias(app_t *a, const char *name) {
    if (a->aliases >= MAX_ALIASES) return;
    canonical(name, a->alias[a->aliases], sizeof a->alias[0]);
    if (a->alias[a->aliases][0]) a->aliases++;
}
static void desktop_aliases(app_t *a, const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[512]; bool entry = false;
    for (int n = 0; n < 256 && fgets(line, sizeof line, f); n++) {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0] == '[') { entry = !strcmp(line, "[Desktop Entry]"); continue; }
        if (!entry) continue;
        if (!strncmp(line, "StartupWMClass=", 15)) alias(a, line+15);
        if (!strncmp(line, "Name=", 5)) alias(a, line+5);
    }
    fclose(f);
    const char *base = strrchr(path, '/');
    char id[128]; snprintf(id, sizeof id, "%.127s", base ? base+1 : path);
    char *dot = strstr(id, ".desktop"); if (dot) *dot = 0;
    alias(a, id);
}
static void extracted_aliases(app_t *a) {
    char root[256];
    snprintf(root, sizeof root, FIFI_APPS_DIR "/%s.d/squashfs-root", a->stem);
    DIR *d = opendir(root);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) && a->aliases < MAX_ALIASES) {
        size_t n = strlen(de->d_name);
        if (n < 9 || strcmp(de->d_name+n-8, ".desktop")) continue;
        char path[512];
        if (snprintf(path, sizeof path, "%s/%s", root, de->d_name) < (int)sizeof path)
            desktop_aliases(a, path);
    }
    closedir(d);
}
static app_t *add(const char *stem, const char *path) {
    for (int i = 0; i < count; i++) if (!strcmp(apps[i].path, path)) {
        apps[i].seen = true;
        return &apps[i];
    }
    if (count >= MAX_APPS) return NULL;
    app_t *a = &apps[count++];
    *a = (app_t){.seen = true};
    snprintf(a->stem, sizeof a->stem, "%s", stem);
    snprintf(a->path, sizeof a->path, "%s", path);
    alias(a, stem);
    return a;
}
static void discover(void) {
    time_t now = time(NULL);
    if (last_scan == now && count) return;
    last_scan = now;
    for (int i = 0; i < count; i++) apps[i].seen = false;
    static const struct { const char *label, *id; } builtin[] = {
        {"Terminal","fifi-terminal"}, {"Files","fifi-filebrowser"},
        {"Settings","fifi-settings"}, {"Image Viewer","fifi-imageviewer"},
        {"App Store","fifi-appstore"}, {"AI Chat","fifi-aichat"},
        {"Text Editor","fifi-editor"}, {"Calculator","fifi-calc"},
        {"Gamepad","fifi-gamepad"}, {"System Monitor","fifi-sysmon"},
        {"Network Monitor","fifi-netmon"}, {"Security Center","fifi-security"},
        {"WiFi Manager","fifi-wifi"}, {"Proton Config","fifi-proton"}
    };
    for (size_t i = 0; i < sizeof builtin/sizeof builtin[0]; i++) {
        char path[256]; snprintf(path, sizeof path, FIFI_ICON_DIR "/%s.png", builtin[i].id);
        app_t *a = add(builtin[i].label, path);
        if (a) snprintf(a->launch, sizeof a->launch, "/bin/%s", builtin[i].id);
        if (a && a->aliases == 1) alias(a, builtin[i].id);
    }
    DIR *d = opendir(FIFI_APPS_DIR);
    if (d) {
        struct dirent *de;
        while ((de = readdir(d))) {
            size_t n = strlen(de->d_name);
            if (n < 4 || n-3 >= sizeof apps[0].stem || strcmp(de->d_name+n-3, ".sh") ||
                !strncmp(de->d_name, "appstore-", 9) || !strncmp(de->d_name, "fifi-", 5)) continue;
            char stem[64], path[256]; memcpy(stem, de->d_name, n-3); stem[n-3] = 0;
            snprintf(path, sizeof path, FIFI_APPS_DIR "/%s.png", stem);
            app_t *a = add(stem, path);
            if (a) snprintf(a->launch, sizeof a->launch, FIFI_APPS_DIR "/%s.sh", stem);
            if (a && a->aliases == 1) extracted_aliases(a);
        }
        closedir(d);
    }
    for (int i = 0; i < count; i++) {
        if (!apps[i].seen) {
            free(apps[i].pixels);
            apps[i] = apps[--count];
            i--;
            continue;
        }
        struct stat st;
        if (stat(apps[i].path, &st) < 0) memset(&st, 0, sizeof st);
        if (apps[i].mtime.tv_sec != st.st_mtim.tv_sec ||
            apps[i].mtime.tv_nsec != st.st_mtim.tv_nsec || apps[i].bytes != st.st_size) {
            free(apps[i].pixels); apps[i].pixels = NULL; apps[i].tried = false;
            apps[i].mtime = st.st_mtim; apps[i].bytes = st.st_size;
        }
    }
}
static bool matches(const app_t *a, const char *id) {
    if (!id[0]) return false;
    for (int j = 0; j < a->aliases; j++) if (!strcmp(a->alias[j], id)) return true;
    return false;
}
static void load(app_t *a) {
    if (a->tried) return;
    a->tried = true;
    /* Bound both compressed input and advertised dimensions before decoding a
     * user-installed icon. Cache only a thumbnail, not the full source image. */
    if (a->bytes <= 0 || a->bytes > 8*1024*1024) return;
    uint32_t width = 0, height = 0;
    uint32_t *p = fifi_load_icon_png(a->path, &width, &height);
    if (!p) return;
    if (!width || !height || width > 2048 || height > 2048) { free(p); return; }
    uint32_t w = width, h = height;
    if (w > THUMB || h > THUMB) {
        if (w >= h) { h = (uint32_t)((uint64_t)h*THUMB/w); w = THUMB; }
        else { w = (uint32_t)((uint64_t)w*THUMB/h); h = THUMB; }
        if (!w) w = 1; if (!h) h = 1;
        uint32_t *small = malloc((size_t)w*h*4);
        if (!small) { free(p); return; }
        for (uint32_t y = 0; y < h; y++) for (uint32_t x = 0; x < w; x++)
            small[y*w+x] = p[(size_t)(y*(uint64_t)height/h)*width+x*(uint64_t)width/w];
        free(p); p = small;
    }
    a->pixels = p; a->width = w; a->height = h;
}
static app_t *find_app(const char *app_id, const char *title) {
    discover();
    char id[128], short_id[128], name[128];
    canonical(app_id, id, sizeof id);
    const char *tail = app_id ? strrchr(app_id, '.') : NULL;
    canonical(tail ? tail+1 : app_id, short_id, sizeof short_id);
    canonical(title, name, sizeof name);
    /* LibreOffice changes its Wayland ID after opening a document.
     * Its desktop entry only advertises the suite's start center. Prefer
     * exact application IDs, then the suite, then the document title. */
    static const char *const modules[] = {
        "soffice", "libreofficestartcenter", "libreofficewriter", "libreofficecalc",
        "libreofficeimpress", "libreofficedraw", "libreofficemath", "libreofficebase"
    };
    const char *suite = "";
    for (size_t i = 0; i < sizeof modules / sizeof modules[0]; ++i)
        if (!strcmp(short_id, modules[i])) { suite = "libreoffice"; break; }
    const char *keys[] = {id, short_id, suite, name};
    app_t *found = NULL;
    for (size_t pass = 0; pass < sizeof keys / sizeof keys[0] && !found; pass++)
        for (int i = 0; i < count; i++)
            if (matches(&apps[i], keys[pass])) {
                found = &apps[i]; break;
            }
    return found;
}
bool fifi_app_launch_path(const char *app_id, const char *title, char *path, size_t size) {
    app_t *found = find_app(app_id, title);
    if (!path || !size) return false;
    path[0] = 0;
    if (!found || !found->launch[0] || strlen(found->launch) >= size) return false;
    memcpy(path, found->launch, strlen(found->launch) + 1);
    return true;
}
const uint32_t *fifi_app_icon(const char *app_id, const char *title, uint32_t *w, uint32_t *h) {
    app_t *found = find_app(app_id, title);
    if (!found) return NULL;
    load(found);
    if (!found->pixels) return NULL;
    *w = found->width; *h = found->height;
    return found->pixels;
}
