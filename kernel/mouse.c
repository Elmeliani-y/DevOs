#include "mouse.h"
#include "isr.h"
#include "port.h"

#define MOUSE_DATA 0x60
#define MOUSE_CMD  0x64

static mouse_state_t state;
static int32_t screen_w = 1024;
static int32_t screen_h = 768;

/* Mouse packet buffer */
static uint8_t  mouse_cycle = 0;
static uint8_t  mouse_byte[3];

static void mouse_wait_input(void)
{
    uint32_t t = 100000;
    while (t--) {
        if (!(inb(MOUSE_CMD) & 0x02)) return;
    }
}
static void mouse_wait_output(void)
{
    uint32_t t = 100000;
    while (t--) {
        if (inb(MOUSE_CMD) & 0x01) return;
    }
}
static void mouse_write(uint8_t val)
{
    mouse_wait_input();
    outb(MOUSE_CMD, 0xD4);
    mouse_wait_input();
    outb(MOUSE_DATA, val);
}
static uint8_t mouse_read(void)
{
    mouse_wait_output();
    return inb(MOUSE_DATA);
}

static void mouse_callback(registers_t *regs)
{
    (void)regs;
    uint8_t b = inb(MOUSE_DATA);

    switch (mouse_cycle) {
    case 0:
        mouse_byte[0] = b;
        if (b & 0x08) mouse_cycle = 1;  /* bit 3 always set in first byte */
        break;
    case 1:
        mouse_byte[1] = b;
        mouse_cycle   = 2;
        break;
    case 2:
        mouse_byte[2] = b;
        mouse_cycle   = 0;

        /* Decode packet */
        state.left   = (mouse_byte[0] & 0x01) != 0;
        state.right  = (mouse_byte[0] & 0x02) != 0;
        state.middle = (mouse_byte[0] & 0x04) != 0;

        state.dx = (int32_t)(int8_t)mouse_byte[1];
        state.dy = -(int32_t)(int8_t)mouse_byte[2];  /* Y is inverted */

        state.x += state.dx;
        state.y += state.dy;

        /* Clamp to screen */
        if (state.x < 0)          state.x = 0;
        if (state.y < 0)          state.y = 0;
        if (state.x >= screen_w)  state.x = screen_w - 1;
        if (state.y >= screen_h)  state.y = screen_h - 1;
        break;
    }
}

void mouse_init(void)
{
    /* Enable auxiliary device */
    mouse_wait_input();
    outb(MOUSE_CMD, 0xA8);

    /* Enable interrupts */
    mouse_wait_input();
    outb(MOUSE_CMD, 0x20);
    mouse_wait_output();
    uint8_t status = inb(MOUSE_DATA) | 2;
    mouse_wait_input();
    outb(MOUSE_CMD, 0x60);
    mouse_wait_input();
    outb(MOUSE_DATA, status);

    /* Use default settings */
    mouse_write(0xF6);
    mouse_read();

    /* Enable sending */
    mouse_write(0xF4);
    mouse_read();

    /* Start centre-screen */
    state.x = screen_w / 2;
    state.y = screen_h / 2;

    irq_install_handler(12, mouse_callback);
}

mouse_state_t mouse_get_state(void)
{
    return state;
}

void mouse_set_bounds(int32_t w, int32_t h)
{
    screen_w = w;
    screen_h = h;
}
