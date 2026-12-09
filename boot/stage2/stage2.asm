; Solace v0.2.0 - Second-stage real-mode bootloader
; Stage 1 loads this one-sector binary at physical address 0x8000 and jumps to it.

BITS 16
ORG 0x8000

    jmp 0x0000:start           ; Normalize CS before using absolute data addresses.

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00             ; Re-establish the documented downward-growing stack.
    cld
    sti

    ; Give Stage 2 a known text display state independent of Stage 1.
    mov ax, 0x0003
    int 0x10

    mov si, startup_screen
    call print_string

halt:
    cli
.wait:
    hlt
    jmp .wait

; BIOS teletype output keeps Stage 2 independent of Stage 1 routines.
print_string:
    lodsb
    test al, al
    jz .done
    mov ah, 0x0E
    mov bx, 0x0007
    int 0x10
    jmp print_string
.done:
    ret

startup_screen:
    db '========================================', 13, 10
    db '                 SOLACE', 13, 10
    db '           Operating System v0.2.0', 13, 10
    db '========================================', 13, 10, 13, 10
    db 'Stage 1: BIOS boot successful.', 13, 10
    db 'Stage 2: Loaded from disk successfully.', 13, 10, 13, 10
    db 'Second-stage bootloader is running.', 13, 10, 13, 10
    db 'Disk loading completed.', 13, 10
    db 'System halted.', 13, 10, 0
