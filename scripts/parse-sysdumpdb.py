#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Extract text and compressed kernel logs from a Unisoc sysdumpdb dump.

The 10 MiB ``sysdumpdb`` partition is not a filesystem: Unisoc's sysdump
driver writes a mix of plain-text reports and zlib/gzip-compressed kernel log
sections into it.  This tool scans the raw image for zlib and gzip streams,
decompresses each one, and writes a small report with the kernel version,
panic/Oops/watchdog lines and all printable strings.

It is read-only and works offline; it never touches the device.  Pull the
partition first (the tester does this), for example::

    adb shell su -c 'dd if=/dev/block/by-name/sysdumpdb of=/sdcard/sysdumpdb.bin'
    adb pull /sdcard/sysdumpdb.bin

then run::

    scripts/parse-sysdumpdb.py sysdumpdb.bin --out out/sysdumpdb-parse
"""

from __future__ import annotations

import argparse
import hashlib
import pathlib
import re
import sys
import zlib

MAX_STREAM_SIZE = 32 * 1024 * 1024
ZLIB_CMF = 0x78
ZLIB_FLG = {0x01, 0x5E, 0x9C, 0xDA}

STRING_RE_TEMPLATE = rb"[\x09\x0a\x0d\x20-\x7e]{%d,}"
INTERESTING_RE = re.compile(
    rb"(panic|oops|bug:|call trace|watchdog|wdt|sprd|pc is at|"
    rb"unable to handle|kernel offset|linux version|dump_report|"
    rb"sysdump|rst_mode|reboot due to)",
    re.IGNORECASE,
)
VERSION_RE = re.compile(rb"Linux version [^\x00\r\n]+")


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def strings(data: bytes, min_len: int) -> list[str]:
    pattern = re.compile(STRING_RE_TEMPLATE % min_len)
    out: list[str] = []
    for match in pattern.finditer(data):
        for line in match.group().decode("ascii", "replace").splitlines():
            line = line.strip()
            if len(line) >= min_len:
                out.append(line)
    return out


def stream_header(data: bytes, offset: int) -> int | None:
    """Return the zlib wbits for a stream at offset, or None."""
    if offset + 2 > len(data):
        return None
    if data[offset] == 0x1F and data[offset + 1] == 0x8B:
        return 31  # gzip
    if data[offset] == ZLIB_CMF and data[offset + 1] in ZLIB_FLG:
        return 15  # zlib
    return None


def find_streams(data: bytes, max_size: int):
    """Yield (offset, consumed, decompressed) for every valid stream."""
    offset = 0
    end = len(data)
    while offset < end - 2:
        wbits = stream_header(data, offset)
        if wbits is None:
            offset += 1
            continue

        dec = zlib.decompressobj(wbits)
        try:
            out = dec.decompress(data[offset:], max_size + 1)
        except zlib.error:
            offset += 1
            continue

        if not out or len(out) > max_size:
            offset += 1
            continue

        consumed = end - offset - len(dec.unused_data) - len(dec.unconsumed_tail)
        if consumed <= 0:
            offset += 1
            continue

        yield offset, consumed, out
        offset += consumed


def interesting_lines(lines: list[str]) -> list[str]:
    return [line for line in lines if INTERESTING_RE.search(line.encode("ascii", "replace"))]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dump", help="sysdumpdb partition image")
    ap.add_argument("--out", default="out/sysdumpdb-parse",
                    help="output directory (default: out/sysdumpdb-parse)")
    ap.add_argument("--min-string", type=int, default=6,
                    help="minimum printable string length (default: 6)")
    ap.add_argument("--max-stream-size", type=int, default=MAX_STREAM_SIZE,
                    help="skip decompressed streams larger than this many bytes")
    ap.add_argument("--no-streams", action="store_true",
                    help="only write the report, do not save decompressed streams")
    args = ap.parse_args()

    dump = pathlib.Path(args.dump)
    if not dump.is_file():
        ap.error(f"not a file: {dump}")

    data = dump.read_bytes()
    out_dir = pathlib.Path(args.out)
    stream_dir = out_dir / "streams"
    out_dir.mkdir(parents=True, exist_ok=True)
    if not args.no_streams:
        stream_dir.mkdir(exist_ok=True)

    raw_lines = strings(data, args.min_string)
    report: list[str] = [
        f"dump: {dump}",
        f"size: {len(data)} bytes",
        f"sha256: {sha256(data)}",
        "",
    ]

    versions = sorted({m.group().decode("ascii", "replace")
                       for m in VERSION_RE.finditer(data)})
    seen: dict[str, str] = {}
    stream_lines: list[str] = []
    stream_count = 0

    for offset, consumed, blob in find_streams(data, args.max_stream_size):
        stream_count += 1
        digest = sha256(blob)
        lines = strings(blob, args.min_string)
        stream_lines.extend(lines)
        for version in VERSION_RE.findall(blob):
            versions.append(version.decode("ascii", "replace"))

        if digest in seen:
            duplicate = seen[digest]
        else:
            duplicate = ""
            seen[digest] = f"0x{offset:08x}"
            if not args.no_streams:
                name = f"{offset:08x}-{len(blob)}.txt"
                (stream_dir / name).write_text(
                    blob.decode("utf-8", "replace"))

        report.append(
            f"stream 0x{offset:08x}: {consumed} B in, {len(blob)} B out, "
            f"sha256 {digest[:16]}"
            + (f" (duplicate of {duplicate})" if duplicate else ""))

    versions = sorted(set(versions))
    report += ["", f"streams: {stream_count} ({len(seen)} unique)", ""]
    report.append("kernel versions:")
    report += [f"  {version}" for version in versions] or ["  (none)"]

    report += ["", "interesting lines:"]
    hits = interesting_lines(raw_lines + stream_lines)
    report += [f"  {line}" for line in hits[:400]] or ["  (none)"]
    if len(hits) > 400:
        report.append(f"  ... {len(hits) - 400} more, see interesting.txt")

    report_path = out_dir / "report.txt"
    report_path.write_text("\n".join(report) + "\n")
    (out_dir / "strings.txt").write_text("\n".join(raw_lines + stream_lines) + "\n")
    (out_dir / "interesting.txt").write_text("\n".join(hits) + "\n")

    print(f"streams: {stream_count} ({len(seen)} unique)")
    for version in versions:
        print(f"kernel: {version}")
    print(f"wrote {report_path}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
