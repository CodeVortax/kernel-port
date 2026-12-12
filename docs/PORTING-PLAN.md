# Porting plan — Realme C51 (RMX3830 / UMS9230) → Linux 7.1

Target: `mainline-7.1` @ `rmx3830/linux-7.1` (7.1.13 today). Base: vendor 5.15.178.
Facts behind every claim here are in `DEVICE-FACTS.md`.

## 0. The honest summary first

This is not a "update the upstream remote" job. Mainline has **no UMS9230/qogirl6 support at
all** — no clock driver, no pinctrl driver, no DTS, no display, no modem/WCN. A 7.1 kernel for
this phone means bringing up a new SoC platform in mainline. Realistically that is a
many-month project, and it is split into two very different halves:

- **Bring-up half** (kernel boots, console, pinmux, clocks, PMIC, storage, display). This is
  the part worth doing, and it is achievable incrementally.
- **Product half** (camera, modem/telephony, WCN, sensors, audio DSP, GPU). These blocks are
  driven by Unisoc blob services on the vendor kernel; upstream has nothing equivalent. Expect
  these to be *missing* for a long time.

What already works in our favour: the whole **SC2730 PMIC family** (mfd, rtc, regulator, adc,
nvmem) is upstream, and mainline already supports the previous-generation Unisoc SoCs
(`ums512`, `ums9620`, `sc9863a`), which are the reference implementations to copy from.

## 1. What is already done

- `~/kernel-port` created, three clones in place (vendor kernel, vendor DT/modules,
  mainline 7.1.13).
- Forks on CodeVortax confirmed/created; remotes wired so upstream sources are fetch-only.
- `rmx3830/linux-7.1` branch created on top of `linux-7.1.y` (7.1.13).
- Upstream sync helper (`scripts/sync-upstream.sh`) and build helper (`scripts/build.sh`).
- **M0/S1 done** — board is `ums9230-hulk` (from `vendor_boot.img` bootconfig).
- **S2 done** — live device inspected read-only: panel, RAM, storage, bootloader state,
  ramoops region all recorded in `DEVICE-FACTS.md`.
- Merged hulk DT generated at `work/board-hulk.dts` (`scripts/merge-dts.sh`).

## 2. Milestones

### M0 — Identify the exact board variant (device-side, ~10 min)

The vendor tree has no "RMX3830" string; the phone ships as a generic Unisoc board. Pull
`boot.img` and `vendor_boot.img` off the device (or use the stock OTA), then:

```sh
# which dtb/dtbo the stock boot actually uses
unpack_bootimg --boot_img boot.img --out boot_out
unpack_bootimg --boot_img vendor_boot.img --out vb_out
ls vb_out/dtb_out 2>/dev/null || dtc -I dtb -O dts vb_out/dtb -o board.dts
grep -E "model|compatible|ums9230" board.dts | head
```

Record the answer in `DEVICE-FACTS.md`. It decides which overlay (`hulk`, `hulkBC`, `latte`,
`dhaka`, ...) our DTS is derived from, i.e. panel, touch controller, charger and GPIO layout.

**Exit:** the board overlay name and panel/touch part numbers are written down.

### M1 — A 7.1 kernel that *builds* for arm64 (laptop, 1 evening)

Nothing device-specific yet. Prove the toolchain and config path before touching SoC code.

```sh
scripts/sync-upstream.sh          # pull latest 7.1.y into the branch
scripts/build.sh defconfig        # arch/arm64/configs/defconfig builds clean
```

**Exit:** `out/arch/arm64/boot/Image` builds from a clean tree with the vendor toolchain.

### M2 — Platform skeleton in 7.1 (the real first step)

Add, copying structure from `ums512`/`ums9620` (closest upstream relatives):

1. `arch/arm64/boot/dts/sprd/ums9230.dtsi` — port from
   `vendor-kernel-5.15/arch/arm64/boot/dts/sprd/ums9230/ums9230.dtsi` (1444 lines), reducing it
   to mainline-bindable nodes only: GIC, arch timers, PSCI, UART, memory.
