# Solace

Solace is an experimental operating system built from scratch, with a long-term goal of becoming a functional 32-bit x86 system. The project advances through small, testable milestones.

**Current development version:** v0.8.0 — Kernel Shell

## Status

Solace v0.8.0 retains BIOS E820 memory discovery, physical and virtual memory management, and the existing VGA, COM1, PS/2 keyboard, IDT/PIC, and PIT drivers. It adds an interactive kernel shell that reads translated characters from the existing keyboard queue and provides basic system-information commands. Solace remains a small bare-metal development milestone, not a general-purpose operating system.

The complete build and QEMU boot were verified with the `i686-elf` cross-toolchain. The build deliberately does not fall back to the host compiler.

## Architecture and boot sequence

1. BIOS loads the 512-byte Stage 1 boot sector at `0x7C00`.
2. Stage 1 saves the BIOS drive number, then loads the two-sector Stage 2 payload from CHS `0:0:2` into `0000:8000`.
3. Stage 2 initializes Real Mode and reads the kernel from disk one sector at a time through BIOS INT 13h, retrying failures.
4. Still in Real Mode, Stage 2 collects BIOS E820 descriptors into the boot-info block at `0x5000`.
5. Stage 2 enables and verifies A20, loads the flat GDT, sets `CR0.PE`, and far-jumps into 32-bit Protected Mode.
6. Stage 2 initializes the flat data selectors and stack, passes the boot-info pointer in EBX, and jumps to the kernel entry at `0x10000`.
7. The kernel Assembly `_start` reinitializes segment registers and the stack, clears `.bss`, and calls C `kernel_main(boot_info)` using i386 cdecl.
8. The C kernel initializes VGA and COM1, loads the IDT, remaps the PIC, registers and programs the PIT, initializes the PS/2 controller and registers IRQ1, then initializes PMM, VMM, paging, and the heap before enabling CPU interrupts. It starts the kernel shell after device and memory setup. The shell consumes characters from the keyboard driver's existing queue while the PIT and interrupts continue running. If `kernel_main` returns, the Assembly entry point halts safely.

## Interrupt architecture

The kernel creates 256 packed 8-byte IDT entries aligned to 16 bytes and loads a 2,047-byte IDT limit with `LIDT`. Every unused vector points to a fatal default stub. Vectors 0–31 use CPU exception stubs, while vectors 32–47 use IRQ stubs; all gates are present 32-bit ring-0 interrupt gates using the existing GDT code selector `0x08`.

Assembly normalizes each entry to this 32-bit C frame, from the lowest address upward:

```text
gs, fs, es, ds,
edi, esi, ebp, saved_esp, ebx, edx, ecx, eax,
vector, error_code,
eip, cs, eflags
```

For exceptions where the processor pushes an error code, the stub adds only the vector; other exception and IRQ stubs add a zero error code and the vector. The error-code stubs cover vectors 8, 10–14, 17, and the feature-defined vectors 21, 29, and 30. The common entry clears DF, saves registers and segment selectors, switches to kernel data selector `0x10`, aligns the temporary C call stack, and passes a pointer to the frame using cdecl. It restores the saved state and returns with `IRETD`. Fatal exceptions print the name, vector, error code, and EIP before disabling interrupts and halting.

The master 8259 PIC is remapped to vectors 32–39 and the slave PIC to 40–47. ICW3 configures the master cascade on IRQ2 and the slave cascade identity as IRQ2. Both masks start at `0xFF`; master IRQ0 is unmasked for the timer and master IRQ1 is unmasked only after the keyboard handler and controller are ready. In QEMU this gives master mask `0xFC` and slave mask `0xFF`. If the PS/2 controller is unavailable, IRQ1 remains masked and the timer can still run. Slave IRQs receive EOI on the slave first and then the master. Other device IRQs remain masked.

PIT channel 0 runs in periodic mode 3, using the conventional 1,193,182 Hz input clock. The default request is 100 Hz; the driver rounds the divisor and rejects values that cannot be represented by a nonzero 16-bit divisor. IRQ0 increments a 64-bit tick counter. The main loop reads it with interrupts briefly disabled and updates VGA outside interrupt context. The displayed value is the low 32 bits.

