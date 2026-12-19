# Testing the C51 (RMX3830): stock baseline, U-Boot chainload, kernel test

Status: **LK has started both the U-Boot chainload image and the final Step-C Linux images on hardware; U-Boot's own execution and the 7.1 kernel output are still not captured.** The U-Boot chainload image, Linux DTB and test packages have been built and statically/CI-verified. The tester performs every flash; this repository never writes to the phone.

Latest Step-C evidence (`step-C-uboot-log.txt`, LK stored log): at
2026-12-19 20:11:27 LK loaded `boot_a` kernel 13,146,624 B and
`vendor_boot` ramdisk 36,140,521 B / dt 65,885 B, then logged
`[start_linux] start linux at PC:0x80080000, dt_addr:0x9df00000`. These match
the final bundle (kernel sha256 `f16fdcee…`, vendor DTB `0a398eca…`). The log
contains no 7.1 kernel output or pstore record and cannot diagnose the
reported visual artifact; a COM5/UART capture or `/sys/fs/pstore/*` is needed.

Latest Step-B evidence (`step-B-uboot-log.txt`, LK stored log): LK loaded the
chainload `boot_a.img` (kernel 436,984 B + 4,096 B ramdisk) and logged
`[start_linux] start linux at PC:0x80080000, dt_addr:0x9df00000` at
2026-12-19 18:08:13. The log has no U-Boot `bootflow`/`extlinux` lines, no
`Linux version 7.` lines and no pstore output. See `docs/BOOT-LOG-ANALYSIS.md`
for details and the evidence needed next.

## Tester bundle (single download)

