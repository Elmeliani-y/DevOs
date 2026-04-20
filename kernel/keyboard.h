#ifndef KEYBOARD_H
#define KEYBOARD_H

#include "../include/types.h"

#define KEY_BUFFER_SIZE 256

/* Special key codes */
#define KEY_NONE        0x00
#define KEY_ESC         0x01
#define KEY_BACKSPACE   0x0E
#define KEY_TAB         0x0F
#define KEY_ENTER       0x1C
#define KEY_LCTRL       0x1D
#define KEY_LSHIFT      0x2A
#define KEY_RSHIFT      0x36
#define KEY_LALT        0x38
#define KEY_CAPS        0x3A
#define KEY_F1          0x3B
#define KEY_F2          0x3C
#define KEY_F3          0x3D
#define KEY_F4          0x3E
#define KEY_F5          0x3F
#define KEY_F6          0x40
#define KEY_F7          0x41
#define KEY_F8          0x42
#define KEY_F9          0x43
#define KEY_F10         0x44
#define KEY_DELETE      0x53
#define KEY_UP          0x48
#define KEY_DOWN        0x50
#define KEY_LEFT        0x4B
#define KEY_RIGHT       0x4D
#define KEY_PGUP        0x49
#define KEY_PGDN        0x51
#define KEY_HOME        0x47
#define KEY_END         0x4F

void keyboard_init(void);
char keyboard_getchar(void);           /* blocking */
bool keyboard_has_key(void);          /* non-blocking poll */
uint8_t keyboard_get_scancode(void);  /* raw scancode */

#endif /* KEYBOARD_H */