Initialization keeps IF clear from kernel entry through device setup, E820 validation, PMM/VMM initialization, paging activation, and heap setup. It registers handlers before unmasking their IRQs, then executes `STI`. Memory, fatal-exception, and driver self-test builds use separate images and are never enabled in the normal build.

The GDT uses selector `0x08` for 32-bit ring-0 code and `0x10` for ring-0 data. Stage 2 enables A20 through port `0x92`, verifies that low and high memory addresses no longer alias, and uses BIOS INT 15h as a fallback. A20 allows addressing above 1 MiB without wraparound; this milestone enables it before the mode transition even though the initial kernel is loaded below 1 MiB. BIOS interrupts are used only before entering Protected Mode.

## Hardware I/O and drivers

`kernel/arch/i386/io/io.c` provides `inb`, `outb`, `inw`, `outw`, and `io_wait` with volatile inline Assembly and compiler memory barriers. PIC, PIT, serial, and keyboard code use this small i386-specific interface rather than defining their own port instructions.

The PS/2 driver configures the first 8042 port, enables controller translation to scan code set 1, registers an IRQ1 callback, then lets the kernel unmask IRQ1. The callback checks controller status, reads one scan byte from port `0x60`, and enqueues it without translating or rendering. A 64-byte single-producer/single-consumer scan queue drops the newest scan code when full; normal kernel context processes make and break events. The keymap covers US layout letters, digits, common punctuation, Enter, Tab, and Backspace. Shift and Caps Lock affect case and punctuation; Control plus a letter produces its ASCII control code; Alt and both sides of Shift/Control/Alt are tracked. `E0` extended keys other than right-side modifiers and `E1` Pause sequences are safely ignored. Unsupported keys do not produce characters.

The VGA driver retains 80x25 text output, attributes, scrolling, and cursor positioning. It now handles Backspace by erasing the previous cell, expands Tab to the next four-column stop, rejects out-of-range cursor positions, and exposes cursor get/set calls. Its driver code remains independent of keyboard input.

COM1 uses base address `0x3F8`, divisor 1 for 115200 baud, 8 data bits, no parity, one stop bit, FIFO enabled, and polling transmission. Initialization checks the UART status and scratch-register readback. Character transmission has a bounded polling timeout and reports failure instead of waiting forever. Kernel startup and driver status messages are mirrored to serial when COM1 is available; echoed keyboard input is also sent there. Serial output uses CRLF line endings.

## Memory management

Before Protected Mode, Stage 2 calls BIOS INT 15h E820 with the `SMAP` signature and collects up to 32 records of 24 bytes each. The `boot_info` header contains a magic value, version, record count, and completion flags; each record stores 64-bit base and length, type, and attributes. Records shorter than the required 20-byte form, zero-length records, invalid extended records, failed calls, missing signatures, and truncated maps are rejected or skipped as appropriate. Stage 2 passes the fixed boot-info address `0x5000` to `_start` in EBX, and the entry point passes it to `kernel_main` using i386 cdecl. If E820 is unavailable or invalid, Solace reports the failure and halts before allocating memory; it does not guess installed RAM. The E820 map describes firmware-reported ranges and may omit platform-specific holes such as legacy video memory, so physical memory below 1 MiB is reserved independently.

PMM supports physical addresses below 4 GiB using 4 KiB frames. Three 128 KiB bitmaps cover the 1,048,576 possible frames: E820-usable pages after non-usable ranges take priority, pages unavailable to the allocator, and pages dynamically allocated by PMM. Partial usable pages are excluded; any page overlapped by a reserved map entry is excluded. The first-fit allocator starts at 1 MiB and can limit page-table allocations to below 16 MiB. It tracks E820-usable, free, and dynamically allocated page counts. Free rejects unaligned, reserved, out-of-range, or already-freed pages. All kernel image and BSS storage, the Stage 2 load area, boot-info block, low 1 MiB, and the `0x80000`–`0x8FFFF` stack region are reserved.

The architecture-specific paging module writes CR3, sets CR0.PG with CR4.PAE clear, reads CR0/CR3, and invalidates individual TLB entries with `INVLPG`. VMM uses a 1,024-entry page directory and 1,024-entry page tables, each 4 KiB aligned. Its APIs map, unmap, and query 4 KiB pages with present, writable, and user flags; conflicting or unaligned mappings return errors. The bootstrap address space identity-maps `0x00001000` through `0x00FFFFFF` as supervisor-writable. This keeps the boot stages, kernel code/data/BSS, stack, E820 block, VGA memory, page directory, and page tables accessible immediately after paging is enabled, while leaving the null page unmapped. Page-directory and table frames are allocated below 16 MiB so the bootstrap identity map keeps their table memory addressable. Other physical pages can be mapped into a virtual range without a permanent physical direct map.

