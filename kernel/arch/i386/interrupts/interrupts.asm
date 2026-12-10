; 32-bit interrupt entries normalize the CPU stack and call C using cdecl.
BITS 32

KERNEL_DATA_SELECTOR equ 0x10

section .text

extern interrupt_dispatch

%macro ISR_NO_ERROR 1
global isr%1
isr%1:
    push dword 0
    push dword %1
    jmp interrupt_common
%endmacro

%macro ISR_ERROR 1
global isr%1
isr%1:
    ; The CPU has already pushed the error code; add only the vector.
    push dword %1
    jmp interrupt_common
%endmacro

%macro IRQ_STUB 1
global irq%1
irq%1:
    push dword 0
    push dword (32 + %1)
    jmp interrupt_common
%endmacro

ISR_NO_ERROR 0
ISR_NO_ERROR 1
ISR_NO_ERROR 2
ISR_NO_ERROR 3
ISR_NO_ERROR 4
ISR_NO_ERROR 5
ISR_NO_ERROR 6
ISR_NO_ERROR 7
ISR_ERROR    8
ISR_NO_ERROR 9
ISR_ERROR    10
ISR_ERROR    11
ISR_ERROR    12
ISR_ERROR    13
ISR_ERROR    14
ISR_NO_ERROR 15
ISR_NO_ERROR 16
ISR_ERROR    17
ISR_NO_ERROR 18
ISR_NO_ERROR 19
ISR_NO_ERROR 20
ISR_ERROR    21
ISR_NO_ERROR 22
ISR_NO_ERROR 23
ISR_NO_ERROR 24
ISR_NO_ERROR 25
ISR_NO_ERROR 26
ISR_NO_ERROR 27
ISR_NO_ERROR 28
ISR_ERROR    29
ISR_ERROR    30
ISR_NO_ERROR 31

global isr_unhandled
isr_unhandled:
    push dword 0
    push dword 255
    jmp interrupt_common

IRQ_STUB 0
IRQ_STUB 1
IRQ_STUB 2
IRQ_STUB 3
IRQ_STUB 4
IRQ_STUB 5
IRQ_STUB 6
IRQ_STUB 7
IRQ_STUB 8
IRQ_STUB 9
IRQ_STUB 10
IRQ_STUB 11
IRQ_STUB 12
IRQ_STUB 13
IRQ_STUB 14
IRQ_STUB 15

interrupt_common:
    cld
    pushad                       ; Saves EDI,ESI,EBP,ESP,EBX,EDX,ECX,EAX in frame order.
    xor eax, eax
    mov ax, ds
    push eax
    xor eax, eax
    mov ax, es
    push eax
    xor eax, eax
    mov ax, fs
    push eax
    xor eax, eax
    mov ax, gs
    push eax

    mov ax, KERNEL_DATA_SELECTOR
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax

    ; GCC's i386 ABI expects a 16-byte aligned call site. Preserve the frame
    ; pointer in EBX (callee-saved), align the temporary call stack, then pass it.
    mov ebx, esp
    and esp, 0xFFFFFFF0
    sub esp, 12
    push ebx                       ; struct interrupt_frame * argument.
    call interrupt_dispatch
    mov esp, ebx                   ; Discard alignment padding and restore frame.

    pop eax
    mov gs, ax
    pop eax
    mov fs, ax
    pop eax
    mov es, ax
    pop eax
    mov ds, ax
    popad
    add esp, 8                     ; Discard normalized vector and error code.
    iretd

section .rodata
align 4
global isr_stub_table
isr_stub_table:
%assign i 0
%rep 32
    dd isr%+i
%assign i i+1
%endrep

global irq_stub_table
irq_stub_table:
%assign i 0
%rep 16
    dd irq%+i
%assign i i+1
%endrep

section .text
global idt_load
idt_load:
    mov eax, [esp + 4]
    lidt [eax]
    ret