2. `sprd,ums9230` machine compatible in `Documentation/devicetree/bindings/arm/sprd/sprd.yaml`
   (+ any new SoC-specific binding YAMLs).
3. `drivers/soc/sprd/ums9230.c` or a compatible entry for chip ID / power domains.
4. Minimal board DTS (`ums9230-<board>.dts`) with `/memory`, `/chosen`, `stdout-path`.

Port the **clock** driver next, because nothing else probes without it:
`vendor drivers/clk/sprd/ums9230-clk.c` (2435 lines) + `sprd,ums9230-clk.h` →
`drivers/clk/sprd/ums9230-clk.c`. Expect API drift from 5.15 to 7.1 (`clk_hw_*`,
`devm_clk_hw_register_*`, `of_clk_hw_onecell_get` naming, `clk_parent_data`).

Then **pinctrl**: `pinctrl-sprd-qogirl6.c` (976 lines) → `drivers/pinctrl/sprd/`, plus its
bindings; the vendor one is close to `pinctrl-sprd-sc9860.c` in shape.

**Exit:** kernel reaches `init/main.c` far enough to print a console banner from a real
board DTS under QEMU (`-M virt` won't do it; a UMS9230 model does not exist, so this is
compile+DTS-validation only, see M3 for hardware proof).

### M3 — First hardware boot (blind, iterating)

1. Build with the vendor fragment as a *starting point*: start from
   `vendor-kernel-5.15/arch/arm64/configs/defconfig` + `sprd_gki_qogirn6l.fragment`, strip the
   GKI/Android-only options, and build everything needed for early boot **in-tree** (no `.ko`,
   because the vendor modules are 5.15-ABI only).
2. Pack the image like the stock one (see `boot_info.txt`: `boot` = v4 header, `Image` +
   `Image.gz`; `vendor_boot` = v4, dtb at `0x1f00000`, vendor ramdisk ≈ 36 MB). Keep the stock
   vendor ramdisk for the first attempts so first-stage init and fstab still work.
3. Debug channel before display exists: no UART pads on this board, so use
   `earlycon` on the SP9832-style UART if a pad can be found, otherwise `pstore`/`ramoops` +
   reboot-to-read, plus `console=tty0` once simplefb/DRM is alive. Expect several dozen
   boot-loop cycles; always keep a known-good stock `boot.img` to restore.

**Exit:** kernel latest-stage prints through a framebuffer console, or pstore dumps.

### M4 — Peripheral bring-up, in dependency order

`clk` → `pinctrl` → `pmic (sc2730 spmi)` → `regulators` → `mmc/sdhci-sprd` →
`usb dwc3` → `thermal` → `display (sprd DRM)` → `touch` → `wifi (wcn)`.

(No UFS stage: this SoC has no UFS controller, storage is eMMC only — see `DEVICE-FACTS.md`.)

Each item is a separate small port from `vendor-kernel-5.15` with upstream style. Track them as
separate commits on `rmx3830/linux-7.1` so the branch stays bisectable.

### M5 — What will NOT happen soon

- Vendor `.ko` set (camera, WCN blobs, NPU, audio DSP) — 5.15 ABI, unusable.
- Modem/telephony — Unisoc modem firmware interface is not upstream.
- GPU — vendor Midgard blob is built for the vendor kernel only.
- Android boot integration (GKI KMI, `vendor_dlkm`) — incompatible by design; a 7.1 build is a
  **postmarketOS/Linux-style** target first, Android second.

Be explicit about this before spending months: a 7.1 kernel on this phone will be a "boots,
charges, shows a console, maybe display+touch" device for a long time.

## 2a. Packaging: rebuilding `boot` and `vendor_boot` (verified 2026-12-09)

