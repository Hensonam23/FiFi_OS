#ifndef FIFI_KEYBOARD_H
#define FIFI_KEYBOARD_H

#include <stdint.h>
#include <stdbool.h>

// Special keys returned by keyboard_try_getchar() (0x80..)
#define KEY_LEFT    0x80
#define KEY_RIGHT   0x81
#define KEY_UP      0x82
#define KEY_DOWN    0x83
#define KEY_DELETE  0x84
#define KEY_HOME    0x85
#define KEY_END     0x86
#define KEY_PGUP    0x87
#define KEY_PGDN    0x88
#define KEY_ALTTAB  0x89
#define KEY_F1      0x8A
#define KEY_F2      0x8B
#define KEY_F3      0x8C
#define KEY_F4      0x8D
#define KEY_F5      0x8E
#define KEY_F6      0x8F
#define KEY_F7      0x90
#define KEY_F8      0x91
#define KEY_F9      0x92
#define KEY_F10     0x93
#define KEY_F11     0x94
#define KEY_F12     0x95
#define KEY_SUPER_LEFT  0x98   /* Super+Left  = snap window left half  */
#define KEY_SUPER_RIGHT 0x99   /* Super+Right = snap window right half */
#define KEY_SUPER_UP    0x9A   /* Super+Up    = maximize window        */
#define KEY_SUPER_DOWN  0x9B   /* Super+Down  = restore window         */
#define KEY_SUPER_D     0x9D   /* Super+D     = show/hide desktop      */
#define KEY_SUPER   0x9E   /* bare Super/Win tap (no combo) — opens the launcher */
#define KEY_AUDIO_MUTE  0xA0   /* dedicated system speaker mute */
#define KEY_SUPER_HELP  0x9F   /* Super+/ — keyboard shortcuts overlay */

// IRQ handler calls this with raw Set 1 scancodes
void keyboard_on_scancode(uint8_t sc);

// Shell polls this; returns -1 if no key.
// Otherwise returns 0..255 (ASCII, control codes, or KEY_* values)
int keyboard_try_getchar(void);


// Debug: number of scancodes received (IRQ1)
uint64_t keyboard_irq_count(void);

// Direct inject: push a single ASCII/KEY_* byte into the ring buffer.
// Used by USB HID keyboard driver to bypass PS/2 scancode translation.
void keyboard_push_char(uint8_t c);

// Initialize 8042 PS/2 controller (enable keyboard interface + IRQ).
// Call once after PIC is set up. Safe on systems without a real 8042.
void keyboard_ps2_init(void);

// Poll PS/2 port directly — fallback when IRQ1 isn't delivering.
// Call from pit_on_tick() at 100Hz. Safe alongside IRQ1 handler.
void keyboard_ps2_poll(void);

// Fire key-repeat events for any held key. Call from pit_on_tick() at 100Hz.
void keyboard_repeat_tick(void);

// Print PS/2 diagnostic summary (call after boot to see results)
void keyboard_ps2_diag(void);

/* Full i8042 init with self-test and keyboard reset */
void keyboard_ps2_full_init(void);

/* Per-scancode raw event counts (before any filtering — shows EC injection rate) */
uint32_t keyboard_sc_make(uint8_t sc);
uint32_t keyboard_sc_break(uint8_t sc);

/* Clear all held-key state and drain the buffer — call once before shell starts */
void keyboard_clear_state(void);

/* USB HID repeat helpers — called by xhci.c process_hid_report() */
void keyboard_hid_make(uint8_t kc, uint8_t ch);   /* key pressed: push + arm repeat */
void keyboard_hid_break(uint8_t kc);               /* key released: stop repeat */

/* Signal that a USB HID keyboard is active; suppresses EC PS/2 ghost injections */
void keyboard_set_hid_present(void);

/* Raw capture mode — accepts ALL bytes from i8042 including AUX */
void keyboard_set_raw_capture(int on);
uint32_t keyboard_raw_total(void);
uint32_t keyboard_raw_aux(void);
int keyboard_has_data(void);

/* GUI keyboard capture — redirect chars away from shell ring buffer */
void keyboard_set_gui_capture(bool on);
int  keyboard_gui_try_getchar(void);

/* Query current modifier key state */
bool kbd_shift_down(void);
bool kbd_ctrl_down(void);
bool kbd_alt_down(void);

#endif
void keyboard_irq_handler(void);
