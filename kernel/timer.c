#include "timer.h"
#include "isr.h"
#include "port.h"

#define PIT_CHANNEL0  0x40
#define PIT_COMMAND   0x43
#define PIT_FREQUENCY 1193180UL

static volatile uint32_t ticks = 0;
static uint32_t hz = 0;

static void timer_callback(registers_t *regs)
{
    (void)regs;
    ticks++;
}

void timer_init(uint32_t frequency)
{
    hz = frequency;
    irq_install_handler(0, timer_callback);

    uint32_t divisor = PIT_FREQUENCY / frequency;
    outb(PIT_COMMAND, 0x36);                  /* channel 0, lo/hi, square wave */
    outb(PIT_CHANNEL0, (uint8_t)(divisor & 0xFF));
    outb(PIT_CHANNEL0, (uint8_t)(divisor >> 8));
}

uint32_t timer_get_ticks(void)
{
    return ticks;
}

void timer_sleep(uint32_t ms)
{
    uint32_t end = ticks + (ms * hz / 1000);
    while (ticks < end)
        __asm__ volatile ("hlt");
}