Stock images live in `/storage/emulated/0/Compressed/stock/{boot,vendor_boot}.img`
and are unpacked into `stock/`. `unpack_bootimg` and `avbtool` can read them in
Termux. `mkbootimg` is not installed as a package, but the AOSP pure-Python
packer is bundled at `scripts/tools/mkbootimg.py`, so image assembly now runs
in Termux as well; kernel builds still belong on the x86_64 host. Nothing
below was flashed.

| image | header | payload | cmdline |
|---|---|---|---|
| `boot.img` | v4 | raw ARM64 `Image` 49,789,440 B, **no ramdisk** | empty |
| `vendor_boot.img` | v4 | LZ4 vendor ramdisk 36,140,521 B + DTBO 134,831 B at `dtb_addr 0x1f00000` | `console=ttyS1,115200n8 bootconfig bootconfig` |

- `boot.img`: 4096-byte header page + kernel rounded to 4096 + **16 KiB
  signature block** = 49,811,456 B; the AVB `vbmeta` (2368 B) starts there and
  the image is padded to 64 MiB. The kernel is a **raw `Image`**, not gzip
  (matches `stock/boot/kernel`).
- `vendor_boot.img`: header 2128 B inside a 4096 page, vendor ramdisk table
  108 B, bootconfig 57 B; AVB `vbmeta` (2240 B) at 36,290,560; padded to 100 MiB.
- `bootconfig` (57 B): `androidboot.hardware=ums9230_hulk` and
  `androidboot.dtbo_idx=0` - keep it byte-identical.
- The `dtb` field is an **Android DTBO image** (`0xd7b7ab1e`, one entry, FDT at
  offset 64, id/rev 0, page_size 2048), not a raw FDT. When replacing it,
  rebuild the 32 B header + 32 B entry around `ums9230-hulk.dtb`.

### Cmdline and the bootloader

Stock base DT `/chosen/bootargs` is
`earlycon console=ttyS1,921600n8 loop.max_part=7 loglevel=1 kpti=0
firmware_class.path=/odm/firmware,/vendor/firmware init=/init root=/dev/ram0 rw
printk.devkmsg=on ftrace_dump_on_oops swiotlb=1 dummy_hcd.num=0
rcupdate.rcu_expedited=1 rcu_nocbs=0-7`.

The live `/proc/cmdline` keeps that prefix and then **appends** bootloader
properties (`prj_name=22716`, `sprdboot.flash=emmc`, `lcd_base=9caa8000`,
`lcd_size=1600x720`, `logo_bpix=24`, ...). The vendor_boot vendor_cmdline
(`console=ttyS1,115200n8 bootconfig bootconfig`) is **not** in the live
cmdline, so the bootloader uses `/chosen/bootargs` as the base; putting the
flags there is the reliable path. The image cmdlines are belt-and-braces.

Therefore `clk_ignore_unused pd_ignore_unused` goes in **both** places:

1. `ums9230-hulk.dts` `/chosen/bootargs` (done), and
2. the rebuilt image cmdline (boot v4 cmdline and/or the vendor_boot vendor
   cmdline). Current DTS cmdline: `earlycon console=tty0
   console=ttyS1,921600n8 ignore_loglevel log_buf_len=4M loop.max_part=7
   firmware_class.path=/odm/firmware,/vendor/firmware init=/init
   root=/dev/ram0 rw printk.devkmsg=on ftrace_dump_on_oops swiotlb=1
   dummy_hcd.num=0 rcupdate.rcu_expedited=1 rcu_nocbs=0-7 kpti=0
   clk_ignore_unused pd_ignore_unused`. It keeps the stock `init=/init` and
   `root=/dev/ram0` (the stock ramdisk's init is `/init`; without it the
   kernel panics), replaces the stock `loglevel=1` with `ignore_loglevel` so
   the whole boot log reaches the framebuffer, and adds
   `clk_ignore_unused`/`pd_ignore_unused`. `earlycon` is enabled because
   `SERIAL_SPRD_CONSOLE` selects `SERIAL_EARLYCON`; `log_buf_len=4M` is the
   blind-debug recommendation from `DEVICE-FACTS.md`. The pack script
   defaults to the same flags plus the stock `bootconfig` keywords; duplicate
   `earlycon`/`console=` tokens are tolerated by the kernel.