The kernel heap occupies virtual `0xD0000000`–`0xD00FFFFF` and grows on demand in 4 KiB pages. Each new page gets a PMM frame and a VMM mapping. The first-fit allocator uses an in-band 16-byte header, 16-byte payload alignment, block splitting, and adjacent-block coalescing. `kmalloc(0)` and requests beyond the 1 MiB arena fail; `kfree` checks exact block starts, rejects invalid and duplicate frees, and reuses freed blocks. The heap is single-core and has no locking or advanced allocator features.

## Kernel shell

The shell runs in kernel context after the existing device and memory initialization completes. `shell.c` owns a fixed 127-character line buffer, prompt, echo, and Enter/Backspace editing. `parser.c` splits up to eight space- or tab-separated arguments in place; quoting, escapes, and command history are not implemented. `commands.c` registers the built-in commands and sends output to VGA, with the same text mirrored to COM1 when available. No heap allocation is needed for normal shell input or command execution.

| Command | Description |
| --- | --- |
| `help` | List registered commands and descriptions |
| `clear` | Clear the VGA terminal and reset its cursor/color |
| `about` | Show the project, architecture, and kernel language |
| `version` | Show the centralized Solace version string |
| `cpuinfo` | Show CPUID vendor, basic family/model/stepping, and feature flags |
| `meminfo` | Show PMM page counts, page size, page directory, and heap mapping capacity |
| `uptime` | Convert PIT ticks to hours, minutes, and seconds |
| `reboot` | Request reset using the legacy 8042 keyboard-controller command |

Press Enter to run a command and Backspace to edit the current line. Empty lines are ignored. Input longer than 127 characters is rejected as a whole; parsing accepts at most eight arguments, and current commands take no arguments. The reboot command requires a responding PC-compatible 8042 controller. It waits for the controller input buffer with a bounded timeout and leaves interrupts enabled; if the controller does not reset the machine, the shell reports the failure and remains available. QEMU started with `-no-reboot` exits when the guest requests reset; omit that option to observe the reboot sequence in the emulator. `cpuinfo` checks for CPUID support before reading processor details. Memory and uptime values come from the active PMM, heap, and PIT APIs.

## Memory layout

| Physical address | Use |
| --- | --- |
| `0x07C00`–`0x07DFF` | Stage 1 boot sector |
| Below `0x07C00` | Real Mode stack (`SS:SP = 0000:7C00`) |
| `0x05000`–`0x0530F` | E820 boot-info block (784 bytes) |
| `0x08000`–`0x083FF` | Stage 2 two-sector load area; includes GDT |
| `0x10000`–`0x13FFF` | Kernel disk load reservation (32 sectors, 16 KiB) |
| `0x10000` | Kernel `_start` and linker entry address |
| `0x10000`–`__kernel_end` | Loaded kernel including `.bss` (below `0x80000`) |
| `0x10000`–`0x7FFFF` | Kernel and BSS safety range; linker enforces the upper bound |
| `0x80000`–`0x8FFFF` | Reserved Protected Mode stack area |
| `0x80000`–`0x8FFFF` | Protected Mode stack; initial `ESP=0x90000` |
| `0xB8000`–`0xB8F9F` | 80x25 VGA text buffer |
| `0x00100000` and above | E820-described physical memory; PMM allocates only usable pages |
| `0xD0000000`–`0xD00FFFFF` | Kernel heap virtual range, mapped on demand |

Stage 2 reserves 32 sectors for the kernel and loads the raw image at `0x10000`; the linker separately ensures the kernel plus BSS remains below `0x80000`. This keeps the loaded image clear of the Protected Mode stack. The flat binary omits ELF `.bss`; `_start` clears the linker-provided BSS range before calling C code. The bootstrap paging map covers the low 16 MiB with 4 KiB identity mappings, leaving address zero unmapped. E820-reserved ranges are never returned by PMM even when the broad low-memory identity map includes them.

