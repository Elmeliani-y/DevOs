#include "stdio.h"
#include "string.h"
#include "../kernel/port.h"

#define SERIAL_COM1 0x3F8

static bool serial_init_done = false;

static void serial_init(void)
{
    outb(SERIAL_COM1 + 1, 0x00); /* Disable interrupts */
    outb(SERIAL_COM1 + 3, 0x80); /* Enable DLAB */
    outb(SERIAL_COM1 + 0, 0x03); /* 38400 baud */
    outb(SERIAL_COM1 + 1, 0x00);
    outb(SERIAL_COM1 + 3, 0x03); /* 8N1 */
    outb(SERIAL_COM1 + 2, 0xC7); /* FIFO */
    outb(SERIAL_COM1 + 4, 0x0B);
    serial_init_done = true;
}

void kputchar(char c)
{
    if (!serial_init_done) serial_init();
    while (!(inb(SERIAL_COM1 + 5) & 0x20));
    outb(SERIAL_COM1, (uint8_t)c);
    if (c == '\n') kputchar('\r');
}

void kputs(const char *s)
{
    while (*s) kputchar(*s++);
}

int kprintf(const char *fmt, ...)
{
    /* va_args by hand (no stdarg.h) */
    uint32_t *arg = (uint32_t *)(&fmt + 1);
    int       n   = 0;
    char      buf[32];

    while (*fmt) {
        if (*fmt != '%') { kputchar(*fmt++); n++; continue; }
        fmt++;
        switch (*fmt) {
        case 's': {
            const char *s = *(const char **)arg++;
            if (!s) s = "(null)";
            while (*s) { kputchar(*s++); n++; }
            break;
        }
        case 'd': {
            int32_t v = *(int32_t *)arg++;
            itoa(v, buf, 10);
            kputs(buf); n += strlen(buf);
            break;
        }
        case 'u': {
            uint32_t v = *arg++;
            utoa(v, buf, 10);
            kputs(buf); n += strlen(buf);
            break;
        }
        case 'x': {
            uint32_t v = *arg++;
            kputs("0x");
            utoa(v, buf, 16);
            kputs(buf); n += strlen(buf) + 2;
            break;
        }
        case 'c': {
            char c = (char)*arg++;
            kputchar(c); n++;
            break;
        }
        case '%':
            kputchar('%'); n++;
            break;
        default:
            kputchar('%'); kputchar(*fmt); n += 2;
            break;
        }
        fmt++;
    }
    return n;
}
