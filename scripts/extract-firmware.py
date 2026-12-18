#!/usr/bin/env python3
"""Extract C51 firmware blobs into a /lib/firmware tree and initramfs.

The metadata manifest is committed; proprietary blobs are not.  Supply the
read-only device pulls (for example work/re/wcn from the live C51) or point
--source-dir at a directory containing the blobs by basename.

The resulting initramfs contains only lib/firmware/* entries so it can be
merged into an existing initramfs or loaded as an early firmware overlay.
Vendor .ko entries are inventoried but never installed.
"""

from __future__ import annotations

import argparse
import gzip
import hashlib
import json
import stat
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent


def sha256_bytes(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def safe_install_path(value: str) -> Path:
    path = Path(value)
    if path.is_absolute() or ".." in path.parts or not path.parts:
        raise ValueError(f"unsafe install_path in manifest: {value!r}")
    return path


def resolve_manifest_path(raw: str) -> Path:
    path = Path(raw)
    if not path.is_absolute():
        path = REPO_ROOT / path
    return path.resolve()


def find_source(entry: dict, source_dirs: list[Path], manifest_dir: Path) -> tuple[Path | None, list[Path]]:
    looked: list[Path] = []

    # Explicit --source-dir directories are searched by basename first.
    for directory in source_dirs:
        candidate = directory / entry["name"]
        looked.append(candidate)
        if candidate.is_file():
            return candidate, looked

    for raw in entry.get("source_candidates", []):
        candidate = Path(raw)
        if not candidate.is_absolute():
            candidate = REPO_ROOT / candidate
        looked.append(candidate)
        if candidate.is_file():
            return candidate, looked

    # Also accept a blob placed next to the manifest, which is convenient for
    # an offline pack assembled outside the repository.
    candidate = manifest_dir / entry["name"]
    if candidate not in looked:
        looked.append(candidate)
    if candidate.is_file():
        return candidate, looked

    return None, looked


def build_newc_archive(files: list[tuple[str, bytes]]) -> bytes:
    """Create a deterministic newc cpio archive with dirs + files."""
    out = bytearray()
    ino = 1

    def add(name: str, mode: int, nlink: int, data: bytes = b"") -> None:
        nonlocal ino
        name_bytes = name.encode("ascii") + b"\x00"
        fields = [
            ino,
            mode,
            0,  # uid
            0,  # gid
            nlink,
            0,  # mtime, reproducible
            len(data),
            0,  # devmajor
            0,  # devminor
            0,  # rdevmajor
            0,  # rdevminor
            len(name_bytes),
            0,  # check
        ]
        header = b"070701" + b"".join(f"{value:08x}".encode("ascii") for value in fields)
        out.extend(header)
        out.extend(name_bytes)
        while len(out) % 4:
            out.append(0)
        out.extend(data)
        while len(out) % 4:
            out.append(0)
        ino += 1

    # Directories needed for /lib/firmware in the merged rootfs.
    add("lib", stat.S_IFDIR | 0o755, 3)
    add("lib/firmware", stat.S_IFDIR | 0o755, 2)
    for relative, data in sorted(files):
        add(f"lib/firmware/{relative}", stat.S_IFREG | 0o644, 1, data)
    add("TRAILER!!!", 0, 1)
    return bytes(out)


def print_inventory(manifest: dict) -> None:
    print(f"# {manifest.get('device', 'unknown device')} firmware/blob inventory")
    print("# install\tclass\tsize\tsha256\tstock_path\tname")
    for entry in manifest["entries"]:
        print(
            "\t".join(
                [
                    "yes" if entry.get("install") else "no",
                    entry.get("class", ""),
                    str(entry.get("size", "")),
                    entry.get("sha256", ""),
                    entry.get("stock_path", ""),
                    entry.get("name", ""),
                ]
            )
        )


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--manifest",
        default="firmware/manifest.json",
        help="manifest JSON path (default: firmware/manifest.json)",
    )
    parser.add_argument(
        "--out",
        default="out/firmware-root",
        help="root directory to receive lib/firmware (default: out/firmware-root)",
    )
    parser.add_argument(
        "--initramfs",
        default="out/firmware-initramfs.cpio.gz",
        help="cpio (or .cpio.gz) initramfs output (default: out/firmware-initramfs.cpio.gz)",
    )
    parser.add_argument(
        "--no-initramfs",
        action="store_true",
        help="only populate --out; do not create an initramfs archive",
    )
    parser.add_argument(
        "--source-dir",
        action="append",
        default=[],
        type=Path,
        help="extra directory searched for blobs by basename; may be repeated",
    )
    parser.add_argument(
        "--allow-missing",
        action="store_true",
        help="warn and skip missing blob sources instead of failing",
    )
    parser.add_argument(
        "--list",
        action="store_true",
        help="print the manifest inventory and exit",
    )
    args = parser.parse_args(argv)

    manifest_path = resolve_manifest_path(args.manifest)
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    if manifest.get("schema") != 1 or "entries" not in manifest:
        raise SystemExit(f"unsupported manifest: {manifest_path}")

    if args.list:
        print_inventory(manifest)
        return 0

    out_root = Path(args.out)
    if not out_root.is_absolute():
        out_root = REPO_ROOT / out_root
    initramfs = Path(args.initramfs)
    if not initramfs.is_absolute():
        initramfs = REPO_ROOT / initramfs

    source_dirs = []
    for raw in args.source_dir:
        directory = raw if raw.is_absolute() else (Path.cwd() / raw)
        source_dirs.append(directory.resolve())

    installed: list[dict] = []
    archive_files: list[tuple[str, bytes]] = []
    skipped: list[str] = []
    total_bytes = 0

    for entry in manifest["entries"]:
        name = entry["name"]
        if not entry.get("install"):
            skipped.append(name)
            continue

        try:
            relative = safe_install_path(entry["install_path"])
        except (KeyError, ValueError) as exc:
            print(f"error: {name}: {exc}", file=sys.stderr)
            return 1

        source, looked = find_source(entry, source_dirs, manifest_path.parent)
        if source is None:
            message = f"{name}: blob not found (looked in: {', '.join(str(p) for p in looked)})"
            if args.allow_missing:
                print(f"warning: {message}", file=sys.stderr)
                continue
            print(f"error: {message}", file=sys.stderr)
            return 1

        data = source.read_bytes()
        expected_size = entry.get("size")
        expected_sha = entry.get("sha256", "").lower()
        actual_sha = sha256_bytes(data)
        if expected_size is not None and len(data) != expected_size:
            print(
                f"error: {name}: size mismatch for {source}: expected {expected_size}, got {len(data)}",
                file=sys.stderr,
            )
            return 1
        if not expected_sha or actual_sha != expected_sha:
            print(
                f"error: {name}: sha256 mismatch for {source}: expected {expected_sha}, got {actual_sha}",
                file=sys.stderr,
            )
            return 1

        destination = out_root / "lib" / "firmware" / relative
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_bytes(data)
        destination.chmod(0o644)
        installed.append(
            {
                "name": name,
                "source": str(source),
                "destination": str(destination),
                "size": len(data),
                "sha256": actual_sha,
            }
        )
        archive_files.append((relative.as_posix(), data))
        total_bytes += len(data)

    print(f"installed {len(installed)} firmware/config files, {total_bytes} bytes into {out_root}/lib/firmware")
    for item in installed:
        print(f"  {item['sha256']}  {item['size']:>9}  {item['name']} -> {item['destination']}")
    if skipped:
        print(f"skipped {len(skipped)} non-installable inventory entries (vendor 5.15 modules): {', '.join(skipped)}")

    if not args.no_initramfs:
        cpio = build_newc_archive(archive_files)
        initramfs.parent.mkdir(parents=True, exist_ok=True)
        if initramfs.name.endswith(".gz"):
            payload = gzip.compress(cpio, compresslevel=9, mtime=0)
        else:
            payload = cpio
        initramfs.write_bytes(payload)
        print(f"wrote initramfs: {initramfs} ({len(payload)} bytes, sha256 {sha256_bytes(payload)})")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
