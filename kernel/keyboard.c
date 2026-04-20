#include "keyboard.h"
#include "isr.h"
#include "port.h"
#include "../libc/string.h"

#define KBD_DATA 0x60
#define KBD_STAT 0x64

static char key_buf[KEY_BUFFER_SIZE];
static volatile uint32_t buf_head = 0;
static volatile uint32_t buf_tail = 0;
static bool shift_pressed = false;
static bool caps_lock     = false;

/* US QWERTY scancode → ASCII (unshifted) */
static const char sc_normal[128] = {
    0,  27, '1','2','3','4','5','6','7','8','9','0','-','=', 8,  9,
    'q','w','e','r','t','y','u','i','o','p','[',']','\n', 0,
    'a','s','d','f','g','h','j','k','l',';','\'','`', 0, '\\',
    'z','x','c','v','b','n','m',',','.','/', 0, '*', 0, ' ',
    0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
    0,  0,  0,  '-', 0,  0,  0, '+', 0,  0,  0,  0,  0,  0,  0,  0
};

/* US QWERTY scancode → ASCII (shifted) */
static const char sc_shift[128] = {
    0,  27, '!','@','#','$','%','^','&','*','(',')','_','+', 8,  9,
    'Q','W','E','R','T','Y','U','I','O','P','{','}','\n', 0,
    'A','S','D','F','G','H','J','K','L',':','"','~', 0, '|',
    'Z','X','C','V','B','N','M','<','>','?', 0, '*', 0, ' ',
    0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
    0,  0,  0,  '-', 0,  0,  0, '+', 0,  0,  0,  0,  0,  0,  0,  0
};

static void keyboard_callback(registers_t *regs)
{
    (void)regs;
    uint8_t sc = inb(KBD_DATA);

    /* Key released: high bit set */
    if (sc & 0x80) {
        sc &= 0x7F;
        if (sc == KEY_LSHIFT || sc == KEY_RSHIFT)
            shift_pressed = false;
        return;
    }

    /* Modifier keys */
    if (sc == KEY_LSHIFT || sc == KEY_RSHIFT) { shift_pressed = true; return; }
    if (sc == KEY_CAPS)                        { caps_lock = !caps_lock; return; }

    char c;
    bool do_shift = shift_pressed ^ caps_lock;

    if (sc < 128) {
        c = do_shift ? sc_shift[sc] : sc_normal[sc];
        if (c == 0) return;

        /* Ring-buffer insert */
        uint32_t next = (buf_head + 1) % KEY_BUFFER_SIZE;
        if (next != buf_tail) {
            key_buf[buf_head] = c;
            buf_head = next;
        }
    }
}

void keyboard_init(void)
{
    irq_install_handler(1, keyboard_callback);
}

bool keyboard_has_key(void)
{
    return buf_head != buf_tail;
}

char keyboard_getchar(void)
{
    while (!keyboard_has_key())
        __asm__ volatile ("hlt");

    char c = key_buf[buf_tail];
    buf_tail = (buf_tail + 1) % KEY_BUFFER_SIZE;
    return c;
}

uint8_t keyboard_get_scancode(void)
{
    return inb(KBD_DATA);
}
