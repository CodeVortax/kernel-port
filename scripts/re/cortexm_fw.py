#!/usr/bin/env python3
"""Raw Cortex-M firmware helper for the Unisoc WCN/gnss modem blobs.

The blobs are raw vector-table images, not ELF files. This script parses the
vector table, disassembles ranges, and scans Thumb LDR-literal references to
recover the embedded source-file/function string map.
"""

from __future__ import annotations

import argparse
import json
import sys

import capstone
from capstone import CS_ARCH_ARM, CS_MODE_LITTLE_ENDIAN, CS_MODE_MCLASS, CS_MODE_THUMB, Cs


EXC_NAMES = [
    "initial-sp", "reset", "nmi", "hardfault", "memmanage", "busfault",
    "usagefault", "reserved-7", "reserved-8", "reserved-9", "reserved-10",
    "svcall", "debugmon", "reserved-13", "pendsv", "systick",
]


def load_image(path: str) -> bytes:
    with open(path, "rb") as fh:
        return fh.read()


def make_disassembler() -> Cs:
    md = Cs(CS_ARCH_ARM, CS_MODE_THUMB | CS_MODE_MCLASS | CS_MODE_LITTLE_ENDIAN)
    md.detail = True
    return md


def thumb_addr(value: int) -> int:
    return value & ~1


def in_image(addr: int, base: int, size: int) -> bool:
    return base <= addr < base + size


def parse_vectors(data: bytes) -> list[int]:
    words = []
    for off in range(0, min(len(data), 0x400), 4):
        words.append(int.from_bytes(data[off:off + 4], "little"))
    return words


def vector_entries(words: list[int], base: int, size: int) -> list[tuple[int, int]]:
    entries = [(0, words[0])]
    for idx in range(1, len(words)):
        value = words[idx]
        if idx < 16:
            entries.append((idx, value))
            continue
        # A Thumb handler pointer is odd and inside the loaded image. Stop at
        # the first slot that is clearly data (the vector table is contiguous).
        if not (value & 1) or not in_image(thumb_addr(value), base, size):
            break
        entries.append((idx, value))
    return entries


def infer_base(words: list[int], explicit: str | None) -> int:
    if explicit and explicit != "auto":
        return int(explicit, 0)
    if len(words) < 2:
        raise SystemExit("image too small for a vector table")
    reset = thumb_addr(words[1])
    return reset & ~0xffff


