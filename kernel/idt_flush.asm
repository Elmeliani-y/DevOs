; ====================================================
;  idt_flush  –  load new IDT pointer
; ====================================================
bits 32
global idt_flush

idt_flush:
    mov eax, [esp+4]
    lidt [eax]
    ret
