#include <assert.h>
#include "../../kernel/src/gui.c"
static int queued;
static int reads;
bool mouse_consume_click(int32_t *x, int32_t *y) {
    reads++;
    if (!queued) return false;
    *x = queued; *y = 100;
    queued--;
    return true;
}
int main(void) {
    /* A live button can become pressed before its deferred queue entry. */
    assert(!gui_begin_tick_click());
    queued = 1; assert(gui_begin_tick_click());
    int32_t x, y;
    assert(gui_consume_tick_click(&x, &y) && x == 1 && y == 100);
    assert(!gui_begin_tick_click()); /* no duplicate live-state press */
    queued = 2;
    assert(gui_begin_tick_click());
    int before = reads;
    assert(gui_consume_tick_click(&x, &y) && x == 2);
    assert(!gui_consume_tick_click(&x, &y));
    assert(reads == before && queued == 1); /* handlers cannot eat next click */
    assert(gui_begin_tick_click());
    assert(gui_consume_tick_click(&x, &y) && x == 1);
    assert(!gui_begin_tick_click());
    puts("[input-test] GUI dispatches deferred presses once and preserves rapid clicks");
}
