; Solace v0.2.0 - BIOS first-stage boot sector
; BIOS loads this sector at physical address 0x7C00 in 16-bit real mode.

BITS 16
ORG 0x7C00

%ifndef STAGE2_SECTORS
%define STAGE2_SECTORS 2       ; Keep in sync with the Makefile image layout.
%endif

STAGE2_SEGMENT      equ 0x0000
STAGE2_OFFSET       equ 0x8000
DISK_READ_ATTEMPTS  equ 3

    jmp 0x0000:start           ; Normalize CS when BIOS entered as 0000:7C00 or 07C0:0000.

start:
    cli                         ; Keep interrupts disabled while setting up SS:SP.
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00             ; Stack grows down, away from the boot sector.
    cld
    mov [boot_drive], dl       ; BIOS supplies the boot device in DL; preserve it.
    sti

    ; Select the standard 80x25 color text mode and clear the screen.
    mov ax, 0x0003
    int 0x10

    mov si, loading_message
    call print_string

    ; The floppy image uses 18 sectors per track. Stage 2 starts at CHS 0/0/2.
    ; It is read to physical 0x0000:0x8000, clear of the boot sector and stack.
    mov byte [disk_retries], DISK_READ_ATTEMPTS
.read_stage2:
    xor ax, ax
    mov es, ax
    mov bx, STAGE2_OFFSET
    mov ax, 0x0200 | STAGE2_SECTORS ; INT 13h AH=02h, AL=reserved sector count.
    xor cx, cx                      ; Cylinder 0, sector bits set below.
    mov cl, 2                       ; First sector after the boot sector (1-based).
    xor dx, dx                      ; Head 0.
    mov dl, [boot_drive]
    int 0x13
    jnc stage2_loaded

    ; Reset the drive and retry a small, fixed number of times.
    xor ah, ah
    mov dl, [boot_drive]
    int 0x13
    dec byte [disk_retries]
    jnz .read_stage2

    mov si, disk_error_message
    call print_string
    jmp halt

stage2_loaded:
    ; A far jump sets CS:IP to the agreed Stage 2 entry address.
    mov dl, [boot_drive]       ; Pass the original BIOS drive to Stage 2.
    jmp STAGE2_SEGMENT:STAGE2_OFFSET

; Print a zero-terminated string with BIOS teletype output (INT 10h/AH=0Eh).
print_string:
    lodsb
    test al, al
    jz .done
    mov ah, 0x0E
    mov bx, 0x0007             ; BH=page 0, BL=light gray (used in graphics modes).
    int 0x10
    jmp print_string
.done:
    ret

halt:
    cli
.wait:
    hlt
    jmp .wait

loading_message:
    db 'Solace BIOS bootloader v0.4.0', 13, 10
    db 'Loading second stage from disk...', 13, 10, 0

disk_error_message:
    db 13, 10, 'Error: unable to load Stage 2 from disk.', 13, 10
    db 'System halted.', 13, 10, 0

boot_drive:
    db 0
disk_retries:
    db 0

; Pad to the BIOS boot signature at offsets 510-511.
times 510 - ($ - $$) db 0
dw 0xAA55
