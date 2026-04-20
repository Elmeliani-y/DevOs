#include "heap.h"
#include "../libc/string.h"

/* ── Block header ── */
typedef struct block_header {
    size_t               size;      /* usable bytes (excl. header) */
    bool                 free;
    struct block_header *next;
    struct block_header *prev;
    uint32_t             magic;     /* 0xDEADBEEF sanity check */
} block_header_t;

#define HEAP_MAGIC   0xDEADBEEF
#define HEADER_SIZE  sizeof(block_header_t)
#define MIN_SPLIT    (HEADER_SIZE + 16)

static block_header_t *heap_start = NULL;
static uint8_t        *heap_ptr   = NULL;
static uint8_t        *heap_end   = NULL;

void heap_init(void)
{
    heap_start = (block_header_t *)HEAP_START;
    heap_ptr   = (uint8_t *)HEAP_START;
    heap_end   = (uint8_t *)HEAP_MAX;

    /* Create one giant free block covering the whole region */
    heap_start->size  = (size_t)(HEAP_MAX - HEAP_START - HEADER_SIZE);
    heap_start->free  = true;
    heap_start->next  = NULL;
    heap_start->prev  = NULL;
    heap_start->magic = HEAP_MAGIC;
}

void *kmalloc(size_t size)
{
    if (size == 0) return NULL;

    /* Align to 8 bytes */
    size = ALIGN_UP(size, 8);

    block_header_t *cur = heap_start;
    while (cur) {
        if (cur->magic != HEAP_MAGIC) return NULL;  /* heap corrupt */
        if (cur->free && cur->size >= size) {
            /* Split if there's enough space left over */
            if (cur->size >= size + MIN_SPLIT) {
                block_header_t *new_block =
                    (block_header_t *)((uint8_t *)cur + HEADER_SIZE + size);
                new_block->size  = cur->size - size - HEADER_SIZE;
                new_block->free  = true;
                new_block->next  = cur->next;
                new_block->prev  = cur;
                new_block->magic = HEAP_MAGIC;
                if (cur->next) cur->next->prev = new_block;
                cur->next = new_block;
                cur->size = size;
            }
            cur->free = false;
            return (void *)((uint8_t *)cur + HEADER_SIZE);
        }
        cur = cur->next;
    }
    return NULL;  /* out of memory */
}

void *kcalloc(size_t count, size_t size)
{
    void *ptr = kmalloc(count * size);
    if (ptr) memset(ptr, 0, count * size);
    return ptr;
}

void kfree(void *ptr)
{
    if (!ptr) return;
    block_header_t *hdr = (block_header_t *)((uint8_t *)ptr - HEADER_SIZE);
    if (hdr->magic != HEAP_MAGIC) return;
    hdr->free = true;

    /* Coalesce with next */
    if (hdr->next && hdr->next->free) {
        hdr->size += HEADER_SIZE + hdr->next->size;
        hdr->next  = hdr->next->next;
        if (hdr->next) hdr->next->prev = hdr;
    }
    /* Coalesce with prev */
    if (hdr->prev && hdr->prev->free) {
        hdr->prev->size += HEADER_SIZE + hdr->size;
        hdr->prev->next  = hdr->next;
        if (hdr->next) hdr->next->prev = hdr->prev;
    }
}

void *krealloc(void *ptr, size_t new_size)
{
    if (!ptr) return kmalloc(new_size);
    block_header_t *hdr = (block_header_t *)((uint8_t *)ptr - HEADER_SIZE);
    if (new_size <= hdr->size) return ptr;
    void *new_ptr = kmalloc(new_size);
    if (new_ptr) {
        memcpy(new_ptr, ptr, hdr->size);
        kfree(ptr);
    }
    return new_ptr;
}
