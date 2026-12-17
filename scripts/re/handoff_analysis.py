#!/usr/bin/env python3
"""Generate the precomputed WCN/GNSS analysis dumps shipped in the Claude handoff.

External reviewers may not have Capstone or an ARM objdump.  This script runs
the local cortexm_fw.py helper and also writes searchable function disassembly
for both raw Cortex-M images.  Output is text only; paths in the text are
relative to the handoff tree where practical.
"""

from __future__ import annotations

import argparse
import json
import subprocess
import sys
from pathlib import Path

import capstone
from capstone import CS_ARCH_ARM, CS_MODE_LITTLE_ENDIAN, CS_MODE_MCLASS, CS_MODE_THUMB, Cs

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
TOOL = HERE / "cortexm_fw.py"

IMAGES = {
    "wcn": {
        "bin": ROOT / "work/re/wcn/wcnmodem.bin",
        "functions": ROOT / "work/re/wcn/wcn_functions.json",
        "base": 0x00100000,
    },
    "gnss": {
        "bin": ROOT / "work/re/wcn/gnssmodem.bin",
        "functions": ROOT / "work/re/wcn/gnss_functions.json",
        "base": 0x00050000,
    },
}


def md() -> Cs:
    dis = Cs(CS_ARCH_ARM, CS_MODE_THUMB | CS_MODE_MCLASS | CS_MODE_LITTLE_ENDIAN)
    dis.detail = True
    return dis


def run_tool(*args: str) -> str:
    return subprocess.check_output([sys.executable, str(TOOL), *args], text=True)


def format_insn(ins) -> str:
    return f"0x{ins.address:08x}: {ins.bytes.hex():<10} {ins.mnemonic:<8} {ins.op_str}"


def load_functions(path: Path) -> list[dict]:
    data = json.loads(path.read_text())
    funcs = data["functions"]
    return sorted(funcs, key=lambda f: int(f["start"], 16))


def owner(funcs: list[dict], addr: int) -> dict | None:
    for f in funcs:
        start = int(f["start"], 16)
        end = int(f["end"], 16)
        if start <= addr < end:
            return f
    return None


def write_range(out, data: bytes, base: int, start: int, end: int, title: str) -> None:
    out.write(f"\n--- {title}: 0x{start:08x}..0x{end:08x} ---\n")
    dis = md()
    count = 0
    for ins in dis.disasm(data[start - base:end - base], start):
        out.write(format_insn(ins) + "\n")
        count += 1
    if not count:
        out.write("(no decodable instructions)\n")


def write_function(out, data: bytes, base: int, func: dict, title: str = "") -> None:
    start = int(func["start"], 16)
    end = int(func["end"], 16)
    head = (f"{title} " if title else "").strip()
    out.write(
        f"\n=== {head} function 0x{start:08x}..0x{end:08x} "
        f"size=0x{end - start:x} calls={func.get('calls', '?')} ===\n"
    )
    dis = md()
    count = 0
    for ins in dis.disasm(data[start - base:end - base], start):
        out.write(format_insn(ins) + "\n")
        count += 1
    if not count:
        out.write("(no decodable instructions)\n")


def write_boot_path(path: Path, image: str, data: bytes, base: int,
                    funcs: list[dict], ranges: list[tuple[int, int, str]],
                    path_roots: list[int]) -> None:
    with path.open("w") as out:
        out.write(
            f"Precomputed boot-path/control-flow disassembly for {image}.\n"
            f"Image base: 0x{base:08x}; file: work/re/wcn/{Path(IMAGES[image]['bin']).name}\n"
            "Regenerate with scripts/re/handoff_analysis.py.  Capstone prints some\n"
            "negative immediates in signed decimal; e.g. -0xf0f0f10 is 0xF0F0F0F0.\n"
        )
        out.write("\n=== info ===\n")
        out.write(run_tool("info", str(IMAGES[image]["bin"])))
        out.write("\n=== call paths ===\n")
        for root in path_roots:
            out.write(run_tool("path", str(IMAGES[image]["bin"]), "--addr",
                               f"0x{root:x}", "--depth", "3",
                               "--max-children", "12"))
        for start, end, title in ranges:
            write_range(out, data, base, start, end, title)
        out.write("\n=== relevant function-map entries ===\n")
        for start, end, title in ranges:
            f = owner(funcs, start)
            if f:
                out.write(
                    f"0x{start:08x} {title}: {f['start']}..{f['end']} "
                    f"strings={len(f.get('strings', []))} "
                    f"callees={f.get('callees', '?')}\n"
                )


