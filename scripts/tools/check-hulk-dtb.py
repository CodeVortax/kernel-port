#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Check that a board DTB can accept the stock RMX3830 Hulk overlay.

LK applies the stock /dtbo Hulk overlay to the board DTB before boot.  For
every label in the overlay's __fixups__ table, libfdt needs the label in the
base DTB's __symbols__ table *and* a phandle on the target node.  Otherwise
fdt_overlay_apply() returns FDT_ERR_NOTFOUND and LK continues with a corrupt
FDT (later FDT_ERR_BADMAGIC, missing /memory and /chosen).

This script checks either a supplied overlay or a symbols list, and can run
fdtoverlay to prove the merge locally.  It needs fdtget and (optionally)
fdtoverlay from device-tree-compiler.
"""

import argparse
import pathlib
import shutil
import subprocess
import sys
import tempfile


def run(cmd: list[str]) -> subprocess.CompletedProcess[str]:
    return subprocess.run(cmd, text=True, capture_output=True)


def property_names(dtb: str, node: str) -> list[str]:
    res = run(["fdtget", "-p", dtb, node])
    if res.returncode != 0:
        raise SystemExit(f"fdtget -p {dtb} {node}: {res.stderr.strip()}")
    return res.stdout.split()


def string_property(dtb: str, node: str, prop: str) -> str:
    res = run(["fdtget", "-t", "s", dtb, node, prop])
    if res.returncode != 0:
        raise SystemExit(f"fdtget -t s {dtb} {node} {prop}: {res.stderr.strip()}")
    return res.stdout.strip()


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--dtb", required=True, help="base board DTB to check")
    ap.add_argument("--overlay", help="stock DTBO/overlay to read __fixups__ from")
    ap.add_argument("--symbols-file",
                    help="one required label per line (used without --overlay)")
    ap.add_argument("--merged-out",
                    help="write the fdtoverlay result here instead of a temp file")
    args = ap.parse_args()

    dtb = str(pathlib.Path(args.dtb))
    overlay = str(pathlib.Path(args.overlay)) if args.overlay else None

    if overlay:
        labels = property_names(overlay, "/__fixups__")
    elif args.symbols_file:
        labels = [
            line.strip()
            for line in pathlib.Path(args.symbols_file).read_text().splitlines()
            if line.strip() and not line.lstrip().startswith("#")
        ]
    else:
        ap.error("one of --overlay or --symbols-file is required")

    symbols = set(property_names(dtb, "/__symbols__"))
    missing = [label for label in labels if label not in symbols]
    if missing:
        print("missing __symbols__ labels: " + " ".join(missing), file=sys.stderr)
        return 1

    bad_phandle = []
    for label in labels:
        path = string_property(dtb, "/__symbols__", label)
        res = run(["fdtget", "-t", "x", dtb, path, "phandle"])
        if res.returncode != 0:
            bad_phandle.append(f"{label} -> {path}")
    if bad_phandle:
        print("target nodes without phandle:", file=sys.stderr)
        for item in bad_phandle:
            print(f"  {item}", file=sys.stderr)
        return 1

    print(f"{dtb}: {len(labels)} overlay labels have symbols and phandles")

    if overlay:
        if not shutil.which("fdtoverlay"):
            print("fdtoverlay not found; symbol check only", file=sys.stderr)
            return 0
        out = args.merged_out
        tmp = None
        if not out:
            tmp = tempfile.NamedTemporaryFile(suffix=".dtb", delete=False)
            tmp.close()
            out = tmp.name
        try:
            res = run(["fdtoverlay", "-i", dtb, "-o", out, overlay])
            if res.returncode != 0:
                print(f"fdtoverlay failed: {res.stderr.strip()}", file=sys.stderr)
                return res.returncode
            print(f"fdtoverlay OK: {overlay} -> {out}")
        finally:
            if tmp:
                pathlib.Path(out).unlink(missing_ok=True)

    return 0


if __name__ == "__main__":
    sys.exit(main())
