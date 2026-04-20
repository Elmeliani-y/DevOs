#ifndef PORT_H
#define PORT_H

#include "../include/types.h"

/* ── Read 1 byte from an I/O port ── */
static ALWAYS_INLINE uint8_t inb(uint16_t port)
{
    uint8_t val;
    __asm__ volatile ("inb %1, %0" : "=a"(val) : "Nd"(port));
    return val;
}

/* ── Read 2 bytes from an I/O port ── */
static ALWAYS_INLINE uint16_t inw(uint16_t port)
{
    uint16_t val;
    __asm__ volatile ("inw %1, %0" : "=a"(val) : "Nd"(port));
    return val;
}

/* ── Write 1 byte to an I/O port ── */
static ALWAYS_INLINE void outb(uint16_t port, uint8_t val)
{
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

/* ── Write 2 bytes to an I/O port ── */
static ALWAYS_INLINE void outw(uint16_t port, uint16_t val)
{
    __asm__ volatile ("outw %0, %1" : : "a"(val), "Nd"(port));
}

/* ── Read 4 bytes from an I/O port ── */
static ALWAYS_INLINE uint32_t inl(uint16_t port)
{
    uint32_t val;
    __asm__ volatile ("inl %1, %0" : "=a"(val) : "Nd"(port));
    return val;
}

/* ── Write 4 bytes to an I/O port ── */
static ALWAYS_INLINE void outl(uint16_t port, uint32_t val)
{
    __asm__ volatile ("outl %0, %1" : : "a"(val), "Nd"(port));
}

/* ── Small I/O delay (give slow ISA devices time to respond) ── */
static ALWAYS_INLINE void io_wait(void)
{
    outb(0x80, 0x00);   /* POST port – always write-only, safe */
}

#endif /* PORT_H */
