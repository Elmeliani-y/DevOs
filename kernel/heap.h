#ifndef HEAP_H
#define HEAP_H

#include "../include/types.h"

/* Kernel heap starts at 3 MB and can grow to 8 MB */
#define HEAP_START 0x00300000
#define HEAP_MAX   0x00800000

void  heap_init(void);
void *kmalloc(size_t size);
void *kcalloc(size_t count, size_t size);
void *krealloc(void *ptr, size_t new_size);
void  kfree(void *ptr);

#endif /* HEAP_H */
