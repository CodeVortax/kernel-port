#!/usr/bin/env python3
"""Raw Cortex-M firmware helper for the Unisoc WCN/gnss modem blobs.

The blobs are raw vector-table images, not ELF files. This script parses the
vector table, disassembles ranges, and scans Thumb LDR-literal references to
recover the embedded source-file/function string map.
"""

from __future__ import annotations

import argparse
import bisect
import json
import math
import sys
from collections import Counter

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


def scan_branch_targets(md: Cs, data: bytes, base: int) -> list[tuple[int, int]]:
    """Return (caller, callee) pairs for every Thumb BL/BLX in the image."""
    pairs: list[tuple[int, int]] = []
    size = len(data)
    for off in range(0, size - 4, 2):
        h = int.from_bytes(data[off:off + 2], "little")
        if (h & 0xf800) != 0xf000:
            continue
        insns = list(md.disasm(data[off:off + 4], base + off, count=1))
        if not insns:
            continue
        ins = insns[0]
        if ins.mnemonic not in ("bl", "blx") or not ins.operands:
            continue
        op = ins.operands[0]
        if op.type != capstone.CS_OP_IMM:
            continue
        target = thumb_addr(op.imm)
        if in_image(target, base, size):
            pairs.append((ins.address, target))
    return pairs


def cmd_files(args) -> int:
    data = load_image(args.file)
    base = infer_base(parse_vectors(data), args.base)
    md = make_disassembler()
    slots = make_string_slot_map(data, base)
    refs = scan_ldr_string_refs(md, data, base, slots)

    grouped: dict[str, list[int]] = {}
    for ref in refs:
        text = ref["string"]
        if args.suffix and not text.endswith(tuple(args.suffix)):
            continue
        grouped.setdefault(text, []).append(int(ref["code"], 16))

    rows = []
    for text, addrs in grouped.items():
        rows.append({
            "name": text,
            "first": min(addrs),
            "last": max(addrs),
            "refs": len(addrs),
        })
    rows.sort(key=lambda r: (r["first"], r["name"]))

    print(f"source-file strings: {len(rows)} (base 0x{base:08x})")
    for row in rows:
        print(f"  0x{row['first']:08x}..0x{row['last']:08x} "
              f"refs={row['refs']:>3d}  {row['name']}")

    if args.json:
        with open(args.json, "w") as fh:
            json.dump({
                "file": args.file,
                "base": f"0x{base:08x}",
                "files": [
                    {
                        "name": r["name"],
                        "first": f"0x{r['first']:08x}",
                        "last": f"0x{r['last']:08x}",
                        "refs": r["refs"],
                    }
                    for r in rows
                ],
            }, fh, indent=2)
    return 0


def cmd_find(args) -> int:
    data = load_image(args.file)
    base = infer_base(parse_vectors(data), args.base)
    text = args.pattern.replace("0x", "").replace(" ", "").replace("_", "")
    if not text or len(text) % 2:
        raise SystemExit("pattern must be an even number of hex digits")
    needle = bytes.fromhex(text)
    if not needle:
        raise SystemExit("empty pattern")

    hits = 0
    pos = 0
    while hits < args.max_hits:
        pos = data.find(needle, pos)
        if pos < 0:
            break
        print(f"file 0x{pos:08x}  virt 0x{base + pos:08x}")
        hits += 1
        pos += max(1, len(needle))
    print(f"{hits} hit(s)")
    return 0


