#include <assert.h>
#define ioctl mute_test_ioctl
#include "../../fifi/platform/linux/audio.c"
#undef ioctl
static long mixer_volume = 79, mixer_switch[2] = {1, 0};
int mute_test_ioctl(int fd, unsigned long request, ...) {
    assert(fd == 42);
    va_list ap; va_start(ap, request);
    struct snd_ctl_elem_value *v = va_arg(ap, struct snd_ctl_elem_value *);
    va_end(ap);
    assert(request == SNDRV_CTL_IOCTL_ELEM_READ || request == SNDRV_CTL_IOCTL_ELEM_WRITE);
    assert(v->id.numid == 1 || v->id.numid == 2);
    if (request == SNDRV_CTL_IOCTL_ELEM_READ) {
        v->value.integer.value[0] = v->id.numid == 1 ? mixer_volume : mixer_switch[0];
        if (v->id.numid == 2) v->value.integer.value[1] = mixer_switch[1];
    } else if (v->id.numid == 1) mixer_volume = v->value.integer.value[0];
    else { mixer_switch[0] = v->value.integer.value[0]; mixer_switch[1] = v->value.integer.value[1]; }
    return 0;
}
int main(void) {
    g_ctl_fd = 42; g_ready = true; g_vol_id.numid = 1;
    g_vol_min = 0; g_vol_max = 100; g_vol_count = 1; g_vol = 79;
    g_mute_switch_count = 1;
    g_mute_switches[0].id.numid = 2; g_mute_switches[0].count = 2;
    assert(hda_toggle_mute());
    assert(hda_is_muted());
    assert(mixer_volume == 0 && mixer_switch[0] == 0 && mixer_switch[1] == 0);
    hda_refresh_volume(); assert(hda_get_volume() == 0);
    assert(!hda_toggle_mute());
    assert(!hda_is_muted());
    assert(hda_get_volume() == 79 && mixer_volume == 79);
    assert(mixer_switch[0] == 1 && mixer_switch[1] == 0);
    assert(hda_toggle_mute());
    hda_set_volume(84); /* Adjusting volume restores the prior speaker switches. */
    assert(!hda_is_muted() && mixer_volume == 84 && mixer_switch[0] == 1 && mixer_switch[1] == 0);
    g_mute_switch_count = 0;
    assert(hda_toggle_mute() && mixer_volume == 0);
    assert(!hda_toggle_mute() && mixer_volume == 84);
    g_mute_switch_count = 1;
    assert(hda_toggle_mute());
    mixer_volume = 42; /* The separate Settings process changes ALSA directly. */
    hda_refresh_volume();
    assert(!g_muted && hda_get_volume() == 42 && mixer_switch[0] == 1);
    g_vol_max = 87; mixer_volume = 53;
    hda_refresh_volume();
    assert(hda_toggle_mute() && mixer_volume == 0);
    assert(!hda_toggle_mute() && mixer_volume == 53); /* Restore raw gain exactly. */
    puts("[audio-test] hardware mute, prior channel states, exact volume restore and switchless fallback PASS");
}