def write_full_disasm(path: Path, name: str, data: bytes, base: int,
                      funcs: list[dict]) -> None:
    dis = md()
    with path.open("w") as out:
        out.write(
            f"Full entry-based disassembly for {name} (raw Cortex-M Thumb-2).\n"
            f"base=0x{base:08x} size=0x{len(data):x} functions={len(funcs)}\n"
            "Function boundaries come from work/re/wcn/*_functions.json (vector\n"
            "handlers, BL/BLX targets and string-xref owners).  Literal pools or\n"
            "data between instructions can decode as garbage; use the address\n"
            "ranges and vector dumps to cross-check.\n"
        )
        for f in funcs:
            start = int(f["start"], 16)
            end = int(f["end"], 16)
            out.write(
                f"\n=== 0x{start:08x}..0x{end:08x} size=0x{end - start:x} "
                f"calls={f.get('calls', '?')} ===\n"
            )
            for ins in dis.disasm(data[start - base:end - base], start):
                out.write(format_insn(ins) + "\n")


def write_gnss_q32(path: Path, data: bytes) -> None:
    import struct

    windows = [
        (0x0, 0x2b000, "vendor M3L_GNSS_FIRMWARE_MAX_SIZE / IRAM window"),
        (0x2b000, 0x30000, "gap after default cap"),
        (0x30000, 0x60000, "extended/DRAM range; includes code block at 0x53fc0"),
        (0x60000, 0x88000, "upper image"),
        (0x88000, len(data), "tail printable ASCII region (host-side strings?)"),
    ]
    lines = [
        "GNSS Q32 layout notes (verified locally from work/re/wcn/gnssmodem.bin).",
        f"size=0x{len(data):x} initial_sp=0x{struct.unpack_from('<I', data, 0)[0]:08x}",
        "GNSS vendor CP start = 0x40a50000; linear CPU link base assumed 0x00050000.",
        f"initial SP minus link base = 0x{struct.unpack_from('<I', data, 0)[0] - 0x50000:x} "
        "(equals file offset of the 0x53fc0 code block)",
        "",
        "Top-level byte-region summary:",
    ]
    for start, end, label in windows:
        chunk = data[start:end]
        nz = sum(1 for b in chunk if b != 0)
        printable = sum(1 for b in chunk if 32 <= b < 127 or b in (9, 10, 13))
        lines.append(
            f"  0x{start:05x}..0x{end:05x} len=0x{end - start:x} "
            f"nonzero={nz} printable={printable} {label}"
        )
    runs = []
    start = None
    for i, b in enumerate(data):
        if b and start is None:
            start = i
        elif not b and start is not None:
            runs.append((start, i))
            start = None
    if start is not None:
        runs.append((start, len(data)))
    merged = []
    for start, end in runs:
        if merged and start - merged[-1][1] < 0x40:
            merged[-1] = (merged[-1][0], end)
        else:
            merged.append((start, end))
    lines += [
        "",
        "Exact nonzero runs (gaps < 0x40 merged):",
    ]
    for start, end in merged:
        if end - start >= 0x20:
            lines.append(
                f"  0x{start:05x}..0x{end:05x} len=0x{end - start:x} "
                f"virt=0x{0x50000 + start:05x}..0x{0x50000 + end:05x}"
            )
    lines += [
        "",
        "Live DT dump windows vs linear system addresses from 0x40a50000:",
        "  offsets 0x00000..0x2b000 -> gnss-iram 0x40a50000..0x40a7b000",
        "  offsets 0x30000..0x60000 -> gnss-dram 0x40a80000..0x40ab0000",
        "  0x40a50000 + 0x30000 == 0x40a80000, so the same linear write lands",
        "  file offset 0x30000 at DRAM start with only the 0x5000 gap skipped.",
        "  gnss-te-mem 0x40e40000 is a separate DT dump window, not linear.",
        "",
        "Firmware-side confirmation of the GNSS CPU-to-system mapping:",
        "  CPU link base 0x00050000 maps to system 0x40a50000 (delta 0x40a00000).",
        "  The firmware function at 0x0005f6ee loads literal 0x000abf4c",
        "  (file offset 0xfae8), compares *(u32 *)0x000abf4c with 0x01314520",
        "  (file offset 0xfaf0) and treats 0x01314520 as the CALI-done flag.",
        "  0x000abf4c + 0x40a00000 == 0x40aabf4c, exactly vendor",
        "  M3L_GNSS_CALI_ADDRESS (file offset 0x5bf4c, inside gnss-dram).",
        "  The bootstatus address 0x40aabf6c corresponds to file offset 0x5bf6c",
        "  (CALI + 0x20).  Literal slots found in the image:",
    ]
    for value, label in [
        (0x000abf4c, "CPU CALI base -> system 0x40aabf4c"),
        (0x01314520, "CALI done flag"),
        (0x12345678, "bootstatus magic"),
        (0x000abf6c, "CPU bootstatus address (expected; none encoded)"),
    ]:
        hits = []
        needle = struct.pack("<I", value)
        pos = 0
        while True:
            pos = data.find(needle, pos)
            if pos < 0:
                break
            hits.append(pos)
            pos += 1
        if hits:
            shown = ", ".join(
                f"file 0x{h:x}/virt 0x{0x50000 + h:05x}" for h in hits[:8]
            )
            lines.append(f"    0x{value:08x} ({label}): {shown}")
        else:
            lines.append(f"    0x{value:08x} ({label}): no raw literal")
    lines += [
        "",
        "First bytes at 0x53fc0 (Thumb code, not just data):",
        "  " + data[0x53fc0:0x54000].hex(" "),
        "",
        "Tail at 0x88000 starts:",
        "  " + repr(data[0x88000:0x88080]),
        "",
        "LDR-literal string scan (gnss_xrefs.json) finds 166 refs to 76",
        "unique string addresses; all fall in the two DT windows above.  The",
        "0x88000..0x91802 tail is not directly referenced by an LDR-literal",
        "string in this scan; it is an @id log/format table.",
        "",
        "Q32 is narrowed by the firmware literal (CPU 0xabf4c == system",
        "0x40aabf4c), but hardware still must confirm writes through the",
        "0x5000 gap and the tail past 0x40ab0000.  The driver has default-off",
        "gnss_upload/gnss_start gates that mirror the full linear write plus",
        "read-only CALI/efuse/bootstatus diagnostics; pub_int_en0 mirrors",
        "sdio_pub_int_gnss_en0().  The 0x88000 tail still needs hardware",
        "confirmation.",
    ]
    path.write_text("\n".join(lines) + "\n")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=str(ROOT / "work/handoff-rmx3830-re/analysis"))
    args = ap.parse_args()
    outdir = Path(args.out)
    outdir.mkdir(parents=True, exist_ok=True)

    for image, spec in IMAGES.items():
        data = spec["bin"].read_bytes()
        base = spec["base"]
        funcs = load_functions(spec["functions"])
        (outdir / f"{image}_info.txt").write_text(
            run_tool("info", str(spec["bin"])))
        (outdir / f"{image}_vectors.txt").write_text(
            run_tool("vectors", str(spec["bin"])))
        (outdir / f"{image}_layout.txt").write_text(
            run_tool("layout", str(spec["bin"])))
        (outdir / f"{image}_files.txt").write_text(
            run_tool("files", str(spec["bin"]), "--suffix", ".c",
                     "--suffix", ".h"))

        if image == "wcn":
            ranges = [
                (0x00100318, 0x0010031c, "reset: b.w 0x100128"),
                (0x00100128, 0x00100180, "startup: bl 0x100130 then bl 0x1002a2"),
                (0x001002a2, 0x001002b8, "main/startup helper 0x1002a2"),
                (0x00100288, 0x0010029e, "startup helper 0x100288"),
                (0x00104ea0, 0x00104ef2, "startup call chain 0x104ea0/0x104ea4"),
                (0x0010d4fc, 0x0010d514, "startup call chain 0x10d4fc"),
                (0x0010d538, 0x0010d544, "startup call chain 0x10d538"),
                (0x001011e0, 0x00101230, "0x1011e0 context and 0x10122a b.w 0x103db2"),
                (0x00103da8, 0x00103db2, "sync-address getters 0x103da8/0x103dac"),
                (0x00103db2, 0x00103dfa, "0x103db2 SYNC/CALI/ALL_FINISHED handshake"),
                (0x00102eea, 0x00102f44, "0x102eea microsecond delay (string '(time_in_us >>10) == 0', 26 ticks/us)"),
                (0x00108d4c, 0x00108e40, "0x108d4c post-CALI_WRITE_DONE platform/service init"),
            ]
            path_roots = [0x00100318, 0x001002a2, 0x0010d4fc, 0x00103dac]
        else:
            ranges = [
                (0x00053c2c, 0x00053c38, "reset: sets r0=0x50000 and b.w 0x50120"),
                (0x00050120, 0x00050128, "startup: ldr sp then bl 0x50a98"),
                (0x00050a98, 0x00050b14, "startup init 0x50a98"),
                (0x00050128, 0x0005012c,
                 "startup: ldr r0 from literal 0x5012c (=0x76515), bx r0"),
                (0x00076514, 0x0007652c, "main entry 0x76514"),
            ]
            path_roots = [0x00053c2c, 0x00050a98, 0x00050128, 0x000764ba]
        write_boot_path(outdir / f"{image}_boot_path.txt", image, data, base,
                        funcs, ranges, path_roots)

        # Keep _functions.json as the machine-readable map; also provide
        # full searchable disassembly for reviewers without Capstone.
        write_full_disasm(outdir / f"{image}_functions_disasm.txt", image,
                          data, base, funcs)

    gnss_data = IMAGES["gnss"]["bin"].read_bytes()
    write_gnss_q32(outdir / "gnss_q32_layout.txt", gnss_data)

    (outdir / "README.txt").write_text(
        "Precomputed WCN/GNSS analysis dumps for the RMX3830 handoff.\n\n"
        "Generated by scripts/re/handoff_analysis.py from the raw blobs and\n"
        "cortexm_fw.py.  No Capstone/ARM objdump is required to read these text\n"
        "files: use grep for addresses, constants, strings or symbols.\n\n"
        "Files:\n"
        "  wcn_info.txt / gnss_info.txt       vector metadata summary\n"
        "  wcn_vectors.txt / gnss_vectors.txt full vector table\n"
        "  wcn_layout.txt / gnss_layout.txt   zero-run and entropy overview\n"
        "  wcn_files.txt / gnss_files.txt     source file strings grouped by range\n"
        "  wcn_boot_path.txt                  reset/startup path + sync handshake\n"
        "  gnss_boot_path.txt                 GNSS reset/startup/main path\n"
        "  wcn_functions_disasm.txt           full entry-based WCN disassembly\n"
        "  gnss_functions_disasm.txt          full entry-based GNSS disassembly\n"
        "  wcn_functions.json / gnss_functions.json  machine-readable map\n"
        "  wcn_xrefs.json / gnss_xrefs.json   string-literal xrefs\n"
        "  gnss_q32_layout.txt                GNSS size/code block/window notes\n"
    )
    print(f"wrote analysis dumps to {outdir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
