BITS 32

section .text
global paging_load_and_enable
global paging_invalidate_page
global paging_read_cr0
global paging_read_cr3

paging_load_and_enable:
    mov eax, [esp + 4]
    mov cr3, eax                 ; Page directory address must be 4 KiB aligned.
    mov eax, cr0
    or eax, 0x80000000           ; Enable CR0.PG with CR4.PAE left clear.
    mov cr0, eax
    jmp short .paging_active     ; Flush the instruction pipeline after transition.
.paging_active:
    ret

paging_invalidate_page:
    mov eax, [esp + 4]
    invlpg [eax]
    ret

paging_read_cr0:
    mov eax, cr0
    ret

paging_read_cr3:
    mov eax, cr3
    ret
