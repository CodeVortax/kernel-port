#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
#
# Package a fork-built arm64 Image plus ums9230-hulk.dtb into the two images
# the RMX3830 bootloader expects:
#
#   boot.img         v4, raw Image, no ramdisk, empty cmdline (as stock)
#   vendor_boot.img  v4, stock vendor ramdisk + our DTBO + stock bootconfig
#
# The board DTS /chosen/bootargs is the cmdline the stock bootloader actually
# uses (the stock vendor_boot vendor_cmdline does not show up in /proc/cmdline),
# so the flags live there; the image cmdlines mirror them as belt-and-braces,
# including the stock init=/init and root=/dev/ram0 flags.
#
# Both outputs are padded with zeros to the stock partition sizes so a stale
# AVB footer from the vendor image cannot survive the flash.  They are NOT
# signed: flashing them requires an unlocked bootloader.  You flash, not this
# script.
#
# Host-side tooling: needs mkbootimg (AOSP) or scripts/tools/mkbootimg.py,
# plus python3.  Packing itself is userspace work and is fine in Termux;
# kernel builds belong on an x86_64 host.

set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repo_root=$(CDPATH= cd -- "$script_dir/.." && pwd)

kernel=
dtb=
out=
stock="$repo_root/stock"
cmdline="earlycon console=tty0 console=ttyS1,921600n8 ignore_loglevel log_buf_len=4M loop.max_part=7 firmware_class.path=/odm/firmware,/vendor/firmware init=/init root=/dev/ram0 rw printk.devkmsg=on ftrace_dump_on_oops swiotlb=1 dummy_hcd.num=0 rcupdate.rcu_expedited=1 rcu_nocbs=0-7 kpti=0 clk_ignore_unused pd_ignore_unused"
vendor_cmdline=
boot_size=64M
vendor_boot_size=100M

usage() {
	cat <<EOF
usage: $0 --kernel Image --dtb ums9230-hulk.dtb [options]

  --out DIR               output directory (default: ./out)
  --stock DIR             unpacked stock dir (default: $repo_root/stock)
  --cmdline STR           boot.img cmdline (default: $cmdline)
  --vendor-cmdline STR    vendor_boot cmdline (default: <cmdline> bootconfig bootconfig)
  --boot-size SIZE        pad boot.img to SIZE (default: 64M)
  --vendor-boot-size SIZE pad vendor_boot.img to SIZE (default: 100M)
EOF
}

while [ $# -gt 0 ]; do
	case "$1" in
	--kernel) kernel=$2; shift 2 ;;
	--dtb) dtb=$2; shift 2 ;;
	--out) out=$2; shift 2 ;;
	--stock) stock=$2; shift 2 ;;
	--cmdline) cmdline=$2; shift 2 ;;
	--vendor-cmdline) vendor_cmdline=$2; shift 2 ;;
	--boot-size) boot_size=$2; shift 2 ;;
	--vendor-boot-size) vendor_boot_size=$2; shift 2 ;;
	-h|--help) usage; exit 0 ;;
	*) echo "unknown argument: $1" >&2; usage >&2; exit 2 ;;
	esac
done

[ -n "$kernel" ] || { echo "--kernel is required" >&2; exit 2; }
[ -n "$dtb" ] || { echo "--dtb is required" >&2; exit 2; }
[ -n "$out" ] || out="$PWD/out"
[ -n "$vendor_cmdline" ] || vendor_cmdline="$cmdline bootconfig bootconfig"

for f in "$kernel" "$dtb" \
	 "$stock/vendor_boot/vendor_ramdisk00" \
	 "$stock/vendor_boot/bootconfig"; do
	[ -f "$f" ] || { echo "missing: $f" >&2; exit 1; }
done