### Rebuild recipe (run 2026-12-11)

`scripts/pack-fork-images.sh` implements the recipe below; `scripts/mkdtbo.py`
builds the DTBO wrapper and reproduces `stock/vendor_boot/dtb` byte-for-byte
when fed the stock FDT (checked 2026-12-11). The script zero-pads both outputs
to the stock partition sizes, which also overwrites the stale vendor AVB
footer. It never signs anything. If `mkbootimg` is not in `PATH` it falls back
to `scripts/tools/mkbootimg.py` (AOSP, Apache-2.0).

1. `boot.img`: `mkbootimg --header_version 4 --kernel arch/arm64/boot/Image
   --cmdline "<flags>" -o boot.img` (no ramdisk, no dtb). The stock image has
   an extra 16 KiB vendor signature block; ours does not. That is fine: the
   header's signature size is 0, and the tail is zero-filled.
2. `vendor_boot.img`: `mkbootimg --header_version 4 --vendor_boot
   vendor_boot.img --vendor_ramdisk stock/vendor_boot/vendor_ramdisk00
   --dtb ums9230-hulk.dtbo --vendor_cmdline "<flags> bootconfig bootconfig"
   --vendor_bootconfig stock/vendor_boot/bootconfig --pagesize 4096
   --base 0 --kernel_offset 0x8000 --ramdisk_offset 0x5400000
   --tags_offset 0x100 --dtb_offset 0x1f00000`.
   `--base 0` is **required**: mkbootimg defaults to `0x10000000`, while the
   stock header stores absolute addresses `0x8000` / `0x5400000` / `0x100` /
   `0x1f00000`, i.e. base 0.
3. DTBO wrapper: 32 B header + 32 B entry (`dt_size`, `dt_offset`, `id`,
   `rev`, `custom[4]=0`) + FDT at offset 64; page_size 2048, id/rev 0. Do not
   substitute a generic `mkdtboimg.py` that page-aligns the FDT.
4. **Initramfs config:** the stock vendor ramdisk is LZ4 legacy
   (`02214c18`). The built Image must have `CONFIG_BLK_DEV_INITRD`,
   `CONFIG_RD_LZ4`, `CONFIG_BOOT_CONFIG`, `CONFIG_TMPFS`, `CONFIG_DEVTMPFS`,
   `CONFIG_NET` and `CONFIG_ANDROID_BINDER_IPC`; the fragment sets these and
   the CI gate asserts them. Without them the kernel ignores the ramdisk and
   panics after the console log. `CONFIG_BOOT_CONFIG` parses the stock
   `androidboot.hardware=ums9230_hulk` / `androidboot.dtbo_idx=0`; Android
   init mounts devtmpfs itself, so `CONFIG_DEVTMPFS_MOUNT` stays off.
5. **AVB is not re-signed.** Both stock images are AVB-signed with the vendor
   key, which we must not touch. The device is unlocked (`flash.locked=0`,
   verity disabled), so unsigned images *should* boot, but this is
   **unverified**; keep a known-good stock `boot.img`/`vendor_boot.img` to
   restore.

### Packed first-boot set (2026-12-12)

Packed from overlay commit `fb065d7` / CI run `48881680613` (artifact
`ums9230-hulk-fork-4a5b97b8...-overlay-fb065d7c`). The files are local under
`out/first-boot/` and are **gitignored**; re-run the packer after a new CI
build.

| file | size | sha256 |
|---|---:|---|
| `out/first-boot/boot.img` | 64 MiB | `d06e1d0224ad3e67695d6eb8166d2a7573db4995dd6558da46cfb786628dc22a` |
| `out/first-boot/vendor_boot.img` | 100 MiB | `32cc739fc0b92c650b66767a3f091d62c66fef571e74b2d9020cb10d955c3430` |
| `out/first-boot/ums9230-hulk.dtbo` | 42,712 B | `f9a09f5518f6afef49318f0a606ed594f0a1966cee0b265cf35680f6bb84d115` |

