; Solace v0.4.0 - Load the C kernel, then enter 32-bit Protected Mode
; Stage 1 loads this binary at physical address 0x8000.

BITS 16
ORG 0x8000

STAGE1_STACK_TOP       equ 0x7C00
PROTECTED_STACK_TOP    equ 0x90000
VGA_TEXT_BUFFER        equ 0xB8000
VGA_ROW_BYTES          equ 160
BOOT_INFO_ADDRESS      equ 0x5000
BOOT_INFO_MAGIC        equ 0x424C4F53 ; "SOLB" in little-endian memory.
BOOT_INFO_VERSION      equ 1
BOOT_INFO_MAX_E820     equ 32
BOOT_INFO_HEADER_SIZE  equ 16
E820_ENTRY_SIZE        equ 24

CODE_SELECTOR          equ 0x08
DATA_SELECTOR          equ 0x10

%ifndef KERNEL_START_LBA
%define KERNEL_START_LBA 3
%endif
%ifndef KERNEL_SECTORS
%define KERNEL_SECTORS 16
%endif
%ifndef KERNEL_LOAD_ADDRESS
%define KERNEL_LOAD_ADDRESS 0x10000
%endif

DISK_READ_ATTEMPTS     equ 3
DISK_SECTORS_PER_TRACK equ 18
DISK_SECTORS_PER_CYL   equ 36

    jmp 0x0000:real_mode_entry ; Normalize CS before referencing ORG-based labels.

real_mode_entry:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, STAGE1_STACK_TOP
    cld
    mov [boot_drive], dl       ; Preserve the BIOS drive passed by Stage 1.
    sti

    ; Keep BIOS video setup in Real Mode; BIOS interrupts are not used after PE.
    mov ax, 0x0003
    int 0x10

    mov si, kernel_loading_message
    call real_mode_print
    call collect_e820_map
    call load_kernel
    jc kernel_read_failure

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

; Load the raw kernel one sector at a time, so reads never cross a track.
; The first kernel LBA and reserved count are shared with the image builder.
load_kernel:
    mov word [kernel_lba], KERNEL_START_LBA
    mov word [sectors_remaining], KERNEL_SECTORS
    mov word [destination_segment], (KERNEL_LOAD_ADDRESS >> 4)

.next_sector:
    mov byte [disk_retries], DISK_READ_ATTEMPTS
.retry_read:
    ; Convert LBA to CHS: cylinder=LBA/36, head=(LBA%36)/18,
    ; sector=(LBA%18)+1. The 1.44 MB floppy fits in an 8-bit cylinder.
    mov ax, [kernel_lba]
    xor dx, dx
    mov bx, DISK_SECTORS_PER_CYL
    div bx
    mov [current_cylinder], al

    mov ax, dx
    xor dx, dx
    mov bx, DISK_SECTORS_PER_TRACK
    div bx
    mov [current_head], al
    mov [current_sector], dl
    inc byte [current_sector]  ; BIOS sector numbering starts at one.

    mov ax, [destination_segment]
    mov es, ax
    xor bx, bx                 ; Each sector starts at offset zero.
    mov ah, 0x02               ; BIOS INT 13h: read sectors.
    mov al, 1
    mov ch, [current_cylinder]
    mov cl, [current_sector]
    mov dh, [current_head]
    mov dl, [boot_drive]
    int 0x13
    jnc .sector_loaded

    ; Reset the original boot device and retry this same LBA up to three times.
    xor ah, ah
    mov dl, [boot_drive]
    int 0x13
    dec byte [disk_retries]
    jnz .retry_read
    stc
    ret

.sector_loaded:
    add word [destination_segment], 0x20 ; Advance the physical buffer by 512 bytes.
    inc word [kernel_lba]
    dec word [sectors_remaining]
    jnz .next_sector
    clc
    ret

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

kernel_read_failure:
    mov si, kernel_error_message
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

; Collect BIOS E820 descriptors into the fixed boot-info buffer at 0x5000.
; The kernel treats an absent, malformed, or truncated map as fatal.
collect_e820_map:
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov dword [BOOT_INFO_ADDRESS], BOOT_INFO_MAGIC
    mov dword [BOOT_INFO_ADDRESS + 4], BOOT_INFO_VERSION
    mov dword [BOOT_INFO_ADDRESS + 8], 0
    mov dword [BOOT_INFO_ADDRESS + 12], 0
    mov dword [e820_continuation], 0

.next_entry:
    mov ax, [BOOT_INFO_ADDRESS + 8]
    cmp ax, BOOT_INFO_MAX_E820
    jae .truncated
    ; DI = header + count * 24 (count*16 + count*8).
    mov di, ax
    shl di, 1
    shl di, 1
    shl di, 1
    mov bx, di
    shl di, 1
    add di, bx
    add di, BOOT_INFO_ADDRESS + BOOT_INFO_HEADER_SIZE
    mov dword [es:di + 20], 1 ; Valid default for 20-byte BIOS records.

    mov eax, 0xE820
    mov edx, 0x534D4150       ; 'SMAP'
    mov ecx, E820_ENTRY_SIZE
    mov ebx, [e820_continuation]
    int 0x15
    jc .failed
    cmp eax, 0x534D4150
    jne .failed
    cmp ecx, 20
    jb .failed
    push eax
    push ecx
    push ebx
    xor ax, ax
    mov ds, ax
    mov es, ax
    pop ebx
    pop ecx
    pop eax
    mov [e820_continuation], ebx

    ; Skip empty descriptors and extended entries marked invalid by firmware.
    cmp dword [es:di + 8], 0
    jne .nonzero_length
    cmp dword [es:di + 12], 0
    je .continue
.nonzero_length:
    cmp ecx, E820_ENTRY_SIZE
    jb .record_valid
    test dword [es:di + 20], 1
    jz .continue
.record_valid:
    inc dword [BOOT_INFO_ADDRESS + 8]

.continue:
    cmp dword [e820_continuation], 0
    jne .next_entry
    cmp dword [BOOT_INFO_ADDRESS + 8], 0
    je .failed
    mov dword [BOOT_INFO_ADDRESS + 12], 1 ; Complete, valid E820 map.
    ret

.truncated:
    mov dword [BOOT_INFO_ADDRESS + 12], 2 ; Kernel must reject truncation.
.failed:
    ; Continue so the kernel can display a clear memory-map error and halt.
    xor ax, ax
    mov ds, ax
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

    ; Flat segmentation and paging-off make this linear address the kernel entry.
    mov ebx, BOOT_INFO_ADDRESS
    mov eax, KERNEL_LOAD_ADDRESS
    jmp eax

protected_mode_halt:
    cli
.wait:
    hlt
    jmp .wait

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

kernel_loading_message:
    db 'Loading C kernel...', 13, 10, 0

kernel_error_message:
    db 13, 10, 'Error: unable to load the kernel from disk.', 13, 10
    db 'System halted.', 13, 10, 0

a20_error_message:
    db 13, 10, 'Error: unable to enable or verify A20.', 13, 10
    db 'Protected Mode transition cancelled.', 13, 10, 0

a20_low_saved:
    db 0
a20_high_saved:
    db 0
a20_test_result:
    db 0

boot_drive:
    db 0
current_cylinder:
    db 0
current_head:
    db 0
current_sector:
    db 0
disk_retries:
    db 0
kernel_lba:
    dw 0
sectors_remaining:
    dw 0
destination_segment:
    dw 0
e820_continuation:
    dd 0