def make_string_slot_map(data: bytes, base: int) -> dict[int, tuple[int, str]]:
    """Find aligned words that point at plausible printable strings."""
    slots: dict[int, tuple[int, str]] = {}
    size = len(data)
    for off in range(0, size - 4, 4):
        value = int.from_bytes(data[off:off + 4], "little")
        if not in_image(value, base, size):
            continue
        toff = value - base
        raw = data[toff:toff + 128]
        end = 0
        while end < len(raw):
            ch = raw[end]
            if ch in (0, 10, 13):
                break
            if 32 <= ch < 127 or ch == 9:
                end += 1
                continue
            break
        if end < 4:
            continue
        text = raw[:end].decode("ascii", "replace").strip()
        if len(text) < 4:
            continue
        # Drop accidental matches in binary data such as random register dumps.
        if sum(c.isalnum() or c in " _:.,%/-" for c in text) < max(4, len(text) * 2 // 3):
            continue
        slots[base + off] = (value, text)
    return slots


def scan_ldr_string_refs(md: Cs, data: bytes, base: int, slots: dict[int, tuple[int, str]]) -> list[dict]:
    """Scan every Thumb LDR-literal encoding and resolve it against slots."""
    refs: list[dict] = []
    size = len(data)
    for off in range(0, size - 2, 2):
        h = int.from_bytes(data[off:off + 2], "little")
        # 16-bit LDR Rt,[pc,#imm8*4]: 01001 Rt imm8.
        # 32-bit LDR.W Rt,[pc,#imm12]: first halfword 0xf8df/0xf85f.
        if not ((h & 0xf800) == 0x4800 or h in (0xf8df, 0xf85f)):
            continue
        insns = list(md.disasm(data[off:off + 4], base + off, count=1))
        if not insns:
            continue
        ins = insns[0]
        for op in ins.operands:
            if op.type != capstone.CS_OP_MEM or md.reg_name(op.mem.base) != "pc":
                continue
            lit = ((ins.address + 4) & ~3) + op.mem.disp
            slot = slots.get(lit)
            if slot is None:
                continue
            target, text = slot
            refs.append({
                "code": f"0x{ins.address:08x}",
                "literal": f"0x{lit:08x}",
                "string_addr": f"0x{target:08x}",
                "string": text,
            })
    return refs


def cmd_info(args) -> int:
    data = load_image(args.file)
    words = parse_vectors(data)
    base = infer_base(words, args.base)
    entries = vector_entries(words, base, len(data))
    print(f"file        : {args.file}")
    print(f"size        : {len(data)} (0x{len(data):x})")
    base_note = " (inferred)" if args.base == "auto" else ""
    print(f"link base   : 0x{base:08x}{base_note}")
    print(f"initial SP  : 0x{entries[0][1]:08x}")
    for idx, value in entries[1:16]:
        print(f"vec[{idx:2d}] {EXC_NAMES[idx]:<10}: 0x{value:08x} -> 0x{thumb_addr(value):08x}")
    irq_entries = entries[16:]
    print(f"external IRQ entries: {len(irq_entries)} (slots 16..{15 + len(irq_entries)})")
    if irq_entries:
        print(f"first IRQ handler: 0x{thumb_addr(irq_entries[0][1]):08x}; "
              f"last: 0x{thumb_addr(irq_entries[-1][1]):08x}")
    return 0


def cmd_disasm(args) -> int:
    data = load_image(args.file)
    base = infer_base(parse_vectors(data), args.base)
    md = make_disassembler()
    addr = int(args.addr, 0)
    count = 0
    for ins in md.disasm(data[addr - base:], addr):
        print(f"0x{ins.address:08x}: {ins.bytes.hex():<10} {ins.mnemonic:<8} {ins.op_str}")
        count += 1
        if count >= args.count:
            break
    return 0


def cmd_xrefs(args) -> int:
    data = load_image(args.file)
    base = infer_base(parse_vectors(data), args.base)
    md = make_disassembler()
    slots = make_string_slot_map(data, base)
    refs = scan_ldr_string_refs(md, data, base, slots)

    # A literal slot can be loaded from multiple instructions; the string
    # address is the resolved literal slot, not every duplicate pool entry.
    refs_by_text: dict[str, list[dict]] = {}
    for ref in refs:
        refs_by_text.setdefault(ref["string"], []).append(ref)

    print(f"string literal slots : {len(slots)}")
    print(f"LDR string refs      : {len(refs)} ({len(refs_by_text)} unique strings)")
    printed = 0
    for text, text_refs in sorted(refs_by_text.items(), key=lambda kv: (-len(kv[1]), kv[0])):
        if args.pattern and args.pattern.lower() not in text.lower():
            continue
        if args.max_strings is not None and printed >= args.max_strings:
            break
        sites = ", ".join(r["code"] for r in text_refs[:8])
        more = "" if len(text_refs) <= 8 else f" (+{len(text_refs) - 8})"
        print(f"  {sites}{more}: {text!r} @ {text_refs[0]['string_addr']}")
        printed += 1

    if args.json:
        ordered = sorted(refs_by_text.items(), key=lambda kv: (-len(kv[1]), kv[0]))
        with open(args.json, "w") as fh:
            json.dump({
                "file": args.file,
                "base": f"0x{base:08x}",
                "string_literal_slots": len(slots),
                "ldr_refs": len(refs),
                "strings": [
                    {"string": text, "refs": text_refs}
                    for text, text_refs in ordered
                ],
            }, fh, indent=2)
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="cmd", required=True)

    info = sub.add_parser("info", help="parse Cortex-M vector table")
    info.add_argument("file")
    info.add_argument("--base", default="auto", help="link base, or 'auto'")
    info.set_defaults(func=cmd_info)

    dis = sub.add_parser("disasm", help="disassemble from an address")
    dis.add_argument("file")
    dis.add_argument("--base", default="auto")
    dis.add_argument("--addr", required=True)
    dis.add_argument("--count", type=int, default=60)
    dis.set_defaults(func=cmd_disasm)

    xrefs = sub.add_parser("xrefs", help="map LDR-literal references to strings")
    xrefs.add_argument("file")
    xrefs.add_argument("--base", default="auto")
    xrefs.add_argument("--pattern", help="only print strings containing this text")
    xrefs.add_argument("--max-strings", type=int, default=40)
    xrefs.add_argument("--json", help="write all results as JSON")
    xrefs.set_defaults(func=cmd_xrefs)

    args = parser.parse_args()
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())
