#include "panic.h"
#include "../libc/stdio.h"
#include "../drivers/fb.h"
#include "../gui/font.h"

NORETURN void kernel_panic(const char *msg, const char *file, uint32_t line)
{
    /* Disable interrupts */
    __asm__ volatile ("cli");

    /* Fill screen red */
    fb_fill(RGB(0x8b, 0x00, 0x00));

    /* Print BSOD-style message */
    char buf[64];
    font_putstr(50, 50,  "*** KERNEL PANIC ***", 0xFFFFFFFF, 0);
    font_putstr(50, 90,  msg,                     0xFFFFFFFF, 0);
    font_putstr(50, 130, "File: ",                0xAAAAAAFF, 0);
    font_putstr(110, 130, file,                   0xAAAAAAFF, 0);
    font_putstr(50, 165, "System halted.",        0xCCCCCCFF, 0);
    fb_swap();

    /* Also print to serial for debugging */
    kprintf("\n\n[KERNEL PANIC] %s\n  at %s:%u\n", msg, file, line);

    /* Halt forever */
    for (;;) {
        __asm__ volatile ("hlt");
    }
}
