#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-only
#
# Assemble the WCN SDIO readback test package from a fork-built Image/DTB
# and a vendor_boot image carrying the stock vendor ramdisk + bootconfig.
#
# The vendor ramdisk is not in this repository.  CI passes a vendor_boot.img
# extracted from an existing public test release; this script only reads its
# ramdisk and bootconfig and never flashes anything.

set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repo_root=$(CDPATH= cd -- "$script_dir/.." && pwd)

kernel=
dtb=
vendor_boot=
out="$repo_root/out/wcn-readback-test"

usage() {
	cat <<EOF
usage: $0 --kernel Image --dtb ums9230-hulk.dtb --vendor-boot vendor_boot.img [--out DIR]
EOF
}

while [ $# -gt 0 ]; do
	case "$1" in
	--kernel) kernel=$2; shift 2 ;;
	--dtb) dtb=$2; shift 2 ;;
	--vendor-boot) vendor_boot=$2; shift 2 ;;
	--out) out=$2; shift 2 ;;
	-h|--help) usage; exit 0 ;;
	*) echo "unknown argument: $1" >&2; usage >&2; exit 2 ;;
	esac
done

[ -n "$kernel" ] || { echo "--kernel is required" >&2; exit 2; }
[ -n "$dtb" ] || { echo "--dtb is required" >&2; exit 2; }
[ -n "$vendor_boot" ] || { echo "--vendor-boot is required" >&2; exit 2; }
for f in "$kernel" "$dtb" "$vendor_boot"; do
	[ -f "$f" ] || { echo "missing: $f" >&2; exit 1; }
done
command -v zip >/dev/null 2>&1 || { echo "zip is required" >&2; exit 1; }

mkdir -p "$out"
tmp="$out/.tmp.$$"
trap 'rm -rf "$tmp"' EXIT INT TERM
mkdir -p "$tmp/stock/vendor_boot"

python3 "$script_dir/tools/unpack_vendor_boot.py" \
	--boot-img "$vendor_boot" --out "$tmp/stock/vendor_boot"

cmdline='earlycon console=tty0 console=ttyS1,921600n8 ignore_loglevel log_buf_len=4M loop.max_part=7 firmware_class.path=/odm/firmware,/vendor/firmware init=/init root=/dev/ram0 rw printk.devkmsg=on ftrace_dump_on_oops swiotlb=1 dummy_hcd.num=0 rcupdate.rcu_expedited=1 rcu_nocbs=0-7 kpti=0 clk_ignore_unused pd_ignore_unused unisoc_wcn_boot.auto_power=1 unisoc_wcn_boot.sdio_transport=1 unisoc_wcn_boot.sdio_readback=1'

"$script_dir/pack-fork-images.sh" \
	--kernel "$kernel" --dtb "$dtb" --stock "$tmp/stock" \
	--out "$out" --cmdline "$cmdline"

kernel_sha=$(sha256sum "$kernel" | cut -d' ' -f1)
dtb_sha=$(sha256sum "$dtb" | cut -d' ' -f1)
boot_sha=$(sha256sum "$out/boot.img" | cut -d' ' -f1)
vendor_sha=$(sha256sum "$out/vendor_boot.img" | cut -d' ' -f1)

branch=${GITHUB_REF_NAME:-$(git -C "$repo_root" branch --show-current 2>/dev/null || echo unknown)}
commit=${GITHUB_SHA:-$(git -C "$repo_root" rev-parse HEAD 2>/dev/null || echo unknown)}
repo=${GITHUB_REPOSITORY:-CodeVortax/kernel-port}
if [ -n "${GITHUB_RUN_ID:-}" ]; then
	run_url="https://github.com/$repo/actions/runs/$GITHUB_RUN_ID"
else
	run_url="(local build; no CI run)"
fi

cat > "$out/test.txt" <<'EOF'
RMX3830 (Realme C51) Linux 7.1 - WCN SDIO readback test
========================================================

This is a diagnostic WCN test, not the first-boot test and not a daily driver.
It powers the Marlin3 Lite WCN chip, brings up SDIO function 1 and READS
registers only.  It does NOT upload firmware, start the WCN core, start GNSS,
or bring up Wi-Fi/Bluetooth.

DO NOT modify, flash or disable vbmeta (vbmeta_a/vbmeta_b/avbmeta_rs)!
The device is unlocked and LK already skips boot-image verification.  Editing
vbmeta flags has crashed the stock LK in its own AVB code (instruction abort
at EL2 PC 0x0) and is not needed.

