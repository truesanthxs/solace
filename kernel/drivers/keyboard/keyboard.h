#ifndef SOLACE_KEYBOARD_H
#define SOLACE_KEYBOARD_H

#include "types.h"

#define KEYBOARD_MOD_SHIFT 0x01u
#define KEYBOARD_MOD_CAPS  0x02u
#define KEYBOARD_MOD_CTRL  0x04u
#define KEYBOARD_MOD_ALT   0x08u

int keyboard_init(void);
void keyboard_poll(void);
int keyboard_has_input(void);
int keyboard_getchar(void); /* Returns a character, or -1 when empty. */
uint8_t keyboard_get_modifiers(void);
uint32_t keyboard_dropped_scan_codes(void);
uint32_t keyboard_dropped_characters(void);

#ifdef SOLACE_KEYBOARD_TEST
int keyboard_self_test(void);
#endif

#endif
