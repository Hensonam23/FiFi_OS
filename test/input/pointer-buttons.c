#include <assert.h>
#include <poll.h>
#include "../../fifi/platform/linux/input.c"
int main(void) {
    g_fb_w = 2560; g_fb_h = 1600; mouse_init();
    int fd;
    assert(input_get_control_fds(&fd,1) == 1);
    struct pollfd ready = {.fd=fd,.events=POLLIN};
    assert(poll(&ready,1,0) == 0);
    int32_t x, y; bool left, right;
    /* All four transitions arrive before the slow application loop polls. */
    mouse_push_rel(0, 0, true, false);
    mouse_push_rel(0, 0, false, false);
    mouse_push_rel(10, 20, true, false);
    mouse_push_rel(0, 0, false, false);
    mouse_get_state(&x, &y, &left, &right);
    assert(!left && !right && g_button_used == 4);
    assert(poll(&ready,1,0) == 1); /* Wake the event loop without polling motion. */
    assert(input_take_pointer_button(&x,&y,&left,&right) && left && x == 1280 && y == 800);
    assert(input_take_pointer_button(&x,&y,&left,&right) && !left);
    assert(poll(&ready,1,0) == 1); /* Remaining edges keep it awake. */
    assert(input_take_pointer_button(&x,&y,&left,&right) && left && x == 1290 && y == 820);
    assert(input_take_pointer_button(&x,&y,&left,&right) && !left);
    assert(!input_take_pointer_button(&x,&y,&left,&right));
    assert(poll(&ready,1,0) == 0);
    mouse_push_rel(0,0,false,true);
    mouse_push_rel(0,0,false,false);
    assert(input_take_pointer_button(&x,&y,&left,&right) && right);
    assert(input_take_pointer_button(&x,&y,&left,&right) && !right);
    for (int i=0;i<100;i++) mouse_push_rel(0,0,(i%2)==0,false);
    while(input_take_pointer_button(&x,&y,&left,&right)) {}
    assert(!left && !right); /* overflow cannot leave an application held */
    assert(poll(&ready,1,0) == 0);
    close(fd);
    input_scroll_event(LIBINPUT_EVENT_POINTER_AXIS, 15);
    assert(!mouse_scroll_pending()); /* legacy copy is ignored */
    for (int i = 0; i < 3; i++) input_scroll_event(LIBINPUT_EVENT_POINTER_SCROLL_WHEEL, 30);
    assert(!mouse_scroll_pending());
    input_scroll_event(LIBINPUT_EVENT_POINTER_SCROLL_WHEEL, 30);
    assert(mouse_consume_scroll() == -1);
    input_scroll_event(LIBINPUT_EVENT_POINTER_SCROLL_WHEEL, -240);
    assert(mouse_consume_scroll() == 2);
    input_scroll_event(LIBINPUT_EVENT_POINTER_SCROLL_FINGER, -5);
    input_scroll_event(LIBINPUT_EVENT_POINTER_SCROLL_CONTINUOUS, -3);
    input_scroll_event(LIBINPUT_EVENT_POINTER_SCROLL_FINGER, 0);
    assert(mouse_consume_scroll() == 2 && !mouse_scroll_pending());
    puts("[input-test] scroll events avoid duplicates and retain wheel fractions and notches");
    puts("[input-test] short left/right clicks retain ordered press/release and release on overflow");
}