# LK's "fix dtb" stage requires the stock root sc-id string; refuse to pack a
# DTB that would be rejected with "Property sprd,sc-id is not formatted
# correctly".  fdtget is optional here; CI has an unconditional check.
if command -v fdtget >/dev/null 2>&1; then
	sc_id=$(fdtget -t s "$dtb" / sprd,sc-id 2>/dev/null || true)
	if [ "$sc_id" != "ums9230 1000 1000" ]; then
		echo "error: $dtb root sprd,sc-id is '$sc_id', expected 'ums9230 1000 1000'" >&2
		exit 1
	fi
	# LK also applies the stock Hulk /dtbo overlay; refuse a DTB that is
	# missing overlay symbols or target phandles (FDT_ERR_NOTFOUND).
	python3 "$script_dir/tools/check-hulk-dtb.py" --dtb "$dtb" \
		--symbols-file "$script_dir/tools/hulk-dtbo-symbols.txt"
fi

if ! command -v mkbootimg >/dev/null 2>&1 &&
   [ ! -f "$script_dir/tools/mkbootimg.py" ]; then
	echo "mkbootimg not found in PATH and $script_dir/tools/mkbootimg.py is missing" >&2
	exit 1
fi

run_mkbootimg() {
	if command -v mkbootimg >/dev/null 2>&1; then
		mkbootimg "$@"
	else
		python3 "$script_dir/tools/mkbootimg.py" "$@"
	fi
}

mkdir -p "$out"

dtbo="$out/ums9230-hulk.dtbo"
boot_img="$out/boot.img"
vendor_boot_img="$out/vendor_boot.img"

python3 "$script_dir/mkdtbo.py" "$dtb" -o "$dtbo"

# boot.img v4: one header page, then the raw Image.  No ramdisk, no signature.
run_mkbootimg --header_version 4 \
	--kernel "$kernel" \
	--cmdline "$cmdline" \
	-o "$boot_img"

# vendor_boot.img v4.  --base 0 is required: mkbootimg defaults to 0x10000000
# and the stock header stores absolute addresses 0x8000 / 0x5400000 / 0x100 /
# 0x1f00000, i.e. base 0.
run_mkbootimg --header_version 4 \
	--vendor_boot "$vendor_boot_img" \
	--vendor_ramdisk "$stock/vendor_boot/vendor_ramdisk00" \
	--dtb "$dtbo" \
	--vendor_cmdline "$vendor_cmdline" \
	--vendor_bootconfig "$stock/vendor_boot/bootconfig" \
	--pagesize 4096 \
	--base 0 \
	--kernel_offset 0x8000 \
	--ramdisk_offset 0x5400000 \
	--tags_offset 0x100 \
	--dtb_offset 0x1f00000

# Extend to the partition size with zeros: the stock images carry an AVB
# footer at their original end, and a short flash would leave the old footer
# in place.  Refuse to truncate a too-large image.
pad_to() {
	file=$1
	size=$2
	num=${size%[KkMmGg]}
	unit=${size#"$num"}
	case "$unit" in
	""|b|B) mult=1 ;;
	k|K) mult=1024 ;;
	m|M) mult=1048576 ;;
	g|G) mult=1073741824 ;;
	*) echo "bad size: $size" >&2; exit 2 ;;
	esac
	limit=$((num * mult))
	cur=$(wc -c < "$file")
	if [ "$cur" -gt "$limit" ]; then
		echo "$file is $cur bytes, larger than the $size limit" >&2
		exit 1
	fi
	truncate -s "$limit" "$file"
}

pad_to "$boot_img" "$boot_size"
pad_to "$vendor_boot_img" "$vendor_boot_size"

if command -v unpack_bootimg >/dev/null 2>&1; then
	tmp=$(mktemp -d)
	mkdir -p "$tmp/boot" "$tmp/vendor"
	echo "== boot.img =="
	unpack_bootimg --boot_img "$boot_img" --out "$tmp/boot" 2>&1 | head -20 || true
	echo "== vendor_boot.img =="
	unpack_bootimg --boot_img "$vendor_boot_img" --out "$tmp/vendor" 2>&1 | head -30 || true
	rm -rf "$tmp"
fi

echo
ls -l "$boot_img" "$vendor_boot_img" "$dtbo"
sha256sum "$boot_img" "$vendor_boot_img" "$dtbo"
echo
echo "Not AVB-signed.  Flash only on an unlocked device; you do the flashing."
