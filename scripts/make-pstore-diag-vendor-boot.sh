#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
#
# Build a pstore-diagnostic vendor_boot.img for the C51.
#
# The stock vendor ramdisk's /init is replaced with a small wrapper that runs
# before Android init.  It copies /sys/fs/pstore/* and the current dmesg to
# the metadata partition, then execs the real /system/bin/init.  This gives us
# a persistent copy of the 7.1 kernel console even when the UART is dead and
# Android would otherwise clear pstore.
#
# This script does not build a kernel and does not flash anything.  It only
# repacks an existing vendor_boot.img (the Step-C one) with a modified vendor
# ramdisk.  The output contains proprietary stock ramdisk content: keep it in
# out/ and never commit it.

set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repo_root=$(CDPATH= cd -- "$script_dir/.." && pwd)

vendor_boot=
out=
work=
keep_work=0
pad_size=100M

usage() {
	cat <<EOF
usage: $0 --vendor-boot vendor_boot.img [options]

  --vendor-boot FILE   base vendor_boot.img (required; e.g. the Step-C one)
  --out DIR            output directory (default: \$repo/out/pstore-diag)
  --work DIR           temporary work directory (default: \$out/work)
  --keep-work          do not delete the work directory
  --pad-size SIZE      pad output to SIZE (default: 100M)
  -h|--help            this help

Requires: python3, cpio, gzip, lz4, truncate and scripts/tools/mkbootimg.py.
EOF
}

while [ $# -gt 0 ]; do
	case "$1" in
	--vendor-boot) vendor_boot=$2; shift 2 ;;
	--out) out=$2; shift 2 ;;
	--work) work=$2; shift 2 ;;
	--keep-work) keep_work=1; shift ;;
	--pad-size) pad_size=$2; shift 2 ;;
	-h|--help) usage; exit 0 ;;
	*) echo "unknown argument: $1" >&2; usage >&2; exit 2 ;;
	esac
done

[ -n "$vendor_boot" ] || { echo "--vendor-boot is required" >&2; exit 2; }
[ -f "$vendor_boot" ] || { echo "missing: $vendor_boot" >&2; exit 1; }
[ -n "$out" ] || out="$repo_root/out/pstore-diag"
[ -n "$work" ] || work="$out/work"

# Make paths absolute: the cpio extraction runs after a cd.
case "$vendor_boot" in /*) ;; *) vendor_boot="$PWD/$vendor_boot" ;; esac
case "$out" in /*) ;; *) out="$PWD/$out" ;; esac
case "$work" in /*) ;; *) work="$PWD/$work" ;; esac

for cmd in python3 cpio gzip lz4 truncate od; do
	command -v "$cmd" >/dev/null 2>&1 || {
		echo "missing command: $cmd" >&2
		exit 1
	}
done
[ -f "$script_dir/tools/mkbootimg.py" ] || {
	echo "missing: $script_dir/tools/mkbootimg.py" >&2
	exit 1
}
[ -f "$script_dir/tools/unpack_vendor_boot.py" ] || {
	echo "missing: $script_dir/tools/unpack_vendor_boot.py" >&2
	exit 1
}

rm -rf "$work"
mkdir -p "$work/base" "$out"
if [ "$keep_work" -eq 0 ]; then
	trap 'rm -rf "$work"' EXIT HUP INT TERM
fi

python3 "$script_dir/tools/unpack_vendor_boot.py" \
	--boot-img "$vendor_boot" --out "$work/base" >/dev/null

# The vendor cmdline is at header offset 28 (vendor_boot v4: 8 magic + 5 u32).
dd if="$vendor_boot" bs=1 skip=28 count=2048 2>/dev/null | \
	tr -d '\000' > "$work/vendor_cmdline"

# Decompress the vendor ramdisk.  Stock C51 uses legacy LZ4; accept gzip and
# plain cpio as well so the script also works with repacked images.
ramdisk="$work/base/vendor_ramdisk00"
magic=$(od -An -tx1 -N4 "$ramdisk" | tr -d ' \n')
case "$magic" in
02214c18) lz4 -d -l -f "$ramdisk" "$work/vendor.cpio" >/dev/null 2>&1 ;;
1f8b*) gzip -dc "$ramdisk" > "$work/vendor.cpio" ;;
*) cp "$ramdisk" "$work/vendor.cpio" ;;
esac

[ -s "$work/vendor.cpio" ] || {
	echo "could not decompress vendor ramdisk" >&2
	exit 1
}

mkdir -p "$work/root"
(cd "$work/root" && cpio -idm --quiet < "$work/vendor.cpio")

# Replace /init (a symlink to /system/bin/init on stock) with our wrapper.
rm -f "$work/root/init"
cat > "$work/root/init" <<'DIAG_EOF'
#!/system/bin/sh
# pstore diagnostic wrapper: runs before Android init.
PATH=/system/bin
export PATH

[ -e /proc/cmdline ] || mount -t proc proc /proc 2>/dev/null
[ -d /sys/fs/pstore ] || mount -t sysfs sysfs /sys 2>/dev/null
[ -e /dev/null ] || mount -t devtmpfs devtmpfs /dev 2>/dev/null

diag_mount=
if [ -d /metadata ] && grep -q ' /metadata ' /proc/mounts; then
	diag_mount=/metadata
else
	mkdir -p /dev/block /mnt/pstore-diag

	# Android ueventd has not run yet, so /dev/block/by-name does not
	# exist.  Ask the kernel's sysfs uevent files for the metadata
	# partition and create the device node ourselves if devtmpfs did not.
	make_dev() {
		dev=$1
		sysdev=$2
		[ -e "$dev" ] && return 0
		[ -r "$sysdev/dev" ] || return 1
		set -- $(cat "$sysdev/dev")
		mknod "$dev" b "$1" "$2"
	}

	metadata_dev=
	for uevent in /sys/block/mmcblk0/mmcblk0p*/uevent; do
		[ -f "$uevent" ] || continue
		grep -q '^PARTNAME=metadata$' "$uevent" || continue
		sysdev=${uevent%/uevent}
		metadata_dev=/dev/block/$(basename "$sysdev")
		make_dev "$metadata_dev" "$sysdev" || metadata_dev=
		break
	done
	# Unit-2 fallback when sysfs is unavailable (metadata = mmcblk0p55).
	if [ -z "$metadata_dev" ]; then
		metadata_dev=/dev/block/mmcblk0p55
		make_dev "$metadata_dev" /sys/block/mmcblk0/mmcblk0p55 ||
			metadata_dev=
	fi
	# by-name may exist on a later boot with ueventd already running.
	if [ -z "$metadata_dev" ] && [ -e /dev/block/by-name/metadata ]; then
		metadata_dev=/dev/block/by-name/metadata
	fi

	if [ -n "$metadata_dev" ]; then
		for fs in ext4 f2fs; do
			if mount -t "$fs" -o rw "$metadata_dev" /mnt/pstore-diag 2>/dev/null; then
				diag_mount=/mnt/pstore-diag
				break
			fi
		done
	fi
