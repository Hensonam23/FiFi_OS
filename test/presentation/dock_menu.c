/* Exercise menu selection and the actual favorites persistence, without a GPU. */
#include <assert.h>
#include <unistd.h>
#include "../../kernel/src/gui.c"
#include "../../kernel/src/gui_taskbar.c"

static uint64_t tokens[3] = {11, 12, 13};
static int nwindows = 3, closed, toggled, saved_focus = 1;
static char launched[192];
static const char *ids[] = {"app0","app1","app2"};
static int nwl, wl_focus = -1, wl_selected = -1;
static const char *wl_ids[] = {"browser","app1","app1"};
uint64_t console_fb_width(void) { return 1920; }
uint64_t console_fb_height(void) { return 1080; }
uint32_t console_font_width(void) { return 8; }
uint32_t console_font_height(void) { return 20; }
uint64_t gui_text_width(const char *s) { return strlen(s)*8u; }
size_t gui_strlen(const char *s) { return strlen(s); }
bool gui_fullscreen_active(void) { return false; }
bool panel_is_vertical(void) { return g_theme.panel_edge == PANEL_LEFT || g_theme.panel_edge == PANEL_RIGHT; }
uint64_t panel_x(void) { return g_theme.panel_edge == PANEL_RIGHT ? 1890 : 0; }
uint64_t panel_y(void) { return g_theme.panel_edge == PANEL_TOP ? 0 : 1050; }
void full_redraw(void) {}
void gui_toast(const char *s, uint32_t c) { (void)s; (void)c; }
int ipc_window_count(void) { return nwindows; }
uint64_t ipc_window_token(int slot) { return slot >= 0 && slot < nwindows ? tokens[slot] : 0; }
bool ipc_window_info(int slot, char *title, int size, bool *focused) {
    if (slot < 0 || slot >= nwindows) return false;
    if (title && size) snprintf(title, (size_t)size, "Document %d", slot);
    if (focused) *focused = slot == saved_focus;
    return true;
}
bool ipc_window_app_id(int slot, char *id, int size) {
    snprintf(id, (size_t)size, "%s", ids[slot]); return true;
}
void ipc_window_close_token(uint64_t token) { closed = (int)token; }
void ipc_window_focus_slot(int slot) { toggled = (int)tokens[slot]; }
int wayland_toplevel_count(void) { return nwl; }
bool wayland_toplevel_info(int i, char *title,int size,bool *focused) {
    if (i < 0 || i >= nwl) return false;
    if (title && size) snprintf(title, (size_t)size, "Changing page title %d", i);
    if (focused) *focused = wl_focus == i;
    return true;
}
bool wayland_toplevel_app_id(int i, char *id,int size) {
    snprintf(id, (size_t)size, "%s", wl_ids[i]); return true;
}
uint64_t wayland_toplevel_token(int i) { return (uint64_t)(101+i); }
void wayland_toplevel_activate(int i) { wl_selected = wl_focus = i; saved_focus = -1; }
void wayland_toplevel_close_token(uint64_t token) { closed = (int)token; }
bool fifi_app_launch_path(const char *id, const char *title, char *path, size_t size) {
    (void)title;
    if (!strcmp(id,"fifi-terminal")) {
        snprintf(path,size,"/bin/fifi-terminal"); return true;
    }
    snprintf(path, size, "/fifi-data/apps/%s.sh", id); return true;
}
void gui_spawn_app(const char *path) { snprintf(launched, sizeof launched, "%s", path); }