def cmd_layout(args) -> int:
    data = load_image(args.file)
    base = infer_base(parse_vectors(data), args.base)
    block = args.block
    last_nonzero = -1
    for off, byte in enumerate(data):
        if byte:
            last_nonzero = off

    print(f"file  : {args.file}")
    print(f"size  : {len(data)} (0x{len(data):x})")
    print(f"base  : 0x{base:08x}")
    if last_nonzero < 0:
        print("last nonzero: none (all-zero image)")
    else:
        print(f"last nonzero: 0x{last_nonzero:08x} "
              f"(virt 0x{base + last_nonzero:08x})")

    zero_runs: list[tuple[int, int]] = []
    run_start = None
    for start in range(0, len(data), block):
        chunk = data[start:start + block]
        is_zero = bool(chunk) and not any(chunk)
        if is_zero and run_start is None:
            run_start = start
        elif not is_zero and run_start is not None:
            zero_runs.append((run_start, start))
            run_start = None
    if run_start is not None:
        zero_runs.append((run_start, len(data)))

    print("zero runs >= one block:")
    for start, end in zero_runs:
        print(f"  0x{start:08x}..0x{end:08x}  {end - start:>8d} B  "
              f"virt 0x{base + start:08x}")

    print("high-entropy blocks (>= 7.0 bits/byte):")
    shown = 0
    for start in range(0, len(data), block):
        chunk = data[start:start + block]
        if len(chunk) < block:
            break
        counts = Counter(chunk)
        entropy = -sum((n / len(chunk)) * math.log2(n / len(chunk))
                       for n in counts.values())
        if entropy >= 7.0:
            if shown < args.max_blocks:
                print(f"  0x{start:08x}  virt 0x{base + start:08x}  "
                      f"H={entropy:.2f}")
            shown += 1
    if shown > args.max_blocks:
        print(f"  ... {shown - args.max_blocks} more")
    return 0


def cmd_functions(args) -> int:
    data = load_image(args.file)
    words = parse_vectors(data)
    base = infer_base(words, args.base)
    size = len(data)
    md = make_disassembler()

    starts = {thumb_addr(value) for _, value in vector_entries(words, base, size)}
    branch_pairs = scan_branch_targets(md, data, base)
    starts.update(target for _, target in branch_pairs)
    starts = sorted(a for a in starts if in_image(a, base, size))

    slots = make_string_slot_map(data, base)
    refs = scan_ldr_string_refs(md, data, base, slots)

    def owner(addr: int) -> int | None:
        idx = bisect.bisect_right(starts, addr) - 1
        return idx if idx >= 0 else None

    calls: dict[int, Counter] = {i: Counter() for i in range(len(starts))}
    for caller, callee in branch_pairs:
        idx = owner(caller)
        if idx is not None:
            calls[idx][callee] += 1

    strings: dict[int, list[dict]] = {i: [] for i in range(len(starts))}
    for ref in refs:
        idx = owner(int(ref["code"], 16))
        if idx is not None:
            strings[idx].append(ref)

    rows = []
    for i, start in enumerate(starts):
        end = starts[i + 1] if i + 1 < len(starts) else base + size
        rows.append({
            "start": start,
            "end": end,
            "size": end - start,
            "calls": sum(calls[i].values()),
            "callees": len(calls[i]),
            "strings": strings[i],
        })

    rows.sort(key=lambda r: (-len(r["strings"]), -r["calls"], r["start"]))
    print(f"function entries : {len(starts)} "
          f"(vector handlers + BL/BLX targets)")
    print(f"branch calls     : {len(branch_pairs)}")
    print(f"string refs      : {len(refs)}")
    print("top entries by string refs (region ends at the next entry):")
    for row in rows[:args.max_functions]:
        texts = []
        for ref in row["strings"]:
            if ref["string"] not in texts:
                texts.append(ref["string"])
        shown = ", ".join(repr(t) for t in texts[:4])
        if len(texts) > 4:
            shown += f" (+{len(texts) - 4})"
        print(f"  0x{row['start']:08x}..0x{row['end']:08x} "
              f"({row['size']:>6d} B) refs={len(row['strings']):>3d} "
              f"calls={row['calls']:>3d} callees={row['callees']:>3d}  {shown}")

    if args.json:
        with open(args.json, "w") as fh:
            json.dump({
                "file": args.file,
                "base": f"0x{base:08x}",
                "functions": [
                    {
                        "start": f"0x{r['start']:08x}",
                        "end": f"0x{r['end']:08x}",
                        "size": r["size"],
                        "calls": r["calls"],
                        "callees": r["callees"],
                        "strings": r["strings"],
                    }
                    for r in rows
                ],
            }, fh, indent=2)
    return 0


