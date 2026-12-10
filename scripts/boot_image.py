#!/usr/bin/env python3
"""Build and verify Solace's fixed-layout 1.44 MB BIOS floppy image."""

import argparse
from pathlib import Path
import sys

SECTOR_SIZE = 512
FLOPPY_SIZE = 1_474_560  # 80 cylinders * 2 heads * 18 sectors * 512 bytes
STAGE2_OFFSET = SECTOR_SIZE
BOOT_SIGNATURE = b"\x55\xaa"
FLOPPY_SECTORS = FLOPPY_SIZE // SECTOR_SIZE


def fail(message: str) -> None:
    raise ValueError(message)


def validate_inputs(
    stage1_path: Path,
    stage2_path: Path,
    kernel_path: Path,
    stage2_sectors: int,
    kernel_start_lba: int,
    kernel_sectors: int,
    kernel_load_address: int,
    kernel_memory_limit: int,
):
    if stage2_sectors < 1 or stage2_sectors > 17:
        fail("Stage 2 sector count must be between 1 and 17 for track 0, head 0.")
    stage1 = stage1_path.read_bytes()
    stage2 = stage2_path.read_bytes()
    if len(stage1) != SECTOR_SIZE:
        fail(f"Stage 1 must be exactly 512 bytes; found {len(stage1)}.")
    if stage1[510:512] != BOOT_SIGNATURE:
        fail("Stage 1 is missing the 55 AA BIOS boot signature at offsets 510-511.")
    capacity = stage2_sectors * SECTOR_SIZE
    if not stage2:
        fail("Stage 2 is empty.")
    if len(stage2) > capacity:
        fail(f"Stage 2 is {len(stage2)} bytes; reserved capacity is {capacity} bytes.")
    stage2_end_lba = 1 + stage2_sectors
    if kernel_start_lba != stage2_end_lba:
        fail(
            f"Kernel must begin at LBA {stage2_end_lba}, immediately after Stage 2; "
            f"configured LBA is {kernel_start_lba}."
        )
    if kernel_sectors < 1:
        fail("Kernel sector reservation must be at least one sector.")
    if kernel_start_lba + kernel_sectors > FLOPPY_SECTORS:
        fail("Kernel reservation extends beyond the 1.44 MB floppy image.")
    kernel = kernel_path.read_bytes()
    kernel_capacity = kernel_sectors * SECTOR_SIZE
    if not kernel:
        fail("Kernel binary is empty.")
    if len(kernel) > kernel_capacity:
        fail(f"Kernel is {len(kernel)} bytes; reserved capacity is {kernel_capacity} bytes.")
    if kernel_load_address < 0x10000:
        fail("Kernel load address overlaps the boot stages; use at least 0x10000.")
    if kernel_load_address % 16 != 0:
        fail("Kernel load address must be paragraph-aligned for the Real Mode loader.")
    if kernel_load_address + kernel_capacity > kernel_memory_limit:
        fail("Reserved kernel load area exceeds the configured safe memory limit.")
    return stage1, stage2, kernel


def build(args) -> None:
    stage1, stage2, kernel = validate_inputs(
        args.stage1,
        args.stage2,
        args.kernel,
        args.stage2_sectors,
        args.kernel_start_lba,
        args.kernel_sectors,
        args.kernel_load_address,
        args.kernel_memory_limit,
    )
    image = bytearray(FLOPPY_SIZE)
    image[:SECTOR_SIZE] = stage1
    image[STAGE2_OFFSET : STAGE2_OFFSET + len(stage2)] = stage2
    kernel_offset = args.kernel_start_lba * SECTOR_SIZE
    image[kernel_offset : kernel_offset + len(kernel)] = kernel
    args.image.parent.mkdir(parents=True, exist_ok=True)
    args.image.write_bytes(image)
    print(
        f"Built {args.image}: {FLOPPY_SIZE} bytes; Stage 1 at LBA 0, "
        f"Stage 2 at LBA 1 ({len(stage2)} bytes, {args.stage2_sectors} sectors), "
        f"kernel at LBA {args.kernel_start_lba} ({len(kernel)} bytes, "
        f"{args.kernel_sectors} sectors) loaded at 0x{args.kernel_load_address:05X}."
    )


def verify(args) -> None:
    stage1, stage2, kernel = validate_inputs(
        args.stage1,
        args.stage2,
        args.kernel,
        args.stage2_sectors,
        args.kernel_start_lba,
        args.kernel_sectors,
        args.kernel_load_address,
        args.kernel_memory_limit,
    )
    image = args.image.read_bytes()
    if len(image) != FLOPPY_SIZE:
        fail(f"Disk image must be {FLOPPY_SIZE} bytes; found {len(image)}.")
    if image[:SECTOR_SIZE] != stage1:
        fail("Disk image sector 0 does not match the Stage 1 binary.")
    start = STAGE2_OFFSET
    if image[start : start + len(stage2)] != stage2:
        fail("Disk image Stage 2 payload does not match the Stage 2 binary at LBA 1.")
    end = start + args.stage2_sectors * SECTOR_SIZE
    if any(image[start + len(stage2) : end]):
        fail("Unused bytes in the reserved Stage 2 sectors must be zero padded.")
    kernel_offset = args.kernel_start_lba * SECTOR_SIZE
    kernel_end = kernel_offset + args.kernel_sectors * SECTOR_SIZE
    if image[kernel_offset : kernel_offset + len(kernel)] != kernel:
        fail("Disk image kernel payload does not match the flat binary at its configured LBA.")
    if any(image[kernel_offset + len(kernel) : kernel_end]):
        fail("Unused bytes in the reserved kernel sectors must be zero padded.")
    if image[kernel_end:] != bytes(FLOPPY_SIZE - kernel_end):
        fail("Disk image contains unexpected data outside the boot stages.")
    print(
        f"Verified Stage 1 (512 bytes, signature 55 AA), Stage 2 "
        f"({len(stage2)}/{args.stage2_sectors * SECTOR_SIZE} bytes), kernel "
        f"({len(kernel)}/{args.kernel_sectors * SECTOR_SIZE} bytes at LBA "
        f"{args.kernel_start_lba}), and 1.44 MB image layout: {args.image}."
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("build", "verify"))
    parser.add_argument("--stage1", type=Path, required=True)
    parser.add_argument("--stage2", type=Path, required=True)
    parser.add_argument("--kernel", type=Path, required=True)
    parser.add_argument("--image", type=Path, required=True)
    parser.add_argument("--stage2-sectors", type=int, required=True)
    parser.add_argument("--kernel-start-lba", type=int, required=True)
    parser.add_argument("--kernel-sectors", type=int, required=True)
    parser.add_argument("--kernel-load-address", type=lambda value: int(value, 0), required=True)
    parser.add_argument("--kernel-memory-limit", type=lambda value: int(value, 0), required=True)
    args = parser.parse_args()
    try:
        (build if args.action == "build" else verify)(args)
    except (OSError, ValueError) as exc:
        print(f"Error: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
