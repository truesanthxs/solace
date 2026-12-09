# Solace

Solace is an experimental operating system built from scratch, with a long-term goal of becoming a functional 32-bit x86 system. The project advances through small, tested milestones.

**Current development version:** v0.3.0 — Protected Mode Transition

## Status

The BIOS boot path now loads a second-stage assembly program, enables and verifies the A20 line, loads a flat Global Descriptor Table, and transitions the CPU from 16-bit Real Mode to 32-bit Protected Mode. Stage 2 initializes 32-bit segment registers and a stack, writes a status screen directly to VGA text memory, and halts. This milestone does not contain a C kernel.

## What changed in v0.3.0

- Added A20 enablement through the fast A20 gate, with a BIOS INT 15h fallback and an address-alias verification.
- Added a flat GDT with ring-0 32-bit code and data descriptors.
- Added the Protected Mode transition, 32-bit stack, and direct VGA text output.
- Expanded the Stage 2 reservation from one to two floppy sectors to fit the transition code.
- Extended verification and documentation for the updated disk and memory layouts.

## Technologies and dependencies

- x86 BIOS boot, 16-bit Real Mode, and 32-bit Protected Mode
- NASM flat-binary assembler
- GNU Make
- QEMU system emulator
- Python 3 for image construction and verification

On Debian or Ubuntu, install the required tools with:

```sh
sudo apt update
sudo apt install nasm make python3 qemu-system-x86
```

## Build and verify

```sh
make
make verify
```

The build assembles Stage 1 and Stage 2 and creates `build/solace.img`, a 1.44 MB floppy image. Verification checks the 512-byte Stage 1 size and `55 AA` signature, Stage 2's two-sector size limit, image capacity, exact stage placement, reserved-sector padding, and zero-filled remaining image.

## Run and debug in QEMU

```sh
make run
```

QEMU boots the floppy image with its legacy BIOS. The Protected Mode success screen is written by 32-bit code directly to VGA text memory at `0xB8000`. The system halts after printing the screen; close QEMU to exit.

To start a paused QEMU VM with a GDB stub on port 1234 and an interrupt/reset log:

```sh
make debug
```

Connect GDB to `localhost:1234` and continue execution to debug the boot path.

## Boot sequence

1. The BIOS loads Stage 1 at physical address `0x7C00` and starts in 16-bit Real Mode.
2. Stage 1 initializes the real-mode segments and stack, saves the BIOS boot drive from `DL`, and reads two sectors from floppy CHS `0:0:2` using INT 13h. It retries failed reads and reports an error if loading cannot complete.
3. Stage 1 loads Stage 2 at `0000:8000` and transfers control with a far jump.
4. Stage 2 initializes its real-mode environment and selects BIOS text mode. It enables A20 through port `0x92` (clearing the reset bit), verifies that addresses `0x00000500` and `0x100500` do not alias, and tries BIOS INT 15h `AX=2401h` if verification fails.
5. Stage 2 loads the GDT, sets `CR0.PE`, and makes a far jump to the 32-bit code selector. It loads all data segment registers, sets `ESP`, and writes the success display without BIOS calls.
6. The CPU remains in 32-bit Protected Mode with interrupts disabled and halts safely.

A20 permits the processor to address memory above 1 MiB without wrapping through the 1 MiB boundary. The verifier saves and restores the probe bytes, so checking the A20 line leaves the tested memory unchanged.

## GDT

The GDT contains three entries and has a 24-byte limit:

| Selector | Descriptor | Base | Effective limit | Access | Flags |
| --- | --- | --- | --- | --- | --- |
| `0x00` | Null | — | — | — | — |
| `0x08` | Ring-0 32-bit code | `0x00000000` | 4 GiB | `0x9A` | `0xC` (4 KiB granularity, 32-bit default size) |
| `0x10` | Ring-0 32-bit data | `0x00000000` | 4 GiB | `0x92` | `0xC` (4 KiB granularity, 32-bit default size) |

Both descriptors use a 20-bit limit of `0xFFFFF`, expanded to 4 GiB by the granularity flag. The GDT is stored in the loaded Stage 2 binary and its linear base is supplied to `LGDT`.

## Disk layout

The image uses standard 1.44 MB floppy geometry: 80 cylinders, 2 heads, 18 sectors per track, and 512 bytes per sector.

| Location | Contents |
| --- | --- |
| LBA 0 / CHS `0:0:1` | 512-byte Stage 1 boot sector and `55 AA` signature |
| LBA 1–2 / CHS `0:0:2`–`0:0:3` | Stage 2 binary, padded to two sectors |
| Remaining sectors | Zero-filled |

The Stage 2 binary must fit in the 1,024-byte reservation. The build passes the same `STAGE2_SECTORS=2` value to Stage 1 and the image builder; oversized payloads are rejected instead of truncated.

## Memory layout

| Physical address | Use |
| --- | --- |
| `0x00000`–`0x004FF` | Real-mode low memory and BIOS data area |
| `0x00500` and `0x100500` | Temporary A20 alias probe bytes; saved and restored |
| `0x07C00`–`0x07DFF` | Stage 1 boot sector |
| Below `0x07C00` | Downward-growing Real Mode stack (`SS:SP = 0000:7C00`) |
| `0x08000`–`0x083FF` | Stage 2 load reservation (1,024 bytes) |
| Within Stage 2 | GDT and GDT pointer; current QEMU GDT base `0x08158` |
| Below `0x90000` | Downward-growing Protected Mode stack; initial `ESP=0x90000` |
| `0xB8000`–`0xB8F9F` | 80x25 VGA text buffer |

The Protected Mode stack is in conventional RAM below the 640 KiB VGA/ROM region and does not overlap either boot stage or the GDT. No memory manager is present.

## Project structure

```text
boot/stage1/boot.asm    BIOS boot sector and disk reader
boot/stage2/stage2.asm  A20, GDT, Protected Mode entry, and VGA status output
scripts/boot_image.py   Build and verify the floppy image
Makefile                Assemble, verify, run, debug, and clean targets
README.md               Project status and implementation notes
LICENSE                 MIT license
.gitignore              Excludes generated artifacts
build/                  Generated files (not tracked)
```

## Verification results

The v0.3.0 implementation was built and verified with NASM, Make, Python, and QEMU. QEMU displayed the requested VGA screen and remained in its halt loop. Its monitor reported `CR0=0x00000011` (PE set, paging clear), `CS=0x0008` with a 32-bit code descriptor, `DS/ES/FS/GS/SS=0x0010`, `ESP=0x00090000`, and `A20=1`. It also reported the loaded GDT at `0x00008150` with limit `0x0017`.

## Limitations and roadmap

The system remains a small assembly boot path. It has no IDT or interrupt handlers; interrupts stay disabled after the transition. There is no C kernel, paging, memory management, kernel heap, device driver, filesystem, multitasking, user mode, system call, or shell. The display is a minimal VGA text writer, and A20 support is verified only in the current BIOS/QEMU environment.

- **v0.1.0 — First Boot:** initial BIOS boot sector.
- **v0.2.0 — Disk Loading:** two-stage BIOS boot and fixed-location Stage 2.
- **v0.3.0 — Protected Mode Transition:** A20, GDT, 32-bit entry, and VGA status display (current).
- **v0.4.0:** future milestone; scope to be defined.
