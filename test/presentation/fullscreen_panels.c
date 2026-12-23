#include <assert.h>
#include "../../kernel/src/gui_text_util.c"
window_t g_wins[MAX_WINS];
static bool fullscreen;
static uint32_t ipc_z;
bool wayland_fullscreen_visible(void) { return fullscreen; }
uint32_t gui_wl_z(void) { return 10; }
uint32_t ipc_topmost_z(void) { return ipc_z; }
int main(void) {
    assert(!gui_fullscreen_active());
    fullscreen = true; assert(gui_fullscreen_active());
    ipc_z = 11; assert(!gui_fullscreen_active());
    ipc_z = 9; assert(gui_fullscreen_active());
    g_wins[0].active = true; g_wins[0].state = WIN_NORMAL;
    g_wins[0].raise_z = 11; assert(!gui_fullscreen_active());
    g_wins[0].state = WIN_HIDDEN; assert(gui_fullscreen_active());
    g_wins[0].state = WIN_NORMAL; g_wins[0].anim_phase = ANIM_CLOSE;
    assert(gui_fullscreen_active());
    g_wins[0].anim_phase = ANIM_NONE; g_wins[0].raise_z = 9;
    assert(gui_fullscreen_active());
    fullscreen = false; assert(!gui_fullscreen_active());
    puts("[fullscreen-test] panels follow fullscreen stacking, minimize, close and focus");
}
