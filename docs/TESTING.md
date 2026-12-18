# Testing the C51 (RMX3830) U-Boot chainload

Status: **unverified on hardware**. The chainload image and U-Boot port have
only been built/validated statically until the first CI run and the tester
flashes them. The tester performs every flash; this repository never writes to
the phone.

## What this path does

1. The stock C51 bootloader loads an Android **header-v4** `boot` image from
   the active `boot` slot.
2. That image's kernel payload is **U-Boot** (`u-boot.bin`), with a **4 KiB
   dummy initramfs** as its ramdisk. [Verified reference: Nura/Jolla C2 uses
   this chainload scheme; our CI builds the same layout with
   `scripts/build-uboot-chainload.sh` and verifies header version 4 and the
   4096-byte zero dummy initramfs with `scripts/verify-uboot-chainload.py`.]
3. U-Boot configures the C51 UART1/framebuffer and scans MMC. Its `bootcmd`
   tries the SD card first (`mmc1` = `sdio0`), then eMMC (`mmc0` = `sdio3`),
   using `bootflow`/extlinux. [Verified static aliases from the stock C51 DT;
   U-Boot hardware detection is an assumption until tested (Q47).]
4. The sample `extlinux.conf` loads the Linux `Image`, the Linux DTB
   `sprd/ums9230-hulk.dtb`, and an optional initramfs from the boot partition.

### Important EL2 caveat (not fixed by this path)

[Verified from the 2026-12-17 test report] The earlier WCN readback attempt
stopped after `vbmeta_a: VERIFICATION_DISABLED` with an **instruction abort at
EL2, PC `0x0`, permission fault level 1**, before any Linux handoff. The cause
is still open (Q48).

A U-Boot chainload **still goes through the stock bootloader loading the
`boot` slot** and may hit the same abort before U-Boot runs at all. This path
does **not** claim to fix that failure. If the same abort appears before a
U-Boot banner, report the complete bootloader log, the exact fastboot/vbmeta
commands used earlier, and any pstore from the first bootloop. Do not blame
U-Boot if U-Boot never starts.

## What CI produces

Run **Actions → `ums9230-hulk U-Boot chainload` → Run workflow** (or push a
change under `uboot/**`). The workflow fetches
`https://codeberg.org/ums9230-mainline/u-boot` at the pinned SHA in the
workflow and applies `uboot/` plus the 24bpp video patch. [Static until the
workflow is pushed and run.] The same overlay and workflow are also published
standalone at <https://github.com/CodeVortax/uboot-rmx3830> (pin
`c92e1b8524374036dfae542c15391ef84e791cbd`); the standalone repo's CI was
triggered on 2026-12-18.

Download the artifact `ums9230-hulk-uboot-chainload-<github-sha>` and extract
it. It contains:

| file | meaning |
|---|---|
| `u-boot.bin` | C51 U-Boot binary (`ARCH=arm` build of `ums9230-hulk_defconfig`) |
| `u-boot.dtb` | U-Boot control DT built from `ums9230-hulk.dts` |
| `boot_a.img` | Android header-v4 chainload image containing `u-boot.bin` + 4 KiB dummy initramfs |
| `dummy-initramfs` | 4096 zero bytes; not the Linux initramfs |
| `extlinux.conf` | sample bootflow/extlinux config to place on the boot partition |
| `SHA256SUMS` | checksums for the files above |
| `uboot-build.log` | CI build log |

Verify before flashing:

```sh
sha256sum -c SHA256SUMS
```

[Verified: `boot_a.img` is built with `--header_version 4`, 4096-byte pages,
`--kernel u-boot.bin`, and a 4096-byte zero `--ramdisk`; the verifier checks
the header and payload offsets.]

## Before you flash

### 1. Know the active slot

[Verified on the live C51, 2026-12-08] the phone booted slot **`_b`**
(`sprdboot.slot_suffix=_b`), and the by-name map exposes both `boot_a` and
`boot_b`. The artifact is named `boot_a.img` after the Nura convention, but its
contents are slot-agnostic. **Write the active slot**, not blindly `boot_a`.
Nura's pmaports deviceinfo uses `boot_a`, which matches its slot-A reference;
the live C51 evidence says slot B.

From the stock bootloader's fastboot mode (use the same method that worked for
the earlier C51 tests):

```sh
fastboot getvar current-slot
```

- If it reports `b` (expected for the live C51):

  ```sh
  fastboot flash boot_b boot_a.img
  ```

- If it reports `a` (or you deliberately switched to slot A):

  ```sh
  fastboot flash boot_a boot_a.img
  ```

[Assumption] `fastboot getvar current-slot` is supported by the C51 stock
fastboot. If it is not, check the slot with the bootloader's displayed
`slot_suffix` or `fastboot getvar all` and choose `boot_b`/`boot_a` accordingly.

