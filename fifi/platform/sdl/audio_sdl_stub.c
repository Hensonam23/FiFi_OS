/* HDA stubs for SDL build — audio runs on the host, no ALSA ioctls needed. */
#include <stdbool.h>
#include "hda.h"

static int s_vol = 50;

bool hda_init(void)              { return false; }
bool hda_is_ready(void)          { return false; }
int  hda_get_volume(void)        { return s_vol; }
static bool s_muted;
static int s_unmuted_volume = 50;
void hda_set_volume(int v)       { s_muted = false; s_vol = v < 0 ? 0 : v > 100 ? 100 : v; }
void hda_play_tone(int f, int d) { (void)f; (void)d; }
void hda_stop(void)              { }
void hda_poll(void)              { }

bool hda_is_muted(void) { return s_muted; }

bool hda_toggle_mute(void) {
    if (s_muted) { hda_set_volume(s_unmuted_volume); return false; }
    s_unmuted_volume = hda_get_volume();
    hda_set_volume(0);
    s_muted = true;
    return true;
}
