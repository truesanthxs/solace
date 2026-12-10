# Solace

Solace is an experimental operating system built from scratch, with a long-term goal of becoming a functional 32-bit x86 system. The project advances through small, testable milestones.

**Current development version:** v0.4.0 — C Kernel Integration

## Status

Version 0.4.0 adds the first freestanding i386 C kernel, an Assembly entry point, a linker script, BIOS kernel loading, and a minimal VGA text driver. The kernel is intended to display its own startup screen after Stage 2 transfers execution in 32-bit Protected Mode. It does not yet provide interrupts, memory management, drivers beyond VGA text output, or other operating-system services.

The `i686-elf` cross-compiler is required to build the kernel. It is not installed in the current development environment, so the complete kernel build and end-to-end QEMU verification remain pending until the toolchain is available. The build deliberately does not fall back to the host compiler.

## Architecture and boot sequence

1. BIOS loads the 512-byte Stage 1 boot sector at `0x7C00`.
2. Stage 1 saves the BIOS drive number, then loads the two-sector Stage 2 payload from CHS `0:0:2` into `0000:8000`.
3. Stage 2 initializes Real Mode, reads the fixed kernel reservation from disk one sector at a time through BIOS INT 13h, and retries failures. Kernel reads happen before Protected Mode.
4. Stage 2 enables and verifies A20, loads the flat GDT, sets `CR0.PE`, and far-jumps into 32-bit Protected Mode.
5. Stage 2 initializes the flat data selectors and stack, then jumps to the loaded kernel entry at `0x10000`.
6. The kernel Assembly `_start` reinitializes segment registers and the stack, clears `.bss`, and calls C `kernel_main` using the i386 cdecl calling convention.
7. The C kernel initializes the VGA driver, displays the startup screen, and halts. If `kernel_main` returns, the Assembly entry point halts safely.

The GDT uses selector `0x08` for 32-bit ring-0 code and `0x10` for ring-0 data. Stage 2 enables A20 through port `0x92`, verifies that low and high memory addresses no longer alias, and uses BIOS INT 15h as a fallback. A20 allows addressing above 1 MiB without wraparound; this milestone enables it before the mode transition even though the initial kernel is loaded below 1 MiB. BIOS interrupts are used only before entering Protected Mode.

## Memory layout

| Physical address | Use |
| --- | --- |
| `0x07C00`–`0x07DFF` | Stage 1 boot sector |
| Below `0x07C00` | Real Mode stack (`SS:SP = 0000:7C00`) |
| `0x08000`–`0x083FF` | Stage 2 two-sector load area; includes GDT |
| `0x10000`–`0x11FFF` | Kernel disk load reservation (8 KiB) |
| `0x10000` | Kernel `_start` and linker entry address |
| Up to `0x80000` | Maximum linked kernel memory end, enforced by the linker script |
| Below `0x90000` | Protected Mode stack; initial `ESP=0x90000` |
| `0xB8000`–`0xB8F9F` | 80x25 VGA text buffer |

The kernel reservation and memory limit keep the kernel clear of Stage 1, Stage 2/GDT, and the Protected Mode stack. The flat binary omits ELF `.bss`; `_start` clears the linker-provided BSS range before calling C code.

## Disk image layout

The build creates a 1.44 MB floppy image with 80 cylinders, 2 heads, 18 sectors per track, and 512 bytes per sector.

| LBA | CHS | Contents |
| --- | --- | --- |
| 0 | `0:0:1` | Stage 1, exactly 512 bytes, ending in `55 AA` |
| 1–2 | `0:0:2`–`0:0:3` | Stage 2, reserved size 1,024 bytes |
| 3–18 | `0:0:4` through `0:1:1` | Kernel, reserved size 8,192 bytes |
| 19 onward | Remaining floppy sectors | Zero-filled |

The shared build values are `STAGE2_SECTORS=2`, `KERNEL_START_LBA=3`, and `KERNEL_SECTORS=16`. Stage 2 reads each kernel sector separately and converts its LBA to CHS, so an individual BIOS read never crosses a track. The image builder rejects oversized payloads and verifies that every binary appears at the configured offset without truncation.

## Kernel structure

```text
boot/stage1/boot.asm              512-byte BIOS loader for Stage 2
boot/stage2/stage2.asm            Kernel disk reader and Protected Mode handoff
kernel/arch/i386/entry.asm        32-bit entry, BSS initialization, cdecl call
kernel/drivers/vga/vga.c          Minimal VGA text driver
kernel/drivers/vga/vga.h          VGA driver interface
kernel/include/types.h            Freestanding integer and size types
kernel/kernel.c                   C kernel_main and startup screen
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

The required `i686-elf-gcc`, `i686-elf-ld`, `i686-elf-objcopy`, and `i686-elf-readelf` tools are not present in this environment. Install Arch's cross-toolchain build prerequisites:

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
make                 # Build boot stages, ELF kernel, flat payload, and floppy image
make bootloader      # Build the BIOS boot stages only
make kernel          # Build the ELF and raw kernel payload
make verify          # Check ELF target/entry, payload sizes, and disk placement
make run             # Boot the complete image in QEMU
make debug           # Start QEMU paused with GDB stub on port 1234
make clean           # Remove build/
```

Kernel compilation uses the `i686-elf-gcc` cross-compiler with 32-bit freestanding, no-PIE, no-stack-protector, no-runtime flags and warning checks. The linker and binary conversion use `i686-elf-ld` and `i686-elf-objcopy`. NASM assembles the BIOS stages and 32-bit entry object.

## VGA driver and startup screen

The C driver writes character/attribute words directly to VGA memory. It supports clearing the 80x25 screen, setting an attribute, writing characters and strings, carriage returns, line breaks, automatic wrapping, and scrolling when output reaches the last row. The kernel screen reports version, architecture, BIOS boot mode, Protected Mode, C as the kernel language, and successful initialization.

## Verification status and limitations

Stage 1 and Stage 2 assemble successfully; Stage 1 remains exactly 512 bytes with the correct signature. The full v0.4.0 ELF, raw kernel, disk image, and QEMU handoff have not yet been built or run because the required `i686-elf` toolchain is missing. After installing it, run the commands above and inspect the ELF header and QEMU/GDB state before treating the milestone as verified.

This milestone adds no IDT, interrupt handlers, PIC/PIT, keyboard or mouse input, paging, memory manager, heap, filesystem, shell, multitasking, user mode, system calls, ELF loading, or networking. Interrupts remain disabled after the Protected Mode transition.

## Roadmap

- **v0.1.0 — First Boot:** initial BIOS boot sector.
- **v0.2.0 — Disk Loading:** two-stage BIOS boot.
- **v0.3.0 — Protected Mode Transition:** A20, GDT, and 32-bit entry.
- **v0.4.0 — C Kernel Integration:** freestanding C kernel and VGA startup screen (current; toolchain verification pending).
- **v0.5.0:** future milestone; scope to be defined.
