; 32-bit entry point called by Stage 2 after loading the kernel at 0x10000.
BITS 32

KERNEL_DATA_SELECTOR equ 0x10
KERNEL_STACK_TOP     equ 0x90000

section .text.entry
global _start
extern kernel_main
extern __bss_start
extern __bss_end

_start:
    cli                         ; Stage 2 leaves interrupts disabled; keep them off.
    mov ax, KERNEL_DATA_SELECTOR
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, KERNEL_STACK_TOP   ; Re-establish the known 32-bit stack.
    cld

    ; The raw image contains loadable sections, not the ELF NOBITS .bss section.
    mov edi, __bss_start
    mov ecx, __bss_end
    sub ecx, edi
    xor eax, eax
    rep stosb

    push ebx                    ; Stage 2 passes the boot-info pointer in EBX.
    call kernel_main            ; GCC i386 cdecl: first argument is on the stack.
    add esp, 4

.halt:
    cli                         ; Safe fallback if kernel_main returns.
    hlt
    jmp .halt
