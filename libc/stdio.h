#ifndef STDIO_H
#define STDIO_H

#include "../include/types.h"

/* Kernel serial/debug output (COM1) */
void kputchar(char c);
void kputs(const char *s);
int  kprintf(const char *fmt, ...);    /* very limited: %s %d %u %x %c %% */

#endif /* STDIO_H */