Check the active slot first:

    fastboot getvar current-slot

Use the active boot slot (for slot a: boot_a, for slot b: boot_b):

    fastboot flash boot_a boot.img
    fastboot flash vendor_boot vendor_boot.img
    fastboot reboot

(If current-slot is b, use boot_b instead of boot_a.  The earlier C51 test
used the generic vendor_boot name; leave vbmeta untouched.)

There is no separate DTBO to flash; it is inside vendor_boot.img.  The images
are unsigned, so the bootloader must be unlocked.  If fastboot refuses them,
restore the stock images and report the exact error.  Send the full
bootloader log after flashing, including any LK lines about boot_a/b,
sprd,sc-id, matching DTB, or vbmeta.

What this build changes
-----------------------
- sdio1 and the Marlin3 Lite WCN node are enabled.
- sdio1 uses broken-cd, so the MMC core can find the card after the driver
  powers the chip.
- The kernel cmdline turns on:
      unisoc_wcn_boot.auto_power=1
      unisoc_wcn_boot.sdio_transport=1
      unisoc_wcn_boot.sdio_readback=1
- All upload/start gates stay off:
      upload_firmware=0 start_core=0 gnss_upload=0 gnss_start=0
      pub_int_en0=0 gnss_readback=0

What to look for in the kernel log
---------------------------------
The useful WCN lines should look like (exact values vary):

    unisoc_wcn_boot ...: resources: ...
    unisoc_wcn_boot ...: Marlin3 Lite WCN power/reset sequence complete
    unisoc_wcn_boot ...: WCN boot driver ready (sdio_transport=1 auto_power=1 ...)
    mmc1: new SDIO card at address ...
    unisoc_wcn_boot ...: SDIO card 0000:0000 found on sdio1 ...
    unisoc_wcn_boot ...: SDIO func1 up (blksz ...); gates: readback=1 ...
    unisoc_wcn_boot ...: readback 0x........ = 0x........  ...

Also report the SDIO vendor/device IDs if the card line prints them, and any
line containing sdhci-sprd, mmc1, sdio1, WCN, error, timeout, or EPROBE_DEFER.

Expected noise
--------------
Because this test uses broken-cd and does not yet have the SDIO-only no-poll
fix, the SDHCI driver may dump registers or time out while the WCN chip is
still off.  Those lines are expected until the card is detected.  Do not stop
at the first timeout: send the lines before and after it.

What to report
--------------
1. The full dmesg/kernel log, or a photo of the last 20-30 visible lines.
2. Whether the WCN power line appears.
3. Whether an SDIO card was found, and its vendor:device ID.
4. Whether "SDIO func1 up" and any "readback" lines appear.
5. Any error/timeout/EPROBE_DEFER around WCN, SDIO, sdhci or regulators.
6. Whether the phone reboots, hangs, or goes black, and when.

Restore
-------
The stock boot/vendor_boot images are in the phone's stock backup
(/sdcard/Compressed/stock/).  Restore them with fastboot if this test leaves
the phone unable to boot.  Check fastboot getvar current-slot first and flash
the active boot slot:

    # slot a:
    fastboot flash boot_a /path/to/stock/boot.img
    # OR slot b:
    fastboot flash boot_b /path/to/stock/boot.img
    fastboot flash vendor_boot /path/to/stock/vendor_boot.img
    fastboot reboot

Do NOT modify or flash vbmeta.  You flash; this package does not touch the
device.
EOF

cat > "$out/README.md" <<EOF
# Realme C51 (RMX3830) - Linux 7.1 WCN SDIO readback test

**Diagnostic test package.** Not a daily driver. Unsigned images: unlocked
bootloader required. The tester flashes; the agent does not write to the
device.

