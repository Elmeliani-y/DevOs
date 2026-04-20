#ifndef TYPES_H
#define TYPES_H

/* ─── Unsigned integers ─── */
typedef unsigned char      uint8_t;
typedef unsigned short     uint16_t;
typedef unsigned int       uint32_t;
typedef unsigned long long uint64_t;

/* ─── Signed integers ─── */
typedef signed char        int8_t;
typedef signed short       int16_t;
typedef signed int         int32_t;
typedef signed long long   int64_t;

/* ─── Pointer-sized types ─── */
typedef uint32_t size_t;
typedef int32_t  ssize_t;
typedef uint32_t uintptr_t;
typedef uint32_t ptrdiff_t;

/* ─── Boolean ─── */
typedef int bool;
#define true  1
#define false 0

/* ─── NULL ─── */
#ifndef NULL
#define NULL ((void*)0)
#endif

/* ─── Limits ─── */
#define UINT8_MAX   0xFF
#define UINT16_MAX  0xFFFF
#define UINT32_MAX  0xFFFFFFFF
#define INT32_MAX   0x7FFFFFFF
#define INT32_MIN   (-0x80000000)

/* ─── Utilities ─── */
#define ARRAY_SIZE(x)    (sizeof(x) / sizeof((x)[0]))
#define MIN(a, b)        ((a) < (b) ? (a) : (b))
#define MAX(a, b)        ((a) > (b) ? (a) : (b))
#define ALIGN_UP(x, a)   (((x) + (a) - 1) & ~((a) - 1))
#define ALIGN_DOWN(x, a) ((x) & ~((a) - 1))

/* ─── Compiler hints ─── */
#define PACKED       __attribute__((packed))
#define NORETURN     __attribute__((noreturn))
#define ALWAYS_INLINE __attribute__((always_inline)) inline
#define UNUSED       __attribute__((unused))

#endif /* TYPES_H */
