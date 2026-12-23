#include <assert.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
static unsigned char *wire;
static size_t wire_size, wire_pos, pause_at;
static int interrupted;
static ssize_t chunk_read(int fd, void *data, size_t length) {
    (void)fd;
    if (interrupted) { interrupted = 0; errno = EINTR; return -1; }
    if (wire_pos == wire_size || wire_pos == pause_at) {
        errno = EAGAIN; return -1;
    }
    if (length > 4093) length = 4093; /* short, unaligned socket chunks */
    if (length > wire_size - wire_pos) length = wire_size - wire_pos;
    if (wire_pos < pause_at && length > pause_at - wire_pos)
        length = pause_at - wire_pos;
    memcpy(data, wire + wire_pos, length);
    wire_pos += length;
    return (ssize_t)length;
}
#define read chunk_read
#include "../../fifi/platform/linux/ipc.c"
#undef read
uint64_t console_fb_width(void) { return 2560; }
uint64_t console_fb_height(void) { return 1600; }
uint64_t desk_top(void) { return 0; }
uint64_t desk_bot(void) { return 1600; }
uint64_t desk_left(void) { return 0; }
uint64_t desk_availw(void) { return 2560; }
uint32_t gui_next_z(void) { return 1; }
void gui_spawn_app_with_arg(const char *path, const char *arg) { (void)path; (void)arg; }
void gui_open_in_viewer(const char *path) { (void)path; }
void gui_set_wallpaper_image(const char *path) { (void)path; }
void gui_add_desktop_icon(const char *path, const char *label) { (void)path; (void)label; }
void system_profile_set(int profile) { (void)profile; }
int main(void) {
    const uint32_t width = 1024, height = 1024;
    const size_t frame = 24u + width * height * 4u;
    wire = calloc(5, frame); assert(wire);
    for (int i = 0; i < 5; i++) {
        uint32_t header[] = {IPC_APP_FRAME, (uint32_t)frame - 8u, 0, 0, width, height};
        memcpy(wire + i * frame, header, sizeof header);
        memset(wire + i * frame + 24, 0x42 + i, frame - 24);
    }
    ipc_client_t client = {.active = true, .fd = 123};
    wire_size = frame; pause_at = 5; interrupted = 1;
    ipc_read_client(&client);
    assert(client.active && client.hdr_got == 5); /* interrupted/partial header */
    pause_at = (size_t)-1;
    ipc_read_client(&client);
    assert(wire_pos == frame && client.hdr_got == 0);
    assert(client.frame_w == width && client.frame_h == height);
    assert(client.frame_buf[0] == 0x42424242u);
    assert(client.frame_buf[width * height - 1] == 0x42424242u);

    wire_pos = 0; wire_size = 5 * frame;
    ipc_read_client(&client);
    assert(wire_pos == 16u * 1024u * 1024u); /* yield with a busy producer */
    assert(client.active && client.pld_got > 0 && client.pld_got < client.pld_len);
    ipc_read_client(&client);
    assert(wire_pos == wire_size && client.hdr_got == 0);
    assert(client.frame_buf[width * height - 1] == 0x46464646u);
    free(client.frame_buf); free(wire);
    puts("[ipc-test] large frames drain short reads, retain framing and yield to input");
}
