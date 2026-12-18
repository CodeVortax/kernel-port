#!/usr/bin/env bash
# Apply the C51 (ums9230-hulk) overlay and patches to an U-Boot fork checkout.
#
# Usage: scripts/prepare-uboot-tree.sh /path/to/u-boot
#
# The target must be a git checkout of https://codeberg.org/ums9230-mainline/u-boot
# at a pinned commit.  Only new C51 board files are copied; Reeder S19 board
# files are never modified.  The single video patch adds 24bpp simplefb/console
# support needed for the C51 720x1600 r8g8b8 framebuffer.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TARGET="${1:-}"

if [ -z "$TARGET" ]; then
	echo "usage: $0 /path/to/u-boot" >&2
	exit 2
fi
if [ ! -d "$TARGET/.git" ] && ! git -C "$TARGET" rev-parse --git-dir >/dev/null 2>&1; then
	echo "error: $TARGET is not a git checkout" >&2
	exit 1
fi
for required in arch/arm/dts/ums9230.dtsi configs/reeder-s19mps_defconfig include/video.h; do
	if [ ! -f "$TARGET/$required" ]; then
		echo "error: $TARGET does not look like the ums9230 U-Boot fork (missing $required)" >&2
		exit 1
	fi
done

cp -a "$ROOT/uboot/arch/." "$TARGET/arch/"
cp -a "$ROOT/uboot/configs/." "$TARGET/configs/"
cp -a "$ROOT/uboot/board/." "$TARGET/board/"

for patch in "$ROOT"/uboot/patches/*.patch; do
	[ -e "$patch" ] || continue
	echo "applying $(basename "$patch")"
	git -C "$TARGET" apply --check "$patch"
	git -C "$TARGET" apply "$patch"
done

test -f "$TARGET/arch/arm/dts/ums9230-hulk.dts"
test -f "$TARGET/configs/ums9230-hulk_defconfig"
test -f "$TARGET/board/unisoc/ums9230-hulk/ums9230-hulk.env"
echo "prepared U-Boot tree at $TARGET"