## Disk image layout

The build creates a 1.44 MB floppy image with 80 cylinders, 2 heads, 18 sectors per track, and 512 bytes per sector.

| LBA | CHS | Contents |
| --- | --- | --- |
| 0 | `0:0:1` | Stage 1, exactly 512 bytes, ending in `55 AA` |
| 1–2 | `0:0:2`–`0:0:3` | Stage 2, reserved size 1,024 bytes |
| 3–34 | `0:0:4` through `0:1:17` | Kernel, reserved size 16,384 bytes |
| 35 onward | Remaining floppy sectors | Zero-filled |

The shared build values are `STAGE2_SECTORS=2`, `KERNEL_START_LBA=3`, and `KERNEL_SECTORS=32`. Stage 2 reads each kernel sector separately and converts its LBA to CHS, so an individual BIOS read never crosses a track. The image builder rejects oversized payloads and verifies that every binary appears at the configured offset without truncation.

## Kernel structure

```text
boot/stage1/boot.asm              512-byte BIOS loader for Stage 2
boot/stage2/stage2.asm            Kernel disk reader and Protected Mode handoff
kernel/arch/i386/entry.asm        32-bit entry, BSS initialization, cdecl call
kernel/arch/i386/memory/paging.asm CR3, CR0.PG, INVLPG, and control-register reads
kernel/arch/i386/memory/paging.c  Paging status helper
kernel/arch/i386/memory/paging.h  i386 paging operation interface
kernel/arch/i386/io/io.c          i386 inb/outb/inw/outw and I/O wait
kernel/arch/i386/io/io.h          Port-I/O interface
kernel/arch/i386/interrupts/interrupts.asm  Shared exception and IRQ entries
kernel/arch/i386/interrupts/idt.c IDT entries, defaults, and LIDT setup
kernel/arch/i386/interrupts/isr.c Exception diagnostics and dispatch
kernel/arch/i386/interrupts/pic.c Legacy 8259 PIC remap, masks, and EOI
kernel/arch/i386/interrupts/pit.c Channel 0 timer and 64-bit ticks
kernel/arch/i386/interrupts/*.h   Interrupt frame and subsystem interfaces
kernel/drivers/keyboard/keyboard.c PS/2 IRQ1 scan-code and keymap driver
kernel/drivers/keyboard/keyboard.h Keyboard polling and modifier API
kernel/drivers/serial/serial.c    Polling COM1 UART driver
kernel/drivers/serial/serial.h    Serial output interface
kernel/drivers/vga/vga.c          VGA text driver with editing and scrolling
kernel/drivers/vga/vga.h          VGA driver and color interface
kernel/include/boot_info.h        E820 boot-info and memory descriptor layout
kernel/include/types.h            Freestanding integer and size types
kernel/mm/pmm.c                   E820-backed physical page bitmap allocator
kernel/mm/pmm.h                   Physical memory manager API
kernel/mm/vmm.c                   32-bit page directory and page table manager
kernel/mm/vmm.h                   Virtual mapping API
kernel/mm/heap.c                  Growing first-fit kernel heap
kernel/mm/heap.h                  kmalloc/kfree and heap range API
kernel/mm/memory_test.c           Isolated PMM/VMM/heap test routine
kernel/shell/shell.c              Kernel prompt, fixed input buffer, and editing
kernel/shell/parser.c             In-place command and bounded-line parsing
kernel/shell/commands.c           Built-in command registry and handlers
kernel/shell/*.h                  Shell, parser, and command interfaces
kernel/shell/parser_test.c        Host-side parser and input-boundary tests
kernel/include/version.h          Centralized kernel version string
kernel/kernel.c                   C kernel startup, memory setup, and shell loop
kernel/linker.ld                  ELF layout, entry, symbols, and memory assertion
scripts/boot_image.py             Build and verify the floppy image
Makefile                          Cross-build, verify, run, debug, and clean targets
build/                            Generated binaries, ELF, and image (not tracked)
```

The linker script places the ELF entry at the same `KERNEL_LOAD_ADDRESS` used by Stage 2 and the image build. It orders `.text`, `.rodata`, `.data`, and `.bss`, exports BSS and kernel boundary symbols, and rejects a kernel memory image that would reach the Protected Mode stack safety limit. `objcopy` turns the linked ELF into the raw disk payload while preserving the ELF for inspection and debugging.

