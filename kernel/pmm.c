#include "pmm.h"
#include "../libc/string.h"
#include "../libc/stdio.h"

/* ── 1-bit per 4 KB page bitmap ── */
#define BITMAP_SIZE (1024 * 1024 / 8)   /* covers 4 GB */

static uint8_t  bitmap[BITMAP_SIZE];
static uint32_t total_blocks = 0;
static uint32_t free_blocks  = 0;

static void bitmap_set(uint32_t bit)   { bitmap[bit / 8] |=  (1 << (bit % 8)); }
static void bitmap_clear(uint32_t bit) { bitmap[bit / 8] &= ~(1 << (bit % 8)); }
static bool bitmap_test(uint32_t bit)  { return (bitmap[bit / 8] >> (bit % 8)) & 1; }

static int32_t bitmap_first_free(void)
{
    for (uint32_t i = 0; i < total_blocks / 8; i++) {
        if (bitmap[i] == 0xFF) continue;
        for (uint8_t j = 0; j < 8; j++) {
            if (!((bitmap[i] >> j) & 1))
                return (int32_t)(i * 8 + j);
        }
    }
    return -1;
}

void pmm_init(multiboot_info_t *mbi)
{
    /* Mark everything as used first */
    memset(bitmap, 0xFF, sizeof(bitmap));

    /* Walk the multiboot memory map */
    if (!(mbi->flags & (1 << 6))) {
        kprintf("PMM: no memory map from GRUB!\n");
        return;
    }

    uint32_t mmap_addr = mbi->mmap_addr;
    uint32_t mmap_end  = mbi->mmap_addr + mbi->mmap_length;

    while (mmap_addr < mmap_end) {
        mmap_entry_t *entry = (mmap_entry_t *)mmap_addr;

        if (entry->type == 1) {
            /* Available RAM – mark free */
            uint64_t base   = entry->base;
            uint64_t length = entry->length;

            /* Skip first MB (reserved for BIOS / kernel) */
            if (base < 0x100000) {
                if (base + length <= 0x100000) goto next;
                length -= (0x100000 - base);
                base    = 0x100000;
            }

            uint32_t block_start = (uint32_t)(base   / PAGE_SIZE);
            uint32_t block_count = (uint32_t)(length / PAGE_SIZE);

            for (uint32_t b = 0; b < block_count; b++) {
                bitmap_clear(block_start + b);
                free_blocks++;
                total_blocks++;
            }
        }
next:
        mmap_addr += entry->size + sizeof(entry->size);
    }

    kprintf("PMM: %u MB free (%u pages)\n",
            (free_blocks * PAGE_SIZE) / (1024 * 1024), free_blocks);
}

void *pmm_alloc_block(void)
{
    if (free_blocks == 0) return NULL;
    int32_t bit = bitmap_first_free();
    if (bit < 0) return NULL;
    bitmap_set((uint32_t)bit);
    free_blocks--;
    return (void *)((uint32_t)bit * PAGE_SIZE);
}

void pmm_free_block(void *ptr)
{
    uint32_t bit = (uint32_t)ptr / PAGE_SIZE;
    bitmap_clear(bit);
    free_blocks++;
}

uint32_t pmm_get_free_blocks(void)  { return free_blocks; }
uint32_t pmm_get_total_blocks(void) { return total_blocks; }
