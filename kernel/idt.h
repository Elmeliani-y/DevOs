#ifndef IDT_H
#define IDT_H

#include "../include/types.h"

/* Maximum number of IDT entries */
#define IDT_ENTRIES 256

/* IRQ base offset into IDT (after CPUs 32 exceptions) */
#define IRQ_BASE    32

typedef void (*isr_handler_t)(void);

void idt_init(void);
void idt_set_gate(uint8_t num, uint32_t base, uint16_t sel, uint8_t flags);

#endif /* IDT_H */
