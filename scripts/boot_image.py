#!/usr/bin/env python3
"""Build and verify Solace's fixed-layout 1.44 MB BIOS floppy image."""

import argparse
from pathlib import Path
import sys

SECTOR_SIZE = 512
FLOPPY_SIZE = 1_474_560  # 80 cylinders * 2 heads * 18 sectors * 512 bytes
STAGE2_OFFSET = SECTOR_SIZE
BOOT_SIGNATURE = b"\x55\xaa"


def fail(message: str) -> None:
    raise ValueError(message)


def validate_inputs(stage1_path: Path, stage2_path: Path, stage2_sectors: int):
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
    return stage1, stage2


def build(args) -> None:
    stage1, stage2 = validate_inputs(args.stage1, args.stage2, args.stage2_sectors)
    image = bytearray(FLOPPY_SIZE)
    image[:SECTOR_SIZE] = stage1
    image[STAGE2_OFFSET : STAGE2_OFFSET + len(stage2)] = stage2
    args.image.parent.mkdir(parents=True, exist_ok=True)
    args.image.write_bytes(image)
    print(
        f"Built {args.image}: {FLOPPY_SIZE} bytes; Stage 1 at LBA 0, "
        f"Stage 2 at LBA 1 ({len(stage2)} bytes, {args.stage2_sectors} sector(s) reserved)."
    )


def verify(args) -> None:
    stage1, stage2 = validate_inputs(args.stage1, args.stage2, args.stage2_sectors)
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
    if image[end:] != bytes(FLOPPY_SIZE - end):
        fail("Disk image contains unexpected data outside the boot stages.")
    print(
        f"Verified Stage 1 (512 bytes, signature 55 AA), Stage 2 "
        f"({len(stage2)}/{args.stage2_sectors * SECTOR_SIZE} bytes), and "
        f"1.44 MB image layout: {args.image}."
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("build", "verify"))
    parser.add_argument("--stage1", type=Path, required=True)
    parser.add_argument("--stage2", type=Path, required=True)
    parser.add_argument("--image", type=Path, required=True)
    parser.add_argument("--stage2-sectors", type=int, required=True)
    args = parser.parse_args()
    try:
        (build if args.action == "build" else verify)(args)
    except (OSError, ValueError) as exc:
        print(f"Error: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
