#include <assert.h>
#include "../../fifi/platform/linux/input.c"
int main(void) {
    assert(!handle_mute_key(KEY_VOLUMEUP, 1));
    assert(handle_mute_key(KEY_MUTE, 1));
    assert(g_gui_used == 1 && g_gui_ring[g_gui_head] == FIFI_KEY_AUDIO_MUTE);
    assert(handle_mute_key(KEY_MUTE, 2));
    assert(handle_mute_key(KEY_MUTE, 0));
    assert(g_gui_used == 1); /* Held keys and releases never retoggle mute. */
    assert(g_kb_used == 0 && g_raw_head == g_raw_tail);
    assert(handle_mute_key(KEY_MUTE, 1));
    assert(g_gui_used == 2); /* The next independent press can unmute. */
    puts("[input-test] speaker mute is a single global toggle without app/terminal input");
}