Do **not** flash `u-boot.bin` raw to a partition, do not flash `spl_a/spl_b`,
do not flash any Reeder/Jolla `u-boot-spl-16k-ufs-sign.bin` or `splloader`, and
do not flash `vendor_boot`, `dtbo`, `super`, or userdata for this test. The
Linux kernel/DTB/initramfs live on the SD card payload in the next section for
the first test. [Verified constraint from Nura audit and the C51
unlocked/AVB-disabled state.]

### 2. Prepare the SD card boot payload (recommended)

Because U-Boot tries `mmc1` (SD card) before `mmc0` (eMMC), an SD card keeps
the chainload test off the eMMC boot partitions until U-Boot is proven.

Use a blank/made-for-test SD card (all data on it will be destroyed). Format
partition 1 as FAT32 or ext4, mount it, and create this layout:

```text
/boot/Image                       <- Linux arm64 Image from the kernel CI artifact
/boot/sprd/ums9230-hulk.dtb       <- Linux DTB from the kernel CI artifact
/boot/initramfs.cpio.gz           <- optional real initramfs (see note below)
/boot/extlinux/extlinux.conf      <- from the U-Boot CI artifact
```

Example on a Linux host or Termux with the needed tools (replace `/dev/sdX1`
with your SD card partition 1):

```sh
sudo mkfs.ext4 -L c51boot /dev/sdX1
sudo mount /dev/sdX1 /mnt/c51boot
sudo mkdir -p /mnt/c51boot/boot/sprd /mnt/c51boot/boot/extlinux
sudo cp Image /mnt/c51boot/boot/Image
sudo cp ums9230-hulk.dtb /mnt/c51boot/boot/sprd/ums9230-hulk.dtb
sudo cp extlinux.conf /mnt/c51boot/boot/extlinux/extlinux.conf
# optional, if you have the real Linux initramfs:
# sudo cp initramfs.cpio.gz /mnt/c51boot/boot/initramfs.cpio.gz
sync
sudo umount /mnt/c51boot
```

Notes:

- `Image` and `ums9230-hulk.dtb` come from the `ums9230-hulk (fork overlay)`
  Linux workflow artifact; the workflow does not currently combine them with
  this U-Boot artifact.
- `extlinux.conf` has an `initrd /boot/initramfs.cpio.gz` line. If you do not
  have a real initramfs at that path, remove/comment the `initrd` line before
  booting; otherwise the extlinux bootmeth may fail to load it. [Assumption:
  bootmeth refuses a missing initrd; safe to remove the line.]
- The sample `append` line mirrors the current C51 test line
  (`init=/init root=/dev/ram0 ... unisoc_wcn_boot.*`). For a postmarketOS
  initramfs, replace the `initrd`/`append` settings with the postmarketOS
  cmdline (remove `init=/init root=/dev/ram0` and the WCN test parameters).
- The `extlinux.conf` sample can also live at `/extlinux/extlinux.conf` on the
  partition root; U-Boot's `bootstd` scans both `/` and `/boot/`.
- [Verified static] `CONFIG_CMD_FAT`/`CONFIG_CMD_EXT4` are selected through
  `BOOTSTD_DEFAULTS`, so both FAT and ext4 boot partitions are intended to
  work.

## Flash and boot

1. Enter the stock bootloader's fastboot mode.
2. Flash the chainload image to the **active** boot slot (from section 1):

   ```sh
   fastboot flash boot_b boot_a.img
   fastboot reboot
   ```

   (Use `boot_a` instead if your active slot is A.)

3. Insert the prepared SD card and power on. Expected, in order:
   - **Stock bootloader** output/banner, then it loads our `boot_b` image.
   - **U-Boot** starts and prints its banner/log on `serial1` @ 921600n8 (if
     accessible) and on the 720x1600 framebuffer console.
   - U-Boot runs `preboot=sspi 0 00` (the SPI-ADI hardware init that turns on
     the SD card rails), then `bootcmd` scans `mmc1` (SD) and then `mmc0`
     (eMMC).
   - extlinux prints `Loading kernel`, `Loading fdt` (and `Loading initrd` if
     configured), then U-Boot `booti` starts Linux.

[Verified static configuration] U-Boot env:
`preboot=sspi 0 00`; `bootcmd=bootflow scan -lb mmc1; bootflow scan -lb mmc0`;
`stdout=serial,vidconsole`; `stderr=serial,vidconsole`; `stdin=serial`;
`kernel_addr_r=0x80080000`; `fdt_addr_r=0x9df00000`;
`ramdisk_addr_r=0xa0000000`; `CONFIG_SYS_BOOTM_LEN=0x4000000` (64 MiB, enough
for the ~13 MiB current `Image`). U-Boot's `serial_sprd.c` does not program the
baud rate, so 921600n8 relies on the stock bootloader leaving UART1 at that
rate. [Verified stock console speed `921600n8`; physical UART pads are not
confirmed present on C51, so the framebuffer console is the practical log
channel unless a pad is found.]

## If U-Boot starts but does not boot Linux