def cmd_path(args) -> int:
    data = load_image(args.file)
    words = parse_vectors(data)
    base = infer_base(words, args.base)
    size = len(data)
    md = make_disassembler()
    root = int(args.addr, 0)

    starts = {thumb_addr(value) for _, value in vector_entries(words, base, size)}
    branch_pairs = scan_branch_targets(md, data, base)
    starts.update(target for _, target in branch_pairs)
    starts.add(root)
    starts = sorted(a for a in starts if in_image(a, base, size))

    def owner(addr: int) -> int | None:
        idx = bisect.bisect_right(starts, addr) - 1
        return idx if idx >= 0 else None

    graph: dict[int, Counter] = {i: Counter() for i in range(len(starts))}
    for caller, callee in branch_pairs:
        src = owner(caller)
        dst = owner(callee)
        if src is not None and dst is not None and src != dst:
            graph[src][dst] += 1

    root_idx = owner(root)
    if root_idx is None:
        raise SystemExit("start address is outside the image")
    root_start = starts[root_idx]

    print(f"call path from 0x{root_start:08x} (base 0x{base:08x}, "
          f"depth {args.depth})")
    seen: set[int] = set()

    def walk(idx: int, depth: int, prefix: str) -> None:
        start = starts[idx]
        if depth == 0:
            print(f"{prefix}0x{start:08x}")
            return
        children = sorted(graph[idx].items(), key=lambda kv: (-kv[1], kv[0]))
        print(f"{prefix}0x{start:08x} calls={sum(graph[idx].values())} "
              f"callees={len(children)}")
        if idx in seen:
            print(f"{prefix}  (cycle)")
            return
        seen.add(idx)
        for child_idx, count in children[:args.max_children]:
            walk(child_idx, depth - 1,
                 prefix + "  " + (f"[{count}x] " if count > 1 else ""))
        if len(children) > args.max_children:
            print(f"{prefix}  ... {len(children) - args.max_children} more")
        seen.remove(idx)

    walk(root_idx, args.depth, "")
    return 0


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


def cmd_vectors(args) -> int:
    data = load_image(args.file)
    words = parse_vectors(data)
    base = infer_base(words, args.base)
    entries = vector_entries(words, base, len(data))
    print(f"file        : {args.file}")
    print(f"size        : {len(data)} (0x{len(data):x})")
    print(f"link base   : 0x{base:08x}")
    print(f"initial SP  : 0x{entries[0][1]:08x}")
    for idx, value in entries[1:]:
        if idx < 16:
            name = EXC_NAMES[idx]
        else:
            name = f"irq{idx - 16}"
        print(f"slot {idx:3d} {name:<10}: raw 0x{value:08x} "
              f"target 0x{thumb_addr(value):08x}")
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

    vectors = sub.add_parser("vectors", help="print all vector table slots")
    vectors.add_argument("file")
    vectors.add_argument("--base", default="auto")
    vectors.set_defaults(func=cmd_vectors)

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

    find = sub.add_parser("find", help="find a hex byte pattern")
    find.add_argument("file")
    find.add_argument("pattern", help="hex bytes, e.g. fff0f0f0")
    find.add_argument("--base", default="auto")
    find.add_argument("--max-hits", type=int, default=50)
    find.set_defaults(func=cmd_find)

    layout = sub.add_parser("layout", help="summarize zero runs and entropy")
    layout.add_argument("file")
    layout.add_argument("--base", default="auto")
    layout.add_argument("--block", type=int, default=4096)
    layout.add_argument("--max-blocks", type=int, default=20)
    layout.set_defaults(func=cmd_layout)

    funcs = sub.add_parser("functions", help="discover entries and their string refs")
    funcs.add_argument("file")
    funcs.add_argument("--base", default="auto")
    funcs.add_argument("--max-functions", type=int, default=30)
    funcs.add_argument("--json", help="write the function map as JSON")
    funcs.set_defaults(func=cmd_functions)

    files = sub.add_parser("files", help="group source-file strings by code range")
    files.add_argument("file")
    files.add_argument("--base", default="auto")
    files.add_argument("--suffix", action="append",
                       help="only names ending with this suffix (repeatable)")
    files.add_argument("--json", help="write the source-file map as JSON")
    files.set_defaults(func=cmd_files)

    path = sub.add_parser("path", help="show the call tree below an address")
    path.add_argument("file")
    path.add_argument("--base", default="auto")
    path.add_argument("--addr", required=True, help="function entry address")
    path.add_argument("--depth", type=int, default=3)
    path.add_argument("--max-children", type=int, default=8)
    path.set_defaults(func=cmd_path)

    args = parser.parse_args()
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())
