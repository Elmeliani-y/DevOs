; =============================================================
;  DevOS  –  Multiboot1 boot stub
;  Assembled with NASM
; =============================================================

bits 32

; ── Multiboot1 constants ──────────────────────────────────────
MBOOT_MAGIC      equ 0x1BADB002
MBOOT_ALIGN      equ 1 << 0          ; align modules on 4 KB pages
MBOOT_MEMINFO    equ 1 << 1          ; provide memory map
MBOOT_VIDEO      equ 1 << 2          ; request framebuffer
MBOOT_FLAGS      equ MBOOT_ALIGN | MBOOT_MEMINFO | MBOOT_VIDEO
MBOOT_CHECKSUM   equ -(MBOOT_MAGIC + MBOOT_FLAGS)

; ── Multiboot header  (must be in first 8 KB of image) ────────
section .multiboot
align 4
    dd MBOOT_MAGIC
    dd MBOOT_FLAGS
    dd MBOOT_CHECKSUM
    ; address fields – unused because we use ELF
    dd 0, 0, 0, 0, 0
    ; video mode request
    dd 0             ; linear (framebuffer) mode
    dd 1280          ; preferred width
    dd 800           ; preferred height
    dd 32            ; preferred bits-per-pixel

; ── Kernel stack (16 KB) ──────────────────────────────────────
section .bss
align 16
stack_bottom:
    resb 16384
stack_top:

; ── Entry point ───────────────────────────────────────────────
section .text
global _start
extern kernel_main

_start:
    ; Set up stack
    mov   esp, stack_top

    ; Clear direction flag
    cld

    ; Push multiboot info pointer and magic to kernel_main
    ; Calling convention: kernel_main(uint32_t magic, multiboot_info_t *mbi)
    push  ebx        ; multiboot_info_t*
    push  eax        ; magic

    ; Disable interrupts until the IDT is loaded
    cli

    ; Call into C kernel
    call  kernel_main

    ; If kernel_main returns, spin forever
.hang:
    hlt
    jmp .hang