Source hashes: `Image` `020b299d...` (7,922,176 B), DTB `5df74bd4...`
(42,648 B). The boot payload and the DTBO FDT were diffed back to those
source files (hashes match). `unpack_bootimg` confirms the stock v4 layout:
kernel 7,922,176 B, ramdisk 0, pagesize 4096; vendor ramdisk 36,140,521 B,
dtbo 42,712 B, bootconfig 57 B, addresses `0x8000` / `0x5400000` / `0x100` /
`0x1f00000`. The packed cmdline is the full stock-preserving line above,
including `init=/init root=/dev/ram0 rw` and `ignore_loglevel`.
The images are zero-padded and **not AVB-signed**.

User flashes (never run by the agent; keep the stock images to restore):

```sh
# phone in fastboot, unlocked bootloader
fastboot flash boot out/first-boot/boot.img
fastboot flash vendor_boot out/first-boot/vendor_boot.img
fastboot reboot
```

The bootloader log carries `lcd_base=9caa8000 lcd_size=1600x720 logo_bpix=24`
and also a `splashimage` at `0x97000000`. **We use `lcd_base` (`0x9caa8000`),
not splashimage** — the logo buffer is `0x13d8000` bytes (≈20 MB). The final
bootloader cmdline starts with `earlycon console=ttyS1,921600n8`, then the DT
bootargs, then the appended `androidboot.*`/`sprdboot.*` properties.

`ums9230-hulk.dts` now describes it as `framebuffer-region@9caa8000` with
`reg = <0x0 0x9caa8000 0x0 0x13d8000>` and a `simple-framebuffer` of
720x1600, stride 2160, format `r8g8b8`.

Stride and format are a **first guess**: `bpix 24` comes from the bootloader
log, but the byte layout does not. If the first boot shows a garbled picture,
the next try is `format = "a8r8g8b8"` with `stride = <2880>` (720 * 4).

## 3. Branch and commit discipline

```
linux-7.1.y            pristine upstream stable (never commit)
rmx3830/linux-7.1      our work, one commit per milestone/feature
```

Rebase onto upstream with `scripts/sync-upstream.sh` (squash-free, keeps history linear).
Keep vendor sources untouched on their `realme/ums9230_v_15.0` branch — they are the reference.

## 4. Immediate next actions

Updated 2026-12-12 (session 11): the port now uses the `ums9230-mainline/linux`
fork as the driver base; this repo carries `overlay/` (board DTS, config
fragment, CI workflow) plus docs.

1. ~~**Push `rmx3830/overlay` and run the CI once**~~ **done** — runs
   `48875587768`, `48877410113` and `48881680613` are green; the Codeberg SHA
   fetch works and the final artifacts contain `Image` (7,922,176 B),
   `ums9230-hulk.dtb` (42,648 B) and `.config`.
2. ~~**Pack images**~~ **done** — `out/first-boot/{boot,vendor_boot}.img` +
   DTBO from commit `fb065d7`, header- and payload-checked against the source
   `Image`/DTB (see §2a). The stock `init=/init root=/dev/ram0` cmdline is
   restored and the initramfs/LZ4/bootconfig config is enabled.
3. **First boot** (user flashes): expect the kernel log on the bootloader
   framebuffer via simpledrm; the stock LZ4 ramdisk can now be unpacked and
   `/init` runs. If the picture is garbled, try `format = "a8r8g8b8"` with
   `stride = <2880>`. If it goes black after the log, the stock Android init
   has no eMMC/Android base configs yet — capture the log and move to eMMC.
4. **After first light:** bring up the SC2730 regulators, eMMC (`sdio3` node
   + rails), then USB, thermal, and finally the FT8057P-S panel/DPU.