Release: **[c51-test-bundle-20261219](https://github.com/CodeVortax/kernel-port/releases/tag/c51-test-bundle-20261219)**
(pre-release, new immutable tag, 2026-12-19; supersedes the 2026-12-18 bundle;
the tester starts with `START-HERE.md`):

| asset | contents / source | sha256 |
|---|---|---|
| `START-HERE.md` | one-page order `backup -> B -> report -> restore -> C -> report -> restore`, active-slot backup/restore commands, vbmeta rule, data request checklist; warns that the old step-C must not be used | `c2594feffe51489e02c821624eea1f4fccf01bd21512d1cd0ea19688b721b4a5` |
| `step-B-chainload-boot.zip` | unchanged: `boot_a.img` + `u-boot.bin` from `CodeVortax/uboot-rmx3830` CI run `50316054321` (commit `59becd2`) + derived `extlinux.conf` (no `initrd` line) + README | `67623bd44edc9e669cdaa4440ef14ac6ef68f31c4d8c244531eb7a43687c78bb` |
| `step-C-kernel-test.zip` | corrected WCN-readback package (`boot.img` `609a7d52…`, `vendor_boot.img` `fa3c82a6…` with the DTB that has all 63 stock-overlay symbols/phandles) | `3398f1b08aec3a755ab9807f6a0d6541c5cf13712be41c609984419dcb935259` |
| `sd-card-payload.zip` | `/boot/Image` (`f16fdcee…`), fixed `/boot/sprd/ums9230-hulk.dtb`, `/boot/extlinux/extlinux.conf` (no initrd), README | `2f9e3411775cc269387b4e3411eee215d8fecab1d109941a804c8fa471954ace` |
| `SHA256SUMS` | checksums of the four assets above | `29ac0e3d3a25c29a22226a18f919607cdeb9d6897a3c465281b9fd4e5771da5b` |

The bundle adds **no** additional stock partition dumps, standalone firmware
blobs, or Reeder/Jolla SPL files; step C is the explicitly requested current
WCN package (its `vendor_boot.img` carries the stock vendor ramdisk + fixed
DTBO). Every U-Boot/kernel hardware claim below remains unverified (Q47). The
paste-ready 6-line tester message is in `docs/TESTER-MESSAGE.md`.

## STOP: DO NOT modify, flash or disable vbmeta

> **Never run `fastboot --disable-verity`, `fastboot --disable-verification`,
> `fastboot flash vbmeta*`, `fastboot erase vbmeta*`, or edit
> `vbmeta_a`/`vbmeta_b`/`avbmeta_rs_a`/`avbmeta_rs_b` for these tests.**
>
> The device is unlocked. Stock LK logs:
>
> ```text
> Device Status is unlock, skip boot image verify
> allow verification error
> ```
>
> so the AVB flags do not need editing and all tests must leave vbmeta alone.
> `vbmeta` is **not** part of any package or command in this document.

**Why (verified from the tester's `post-restore-uboot-log.txt`, 2026-12-18):**

- **Attempt 2 edited `vbmeta_a` flags.** Right after
  `vbmeta_a: VERIFICATION_DISABLED bit is set`, stock LK crashed in its **own
  AVB code**:
  `instruction abort, PC 0x0, ESR 0x8600000d, EL2`, `elr = 0`, `x3 = 0`, with
  `blr x3` just before the return address. It was seen 5 times. This is a
  stock-bootloader NULL function-pointer bug triggered by the flag, **not our
  image**. Do not edit vbmeta to "fix" or bypass verification.
- **Attempt 1 did not edit vbmeta.** LK reached the DTB loader, read our
  `vendor_boot` DTB, and failed there because the root `sprd,sc-id` property
  was missing. That DTB bug is fixed in this commit (see below); the AVB crash
  is avoided by leaving vbmeta untouched.

If you already modified `vbmeta_a`/`vbmeta_b` in an earlier attempt, restore
the **stock vbmeta image from your backup** to the exact partition you wrote
before starting step A below. That is restoring stock, not editing flags; never
create a new modified vbmeta. If you do not have a stock vbmeta backup, report
that before flashing.

## What changed after the 2026-12-18 LK DTB rejection

[Verified from the tester's `post-restore-uboot-log.txt`, slot A:]

1. With vbmeta untouched, stock LK loaded `boot_a`, then at
   `loading fix dtb` read our `vendor_boot` DTB (log: offset `0x2279040`,
   size `0xc175`) and failed 34 times with:
   `Property sprd,sc-id is not formatted correctly` →
   `No matching DTB could be found` → `panic: kernel_dtb_parse thread is error`.
2. The **stock `vendor_boot` DTB** (log: offset `0x2281040`, size `0x20f83`)
   is accepted. LK prints `sprd,sc-id=ums9230 1000 1000`; LK's own control DT
   has `ums9230 hulk 1000`. LK also reads `sprd,board_id`, printed as `<null>`
   for the stock DTB.

Root property comparison, extracted with `fdtget` from the stock DTB
(`stock/vendor_boot/board.dtb`, the FDT inside `stock/vendor_boot/dtb`) and
the pre-fix overlay DTB:

| Root property | Stock vendor_boot DTB | Overlay before fix | Overlay now |
|---|---|---|---|
| `sprd,sc-id` | string `"ums9230 1000 1000"` | **missing** (LK rejection) | exact stock string added |
| `sprd,board_id` | **absent** (LK prints `<null>`) | absent | left absent; do not invent it |
| `cpuinfo_hardware` | string `"Unisoc ums9230"` | absent | exact stock string added |
| `soc-module` | string `"UMS9230"` | absent | exact stock string added |
| `soc-manufacturer` | string `"Spreadtrum"` | absent | exact stock string added |
| `model` | string `"Spreadtrum UMS9230 1H10 SoC"` | `"Unisoc UMS9230 HULK Board (Realme C51)"` | kept board-specific |
| `compatible` | string `"sprd,ums9230"` | `"sprd,ums9230-hulk"`, `"sprd,ums9230"` | kept board-specific |
| `#address-cells` | `<2>` | `<2>` | unchanged (`ums9230.dtsi`) |
| `#size-cells` | `<2>` | `<2>` | unchanged (`ums9230.dtsi`) |
| `interrupt-parent` | `<1>` | `<1>` | unchanged (`ums9230.dtsi`) |

Notes (verified vs assumed):

- **Verified:** the stock `sprd,sc-id` value/type is the string
  `"ums9230 1000 1000"`, not the LK control-DT string `"ums9230 hulk 1000"`.
  The stock base DTB was accepted by LK; copy the stock value exactly.
- **Verified:** `sprd,board_id` is not present in the stock DTB. Do not add a
  guessed board ID.
- **Assumption:** `cpuinfo_hardware`, `soc-module` and `soc-manufacturer` are
  copied from the stock root for parity; the log only shows LK rejecting the
  missing `sprd,sc-id`. Board-specific `model`/`compatible` are intentionally
  not replaced with the stock base values.
- **Verified:** CI now runs `fdtget -t s ... / sprd,sc-id` on the built
  `ums9230-hulk.dtb` and fails if the property is missing or differs from
  `ums9230 1000 1000` (`.github/workflows/build-ums9230-fork.yml`, step
  "Verify LK DTB root properties"). `scripts/pack-fork-images.sh` also refuses
  to pack a DTB with the wrong root value when `fdtget` is available.

## 2026-12-19: the same LK stage also applies the stock `/dtbo` overlay

The root-property fix was necessary but **not sufficient**.  After matching the
base DTB, stock LK also applies the stock Hulk `/dtbo` overlay.  That overlay
has 63 symbols in `__fixups__`; a base DTB built without `dtc -@` has no
`__symbols__`, so libfdt fails:

```text
fdt_overlay_apply(): FDT_ERR_NOTFOUND
merge_bootargs: cann't find chosenbootargs and bootargs_ext merge failed
image is not a fdt
fdt_chosen_bootargs_append: FDT_ERR_BADMAGIC
/memory nodeoffset = -9, ddr_base: 0x80000000, ddr_size: 0xfffff000
```

The log then still jumps to Linux with the corrupt tree, which is why there is
no kernel/earlycon output.  `docs/BOOT-LOG-ANALYSIS.md` has the interval counts:
all 44 loads reporting DTB size `0xc1a0` and both reporting `0xc23d` show this
failure; all 18 stock-sized `0x20f83` loads do not.

**The DTB in the published `c51-test-bundle-20261218` step-C package (and in
the rolling `wcn-readback-test` package) predates this fix.**  It is the
`0xc23d` DTB and will still hit `FDT_ERR_NOTFOUND`; do not treat it as a
bootable test.  The corrected package is published in
**[c51-test-bundle-20261219](https://github.com/CodeVortax/kernel-port/releases/tag/c51-test-bundle-20261219)**
as `step-C-kernel-test.zip`
(sha256 `3398f1b08aec3a755ab9807f6a0d6541c5cf13712be41c609984419dcb935259`;
`boot.img` `609a7d52…` unchanged, `vendor_boot.img`
`fa3c82a68bddff1c711a4ad46a41e291c681a73ccfe87182d2644c4fcf8c9e4f`).
The release's SD payload also carries the same fixed DTB.

The fix is static/local verified with `fdtoverlay` (0 errors); hardware boot is
still unverified (Q47).  The overlay-only WCN node at `/sprd-marlin3` is kept
disabled and the mainline WCN node is `/sprd-marlin3-mainline`; see
`docs/DTB-COMPARISON.md` for the full merged-tree comparison.

## What the U-Boot chainload path does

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

Static DTB handoff audit: `uboot/board/unisoc/ums9230-hulk/ums9230-hulk.env`
has `bootcmd=bootflow scan -lb mmc1; bootflow scan -lb mmc0` (SD first), and
`uboot/extlinux/extlinux.conf` has `fdt /boot/sprd/ums9230-hulk.dtb`.  U-Boot's
bootflow/extlinux path therefore loads that file and hands **it** to Linux; it
does not hand LK's merged FDT to Linux.  The LK overlay failure described above
is in the step-C path (Linux booted directly from `boot`/`vendor_boot`).  In
step B, LK still loads U-Boot using the vendor_boot DTB; the stock vendor_boot
DTB is the one LK was designed to overlay.  U-Boot itself may still use the
control FDT LK passed, so a corrupt LK tree can prevent U-Boot from starting;
this audit only covers the Linux DTB handoff.  Hardware remains unverified
(Q47).

The chainload still goes through the stock bootloader. It does not replace LK
and does not protect against a modified vbmeta, which is why the vbmeta rule
above is absolute.

## What CI produces

Run **Actions → `ums9230-hulk U-Boot chainload` → Run workflow** (or push a
change under `uboot/**`). The workflow fetches
`https://codeberg.org/ums9230-mainline/u-boot` at the pinned SHA in the
workflow and applies `uboot/` plus the 24bpp video patch. Earlier CI runs
succeeded: kernel-port run `50316240216` and standalone-repo run
`50316054321` (1m21s). The same overlay and workflow are also published
standalone at <https://github.com/CodeVortax/uboot-rmx3830> (pin
`c92e1b8524374036dfae542c15391ef84e791cbd`).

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

## Before you flash: active slot and backups

### Slot rule (use the ACTIVE slot)

[Verified on the live C51, 2026-12-08] the phone then booted slot `_b`
(`sprdboot.slot_suffix=_b`), and the by-name map exposes both `boot_a` and
`boot_b`. The 2026-12-18 `post-restore-uboot-log.txt` report is from **slot
A**. Slots can change; check every time.

```sh
fastboot getvar current-slot
```

The artifact is named `boot_a.img` after the Nura convention, but its contents
are slot-agnostic. **Write the active slot**, not blindly `boot_a`:

```sh
# if current-slot is a:
fastboot flash boot_a <image>

# if current-slot is b:
fastboot flash boot_b <image>
```

[Assumption] `fastboot getvar current-slot` is supported by the C51 stock
fastboot. If it is not, check the bootloader's displayed `slot_suffix` or
`fastboot getvar all` and choose `boot_a`/`boot_b` accordingly.

**`vendor_boot` partition name:** the earlier C51 test used the generic
command `fastboot flash vendor_boot vendor_boot.img`, and the 2026-12-18 log
confirms LK read that DTB. The earlier by-name dump was truncated at 60
entries, so whether the by-name entry is `vendor_boot` or a slot-suffixed name
is unverified. Use the exact generic command above; if `fastboot getvar all`
shows a slot-suffixed `vendor_boot_a`/`vendor_boot_b`, use the active-slot one.
Never guess a partition name.

Do **not** flash `u-boot.bin` raw to a partition, do not flash `spl_a/spl_b`,
do not flash any Reeder/Jolla `u-boot-spl-16k-ufs-sign.bin` or `splloader`, and
do not flash `dtbo`, `super`, or userdata. [Verified constraint from Nura audit
and the C51 unlocked/AVB-disabled state.]

### Backups (do this once, before the first flash)

The exact copy/paste version for the tester is `START-HERE.md` in release
`c51-test-bundle-20261218`. The known-good stock images are also in the phone's
stock dump at `/storage/emulated/0/Compressed/stock/` (`boot.img`,
`vendor_boot.img`). The active-slot backup must be **read-only and only the
three required partitions**; never dump the whole device and never write vbmeta.

```sh
# 1) In fastboot, note the ACTIVE slot:
fastboot getvar current-slot

# 2) In rooted stock Android, list the exact names before copying:
adb shell su -c 'mkdir -p /sdcard/c51-backup'
adb shell su -c 'ls -l /dev/block/by-name | grep -E "boot|vendor_boot|vbmeta"'

# 3) Copy the ACTIVE slot only (use the exact names printed by ls;
#    boot_a/boot_b are verified, vendor_boot suffix is unverified, and LK
#    prints vbmeta_a/vbmeta_b; by-name also shows avbmeta_rs_a/b):
# if current-slot is a:
adb shell su -c 'dd if=/dev/block/by-name/boot_a of=/sdcard/c51-backup/boot_a.img'
adb shell su -c 'dd if=/dev/block/by-name/vendor_boot of=/sdcard/c51-backup/vendor_boot.img'
adb shell su -c 'dd if=/dev/block/by-name/vbmeta_a of=/sdcard/c51-backup/vbmeta_a.img'
# if current-slot is b: use boot_b / vbmeta_b instead (vendor_boot same exact name)

adb pull /sdcard/c51-backup ./c51-backup
ls -lh c51-backup
sha256sum c51-backup/*
```

The `boot_a`/`boot_b` paths are verified in by-name; the `vendor_boot` path is
confirmed from the first command (`vendor_boot` or a slot-suffixed entry). The
`vbmeta_a`/`vbmeta_b` backup is read-only; if `ls` shows no such partition, stop
and report instead of guessing. Keep the backup off the phone. The exact restore
commands are in the failure-ladder restore blocks below (normal restore flashes
**only boot** after B and **boot + vendor_boot** after C; vbmeta remains
untouched). If Android does not boot, use the pulled backups or the stock dump
images from `/storage/emulated/0/Compressed/stock/` copied to the host running
fastboot; verify they are non-empty before flashing.

## Failure ladder

`START-HERE.md` in release `c51-test-bundle-20261218` is the tester's one-page
version of this ladder. Do these in order. **After every step, send us the full bootloader log** from
the bootloader banner through handoff (include every LK line mentioning
`boot_a`/`boot_b`, `fix dtb`, `sprd,sc-id`, `matching DTB`, `vbmeta`, and any
abort/panic), plus the exact fastboot command/output, active-slot value, and
what was flashed. If U-Boot or Linux starts, include their full logs too.

### A. Stock images (baseline)

Purpose: confirm the stock boot path works before testing any custom image.

[Verified: stock `boot.img` and `vendor_boot.img` exist in the stock dump; the
stock vendor_boot DTB is accepted by LK.] If an earlier attempt changed
`vbmeta_a`/`vbmeta_b`, restore its stock backup to the exact partition **first**
(see the vbmeta rule); otherwise leave vbmeta untouched.

```sh
fastboot getvar current-slot

# current-slot: a
fastboot flash boot_a /path/to/stock/boot.img
# current-slot: b
fastboot flash boot_b /path/to/stock/boot.img

# The prior C51 test command (see partition-name note above):
fastboot flash vendor_boot /path/to/stock/vendor_boot.img

fastboot reboot
```

Expected: stock LK loads the active boot slot, accepts the stock vendor_boot
DTB at `loading fix dtb`, and boots stock Android. If it does not, stop and
send the full bootloader log. **Do not touch vbmeta.** No custom image was
written, so no restore is needed for this step; if you need to reapply stock,
rerun the same three flash commands.

### B. Chainload boot image only, STOCK vendor_boot, vbmeta untouched (safest first test)

Purpose: test whether stock LK chainloads our U-Boot v4 image while leaving
Linux/DTS entirely stock. Only the active `boot` slot is written.

Precondition: step A baseline passed and vendor_boot is stock (if unsure, flash
stock vendor_boot with the step A command before flashing boot).

Prepare the SD card payload first from the new release asset
`sd-card-payload.zip` (see "SD card boot payload" below), then unzip
`step-B-chainload-boot.zip` and flash:

```sh
fastboot getvar current-slot

# current-slot: a
fastboot flash boot_a step-B/boot_a.img
# current-slot: b
fastboot flash boot_b step-B/boot_a.img

# DO NOT flash vendor_boot in this step. DO NOT flash u-boot.bin raw.
# DO NOT touch vbmeta.
fastboot reboot
```

Insert the prepared SD card before powering on. Expected, in order:

- **Stock bootloader** banner, then it loads our active `boot` slot.
- **U-Boot** starts and prints its banner/log on `serial1` @ 921600n8 (if
  accessible) and on the 720x1600 framebuffer console.
- U-Boot runs `preboot=sspi 0 00` (the SPI-ADI hardware init that turns on
  the SD card rails), then `bootcmd` scans `mmc1` (SD) and then `mmc0`
  (eMMC).
- extlinux prints `Loading kernel`, `Loading fdt` (and `Loading initrd` if
  configured), then U-Boot `booti` starts Linux.

If U-Boot does not start (LK abort, DTB rejection before U-Boot, or black
screen), restore the stock boot image to the same active slot and report the
full bootloader log:

```sh
# same slot you flashed:
fastboot flash boot_a /path/to/stock/boot.img   # if slot a
fastboot flash boot_b /path/to/stock/boot.img   # if slot b
fastboot reboot
```

No vendor_boot or vbmeta change was made in this step.

### C. Kernel test: our boot + our vendor_boot with the fixed DTB, vbmeta untouched

Purpose: test the Linux kernel/DTS after the root `sprd,sc-id` fix.

Precondition: use `step-C-kernel-test.zip` from release
`c51-test-bundle-20261218` (exact copy of the rebuilt WCN-readback package
`kernel-test-wcn-readback-rmx3830.zip`, `boot.img` + `vendor_boot.img` with the
fixed DTB). Confirm the packed DTB has
`sprd,sc-id = "ums9230 1000 1000"` (the package build runs `fdtget`; the CI
build step also checks it).

```sh
unzip step-C-kernel-test.zip -d step-C
cd step-C
sha256sum -c SHA256SUMS.txt
fastboot getvar current-slot

# current-slot: a
fastboot flash boot_a boot.img
# current-slot: b
fastboot flash boot_b boot.img

# Prior C51 test command; no separate dtbo:
fastboot flash vendor_boot vendor_boot.img

# DO NOT touch vbmeta. DO NOT pass --disable-verity/--disable-verification.
fastboot reboot
```

Expected: stock LK's `loading fix dtb` reads our vendor_boot DTB and finds the
root `sprd,sc-id = "ums9230 1000 1000"`, prints a matching DTB, and proceeds to
Linux. If LK prints `Property sprd,sc-id is not formatted correctly` or
`No matching DTB could be found`, stop and send the full log; do not edit
vbmeta or DTB in response.

Restore stock after this step (same active slot):

```sh
# same slot you flashed:
fastboot flash boot_a /path/to/stock/boot.img   # if slot a
fastboot flash boot_b /path/to/stock/boot.img   # if slot b
fastboot flash vendor_boot /path/to/stock/vendor_boot.img
fastboot reboot
```

If you ever modified vbmeta earlier, restore its stock backup to the exact
partition from your earlier command; otherwise do not touch it. Do not lock
the bootloader and do not wipe data.

## SD card boot payload (for step B)

Because U-Boot tries `mmc1` (SD card) before `mmc0` (eMMC), an SD card keeps
the chainload test off the eMMC boot partitions until U-Boot is proven.

Release `c51-test-bundle-20261218` provides a ready-made
`sd-card-payload.zip` whose root contains:

```text
boot/Image                       Linux arm64 Image (CI run 50316240094, sha256 f16fdcee…)
boot/sprd/ums9230-hulk.dtb       fixed Linux DTB (sha256 ed0fe297…)
boot/extlinux/extlinux.conf      derived from the U-Boot CI artifact, no initrd line
README.md                        layout and source notes
```

Unzip it directly onto the root of the SD card's first partition (FAT32 or
ext4). The tester bundle includes **no initramfs**; `extlinux.conf` therefore
omits the `initrd` line, and Linux may stop/panic after early boot. That still
verifies the U-Boot SD/extlinux/Linux handoff. Use a blank/made-for-test SD
card (formatting destroys all data on it). Example on a Linux host (replace
`/dev/sdX1` with your card's first partition):

```sh
sudo mkfs.ext4 -L c51boot /dev/sdX1
sudo mount /dev/sdX1 /mnt/c51boot
unzip -q sd-card-payload.zip -d /mnt/c51boot
sync
sudo umount /mnt/c51boot
```

Notes:

- `Image` is the CI-built WCN-readback `Image` and `ums9230-hulk.dtb` is the
  locally built fixed DTB; both hashes are listed in the bundle's
  `sd-card-payload.zip` README.
- The raw U-Boot artifact `extlinux.conf` had an
  `initrd /boot/initramfs.cpio.gz` line. The bundle's copy removes that line
  because no initramfs is included. [Assumption: bootmeth would fail on a
  missing initrd; removing the line lets U-Boot attempt the kernel boot.]
- The sample `append` line mirrors the current C51 test line
  (`init=/init root=/dev/ram0 ... unisoc_wcn_boot.*`). For a postmarketOS
  initramfs, replace the `initrd`/`append` settings with the postmarketOS
  cmdline (remove `init=/init root=/dev/ram0` and the WCN test parameters).
- The `extlinux.conf` sample can also live at `/extlinux/extlinux.conf` on the
  partition root; U-Boot's `bootstd` scans both `/` and `/boot/`.
- [Verified static] `CONFIG_CMD_FAT`/`CONFIG_CMD_EXT4` are selected through
  `BOOTSTD_DEFAULTS`, so both FAT and ext4 boot partitions are intended to
  work.
- No proprietary firmware or stock partitions are included in the payload.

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

The compact checklist is at the end of `START-HERE.md` (always bootloader log,
screen photo, step, slot, pass/fail; optional read-only root/adb commands for
Q49/Q50; U-Boot commands if U-Boot comes up). For every rung of the failure
ladder, report:

1. Active slot (`fastboot getvar current-slot`), exact fastboot commands and
   output, and which files/versions were flashed.
2. **Full bootloader log** from the LK banner through handoff/panic, including
   every `fix dtb`/`sprd,sc-id`/`matching DTB`/`vbmeta` line.
3. Whether LK reached stock Android (A), U-Boot banner (B/C), or stopped
   before either (with the exact abort/panic text).
4. Full U-Boot log from serial and/or framebuffer photo, especially `mmc list`
   / `bootflow` output.
5. Whether SD (`mmc1`) and eMMC (`mmc0`) are detected, and whether extlinux
   finds `/boot/extlinux/extlinux.conf`.
6. If Linux starts: `dmesg`/console output, `cat /proc/cmdline`, and pstore
   contents from `/sys/fs/pstore` if present.
7. Whether the phone hangs, reboots, or returns to fastboot.

## Recovery path

This test writes the active `boot` slot (steps B/C), and step C also writes
`vendor_boot`. The SD card is untouched by flashing and can simply be removed.
If the phone does not boot:

1. Power off, remove the SD card, and enter the stock bootloader's fastboot
   mode using your known C51 method (the same method used for earlier tests).
2. Restore the stock boot image to the **same slot** you overwrote. The stock
   backups are in the phone's stock dump at
   `/storage/emulated/0/Compressed/stock/` (or copy them to the host running
   fastboot):

   ```sh
   # If you flashed boot_b (slot B):
   fastboot flash boot_b /path/to/stock/boot.img

   # If you flashed boot_a (slot A):
   fastboot flash boot_a /path/to/stock/boot.img

   fastboot reboot
   ```

   Example using the phone's stock dump path directly, when fastboot runs on a
   host with access to that file: pass the host path to
   `/storage/emulated/0/Compressed/stock/boot.img` (or copy the file to the
   host first).
3. If step C wrote `vendor_boot`, restore stock vendor_boot too:

   ```sh
   fastboot flash vendor_boot /path/to/stock/vendor_boot.img
   ```

   Never edit or flash modified vbmeta as part of recovery. If an earlier
   attempt edited `vbmeta_a`/`vbmeta_b`, restore the stock vbmeta backup to
   that exact partition from your earlier command; do not guess a partition
   name. [Verified] the C51 by-name map has separate
   `avbmeta_rs_a`/`avbmeta_rs_b` partitions and the live stock dump contains
   `boot.img` and `vendor_boot.img` in `/storage/emulated/0/Compressed/stock/`.
4. If fastboot itself is unavailable, use the stock recovery/OTA/backup path
   that worked previously; do not lock the bootloader and do not wipe data.
   [The tester has the known-good first-boot/WCN packages and the stock
   boot/vendor_boot backups; this repository does not modify or flash them.]

## Verified vs assumed summary

| Claim | Status |
|---|---|
| Stock vendor_boot DTB root `sprd,sc-id` is string `"ums9230 1000 1000"`; `sprd,board_id` is absent | **Verified** by `fdtget` on `stock/vendor_boot/board.dtb` |
| Missing root `sprd,sc-id` caused LK `Property sprd,sc-id is not formatted correctly` / `No matching DTB could be found` / kernel_dtb_parse panic (34 times) | **Verified** from 2026-12-18 `post-restore-uboot-log.txt` |
| Overlay DTB now has exact stock `sprd,sc-id`, `cpuinfo_hardware`, `soc-module`, `soc-manufacturer` strings | **Verified** by local `cpp`+`dtc`+`fdtget`, and by unpacking the rebuilt package's `vendor_boot.img` (FDT 49,725 B at offset 64) and reading `sprd,sc-id = "ums9230 1000 1000"`. CI `fdtget` gate added; branch CI fetch from Codeberg failed externally on 2026-12-18 (see PROGRESS). |
| LK control DT says `ums9230 hulk 1000`; accepted stock DTB says `ums9230 1000 1000` | **Verified** from the 2026-12-18 report |
| Editing `vbmeta_a` flags causes stock-LK AVB instruction abort at EL2 PC `0x0` (`blr x3`, `x3=0`) | **Verified** from 2026-12-18 `post-restore-uboot-log.txt` (5 times) |
| Device unlocked; LK skips verification without vbmeta edit | **Verified** from same log |
| C51 U-Boot board files, 24bpp patch, CI scripts/workflow build and artifact layout | **Static/CI-verified**; kernel-port CI run `50316240216` and standalone repo run `50316054321` succeeded; hardware unverified (Q47) |
| Chainload `boot_a.img` is header v4 with 4 KiB zero dummy initramfs | **Verified by script logic and `verify-uboot-chainload.py`**; not yet flashed on C51 |
| C51 live active slot was `_b` on 2026-12-08; tester was on slot A on 2026-12-18; `boot_a`/`boot_b` exist in by-name | **Verified** from live C51 dump/report; always re-check `current-slot` |
| Nura uses `fastboot_partition_kernel="boot_a"` for its slot-A device | **Verified** from Nura pmaports deviceinfo |
| C51 stock bootloader chainloads this exact v4 U-Boot image | **Assumption / Q47 pending hardware test** |
| C51 U-Boot can read SD (`sdio0`) and eMMC (`sdio3`) | **Assumption / Q47 pending hardware test** |
| C51 U-Boot 24bpp framebuffer console works on `0x9caa8000` | **Assumption / hardware verification pending** |
| U-Boot serial1 921600n8 works without baud programming | **Verified stock rate; physical UART access unverified** |
| U-Boot vendor_boot partition name is generic `vendor_boot` | **Assumption for by-name; generic fastboot command worked in prior C51 test** |
| Tester release `c51-test-bundle-20261218` assets and hashes | **Verified** locally with `unzip -l`, `sha256sum`, `fdtget` on the DTB, and `verify-uboot-chainload.py` on `boot_a.img` (artifact from uboot-rmx3830 run `50316054321`, commit `59becd2`; no build changes since, only README `254f049`); no additional stock partition dumps, standalone firmware blobs, or Reeder/Jolla SPL files (step C is the explicitly requested current WCN package) |
| Tester bundle U-Boot/SD/Linux behavior | **Assumption / Q47 pending hardware test** |
