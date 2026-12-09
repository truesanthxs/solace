; Solace v0.3.0 - Real Mode to 32-bit Protected Mode transition
; Stage 1 loads this binary at physical address 0x8000.

BITS 16
ORG 0x8000

STAGE1_STACK_TOP       equ 0x7C00
PROTECTED_STACK_TOP    equ 0x90000
VGA_TEXT_BUFFER        equ 0xB8000
VGA_ROW_BYTES          equ 160

CODE_SELECTOR          equ 0x08
DATA_SELECTOR          equ 0x10

    jmp 0x0000:real_mode_entry ; Normalize CS before referencing ORG-based labels.

real_mode_entry:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, STAGE1_STACK_TOP
    cld
    sti

    ; Keep BIOS video setup in Real Mode; BIOS interrupts are not used after PE.
    mov ax, 0x0003
    int 0x10

    ; Try the fast A20 gate first, then ask the BIOS as a fallback if necessary.
    call enable_fast_a20
    call verify_a20
    jnc a20_enabled

    mov ax, 0x2401             ; INT 15h, AX=2401h: enable A20 via BIOS.
    int 0x15
    xor ax, ax                  ; Re-establish known data segments after the BIOS call.
    mov ds, ax
    mov es, ax
    call verify_a20
    jc a20_failure

a20_enabled:
    cli                         ; No interrupts during LGDT / CR0 / far jump.
    lgdt [gdt_descriptor]

    mov eax, cr0
    or eax, 0x00000001          ; Set CR0.PE (Protection Enable).
    mov cr0, eax

    ; Reload CS and enter the label assembled with BITS 32.
    jmp CODE_SELECTOR:protected_mode_entry

enable_fast_a20:
    ; System Control Port A (0x92), bit 1 enables A20; clear bit 0 to avoid reset.
    in al, 0x92
    or al, 0x02
    and al, 0xFE
    out 0x92, al
    ret

; Verify A20 by checking that 0x00000500 and 0x100500 no longer alias.
; Save and restore both bytes so this test does not leave memory modified.
verify_a20:
    push ds
    push es
    push di

    xor ax, ax
    mov ds, ax
    mov ax, 0xFFFF
    mov es, ax
    mov di, 0x0510             ; FFFF:0510 is physical 0x100500 with A20 enabled.

    mov al, [0x0500]
    mov [a20_low_saved], al
    mov al, [es:di]
    mov [a20_high_saved], al

    mov byte [0x0500], 0x00
    mov byte [es:di], 0xFF
    mov byte [a20_test_result], 0
    cmp byte [0x0500], 0x00
    jne .restore
    mov byte [a20_test_result], 1

.restore:
    mov al, [a20_low_saved]
    mov [0x0500], al
    mov al, [a20_high_saved]
    mov [es:di], al

    pop di
    pop es
    pop ds

    cmp byte [a20_test_result], 1
    jne .failed
    clc
    ret
.failed:
    stc
    ret

a20_failure:
    ; BIOS text output remains available because Protected Mode was not entered.
    mov si, a20_error_message
    call real_mode_print
    jmp real_mode_halt

real_mode_print:
    lodsb
    test al, al
    jz .done
    mov ah, 0x0E
    mov bx, 0x0007
    int 0x10
    jmp real_mode_print
.done:
    ret

real_mode_halt:
    cli
.wait:
    hlt
    jmp .wait

; -------------------- 32-bit Protected Mode --------------------
BITS 32

protected_mode_entry:
    mov ax, DATA_SELECTOR
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, PROTECTED_STACK_TOP
    cld

    call clear_screen

    mov esi, protected_title
    mov edi, VGA_TEXT_BUFFER + (8 * VGA_ROW_BYTES)
    mov bl, 0x0B               ; Bright cyan title.
    call vga_write_string

    mov esi, version_line
    mov edi, VGA_TEXT_BUFFER + (10 * VGA_ROW_BYTES)
    mov bl, 0x0F
    call vga_write_string

    mov esi, mode_line
    mov edi, VGA_TEXT_BUFFER + (11 * VGA_ROW_BYTES)
    call vga_write_string

    mov esi, gdt_line
    mov edi, VGA_TEXT_BUFFER + (12 * VGA_ROW_BYTES)
    call vga_write_string

    mov esi, a20_line
    mov edi, VGA_TEXT_BUFFER + (13 * VGA_ROW_BYTES)
    call vga_write_string

    mov esi, success_line
    mov edi, VGA_TEXT_BUFFER + (14 * VGA_ROW_BYTES)
    mov bl, 0x0A               ; Bright green success line.
    call vga_write_string

protected_mode_halt:
    cli
.wait:
    hlt
    jmp .wait

; Clear all 80x25 text cells using character+attribute words.
clear_screen:
    mov edi, VGA_TEXT_BUFFER
    mov ecx, 80 * 25
    mov ax, 0x0720             ; Space with light-gray-on-black attribute.
    cld
    rep stosw
    ret

; Write a zero-terminated string to VGA memory. Inputs: ESI=string, EDI=cell,
; BL=text attribute. The caller selects each line's screen position.
vga_write_string:
    lodsb
    test al, al
    jz .done
    mov ah, bl
    stosw
    jmp vga_write_string
.done:
    ret

; Flat 4 GiB GDT: null, 32-bit ring-0 code, and 32-bit ring-0 data.
ALIGN 8, db 0
gdt_start:
    dq 0x0000000000000000       ; Null descriptor.
gdt_code:
    dq 0x00CF9A000000FFFF       ; Base 0, 4 GiB, present ring-0 executable code.
gdt_data:
    dq 0x00CF92000000FFFF       ; Base 0, 4 GiB, present ring-0 writable data.
gdt_end:

gdt_descriptor:
    dw gdt_end - gdt_start - 1
    dd gdt_start                ; ORG makes this the linear address in the loaded image.

protected_title:
    db 'SOLACE KERNEL', 0
version_line:
    db 'Version: 0.3.0', 0
mode_line:
    db 'CPU MODE: 32-bit Protected Mode', 0
gdt_line:
    db 'GDT: Initialized', 0
a20_line:
    db 'A20: Enabled', 0
success_line:
    db 'STATUS: SUCCESS', 0

a20_error_message:
    db 13, 10, 'Error: unable to enable or verify A20.', 13, 10
    db 'Protected Mode transition cancelled.', 13, 10, 0

a20_low_saved:
    db 0
a20_high_saved:
    db 0
a20_test_result:
    db 0
