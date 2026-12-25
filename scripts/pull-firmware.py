#!/usr/bin/env python3
"""Read-only pull of the C51 firmware blobs from an attached stock phone.

This is the owner-side half of the open-source firmware workflow.  The
repository carries only metadata in firmware/manifest.json; this script asks a
rooted stock Android device for the exact stock paths listed there and verifies
each file's size and SHA-256 before keeping it.

It never writes to the phone: only `adb exec-out ... cat <path>` is used.
The output directory defaults to work/re/wcn, which is ignored by git.

Example:
    adb devices
    python3 scripts/pull-firmware.py
    python3 scripts/extract-firmware.py --source-dir work/re/wcn

By default only entries marked stock_path_verified are pulled.  Pass
--include-unverified to also try the inferred touch firmware paths.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import shlex
import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def adb_command(adb: str, serial: str | None, args: list[str]) -> list[str]:
    command = [adb]
    if serial:
        command += ["-s", serial]
    command += args
    return command


def pull_one(adb: str, serial: str | None, entry: dict, out_dir: Path,
             force: bool) -> tuple[str, Path | None]:
    name = entry["name"]
    stock_path = entry.get("stock_path", "")
    if not stock_path.startswith("/"):
        return "skip", None

    target = out_dir / name
    expected_size = entry.get("size")
    expected_sha = entry.get("sha256")

    if target.is_file():
        if (expected_size is None or target.stat().st_size == expected_size) and \
           (not expected_sha or sha256_file(target) == expected_sha):
            return "exists", target
        if not force:
            return f"bad-existing:{target}", None

    # `adb exec-out` preserves binary stdout.  It joins its arguments with
    # spaces for the device shell, so pass the whole `su -c ...` line as one
    # argument with the path quoted for both the device shell and su.
    remote_cmd = f"cat {shlex.quote(stock_path)}"
    cmd = adb_command(adb, serial,
                      ["exec-out", f"su -c {shlex.quote(remote_cmd)}"])
    print(f"pull {stock_path} -> {target}", flush=True)

    tmp = target.with_name(target.name + ".part")
    out_dir.mkdir(parents=True, exist_ok=True)
    try:
        with tmp.open("wb") as handle:
            proc = subprocess.run(cmd, stdout=handle, stderr=subprocess.PIPE)
    except OSError as exc:
        return f"adb-error:{exc}", None

    if proc.returncode != 0:
        tmp.unlink(missing_ok=True)
        detail = proc.stderr.decode("utf-8", "replace").strip()
        return f"pull-failed:{proc.returncode}:{detail}", None

    actual_size = tmp.stat().st_size
    actual_sha = sha256_file(tmp)
    if actual_size == 0:
        tmp.unlink(missing_ok=True)
        return "empty-or-denied", None
    if expected_size is not None and actual_size != expected_size:
        tmp.unlink(missing_ok=True)
        return f"size-mismatch:{actual_size}!={expected_size}", None
    if expected_sha and actual_sha != expected_sha:
        tmp.unlink(missing_ok=True)
        return f"sha256-mismatch:{actual_sha}!={expected_sha}", None
    if expected_size is None and expected_sha is None:
        tmp.unlink(missing_ok=True)
        return "manifest-missing-digest", None

    tmp.replace(target)
    return "pulled", target


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--manifest", default="firmware/manifest.json",
                        help="manifest JSON path (default: firmware/manifest.json)")
    parser.add_argument("--out", default="work/re/wcn",
                        help="local output directory (default: work/re/wcn)")
    parser.add_argument("--adb", default=os.environ.get("ADB", "adb"),
                        help="adb executable (default: $ADB or adb)")
    parser.add_argument("--serial", help="adb device serial (-s)")
    parser.add_argument("--only", action="append", default=[],
                        help="pull only this manifest name; may be repeated")
    parser.add_argument("--include-unverified", action="store_true",
                        help="also try entries whose stock_path is not verified")
    parser.add_argument("--force", action="store_true",
                        help="replace an existing local file with a bad digest")
    args = parser.parse_args(argv)

    manifest_path = Path(args.manifest)
    if not manifest_path.is_absolute():
        manifest_path = REPO_ROOT / manifest_path
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    out_dir = Path(args.out)
    if not out_dir.is_absolute():
        out_dir = REPO_ROOT / out_dir

    only = set(args.only)
    selected = []
    for entry in manifest.get("entries", []):
        if entry.get("class") == "vendor_kernel_module":
            continue
        if only and entry.get("name") not in only:
            continue
        if not only and not args.include_unverified and not entry.get("stock_path_verified"):
            print(f"skip unverified path: {entry.get('name')} "
                  f"({entry.get('stock_path', '?')})")
            continue
        selected.append(entry)

    if not selected:
        print("no manifest entries selected", file=sys.stderr)
        return 2

    failures = 0
    for entry in selected:
        status, path = pull_one(args.adb, args.serial, entry, out_dir, args.force)
        if status in ("pulled", "exists"):
            print(f"OK {entry['name']}: {status} ({path})")
        else:
            failures += 1
            print(f"FAIL {entry['name']}: {status}", file=sys.stderr)

    print(f"\n{len(selected) - failures}/{len(selected)} files verified in {out_dir}")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
