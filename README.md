# Solace

Solace is an experimental operating system built from scratch, with a long-term goal of becoming a functional 32-bit x86 system. The project develops one small, testable milestone at a time.

**Current development version:** v0.1.0 — First Boot

## Status

Version 0.1.0 contains only an initial BIOS boot sector. It initializes a real-mode stack and segment environment, selects BIOS text mode, prints a Solace startup screen, and halts. It does not load another stage or contain a kernel.

## Goals

- Learn and document the layers involved in booting a custom x86 operating system.
- Keep each milestone small, verifiable, and understandable.
- Build low-level components directly rather than replacing them with a bootloader framework or existing kernel.

## Technologies

- x86 16-bit real mode and legacy BIOS services
- NASM flat-binary assembler
- GNU Make
- QEMU system emulator
- Python 3 for boot-sector verification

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

This assembles `boot/stage1/boot.asm` into a raw 512-byte boot sector, verifies its size and `55 AA` signature, and copies it to `build/solace.img` as a one-sector floppy image.

Run verification explicitly at any time:

```sh
make verify
```

## Run in QEMU

```sh
make run
```

QEMU starts the image as a floppy using its legacy BIOS. The bootloader prints the startup screen and then halts in a loop. Close the QEMU window to exit.

## Project structure

```text
boot/stage1/boot.asm   Initial BIOS boot sector
Makefile              Assemble, verify, run, and clean targets
README.md             Project status and instructions
LICENSE               MIT license
.gitignore            Excludes generated artifacts
build/                Generated files (not tracked)
```

## Limitations

This milestone depends on BIOS-provided video services and runs only in 16-bit real mode. The image contains one boot sector and has no disk-loading logic, second stage, kernel, protected mode, interrupt tables, memory manager, drivers, filesystem, multitasking, or shell. The text screen is not a graphical interface.

## Roadmap

- **v0.1.0 — First Boot:** initial BIOS boot sector and startup screen (current).
- **v0.2.0 — Disk Loading:** planned next milestone; not implemented.
- Later milestones may introduce further x86 operating-system facilities after their scope is defined and reviewed.
