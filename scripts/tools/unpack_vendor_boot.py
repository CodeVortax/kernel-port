#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Minimal unpacker for Android vendor_boot v4 images.

Only the fields this project needs are extracted: the vendor ramdisk,
the DTB and the bootconfig.  It deliberately refuses other header
versions instead of guessing their layout.
"""

import argparse
import os
import struct
import sys

MAGIC = b"VNDRBOOT"
HEADER_V4_SIZE = 2128


def align(value, alignment):
    return (value + alignment - 1) & ~(alignment - 1)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--boot-img", required=True,
                        help="vendor_boot.img to unpack")
    parser.add_argument("--out", required=True,
                        help="output directory")
    args = parser.parse_args()

    with open(args.boot_img, "rb") as f:
        blob = f.read()

    if len(blob) < HEADER_V4_SIZE or blob[:8] != MAGIC:
        sys.exit(f"{args.boot_img}: not a vendor_boot image")

    (version, page_size, _kernel_addr, _ramdisk_addr,
     vendor_ramdisk_size) = struct.unpack_from("<5I", blob, 8)
    if version != 4:
        sys.exit(f"{args.boot_img}: unsupported vendor_boot header v{version}")
    if page_size < 512 or page_size & (page_size - 1):
        sys.exit(f"{args.boot_img}: bad page size {page_size}")

    # Header field offsets follow the AOSP vendor_boot v4 layout:
    # magic[8], version, page_size, kernel_addr, ramdisk_addr,
    # vendor_ramdisk_size, cmdline[2048], tags_addr, name[16],
    # header_size, dtb_size, dtb_addr, table_size, table_num,
    # table_entry_size, bootconfig_size.
    header_size = struct.unpack_from("<I", blob, 2096)[0]
    dtb_size = struct.unpack_from("<I", blob, 2100)[0]
    table_size, _table_num, _entry_size, bootconfig_size = \
        struct.unpack_from("<4I", blob, 2112)

    if header_size != HEADER_V4_SIZE:
        sys.exit(f"{args.boot_img}: unexpected v4 header size {header_size}")

    off = page_size
    vendor_ramdisk = blob[off:off + vendor_ramdisk_size]
    off += align(vendor_ramdisk_size, page_size)
    dtb = blob[off:off + dtb_size]
    off += align(dtb_size, page_size)
    off += align(table_size, page_size)
    bootconfig = blob[off:off + bootconfig_size]

    if len(vendor_ramdisk) != vendor_ramdisk_size:
        sys.exit(f"{args.boot_img}: truncated vendor ramdisk")
    if len(dtb) != dtb_size:
        sys.exit(f"{args.boot_img}: truncated dtb")
    if len(bootconfig) != bootconfig_size:
        sys.exit(f"{args.boot_img}: truncated bootconfig")

    os.makedirs(args.out, exist_ok=True)
    with open(os.path.join(args.out, "vendor_ramdisk00"), "wb") as f:
        f.write(vendor_ramdisk)
    with open(os.path.join(args.out, "dtb"), "wb") as f:
        f.write(dtb)
    with open(os.path.join(args.out, "bootconfig"), "wb") as f:
        f.write(bootconfig)

    print(f"vendor_ramdisk00: {vendor_ramdisk_size} bytes")
    print(f"dtb:              {dtb_size} bytes")
    print(f"bootconfig:       {bootconfig_size} bytes")


if __name__ == "__main__":
    main()
