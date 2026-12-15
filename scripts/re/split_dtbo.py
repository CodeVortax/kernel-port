#!/usr/bin/env python3
"""Split an Android dtbo.img (dt_table) into its individual overlay DTBs.

Format: 32-byte header, then one 32-byte entry per overlay, then the blobs.
All fields are big-endian.
"""
import os
import struct
import sys


def main(path, outdir):
    data = open(path, "rb").read()
    magic, total, hdr_sz, entry_sz, entry_cnt, entry_off, page_sz, ver = \
        struct.unpack(">8I", data[:32])
    if magic != 0xD7B7AB1E:
        sys.exit(f"{path}: not a dt_table (magic 0x{magic:08x})")
    print(f"entries={entry_cnt} entry_size={entry_sz} entry_off={entry_off} "
          f"page={page_sz} version={ver}")

    os.makedirs(outdir, exist_ok=True)
    for i in range(entry_cnt):
        base = entry_off + i * entry_sz
        # AOSP dt_table_entry: dtb_size, dtb_offset, id, rev, custom[4]
        (size, off, id_, rev) = struct.unpack(">4I", data[base:base + 16])
        # dtb_offset is measured from the start of the image, not page-aligned
        blob = data[off:off + size]
        name = os.path.join(outdir, f"overlay-{i}-id{id_}-rev{rev}.dtb")
        with open(name, "wb") as f:
            f.write(blob)
        hdr = ""
        if len(blob) > 8:
            m = struct.unpack(">I", blob[:4])[0]
            hdr = f"fdt_magic=0x{m:08x}"
        print(f"  [{i}] size={size} off={off} id={id_} rev={rev} -> {name} {hdr}")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else "dtbo-split")
