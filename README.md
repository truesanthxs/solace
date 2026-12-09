# Solace

Solace is an experimental operating system built from scratch, with a long-term goal of becoming a functional 32-bit x86 system. The project develops one small, testable milestone at a time.

**Current development version:** v0.2.0 — Disk Loading

## Status

Solace v0.2.0 implements a two-stage legacy BIOS boot process. Stage 1 occupies the 512-byte boot sector, reads Stage 2 from the next floppy sector through BIOS INT 13h, and transfers control to it. Stage 2 runs in 16-bit real mode, displays a success screen through BIOS video services, and halts. No kernel is loaded or implemented.

## What changed in v0.2.0

- Added an independent 16-bit Stage 2 bootloader.
- Added CHS floppy disk reading with three attempts and a disk reset between failures.
- Added a fixed 1.44 MB floppy image builder and integrity checks.
- Added a QEMU debug target and documented the disk and memory layouts.

## Goals

- Learn and document the layers involved in booting a custom x86 operating system.
- Keep each milestone small, verifiable, and understandable.
- Build low-level components directly rather than replacing them with a bootloader framework or existing kernel.

## Technologies

- x86 16-bit real mode and legacy BIOS services
- NASM flat-binary assembler
- GNU Make
- QEMU system emulator
- Python 3 for image construction and verification

## Dependencies

Install NASM, GNU Make, Python 3, and QEMU with the i386 system emulator. On Debian or Ubuntu:

```sh
sudo apt update
sudo apt install nasm make python3 qemu-system-x86
```

## Build

From the repository root:

```sh
make
```

This assembles both stages, validates the boot-sector size and signature, and writes `build/solace.img` as a 1.44 MB floppy image. Stage 2 is limited to the configured reserved sector count; the default is one sector (512 bytes).

Run all binary and image layout checks explicitly with:

```sh
make verify
```

The image verifier checks the exact floppy size, the Stage 1 bytes and signature at LBA 0, the Stage 2 payload at LBA 1, the reserved-sector padding, and the remaining zero-filled image.

## Run and debug in QEMU

```sh
make run
```

QEMU boots the image as a floppy using its legacy BIOS. Stage 1 prints a loading message, reads Stage 2, and jumps to it. Stage 2 prints the v0.2.0 success screen and halts. Close the QEMU window to exit.

For a paused QEMU instance with a GDB stub on TCP port 1234 and an interrupt/reset log at `build/qemu-debug.log`:

```sh
make debug
```

The VM starts paused; connect a GDB session to `localhost:1234` to begin execution.

## Boot process

1. BIOS loads disk sector 0 to physical address `0x7C00` and enters 16-bit real mode.
2. Stage 1 normalizes `CS`, initializes `DS`, `ES`, `SS`, and `SP`, and saves the BIOS boot drive from `DL`.
3. Stage 1 uses BIOS INT 13h, function `AH=02h`, to read the configured number of sectors from CHS cylinder 0, head 0, sector 2. It retries up to three times, resetting the disk between failures.
4. After a successful read, Stage 1 makes a far jump to `0000:8000`. If all reads fail, it displays an error and halts.
5. Stage 2 initializes its own real-mode segments and stack, sets text mode, displays its success message, and halts.

## Disk layout

The image uses standard 1.44 MB floppy geometry: 80 cylinders, 2 heads, 18 sectors per track, and 512 bytes per sector.

| Location | Contents |
| --- | --- |
| LBA 0 / CHS 0:0:1 | 512-byte Stage 1 boot sector, ending in signature `55 AA` |
| LBA 1 / CHS 0:0:2 | Stage 2 binary, padded to the configured reserved-sector count |
| Remaining sectors | Zero-filled |

The default `STAGE2_SECTORS=1` reserves 512 bytes. Stage 1 and the image builder receive the same Make variable, and image construction fails if Stage 2 exceeds that capacity. The read begins at sector 2 and remains on the first track; the builder limits the count to 17 sectors maximum.

## Memory layout

| Physical address | Use |
| --- | --- |
| `0x00000` and low memory | BIOS data and real-mode memory |
| `0x07C00`–`0x07DFF` | Stage 1 boot sector |
| Below `0x07C00` | Downward-growing stack (`SS:SP = 0000:7C00`) |
| `0x08000` onward | Stage 2 load area (`0000:8000`) |

Stage 2 is limited so it cannot overlap the boot sector or stack. The image currently reserves one sector; both stages remain well below the conventional-memory ceiling.

## Project structure

```text
boot/stage1/boot.asm    BIOS boot sector and disk reader
boot/stage2/stage2.asm  Independent second-stage loader
scripts/boot_image.py   Build and verify the floppy image
Makefile                Assemble, verify, run, debug, and clean targets
README.md               Project status and instructions
LICENSE                 MIT license
.gitignore              Excludes generated artifacts
build/                  Generated files (not tracked)
```

## Limitations

Both stages execute in 16-bit real mode and depend on BIOS disk and video services. Stage 1 currently assumes the documented floppy CHS geometry and a fixed Stage 2 location. This release does not contain a kernel or implement protected mode, GDT, IDT, paging, memory management, interrupt handling, device drivers, multitasking, a filesystem, ELF loading, user mode, system calls, or a shell.

## Roadmap

- **v0.1.0 — First Boot:** initial BIOS boot sector and startup screen.
- **v0.2.0 — Disk Loading:** two-stage BIOS boot and fixed-location Stage 2 loading (current).
- **v0.3.0 — Protected Mode:** planned; not implemented.
- Later milestones may define kernel and other operating-system facilities after their scope is reviewed.