## Cross-compiler setup on Arch Linux

Install the native build and emulator dependencies:

```sh
sudo pacman -S --needed nasm make python qemu-system-x86
```

The required `i686-elf-gcc`, `i686-elf-ld`, `i686-elf-objcopy`, and `i686-elf-readelf` tools must be available on `PATH`. Install Arch's cross-toolchain build prerequisites:

```sh
sudo pacman -S --needed base-devel gmp libmpc mpfr
```

Build GNU Binutils and GCC from matching upstream source releases for target `i686-elf`; install the toolchain under a user prefix rather than replacing the system compiler. For example:

```sh
export TARGET=i686-elf
export PREFIX="$HOME/opt/cross"
export PATH="$PREFIX/bin:$PATH"
# Download and unpack matching GNU Binutils and GCC source releases under ~/src.
cd ~/src
mkdir build-binutils && cd build-binutils
../binutils-<version>/configure --target="$TARGET" --prefix="$PREFIX" \
  --with-sysroot --disable-nls --disable-werror
make -j"$(nproc)" && make install
cd ~/src
mkdir build-gcc && cd build-gcc
../gcc-<version>/configure --target="$TARGET" --prefix="$PREFIX" \
  --disable-nls --enable-languages=c --without-headers
make -j"$(nproc)" all-gcc all-target-libgcc
make install-gcc install-target-libgcc
```

