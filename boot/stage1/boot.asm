; Solace v0.1.0 - BIOS boot sector
; Loaded by a legacy BIOS at physical address 0x7C00 in 16-bit real mode.

BITS 16
ORG 0x7C00

    jmp 0x0000:start           ; Normalize CS when BIOS entered as 0000:7C00 or 07C0:0000.

start:
    cli                         ; Keep interrupts disabled while setting up SS:SP.
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00             ; Stack grows below the boot sector.
    cld
    sti

    ; Select the standard 80x25 color text mode and clear the screen.
    mov ax, 0x0003
    int 0x10
    jc bios_error

    mov si, startup_screen
    call print_string
    jc bios_error

halt:
    cli
.wait:
    hlt
    jmp .wait

; Print a zero-terminated string with BIOS teletype output (INT 10h/AH=0Eh).
; Preserves SI and reports BIOS carry errors to the caller.
print_string:
    lodsb
    test al, al
    jz .done
    mov ah, 0x0E
    mov bx, 0x0007             ; BH=page 0, BL=light gray (used in graphics modes).
    int 0x10
    jc .failed
    jmp print_string
.done:
    clc
    ret
.failed:
    stc
    ret

bios_error:
    ; Best-effort error message, then enter the same stable halt loop.
    mov si, error_message
    call print_string
    jmp halt

startup_screen:
    db '========================================', 13, 10
    db '                 SOLACE', 13, 10
    db '           Operating System v0.1.0', 13, 10
    db '========================================', 13, 10, 13, 10
    db 'Initializing bootloader...', 13, 10, 13, 10
    db 'Solace bootloader loaded successfully.', 13, 10, 13, 10
    db 'System halted. Awaiting next stage.', 13, 10, 0

error_message:
    db 13, 10, 'BIOS video service failed.', 13, 10, 0

; Pad to the BIOS boot signature at offsets 510-511.
times 510 - ($ - $$) db 0
dw 0xAA55