**DO NOT modify, flash or disable vbmeta** (vbmeta_a/vbmeta_b/avbmeta_rs).
The device is unlocked and LK skips boot-image verification; editing vbmeta
flags crashes stock LK in its own AVB code (EL2 PC 0x0).  Leave it untouched.
Check \`fastboot getvar current-slot\` and flash the active \`boot_a\` or \`boot_b\`;
the earlier C51 test used \`fastboot flash vendor_boot vendor_boot.img\`.  Send
the full bootloader log after flashing.

This build enables \`sdio1\` and the Marlin3 Lite WCN node, powers the chip and
reads registers over SDIO function 1. It does **not** upload firmware, start
the WCN core, start GNSS, or bring up Wi-Fi/Bluetooth.  The DTB carries the
stock root \`sprd,sc-id = "ums9230 1000 1000"\` string required by LK's DTB
matching.

## Package contents

| file | purpose |
|---|---|
| \`boot.img\` | Linux 7.1 kernel with the WCN readback test |
| \`vendor_boot.img\` | stock vendor ramdisk + board DTBO + stock bootconfig |
| \`test.txt\` | test instructions and known limits |
| \`README.md\` | this file |
| \`SHA256SUMS.txt\` | image checksums |

There is **no separate DTBO** to flash: it is inside \`vendor_boot.img\`.

## Source

- Meta repo: <https://github.com/$repo>
- Branch: \`$branch\`
- Meta commit: \`$commit\`
- Kernel fork: \`https://codeberg.org/ums9230-mainline/linux\` @ \`4a5b97b821b846f9a25a99a4fdcb3040fd910965\`
- CI run: $run_url
- Source \`Image\` sha256: \`$kernel_sha\`
- Source DTB sha256: \`$dtb_sha\`

## Verify

\`\`\`sh
sha256sum boot.img vendor_boot.img
\`\`\`

Expected:

\`\`\`text
$boot_sha  boot.img
$vendor_sha  vendor_boot.img
\`\`\`

## Flash

Phone in fastboot, bootloader unlocked.  Check the active slot first:

\`\`\`sh
fastboot getvar current-slot
\`\`\`

On slot a (the tester's slot):

\`\`\`sh
fastboot flash boot_a boot.img
fastboot flash vendor_boot vendor_boot.img
fastboot reboot
\`\`\`

On slot b use \`fastboot flash boot_b boot.img\`; keep
\`fastboot flash vendor_boot vendor_boot.img\` (prior C51 test command).
Do **not** modify, flash or disable vbmeta; leave it untouched.  No other
partition is written. Do not flash a \`.dtbo\` separately.  Send the full
bootloader log after flashing.

## Expected result

- The WCN driver should print its power/reset sequence and register readback
  values.
- The SDIO card may print as \`0000:0000\`; the readback test is matching on
  the \`sdio1\` controller rather than a known vendor ID.
- Wi-Fi, Bluetooth, GNSS, modem, camera and GPU are **not** expected to work.
- The stock Android vendor ramdisk is used. The stock \`/odm/firmware\` WCN blobs
  are read from the phone; no proprietary firmware is in this package.

Because this test uses \`broken-cd\` and not yet the SDIO-only no-poll fix,
SDHCI timeout/register-dump lines are possible until the card is detected.
Report them together with the WCN lines around them.

If the screen stays black or the phone hangs, report whether it is alive, when
it stopped, a photo/video, the last visible lines, and any fastboot error. The
known-good first-boot package remains on the test phone at
\`/sdcard/kernel-test-rmx3830.zip\`.

## Restore stock

Keep the stock \`boot.img\` and \`vendor_boot.img\` before flashing.  Check
\`fastboot getvar current-slot\` and restore the active boot slot:

\`\`\`sh
# slot a: fastboot flash boot_a /path/to/stock/boot.img
# slot b: fastboot flash boot_b /path/to/stock/boot.img
fastboot flash vendor_boot /path/to/stock/vendor_boot.img
fastboot reboot
\`\`\`

Do not modify or flash vbmeta.  Do not lock the bootloader and do not wipe
data.
EOF

(cd "$out" && sha256sum boot.img vendor_boot.img > SHA256SUMS.txt)

zip="$out/kernel-test-wcn-readback-rmx3830.zip"
rm -f "$zip"
(cd "$out" && zip -1 -q "$(basename "$zip")" \
	boot.img vendor_boot.img test.txt README.md SHA256SUMS.txt)
zip_sha=$(sha256sum "$zip" | cut -d' ' -f1)

cat > "$out/release-notes.md" <<EOF
# WCN SDIO readback test (rolling)

Built from \`$branch\` @ \`$commit\`.

- CI run: $run_url
- Package: \`$(basename "$zip")\`
- Package sha256: \`$zip_sha\`
- \`boot.img\`: \`$boot_sha\`
- \`vendor_boot.img\`: \`$vendor_sha\`

This test enables \`sdio1\` + Marlin3 Lite with \`auto_power\`,
\`sdio_transport\` and \`sdio_readback\` only. Firmware upload, WCN core start,
GNSS start and PUB_INT writes are disabled. Tester instructions are in
\`test.txt\` inside the package.
EOF

echo
echo "package: $zip"
echo "sha256:  $zip_sha"
echo "boot:    $boot_sha"
echo "vendor:  $vendor_sha"
