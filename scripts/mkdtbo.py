#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
#
# Wrap a raw FDT in the one-entry Android DTBO container used by this phone's
# stock vendor_boot.img:
#
#   0x00  dt_table_header (32 bytes, big endian)
#   0x20  dt_table_entry  (32 bytes, big endian)
#   0x40  FDT
#
# The stock wrapper uses page_size 2048 but puts the FDT at offset 64 without
# padding.  Replicate that exactly; the bootloader is known to accept it.
#
# Host-side only.  Termux has python3, so the wrapper itself can be built and
# checked here, but pack-fork-images.sh needs mkbootimg from the host.

import argparse
import struct
import sys

DTBO_MAGIC = 0xD7B7AB1E
FDT_MAGIC = b"\xd0\r\xfe\xed"

HEADER_SIZE = 32
ENTRY_SIZE = 32
ENTRY_COUNT = 1
ENTRIES_OFFSET = HEADER_SIZE
FDT_OFFSET = HEADER_SIZE + ENTRY_SIZE


def main() -> int:
    ap = argparse.ArgumentParser(description="wrap an FDT in the stock DTBO container")
    ap.add_argument("dtb", help="raw FDT/DTB to wrap")
    ap.add_argument("-o", "--output", required=True, help="DTBO image to write")
    ap.add_argument("--page-size", type=lambda s: int(s, 0), default=2048,
                    help="dt_table_header.page_size (stock: 2048)")
    ap.add_argument("--id", type=lambda s: int(s, 0), default=0,
                    help="dt_table_entry.id (stock: 0)")
    ap.add_argument("--rev", type=lambda s: int(s, 0), default=0,
                    help="dt_table_entry.rev (stock: 0)")
    args = ap.parse_args()

    with open(args.dtb, "rb") as f:
        fdt = f.read()

    if fdt[:4] != FDT_MAGIC:
        print(f"{args.dtb}: not an FDT (magic {fdt[:4]!r})", file=sys.stderr)
        return 1
    if len(fdt) >= 0x100000000:
        print(f"{args.dtb}: FDT too large for a DTBO entry", file=sys.stderr)
        return 1

    total_size = FDT_OFFSET + len(fdt)
    header = struct.pack(
        ">8I",
        DTBO_MAGIC,
        total_size,
        HEADER_SIZE,
        ENTRY_SIZE,
        ENTRY_COUNT,
        ENTRIES_OFFSET,
        args.page_size,
        0,  # version
    )
    # dt_table_entry: dt_size, dt_offset, id, rev, custom[4] (all zero).
    entry = struct.pack(
        ">8I",
        len(fdt),
        FDT_OFFSET,
        args.id,
        args.rev,
        0,
        0,
        0,
        0,
    )

    with open(args.output, "wb") as f:
        f.write(header)
        f.write(entry)
        f.write(fdt)

    print(f"{args.output}: {total_size} bytes (FDT {len(fdt)} at {FDT_OFFSET})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
