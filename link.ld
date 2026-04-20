/* =========================================================
 *  DevOS Linker Script  –  i686 bare-metal
 * ========================================================= */

ENTRY(_start)

SECTIONS
{
    /* Kernel is loaded at 1 MB by GRUB */
    . = 1M;

    /* ── Multiboot header + code ── */
    .text ALIGN(4K) :
    {
        *(.multiboot)       /* Multiboot header MUST be first */
        *(.text)
    }

    /* ── Read-only data ── */
    .rodata ALIGN(4K) :
    {
        *(.rodata)
        *(.rodata.*)
    }

    /* ── Initialised data ── */
    .data ALIGN(4K) :
    {
        *(.data)
    }

    /* ── Uninitialised data (zero-filled by boot stub) ── */
    .bss ALIGN(4K) :
    {
        *(COMMON)
        *(.bss)
    }

    /* ── Debug / metadata (discarded in release) ── */
    /DISCARD/ :
    {
        *(.comment)
        *(.note*)
    }
}
