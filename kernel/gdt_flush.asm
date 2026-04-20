; ============================================================
;  gdt_flush  –  load new GDT and reload segment registers
; ============================================================
bits 32
global gdt_flush

gdt_flush:
    mov  eax, [esp + 4]   ; pointer to gdt_ptr_t
    lgdt [eax]

    ; Reload CS via a far jump
    jmp  0x08:.flush
.flush:
    ; Reload all data-segment registers with kernel data selector
    mov  ax, 0x10
    mov  ds, ax
    mov  es, ax
    mov  fs, ax
    mov  gs, ax
    mov  ss, ax
    ret