Then confirm `i686-elf-gcc --version`, `i686-elf-ld --version`, `i686-elf-objcopy --version`, and `i686-elf-readelf --version` work. The GCC setup must be freestanding and headerless (`--target=i686-elf --without-headers --enable-languages=c`). The [OSDev GCC cross-compiler guide](https://wiki.osdev.org/GCC_Cross-Compiler) documents the Binutils/GCC build sequence; Arch's [cross-toolchain packaging guidance](https://wiki.archlinux.org/title/Cross-compiling_tools_package_guidelines) explains target-prefixed tool naming.

The project will fail with a direct missing-tool message instead of silently using host `gcc`. No Linux system headers or runtime are used by the kernel.

## Build, verify, run, and debug

```sh
make                     # Build boot stages, ELF kernel, flat payload, and floppy image
make bootloader          # Build the BIOS boot stages only
make kernel              # Build the ELF and raw kernel payload
make verify              # Check ELF target/entry, payload sizes, and disk placement
make run                 # Boot the complete image in QEMU
make debug               # Start QEMU paused with GDB stub on port 1234
make exception-test-no-error # Build a separate image that triggers #UD
make exception-test-error    # Build a separate image that triggers #GP
make vga-test                # Build a separate VGA driver self-test image
make keyboard-test           # Build a separate keyboard queue self-test image
make memory-test             # Build a separate PMM/VMM/heap test image
make shell-parser-test       # Run host-side parser and input-boundary tests
make shell-test              # Build a separate kernel shell self-test image
make clean               # Remove build/
```

The exception-test targets only build isolated test images. Run one at a time in QEMU; each intentionally prints a fatal diagnostic and halts:

```sh
qemu-system-i386 -drive format=raw,file=build/exception-test-no-error/solace.img,if=floppy -boot a -no-reboot
qemu-system-i386 -drive format=raw,file=build/exception-test-error/solace.img,if=floppy -boot a -no-reboot
qemu-system-i386 -drive format=raw,file=build/vga-test/solace.img,if=floppy -boot a
qemu-system-i386 -drive format=raw,file=build/keyboard-test/solace.img,if=floppy -boot a
qemu-system-i386 -drive format=raw,file=build/memory-test/solace.img,if=floppy -boot a
qemu-system-i386 -drive format=raw,file=build/shell-test/solace.img,if=floppy -boot a
```

The VGA test image checks character/string output, newline, carriage return, backspace (including at screen origin), scrolling, bottom-right wrapping, and rejected cursor boundaries, then displays `VGA driver self-test: PASS` and halts. The keyboard test image initializes the PS/2 controller, fills each bounded queue, verifies that the 65th entry is dropped while earlier entries remain readable, then displays `PS/2 keyboard queue self-test: PASS` and halts. For the normal interactive demonstration, run `make run` and type in the QEMU window. To keep the VGA window and capture COM1 diagnostics to a file, run:

The memory test image runs PMM allocation/free, double-free and reserved-page rejection, VMM mapping/translation/conflict/permissions/unmap/remap, TLB replacement, and heap alignment/growth/reuse/invalid-free/failure checks. It displays `[OK] PMM, paging/VMM, and heap tests` after passing. The shell test image checks command registration, empty and spaced arguments, the eight-argument limit, and line-buffer append/overflow/backspace behavior, then reports `Shell self-test: PASS`. These test targets build isolated images; the normal kernel does not perform intentional invalid accesses.

```sh
qemu-system-i386 -drive format=raw,file=build/solace.img,if=floppy -boot a \
  -serial file:build/solace-serial.log -no-reboot
```

The `build/solace-serial.log` file receives startup status, shell prompts, typed characters, and command output. QEMU's default PS/2 keyboard is the expected input device. Try `help`, `version`, `cpuinfo`, `meminfo`, and `uptime` at the `solace>` prompt.

Kernel compilation uses the `i686-elf-gcc` cross-compiler with 32-bit freestanding, no-PIE, no-stack-protector, no-runtime flags and warning checks. The linker and binary conversion use `i686-elf-ld` and `i686-elf-objcopy`. NASM assembles the BIOS stages and 32-bit entry object.

## VGA driver and startup screen

The VGA driver writes character/attribute words directly to text memory. It supports clearing the screen, configurable attributes, character and string output, hexadecimal values, cursor get/set, CR/LF, Tab, Backspace, wrapping, and scrolling. The kernel displays initialization status followed by the shell prompt; typed characters and command output are mirrored to serial when available.

## Verification status and limitations

`make verify` checks the normal image and isolated test images. `make shell-parser-test` covers empty and whitespace-only commands, in-place argument parsing, the eight-argument boundary, invalid API inputs, the 127-character line boundary, overflow rejection, and backspace recovery. The shell self-test image exercises command registration and line editing in the kernel. QEMU 11.1.4 was used to boot the interactive normal image and send keyboard input through its PS/2 device. The shell returned to its prompt after empty input, reported an unknown command, listed all eight commands, rejected arguments cleanly, and ran repeated commands. CPUID returned the QEMU processor vendor; `meminfo` reported the live 32,639-page E820 usable count, free/used pages, heap mapping, and page directory; `uptime` advanced using PIT ticks. VGA, keyboard queue, PMM/VMM/heap, and exception test image builds remain available.

Current limitations: E820 reports at most 32 descriptors; truncated or unavailable maps stop memory initialization instead of using a guessed fallback. Physical addressing is limited to 4 GiB, paging uses non-PAE 4 KiB pages, and the bootstrap keeps a broad supervisor identity map for the first 16 MiB. VMM has one kernel address space and no process isolation, page-table reclamation, demand paging, or page-fault recovery. The heap is a single-core first-fit allocator with a fixed 1 MiB virtual limit and no locking. The kernel shell has a fixed input buffer, eight-argument parser, no quoting or history, and commands currently take no arguments. The keyboard driver assumes an 8042-compatible PS/2 controller with translated Set 1 scan codes and a US keymap; most extended keys are ignored and queues drop newest entries when full. COM1 is polling-only and may be unavailable. VGA requires legacy text memory. Fatal exceptions halt. There is no USB, PCI enumeration, ACPI, APIC support, filesystem, multitasking, user mode, system calls, ELF loading, or networking. The PIT remains a basic tick source.

## Roadmap

- **v0.1.0 — First Boot:** initial BIOS boot sector.
- **v0.2.0 — Disk Loading:** two-stage BIOS boot.
- **v0.3.0 — Protected Mode Transition:** A20, GDT, and 32-bit entry.
- **v0.4.0 — C Kernel Integration:** freestanding C kernel and VGA text output.
- **v0.5.0 — Interrupt Management:** IDT, CPU exception reporting, remapped PIC, PIT, and timer ticks.
- **v0.6.0 — Device Drivers:** i386 port I/O, PS/2 keyboard, VGA editing, and COM1 serial.
- **v0.7.0 — Memory Management:** E820, PMM, non-PAE paging, VMM, and kernel heap.
- **v0.8.0 — Kernel Shell:** interactive kernel command line and system-information commands (current).
- **v0.9.0:** future milestone; scope to be defined.
