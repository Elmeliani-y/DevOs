#include "gdt.h"

/* ── GDT entry (8 bytes) ── */
typedef struct {
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t  base_mid;
    uint8_t  access;
    uint8_t  gran;        /* granularity + upper 4 bits of limit */
    uint8_t  base_high;
} __attribute__((packed)) gdt_entry_t;

/* ── GDT pointer (passed to lgdt) ── */
typedef struct {
    uint16_t limit;
    uint32_t base;
} __attribute__((packed)) gdt_ptr_t;

static gdt_entry_t gdt[5];
static gdt_ptr_t   gdt_ptr;

/* Declared in gdt_flush.asm */
extern void gdt_flush(uint32_t);

static void gdt_set_gate(int num, uint32_t base, uint32_t limit,
                          uint8_t access, uint8_t gran)
{
    gdt[num].base_low  = (base & 0xFFFF);
    gdt[num].base_mid  = (base >> 16) & 0xFF;
    gdt[num].base_high = (base >> 24) & 0xFF;

    gdt[num].limit_low = (limit & 0xFFFF);
    gdt[num].gran      = ((limit >> 16) & 0x0F) | (gran & 0xF0);

    gdt[num].access    = access;
}

void gdt_init(void)
{
    gdt_ptr.limit = (sizeof(gdt_entry_t) * 5) - 1;
    gdt_ptr.base  = (uint32_t)&gdt;

    /* 0: Null descriptor */
    gdt_set_gate(0, 0, 0, 0, 0);
    /* 1: Kernel code  (0x08) – ring 0, execute/read */
    gdt_set_gate(1, 0, 0xFFFFFFFF, 0x9A, 0xCF);
    /* 2: Kernel data  (0x10) – ring 0, read/write */
    gdt_set_gate(2, 0, 0xFFFFFFFF, 0x92, 0xCF);
    /* 3: User code    (0x18) – ring 3, execute/read */
    gdt_set_gate(3, 0, 0xFFFFFFFF, 0xFA, 0xCF);
    /* 4: User data    (0x20) – ring 3, read/write */
    gdt_set_gate(4, 0, 0xFFFFFFFF, 0xF2, 0xCF);

    gdt_flush((uint32_t)&gdt_ptr);
}