fi

if [ -n "$diag_mount" ]; then
	dest="$diag_mount/pstore-diag"
	mkdir -p "$dest"
	{
		echo "copied at: $(date)"
		echo "metadata: ${metadata_dev:-already mounted}"
		echo "cmdline:"
		cat /proc/cmdline 2>/dev/null
		echo
		echo "pstore files:"
		ls -la /sys/fs/pstore 2>/dev/null
	} > "$dest/status.txt"
	cat /proc/cmdline > "$dest/cmdline.txt" 2>/dev/null
	for f in /sys/fs/pstore/*; do
		[ -f "$f" ] || continue
		cat "$f" > "$dest/$(basename "$f")" 2>/dev/null
	done
	dmesg > "$dest/dmesg.txt" 2>/dev/null
	sync
	if [ "$diag_mount" != /metadata ]; then
		umount "$diag_mount" 2>/dev/null || umount -l "$diag_mount" 2>/dev/null
	fi
	echo "pstore-diag: wrote to $dest" > /dev/kmsg 2>/dev/null
else
	echo "pstore-diag: metadata mount failed" > /dev/kmsg 2>/dev/null
fi

exec /system/bin/init "$@"
DIAG_EOF
chmod 0755 "$work/root/init"

# Repack as gzip cpio.  Ownership is normalised to root; SELinux labels come
# from file_contexts, not from the cpio archive.
(cd "$work/root" && find . -print | cpio -o -H newc --quiet -R 0:0 2>/dev/null) | \
	gzip -9 > "$work/vendor_ramdisk.gz"

python3 "$script_dir/tools/mkbootimg.py" \
	--header_version 4 \
	--vendor_boot "$out/vendor_boot.img" \
	--vendor_ramdisk "$work/vendor_ramdisk.gz" \
	--dtb "$work/base/dtb" \
	--vendor_cmdline "$(cat "$work/vendor_cmdline")" \
	--vendor_bootconfig "$work/base/bootconfig" \
	--pagesize 4096 \
	--base 0 \
	--kernel_offset 0x8000 \
	--ramdisk_offset 0x5400000 \
	--tags_offset 0x100 \
	--dtb_offset 0x1f00000

cur=$(wc -c < "$out/vendor_boot.img")
num=${pad_size%[KkMmGg]}
unit=${pad_size#"$num"}
case "$unit" in
""|b|B) mult=1 ;;
k|K) mult=1024 ;;
m|M) mult=1048576 ;;
g|G) mult=1073741824 ;;
*) echo "bad pad size: $pad_size" >&2; exit 2 ;;
esac
limit=$((num * mult))
if [ "$cur" -gt "$limit" ]; then
	echo "vendor_boot.img is $cur bytes, larger than $pad_size" >&2
	exit 1
fi
truncate -s "$limit" "$out/vendor_boot.img"

echo
echo "wrote: $out/vendor_boot.img"
sha256sum "$out/vendor_boot.img"
echo
echo "Flash together with the matching Step-C boot.img.  You flash; this"
echo "script never touches the device."
