#include "../include/types.h"
#include "gdt.h"
#include "idt.h"
#include "isr.h"
#include "pmm.h"
#include "heap.h"
#include "timer.h"
#include "keyboard.h"
#include "mouse.h"
#include "../libc/stdio.h"
#include "../drivers/fb.h"
#include "../gui/desktop.h"
#include "../net/net.h"

/* The magic number passed by a Multiboot-compliant bootloader */
#define MULTIBOOT_BOOTLOADER_MAGIC  0x2BADB002

void kernel_main(uint32_t magic, multiboot_info_t *mbi)
{
    /* Clear interrupts */
    __asm__ volatile ("cli");

    /* Initialize core architecture */
    gdt_init();
    idt_init();
    isr_init();

    /* Setup memory management */
    pmm_init(mbi);
    heap_init();

    /* Initialize hardware drivers */
    timer_init(100);    /* 100 Hz timer */
    keyboard_init();
    mouse_init();

    /* Enable interrupts now that vector tables and drivers are ready */
    __asm__ volatile ("sti");

    /* Initialise network stack (RTL8139 + DHCP) */
    net_init();

    kprintf("==========================================\n");
    kprintf("  DevOS Booting...\n");
    kprintf("==========================================\n");

    if (magic != MULTIBOOT_BOOTLOADER_MAGIC) {
        kprintf("PANIC: Invalid multiboot magic number: 0x%x\n", magic);
        for (;;) { __asm__ volatile ("hlt"); }
    }

    if (!(mbi->flags & (1 << 12))) {
        kprintf("PANIC: GRUB did not provide a framebuffer!\n");
        kprintf("Make sure 'set gfxpayload=keep' or the multi-boot video request is correct.\n");
        for (;;) { __asm__ volatile ("hlt"); }
    }

    /* GUI subsystem */
    fb_init(mbi);
    desktop_init();

    /* Open the terminal and browser by default on boot */
    extern void *terminal_open(int32_t x, int32_t y);
    extern void *browser_open(int32_t x, int32_t y);
    terminal_open(80, 120);
    browser_open(320, 80);

    /* Run the desktop event loop infinitely */
    desktop_run();

    /* We should never reach here */
    for (;;) {
        __asm__ volatile ("hlt");
    }
}
