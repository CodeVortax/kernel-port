#!/usr/bin/env python3
"""Verify the C51 chainload boot_a image layout."""

from __future__ import annotations

import argparse
import struct
from pathlib import Path

PAGE_SIZE = 4096


def round_up(value: int, alignment: int) -> int:
    return (value + alignment - 1) & ~(alignment - 1)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--image", required=True, type=Path)
    parser.add_argument("--uboot-bin", required=True, type=Path)
    args = parser.parse_args()

    image = args.image.read_bytes()
    uboot = args.uboot_bin.read_bytes()
    if image[:8] != b"ANDROID!":
        raise SystemExit("boot_a image has no ANDROID! magic")
    if len(image) < PAGE_SIZE:
        raise SystemExit("boot_a image is smaller than one page")

    kernel_size, ramdisk_size, _os_version, header_size = struct.unpack_from("<4I", image, 8)
    header_version = struct.unpack_from("<I", image, 40)[0]
    if header_version != 4:
        raise SystemExit(f"expected boot header version 4, got {header_version}")
    if header_size != 1584:
        raise SystemExit(f"unexpected v4 header size {header_size}")
    if kernel_size != len(uboot):
        raise SystemExit(f"kernel size mismatch: image={kernel_size}, u-boot.bin={len(uboot)}")
    if ramdisk_size != PAGE_SIZE:
        raise SystemExit(f"expected 4 KiB dummy initramfs, got {ramdisk_size} bytes")

    kernel_offset = PAGE_SIZE
    ramdisk_offset = kernel_offset + round_up(kernel_size, PAGE_SIZE)
    if image[kernel_offset : kernel_offset + kernel_size] != uboot:
        raise SystemExit("kernel payload does not match u-boot.bin")
    dummy = image[ramdisk_offset : ramdisk_offset + PAGE_SIZE]
    if len(dummy) != PAGE_SIZE or dummy != b"\x00" * PAGE_SIZE:
        raise SystemExit("dummy initramfs is not 4096 zero bytes")
    expected_size = ramdisk_offset + PAGE_SIZE
    if len(image) != expected_size:
        raise SystemExit(f"unexpected boot_a size: expected {expected_size}, got {len(image)}")

    print(
        "verified header v4 boot_a image: "
        f"kernel={kernel_size} B, dummy-initramfs={ramdisk_size} B at offset {ramdisk_offset}, "
        f"total={len(image)} B"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
