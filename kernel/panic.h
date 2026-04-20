#ifndef PANIC_H
#define PANIC_H

#include "../include/types.h"

NORETURN void kernel_panic(const char *msg, const char *file, uint32_t line);

/* Convenience macro that fills in file/line automatically */
#define PANIC(msg) kernel_panic(msg, __FILE__, __LINE__)
#define ASSERT(cond) do { if (!(cond)) PANIC("Assertion failed: " #cond); } while(0)

#endif /* PANIC_H */
