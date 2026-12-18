#!/usr/bin/env bash
# Build the C51 chainload boot_a image (Android header v4 + 4 KiB dummy
# initramfs) from a built U-Boot binary.
#
# Usage: scripts/build-uboot-chainload.sh --uboot-bin /path/to/u-boot.bin \
#            [--out out/uboot-chainload] [--extlinux uboot/extlinux/extlinux.conf]
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
UBOOT_BIN=""
OUT="$ROOT/out/uboot-chainload"
EXTLINUX="$ROOT/uboot/extlinux/extlinux.conf"

while [ $# -gt 0 ]; do
	case "$1" in
		--uboot-bin)
			UBOOT_BIN="${2:-}"
			shift 2
			;;
		--out)
			OUT="${2:-}"
			shift 2
			;;
		--extlinux)
			EXTLINUX="${2:-}"
			shift 2
			;;
		-h|--help)
			sed -n '2,9p' "$0"
			exit 0
			;;
		*)
			echo "error: unknown argument: $1" >&2
			exit 2
			;;
	esac
done

if [ -z "$UBOOT_BIN" ] || [ ! -s "$UBOOT_BIN" ]; then
	echo "error: --uboot-bin must name a non-empty u-boot.bin" >&2
	exit 2
fi
if [ ! -f "$EXTLINUX" ]; then
	echo "error: extlinux sample not found: $EXTLINUX" >&2
	exit 1
fi

mkdir -p "$OUT"
cp "$UBOOT_BIN" "$OUT/u-boot.bin"
cp "$EXTLINUX" "$OUT/extlinux.conf"

# Nura/Jolla C2 uses a 4 KiB dummy initramfs in the boot_a image; the stock
# bootloader only needs a valid ramdisk payload while U-Boot chainloads.
rm -f "$OUT/dummy-initramfs"
dd if=/dev/zero of="$OUT/dummy-initramfs" bs=4096 count=1 status=none
test "$(stat -c %s "$OUT/dummy-initramfs")" -eq 4096

python3 "$ROOT/scripts/tools/mkbootimg.py" \
	--header_version 4 \
	--pagesize 4096 \
	--kernel "$OUT/u-boot.bin" \
	--ramdisk "$OUT/dummy-initramfs" \
	-o "$OUT/boot_a.img"

if [ ! -s "$OUT/boot_a.img" ]; then
	echo "error: mkbootimg did not produce boot_a.img" >&2
	exit 1
fi

(
	cd "$OUT"
	sha256sum u-boot.bin dummy-initramfs boot_a.img extlinux.conf > SHA256SUMS
)

echo "chainload artifacts in $OUT:"
ls -l "$OUT/u-boot.bin" "$OUT/dummy-initramfs" "$OUT/boot_a.img" "$OUT/extlinux.conf"