static void open_task(int slot) {
    taskbar_refresh();
    uint64_t x,y,w,h;
    assert(taskbar_task_rect(slot,&x,&y,&w,&h));
    assert(dockctx_open_at((int32_t)(x+w/2), (int32_t)(y+h/2)));
    assert(g_dockctx_open);
}
static void select_row(int row, bool right) {
    assert(dockctx_input(g_dockctx.x+12,
        g_dockctx.y+4+(int32_t)dockctx_row_h()*row+10, !right, right));
    assert(!g_dockctx_open);
}
int main(void) {
    g_theme.panel_edge = PANEL_BOTTOM;
    g_theme.panel_align = PALIGN_START;
    g_theme.panel_size = 0;
    g_theme.panel_autohide = false;
    open_task(1);
    assert(!closed && !toggled && !g_fav_count); /* opening does nothing */
    assert(gui_topmost_z_at(0,0) == UINT32_MAX); /* prevent click-through */
    select_row(2, true);
    assert(!closed); /* even right-clicking Close does not execute it */
    open_task(1); select_row(1, false);
    assert(g_fav_count == 1 && !strcmp(g_favs[0].path,"/fifi-data/apps/app1.sh"));
    g_fav_count = 0; memset(g_favs,0,sizeof g_favs); gui_fav_load();
    assert(g_fav_count == 1 && !strcmp(g_favs[0].path,"/fifi-data/apps/app1.sh"));
    assert(!closed); /* pinning never closes the app */
    int px = (int)(favbar_start_x()+FAVBAR_BUILTINS*(fav_btn_w()+TASKBTN_GAP)+8);
    assert(taskbar_running_count() == 2 && favbar_focused(FAVBAR_BUILTINS));
    assert(!taskbar_refresh()); /* no repaint on an unchanged frame */
    taskbar_activate(1); assert(toggled == 13); /* compacted index */
    favbar_activate(FAVBAR_BUILTINS); assert(toggled == 12 && !launched[0]);
    ids[0] = "fifi-terminal"; saved_focus = -1; nwl = 3;
    assert(taskbar_refresh() && taskbar_running_count() == 2);
    assert(favbar_running(0) && !favbar_focused(0));
    favbar_activate(0); assert(toggled == 11 && !launched[0]);
    taskbar_activate(1); assert(wl_selected == 0);
    saved_focus = 1; wl_focus = -1; taskbar_refresh();
    favbar_activate(FAVBAR_BUILTINS); assert(wl_selected == 1);
    favbar_activate(FAVBAR_BUILTINS); assert(wl_selected == 2);
    favbar_activate(FAVBAR_BUILTINS); assert(toggled == 12);
    assert(dockctx_open_at(px,1060)); select_row(2,false);
    assert(closed == 103); closed = 0;
    ids[0] = "app0"; nwl = 0; saved_focus = 1; taskbar_refresh();
    assert(dockctx_open_at(px,1060)); select_row(3,false);
    assert(!strcmp(launched,"/fifi-data/apps/app1.sh"));
    assert(dockctx_open_at(px,1060)); select_row(1,false);
    assert(taskbar_running_count() == 3);
    assert(g_fav_count == 0); /* same menu unpins */
    open_task(1);
    tokens[0] = 12; tokens[1] = 13; nwindows = 2; /* earlier window closes */
    select_row(2, false);
    assert(closed == 12); /* close the selected instance, now slot zero */
    closed = 0; open_task(0); tokens[0] = 14;
    select_row(2, false); assert(!closed); /* no accidental close on reuse */
    open_task(1); dockctx_key(KEY_DOWN);
    dockctx_input(g_dockctx.pointer_x, g_dockctx.pointer_y, false, false);
    dockctx_key('\n');
    assert(toggled == 13); /* keyboard Restore/Minimize */
    open_task(0); dockctx_key(27); assert(!g_dockctx_open);
    open_task(0); assert(dockctx_input(0,0,true,false)); assert(!closed);
    assert(gui_fav_add("/fifi-data/apps/Code Editor.sh","Code Editor"));
    int x = (int)(favbar_start_x()+FAVBAR_BUILTINS*(fav_btn_w()+TASKBTN_GAP)+8);
    assert(dockctx_open_at(x,1060)); select_row(0,false);
    assert(!strcmp(launched,"/fifi-data/apps/Code Editor.sh"));
    assert(dockctx_open_at(x,1060)); select_row(1,false); assert(!g_fav_count);
    assert(!gui_fav_add("relative.sh","Bad"));
    assert(!gui_fav_add("/tmp/x\nfav=/tmp/y","Bad"));
    assert(!gui_fav_add("/tmp/x","Bad\tlabel"));
    assert(!gui_fav_add("/bin/fifi-terminal","Duplicate built-in"));
    char long_path[256]; memset(long_path,'a',sizeof long_path); long_path[0]='/'; long_path[255]=0;
    assert(!gui_fav_add(long_path,"Too long"));
    unlink(FIFI_FAV_PATH);
    assert(!symlink("/dev/null", FIFI_FAV_PATH));
    assert(gui_fav_add("/tmp/safe.sh","Safe")); gui_fav_save();
    struct stat st; assert(!lstat(FIFI_FAV_PATH,&st) && S_ISREG(st.st_mode));
    g_fav_count = 0; gui_fav_load(); assert(g_fav_count == 1);
    /* Force rename failure even when the test runs as root. */
    assert(!unlink(FIFI_FAV_PATH) && !mkdir(FIFI_FAV_PATH,0700));
    gui_fav_remove_at(0);
    assert(!gui_fav_save() && g_fav_count == 1 && !strcmp(g_favs[0].path,"/tmp/safe.sh"));
    assert(gui_fav_add("/tmp/new.sh","New"));
    assert(!gui_fav_save() && g_fav_count == 1 && !g_favs[1].active);
    assert(!rmdir(FIFI_FAV_PATH));
    assert(gui_fav_save());
    for (int edge=PANEL_BOTTOM; edge<=PANEL_RIGHT; edge++) {
        g_theme.panel_edge = edge; open_task(0);
        assert(g_dockctx.x >= 0 && g_dockctx.y >= 0);
        assert(g_dockctx.x+(int32_t)dockctx_w() <= 1920);
        assert(g_dockctx.y+(int32_t)(dockctx_rows()*dockctx_row_h()+8) <= 1080);
        dockctx_key(27);
    }
    puts("[dock-menu-test] explicit actions, stable selection, keyboard, edges and persistent pins PASS");
}