Interrupt autoboot at the U-Boot prompt and collect:

```text
mmc list
mmc dev 0; mmc info
mmc dev 1; mmc info
bootflow scan -lb mmc1
bootflow scan -lb mmc0
```

Also check:

```text
ls mmc 1:1 /
ls mmc 1:1 /boot
```

(Partition number `1` assumes the first partition; adjust if different.)
Report the complete U-Boot log and whether the SD card/eMMC are detected.
[All Q47 hardware behavior is unverified until this run.] If the framebuffer
works, photograph or transcribe the last 20–30 lines; if the serial adapter is
available, save the full UART log. If U-Boot `fastboot usb 0` is reachable,
that can be used for diagnostics, but this build has not been hardware-tested
for fastboot flashing.

## Test matrix / evidence to report

For the first run, report:

1. Exact fastboot commands and output (`getvar current-slot`, flash result).
2. Whether the stock bootloader reached U-Boot (banner) or the EL2 abort at
   PC `0x0` appeared again (Q48).
3. Full U-Boot log from serial and/or framebuffer photo, especially `mmc list`
   / `bootflow` output.
4. Whether SD (`mmc1`) and eMMC (`mmc0`) are detected, and whether extlinux
   finds `/boot/extlinux/extlinux.conf`.
5. If Linux starts: `dmesg`/console output, `cat /proc/cmdline`, and pstore
   contents from `/sys/fs/pstore` if present.
6. Whether the phone hangs, reboots, or returns to fastboot.

## Recovery path

This test writes only the active `boot` slot. The SD card is untouched by
flashing and can simply be removed. If the phone does not boot:

1. Power off, remove the SD card, and enter the stock bootloader's fastboot
   mode using your known C51 method (the same method used for earlier tests).
2. Restore the stock boot image to the **same slot** you overwrote. The stock
   backup files are in the phone's stock dump at
   `/storage/emulated/0/Compressed/stock/` (or copy them to the host running
   fastboot):

   ```sh
   # If you flashed boot_b (live active slot _b):
   fastboot flash boot_b /path/to/stock/boot.img

   # If you flashed boot_a (slot A):
   fastboot flash boot_a /path/to/stock/boot.img

   fastboot reboot
   ```

   Example using the phone's stock dump path directly, when fastboot runs on a
   host with access to that file: pass the host path to
   `/storage/emulated/0/Compressed/stock/boot.img` (or copy the file to the
   host first).

3. If earlier tests changed `vendor_boot` or `vbmeta`/`avbmeta_rs` from stock,
   restore those stock images too, using the exact partition names you wrote
   before:

   ```sh
   fastboot flash vendor_boot /path/to/stock/vendor_boot.img
   # only if you changed the AVB metadata partition in an earlier test:
   fastboot flash <the-stock-avb-partition> /path/to/stock/vbmeta.img
   fastboot reboot
   ```

   Do not guess an AVB partition name: use the one from your earlier commands.
   [Verified] the C51 by-name map has separate `avbmeta_rs_a`/`avbmeta_rs_b`
   partitions and the live stock dump contains `boot.img` and `vendor_boot.img`
   in `/storage/emulated/0/Compressed/stock/`.

4. If fastboot itself is unavailable, use the stock recovery/OTA/backup path
   that worked previously; do not lock the bootloader and do not wipe data.
   [The tester has the known-good first-boot/WCN packages and the stock
   boot/vendor_boot backups; this repository does not modify or flash them.]

## Verified vs assumed summary

| Claim | Status |
|---|---|
| C51 U-Boot board files, 24bpp patch, CI scripts/workflow build and artifact layout | **Static-verified in this repo** (`dtc` check of U-Boot DTS, patch apply-check, chainload header verifier, YAML parse); **CI build not yet run** |
| Chainload `boot_a.img` is header v4 with 4 KiB zero dummy initramfs | **Verified by script logic and `verify-uboot-chainload.py`**; not yet flashed on C51 |
| C51 live active slot is `_b`; `boot_a`/`boot_b` exist in by-name | **Verified on live C51 (2026-12-08)** |
| Nura uses `fastboot_partition_kernel="boot_a"` for its slot-A device | **Verified from Nura pmaports deviceinfo** |
| C51 stock bootloader chainloads this exact v4 U-Boot image | **Assumption / Q47 pending hardware test** |
| C51 U-Boot can read SD (`sdio0`) and eMMC (`sdio3`) | **Assumption / Q47 pending hardware test** |
| C51 U-Boot 24bpp framebuffer console works on `0x9caa8000` | **Assumption / hardware verification pending** |
| U-Boot serial1 921600n8 works without baud programming | **Verified stock rate; physical UART access unverified** |
| EL2 instruction abort at PC `0x0` after `vbmeta_a: VERIFICATION_DISABLED` | **Verified from 2026-12-17 report; cause Q48 unresolved** |
| Chainload fixes or bypasses the EL2 abort | **Not claimed; unknown/unproven** |
