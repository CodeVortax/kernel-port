# Device facts (verified in this workspace)

Everything below was checked against the actual clones / kernel.org, not assumed.

## SoC and board

| Item | Value | How verified |
|---|---|---|
| Phone | Realme C51, model **RMX3830** | your device dumps in `~/REALME C51 rmx3830/` |
| SoC | Unisoc **UMS9230**, platform family **qogirl6** | vendor `arch/arm64/boot/dts/sprd/Makefile` puts every `ums9230-*` overlay under `BSP_BUILD_FAMILY=qogirl6` |
| Vendor source drop | `RMX3830export_15.F.98`, Linux **5.15.178** | commit message `b5a613a` in the kernel repo; `Makefile` `SUBLEVEL = 178` |
| Vendor kernel base | GKI tree, Unisoc tag `android13-5.15.123_r00` | commit message of `b5a613a` |
| Modules / DT repo | `090fbf4`, same Realme drop | commit message in `vendor-dt-modules-5.15` |

Note: the vendor tree contains **no string "RMX3830"**. Realme ships this device as one of the
generic Unisoc boards, renamed in the Android product tree.

### M0 answer: the board is `hulk` — RESOLVED

Read from the stock dump at `/storage/emulated/0/Compressed/stock/`:

```
$ unpack_bootimg --boot_img vendor_boot.img --out ...
vendor boot image header version: 4
dtb size: 134831      dtb address: 0x1f00000
$ cat .../bootconfig
androidboot.hardware=ums9230_hulk
androidboot.dtbo_idx=0
```

So: **board = `ums9230_hulk`**, and the bootloader applies **dtbo index 0**.

The `dtb` field inside `vendor_boot.img` is **not a raw FDT** — it is an Android DTBO image
(magic `0xd7b7ab1e`, 32-byte header + 32-byte entry, one FDT at offset 64, size 134767).
After extracting it (`dd skip=64 count=134767`) `dtc` gives:

```
model = "Spreadtrum UMS9230 1H10 SoC";
compatible = "sprd,ums9230";
sprd,sc-id = "ums9230 1000 1000";      /* base/1H10 DT, overlay applied later */
memory@80000000 { reg = <0x0 0x80000000 0x2 0x0>; };   /* nominal 8 GB */
```

**The stock DT's 8 GB is nominal only.** The live kernel reports a different `reg`
(see "SoC and memory" below); the bootloader trims `/memory`, and mainline has no
such fixup, so the board DTS must carry the trimmed value.

The Realme-specific board file in the vendor tree is
`vendor-kernel-5.15/arch/arm64/boot/dts/sprd/ums9230-hulk-overlay.dts` (790 lines):

```
model = "Spreadtrum UMS9230 HULK Board";
compatible = "sprd,ums9230-hulk";
sprd,sc-id = "ums9230 hulk 1000";
#include "battery/HULK_REALME_ATL_4V45_5000mah.dtsi"
#include "battery/HULK_REALME_GUANYU_4V45_5000mah.dtsi"
#include "ums9230-hulk-charger.dtsi"
```

Panels offered by the hulk overlay: `icnl9916c` (hjc/ld/inx), `ft8057`/`ft8057p`, `hx83108a`
(lce/boe), `td4160`/`td4160b`, `g40396` (truly FHD), `nt36672e` (truly FHD, no DSC); touch via
`touchscreen/ums9230-spi3-gpio144-145-tp.dtsi`. The 5000 mAh Realme batteries match the C51.

### Stock images on this phone

| File | Notes |
|---|---|
| `boot.img` | header v4, kernel 49,789,440 B, ramdisk 0, signature 0 |
| `vendor_boot.img` | header v4, vendor ramdisk 36,140,521 B, dtb 134,831 B @ `0x1f00000` |
| `init_boot.img` | 8 MB |
| `kernelsu_next_patched_20261206_092040.img` | KernelSU-patched boot (already flashed at some point) |

Stock kernel string:

```
Linux version 5.15.178-android13-8-g1e62f652da31-ab1926
Android (8508608, based on r450784e) clang version 14.0.7, LLD 14.0.7
#1 SMP PREEMPT Fri Dec 5 06:34:42 UTC 2025
```

Extracted artefacts live in `kernel-port/stock/` (`vendor_boot/board.dts` is the decompiled
base DT, `vendor_boot/dtb` the raw DTBO, `boot/kernel` the stock Image).

### LK fix-DTB root properties and vbmeta (verified 2026-12-18)

`fdtget` on the stock vendor_boot FDT (`stock/vendor_boot/board.dtb`) gives the
complete root property set; properties relevant to LK are:

| property | stock value/type | our overlay before fix |
|---|---|---|
| `sprd,sc-id` | string `"ums9230 1000 1000"` | absent |
| `sprd,board_id` | absent (LK prints `<null>`) | absent, left absent |
| `cpuinfo_hardware` | string `"Unisoc ums9230"` | absent |
| `soc-module` | string `"UMS9230"` | absent |
| `soc-manufacturer` | string `"Spreadtrum"` | absent |
| `model` | string `"Spreadtrum UMS9230 1H10 SoC"` | `"Unisoc UMS9230 HULK Board (Realme C51)"` |
| `compatible` | string `"sprd,ums9230"` | `"sprd,ums9230-hulk"`, `"sprd,ums9230"` |
| `#address-cells` / `#size-cells` | `<2>` / `<2>` | `<2>` / `<2>` |
| `interrupt-parent` | `<1>` | `<1>` |

Verified from the tester's 2026-12-18 `post-restore-uboot-log.txt` (slot A):

- With vbmeta untouched, stock LK accepted the stock vendor_boot DTB and printed
  `sprd,sc-id=ums9230 1000 1000` (LK's control DT says `ums9230 hulk 1000`);
  LK also reads `sprd,board_id` and printed `<null>` for stock.
- Our pre-fix vendor_boot DTB (offset `0x2279040`, size `0xc175`) was rejected at
  `loading fix dtb` with `Property sprd,sc-id is not formatted correctly` →
  `No matching DTB could be found` → `panic: kernel_dtb_parse thread is error`
  (34 times).
- Editing `vbmeta_a` flags caused stock LK itself to crash right after
  `vbmeta_a: VERIFICATION_DISABLED bit is set`: instruction abort, PC `0x0`,
  ESR `0x8600000d`, EL2, `elr=0`, `x3=0` (5 times). The device is unlocked and
  LK logs `Device Status is unlock, skip boot image verify` and
  `allow verification error`; no vbmeta edit is needed.

The overlay DTS now carries the exact stock `sprd,sc-id`, `cpuinfo_hardware`,
`soc-module` and `soc-manufacturer` strings; `sprd,board_id` remains absent.
CI verifies the built DTB's `sprd,sc-id` with `fdtget` (Q48 explained above;
Q47 remains the chainload hardware verification).

### LK /dtbo overlay compatibility (verified 2026-12-19)

The stock bootloader applies the stock Hulk `/dtbo` overlay to the board DTB
before boot.  This was verified locally:

- `stock/vendor_boot/board.dtb` + `work/hulk.dtbo` with `fdtoverlay` produces a
  211,107-byte tree whose sha256 is
  `3d214e19eac9fcf6e15f585e4203f43f1fdb4512bd7610fad9e486cf0f34a6f2`,
  byte-identical to `work/board-hulk.dtb`.
- `work/hulk.dtbo` is 94,965 B and its `/__fixups__` node has **63 labels**.
- The stock base DTB has `/__symbols__` and phandles on the overlay targets.
  Our pre-fix DTB had no `/__symbols__` at all (`fdtget -p ... /__symbols__`
  failed), so libfdt returned `FDT_ERR_NOTFOUND`.
- The tester log shows the consequence: `fdt_overlay_apply(): FDT_ERR_NOTFOUND`
  -> `merge_bootargs ... merge failed` -> `image is not a fdt` ->
  repeated `fdt_chosen_bootargs_append: FDT_ERR_BADMAGIC` ->
  `/memory nodeoffset = -9` -> jump to Linux with an invalid tree.  See
  `docs/BOOT-LOG-ANALYSIS.md` for the per-DTB interval counts.
- The fixed DTB is built with `dtc -@`, has all 63 labels in `/__symbols__`
  and a phandle on every target, and `fdtoverlay -i fixed.dtb -o merged.dtb
  work/hulk.dtbo` returns 0 (143,423-byte merged tree).

The overlay's vendor edits are deliberately isolated from live mainline
devices: the overlay-only WCN node at `/sprd-marlin3` stays disabled (it would
set `enable-gpios` active-low), while our real WCN node is
`/sprd-marlin3-mainline` with active-high enable.  Overlay targets for SPI3,
I2C2, USB, HS PHY, PMIC FGU/PD/Type-C/FCHG, panel, pinctrl and PWM resolve to
stub nodes, and our battery is `/battery-mainline` so the stock overlay cannot
replace its charge voltage.  Full stock-vs-ours merged-tree values are in
`docs/DTB-COMPARISON.md`.  This is static verification only; Q47 (hardware)
remains open.

### Test image handoffs (verified from tester logs 2026-12-19)

Logs: `step-B-uboot-log.txt` and `step-C-uboot-log.txt` (LK stored logs, 266
LK sections each; no U-Boot or Linux console output). On unit 2
(`lcd_id=ID41`, `lcd_icnl9916c_inx_mipi_hd`, `rfboard.id=2`, slot `_a`):

- At `2026-12-19_18-08-13` LK loaded header-v4 `boot_a` with kernel
  436,984 B and dummy ramdisk 4,096 B (matching `step-B-chainload-boot.zip`'s
  `boot_a.img` containing `u-boot.bin`) and logged
  `[start_linux] start linux at PC:0x80080000, dt_addr:0x9df00000`.
  So the stock bootloader did start the U-Boot chainload image.
- At `2026-12-19_20-11-27` LK loaded `boot_a` kernel 13,146,624 B (zero
  ramdisk) and `vendor_boot` ramdisk 36,140,521 B / vendor dt 65,885 B, then
  logged the same `start_linux` PC/dt. These match the final
  `c51-test-bundle-20261219` Step-C images (kernel sha256 `f16fdcee…`,
  vendor DTB `0a398eca…`), so the final C images were started too.
- Neither log contains `U-Boot`, `bootflow`, `extlinux`, `Linux version 7.`
  or pstore output; they end at the kernel handoff and cannot show how far
  Linux got or what caused the reported visual artifact.
- The 18:10:00 boot entered `AUTODLOADER_REBOOT`/USB download mode and wrote
  `vendor_boot_a` (`0x6400000` = 104,857,600 B); the 20:16:11 download boot
  wrote slot-B `boot_b`, `dtbo_b`, `vbmeta_b`, `vendor_boot_b`.
- Unit 2 slot-A stock sizes observed in the logs: `boot` kernel 44,050,944 B;
  `vendor_boot` ramdisk 36,175,139 B / vendor dt 135,107 B. These differ from
  the unit-1 `~/bo` dump (49,789,440 B; 36,140,521 B / 134,831 B).

### Packaging facts (verified 2026-12-11)

- Stock `boot.img`: the 49,789,440 B kernel ends at 49,795,072; a **16 KiB
  vendor signature block** follows; the AVB `vbmeta` (2368 B) starts at
  49,811,456 and the image is padded to 64 MiB. The header's signature size
  field is 0. A rebuilt `mkbootimg` image has no such block; zero-padding to
  64 MiB also overwrites the old AVB footer.
- Stock `vendor_boot.img`: header 2128 B inside a 4096-byte page, one-entry
  vendor ramdisk table (108 B), ramdisk 36,140,521 B, DTBO 134,831 B,
  bootconfig 57 B; AVB `vbmeta` (2240 B) at 36,290,560; padded to 100 MiB.
- vendor_boot load addresses are kernel `0x8000`, ramdisk `0x5400000`, tags
  `0x100`, DTBO `0x1f00000`. That is **base 0**; `mkbootimg`'s default base is
  `0x10000000`, so a rebuild must pass `--base 0`.
- The `dtb` field is a one-entry Android DTBO: 32 B `dt_table_header` + 32 B
  `dt_table_entry` (`dt_size`, `dt_offset`, `id`, `rev`, `custom[4]`) + FDT at
  offset 64, `page_size` 2048, id/rev 0. `scripts/mkdtbo.py` reproduces the
  stock file byte-for-byte when fed the stock FDT.
- The live `/proc/cmdline` starts with the DT `/chosen/bootargs`; the
  vendor_boot vendor_cmdline (`console=ttyS1,115200n8 bootconfig bootconfig`)
  is not present. The DT is the reliable cmdline base.
- **The stock `/chosen/bootargs` includes `init=/init root=/dev/ram0 rw`**
  (plus `firmware_class.path`, `loop.max_part=7`, `loglevel=1`). Replacing the
  bootargs without those flags leaves the stock vendor ramdisk with no init;
  the overlay now keeps the stock flags and adds `ignore_loglevel` instead of
  the quiet `loglevel=1`.
- The stock `vendor_ramdisk00` is **LZ4 legacy** (`02214c18`, `file`:
  "LZ4 compressed data (v0.1-v0.9)") and is the first-boot initramfs. The 7.1
  `.config` must have `CONFIG_BLK_DEV_INITRD`, `CONFIG_RD_LZ4`,
  `CONFIG_TMPFS`, `CONFIG_DEVTMPFS` and `CONFIG_BOOT_CONFIG`; the merged
  config built on 2026-12-11 initially had **all of them unset**, which would
  panic after the console log. The fragment and the CI gate now force them.
  `CONFIG_BOOT_CONFIG` also supplies the stock bootconfig
  (`androidboot.hardware=ums9230_hulk`, `androidboot.dtbo_idx=0`).

### Stock eMMC and Android first-stage mount (verified 2026-12-12)

- The stock 5.15.178 config is embedded in `stock/boot/kernel`: the gzip
  config sits between `IKCFG_ST` (offset 25,248,928) and `IKCFG_ED`
  (25,293,061), 44,125 B compressed / 7,485 config lines. It is the Android
  clang 14.0.7 build.
- The stock eMMC node is `sdio3: sdio@201d0000`, compatible
  `sprd,sdhci-r11`, IRQ 10, 8-bit, `non-removable`, `cap-mmc-hw-reset`;
  `vmmc-supply` is `LDO_VDDEMMCCORE`, `voltage-ranges = <3000 3000>`; it has
  the HS400/HS200/DDR52/HS phy-delay values and `supports-swcq`. There is
  **no `vqmmc-supply`**. The LDO is 1.2–3.75 V and not always-on.
- The stock first-stage fstab is
  `vendor_ramdisk00:first_stage_ramdisk/fstab.ums9230_hulk`. It mounts
  `system`, `system_ext`, `vendor`, `odm`, `product`, `vendor_dlkm` and
  `system_dlkm` from **erofs** (system also has an ext4 entry) as `logical`,
  `first_stage_mount`, `slotselect`, `avb=...`; `metadata` is f2fs/ext4.
  The `super` partition is a dm-linear logical device.
- Stock 5.15 config symbols relevant to that mount: `MMC=y`,
  `MMC_BLOCK=y`, `MMC_BLOCK_MINORS=8`, `MMC_SDHCI_SPRD=m`, `MMC_HSQ=m`,
  `MMC_CRYPTO=y`, `EROFS_FS=y`, `EXT4_FS=y`, `F2FS_FS=y`, `VFAT_FS=y`,
  `EXFAT_FS=y`, `FUSE_FS=y`, `OVERLAY_FS=y`, `BLK_DEV_LOOP=y`, `MD=y`,
  `BLK_DEV_DM=y`, `DM_CRYPT=y`, `DM_VERITY=y`, `CGROUPS=y`,
  `SECURITY_SELINUX=y`, `DEFAULT_SECURITY_SELINUX=y`.

## Fork base: `ums9230-mainline/linux` (7.1.0-rc1)

The active port base is the canonical fork, pinned in the CI workflow:

- Repo `https://codeberg.org/ums9230-mainline/linux`, branch `ums9230`,
  pinned commit `4a5b97b821b846f9a25a99a4fdcb3040fd910965` (2026-05-18).
- It already carries the UMS9230 clock driver (with resets), the QOGIRL6
  pinctrl driver and binding, the SC2730 MFD/regulator, the ADI bus, the
  opinionated DRM/DPU/DSI series, IOMMU and SIPC. Our `overlay/` only adds the
  C51 board DTS, the config fragment and CI.
- 7.1 source facts the overlay relies on:
  - `/chosen` children are instantiated by `of_platform_default_populate_init`
    through `of_get_compatible_child(of_chosen, "simple-framebuffer")`; the
    node name is not significant, the compatible is.
  - `simpledrm` (`drivers/gpu/drm/sysfb/simpledrm.c`) supports `memory-region`
    via `of_reserved_mem_region_to_resource()` and accepts `"r8g8b8"` from
    `SIMPLEFB_FORMATS`.
  - `DRM_FBDEV_EMULATION` lives in `drivers/gpu/drm/clients/Kconfig` and
    selects `FB_CORE`; `FRAMEBUFFER_CONSOLE` depends on `FB_CORE`.
  - `SERIAL_SPRD_CONSOLE` selects `SERIAL_EARLYCON`, so `earlycon` works
    without an extra symbol.
  - `SPI_SPRD_ADI` (the SC2730's bus) is **not** in the fork defconfig; it must
    be enabled explicitly.


## Vendor 5.15 tree (what a port has to replace)

- 5.15.178, GKI-style: `build.config.gki.aarch64`, `arch/arm64/configs/defconfig` +
  `sprd_gki_*.fragment` (qogirl6 uses `sprd_gki_qogirn6l.fragment`).
- ~31,000 files under `drivers/`, of which ~955 are Unisoc-named, plus an out-of-tree-style
  pile under `drivers/unisoc_platform/` (717 files): `sched`, `io`, `mm`, `thermal`, `power`,
  `performance`, `sprd_disp`, `modem`, `sprdwcn`, ...
- UMS9230 DTS: `arch/arm64/boot/dts/sprd/ums9230-base.dts`, `ums9230.dtsi`, a 21-file
  `ums9230/` directory, 30+ board overlays, and 588 files total under `dts/sprd`.
- UMS9230 specific drivers: `drivers/clk/sprd/ums9230-clk.c`,
  `drivers/pinctrl/sprd/pinctrl-sprd-qogirl6.c`,
  `include/dt-bindings/clock/sprd,ums9230-clk.h`.

## Mainline 7.1 (the port target) — what already exists

Linux **7.1.13** (`linux-7.1.y`, commit `81d39240`). Mainline Spreadtrum support is real but it
stops one generation short of this phone:

- `arch/arm64/boot/dts/sprd/`: `sc9836`, `sc9860`, `sc9863a`, `sp9860g-1h10`, `sp9863a-1h10`,
  `ums512`, `ums9620`, `sharkl3`, `sharkl64`, `whale2` — **no `ums9230`**.
- `drivers/clk/sprd/`: `sc9860-clk.c`, `sc9863a-clk.c`, `ums512-clk.c` — **no `ums9230-clk.c`**.
- `drivers/pinctrl/sprd/`: `pinctrl-sprd-sc9860.c` only in the SoC-specific space —
  **no qogirl6**. `drivers/clk/sprd/*` also has no reset driver for this SoC.
- `drivers/soc/sprd/`: only `domain/`, `sprd_pike2_sleep.c`, `sprd_pmic_refout.c`.
- `drivers/mfd/sprd-sc27xx-spi.c` **already binds `"sprd,sc2730"` and `"sprd,sc2731"`**, and
  sc2730 support is also in `drivers/rtc`, `drivers/regulator`, `drivers/iio/adc`, `drivers/nvmem`.
  This is the single biggest piece of good news: **the PMIC block is already upstream.**

## What this port adds (branch `rmx3830/linux-7.1`)

Kept separate from the upstream inventory above, because these are our commits and they are
**not** upstream:

| Commit | Adds |
|---|---|
| `5bbb8c59` | `arch/arm64/boot/dts/sprd/ums9230.dtsi`, `ums9230-hulk.dts`, Makefile entry, `sprd,ums9230-hulk` in `sprd.yaml` |
| `2decf47f` | `drivers/clk/sprd/ums9230-clk.c`, `SPRD_UMS9230_CLK`, `include/dt-bindings/clock/sprd,ums9230-clk.h` (371 IDs) |

### 5.15 → 7.1 clock API delta

Derived by diffing the vendor and mainline `ums512-clk.c` — the same driver family at the
same vendor vintage, so the diff isolates the API drift exactly:

| 5.15 vendor | 7.1 mainline | Effect on the port |
|---|---|---|
| `struct sprd_clk_desc` has `resets`/`num_resets` | fields gone | eight `sprd_reset_map` tables dropped; no reset controller registered |
| `struct freq_table { ibias, max_freq, vco_sel }` | `const u64 itable[]`, `itable[0]` = item count, index == ibias | three tables re-encoded with padding zeros so `pll_get_ibias()` returns the vendor ibias |
| `PLL_FACT_MAX` includes `refdiv`, `vco_sel` | both removed (`PLL_FACT_MAX` = 11) | two initializer lines removed from each of the three PLL factor arrays |
| `SPRD_GATE_NON_AON` passed for mm/gpu gates | `0` passed instead | 23 call sites changed |
| `sprd_clk_regmap_init()` returns void | returns `int` | probe() now propagates the error |
| `of_device.h`, `"GPL v2"` | `mod_devicetable.h`, `"GPL"` | include/licence swap |

The `composite.h` delta (an added `_doffset` argument to `SPRD_COMP_CLK_DATA_OFFSET`) does
**not** affect this SoC — the driver never uses that macro.

### No Unisoc reset driver in mainline

`drivers/clk/sprd/` has no `reset.c`/`reset.h` (vendor-only), and `drivers/reset/` has no
Unisoc/Spreadtrum driver either. So `resets = <&apapb_gate RESET_...>` phandles cannot work on
7.1 until someone ports the vendor `drivers/clk/sprd/reset.c` into `drivers/reset/`.

## Hard realities for this device

1. **GKI ABI does not survive the jump.** Vendor `.ko` modules are built against the 5.15 KMI.
   Nothing from `vendor_dlkm` / the vendor ramdisk will load on 7.1. Every driver needed for
   boot must be built in-tree, or rebuilt against 7.1.
2. **Bootloader is the gate.** Realme signatures `boot.img`/`vendor_boot.img`. A 7.1 kernel can
   only be tried if the bootloader is unlocked, and the image must be packed exactly the way
   the 5.15 one is: kernel (v4 header, `Image.gz`/`Image.lz4`) plus a `dtb`/`dtbo` and the
   vendor ramdisk carrying first-stage modules.
3. **No serial console on this phone** (no UART pads). Debug output has to come from a ramdisk
   console (e.g. a pstore/`no_console_suspend` + `console=tty0` display-driven setup) or from
   the vendor ramdisk's own logging. Booting blind is the normal failure mode for these ports.
4. **Vendor code is a 5.15-era fork of GKI**, so most `drivers/unisoc_platform/*` hooks will not
   compile on 7.1 and, more importantly, will not be wanted upstream.
5. Disk/image budget: kernel source repos are ~3 GB of history; the sparse clones here avoid
   that, but a full build tree plus toolchain wants several GB more.

## Vendor tree inventory (full checkout, 1.5 GB)

Confirmed after the full (non-sparse) checkout:

| Area | Location in `vendor-kernel-5.15` |
|---|---|
| Storage | **eMMC**, `drivers/mmc/host/sdhci-sprd.c` (+ 15 debug/ffu/health/tuning files). **No `drivers/ufs`** — this SoC has no UFS. |
| Display | `drivers/unisoc_platform/sprd_disp/` with `dpu/`, `dsi/`, `dphy/`, `disp_lib.c`, `disp_trusty.c`. **Not** in `drivers/gpu/drm` (only generic DRM core there). |
| SoC glue | `drivers/unisoc_platform/**` (717 files), `drivers/soc/sprd` (`domain/`, pike2 sleep, pmic refout) |
| Clocks | `drivers/clk/sprd/ums9230-clk.c` (2435 L) + `include/dt-bindings/clock/sprd,ums9230-clk.h` |
| Pinmux | `drivers/pinctrl/sprd/pinctrl-sprd-qogirl6.c` (976 L) |
| Battery/charger board data | `arch/arm64/boot/dts/sprd/battery/HULK_REALME_*.dtsi` (ATL / GUANYU, 4V45 5000 mAh), `HULKAD/HULKBC/HULKK` variants for sibling boards |

`drivers/regulator` (194 entries), `drivers/thermal` (57), `drivers/usb` (28) are present as in
any 5.15 GKI tree — those generic parts are the ones 7.1 can reuse.

## Merged hulk device tree

`scripts/merge-dts.sh` regenerates it: preprocess + compile `ums9230-hulk-overlay.dts`
(132 fragments) and apply it to the stock base DT. Result: `work/board-hulk.dts` (303 KB).

**Caveat:** `fdtoverlay` applies only fragments, so root-level properties of the overlay
(`model`, `compatible`, `sprd,sc-id`) are *not* merged — read them from `work/hulk.dts`:

```
model = "Spreadtrum UMS9230 HULK Board";
compatible = "sprd,ums9230-hulk";
sprd,sc-id = "ums9230 hulk 1000";
```

## Live device (read from the running phone, 2026-12-08)

Read-only inspection of `/proc/device-tree`, `/sys`, `/proc` — nothing on the device was written.
The phone currently runs a **modified** kernel, not the one in the stock dump:

```
Linux localhost 5.15.178-android13-8-gabf75819a85e-ab569
  #1 SMP PREEMPT Mon Aug 11 16:35:39 UTC 2025 aarch64 Android
```

(the stock dump has `...-ab1926`, Dec 5 2025 — so boot/vendor_boot/init_boot are custom images).

### Identity

| Item | Value |
|---|---|
| Model | `RMX3830`, Android 16, slot **`_b`** active |
| `ro.boot.hardware` | `ums9230_hulk` (matches the dump) |
| `/proc/device-tree/model` | `Spreadtrum UMS9230 1H10 SoC` |
| compatible | `sprd,ums9230`, `sprd,sc-id = "ums9230 1000 1000"` |
| cpuinfo hardware | `Unisoc UMS9230H` |
| Serial | `37794823930722` |
| RAM | `MemTotal` 3,851,880 kB; live `reg = <0x0 0x80000000 0x0 0xfffff000>` → **4 GiB, top 4 KiB excluded** (Q4 + Q6 answered) |

### Bootloader state (Q2 answered — good news)

```
ro.boot.verifiedbootstate = orange
ro.boot.flash.locked     = 0
ro.boot.veritymode       = disabled
```

Unlocked, AVB verification disabled → custom `boot.img`/`vendor_boot.img` can be flashed.
Also `androidboot.selinux=permissive`, `secure_type=0`, `eng_version=userdebug`.

### Panel (Q1 answered)

The kernel's live panel node is the authority, not the overlay:

```
/sys/class/display/panel0/of_node -> /sys/firmware/devicetree/base/lcds/lcd_ft8057p_s_ld_mipi_hd
resolution 720x1600, 4 lanes, pixel_clock 168000000, max_fps 90
panel_fps 60.22, screen_size 71mm x 156mm
hporch: hfp=172 hbp=32 hsync=8      vporch: vfp=1349 vbp=34 vsync=10
esd_check_enable=1 mode=1 period=2000, reg 0x0a, expected 0x9c
```

**Panel = `lcd_ft8057p_s_ld_mipi_hd`** (FocalTech FT8057P-S). Board bootargs confirm it:

```
lcd_id=ID23  lcd_name=lcd_ft8057p_s_ld_mipi_hd  lcd_base=9caa8000  lcd_size=1600x720
logo_bpix=24  prj_name=22716  pcb.version=7  dtsi_name=22716  rfboard.id=1  rfhw.id=32816
sprdboot.flash=emmc  sprdboot.slot_suffix=_b  crystal=6  marlin.clktype=0
```

Source DTSI: `vendor-kernel-5.15/arch/arm64/boot/dts/sprd/lcd/lcd_ft8057p_s_ld_mipi_hd.dtsi` —
`dsi-work-mode = <1>` (video burst), 4 lanes, `rgb888`, `phy-bit-clock = 1008000` kbps,
`phy-escape-clock = 20000` kHz, `dpi-clk-div = 6`, `esd-check-mode = 1/period 2000`,
`reset-on-sequence = <1 5>, <0 5>, <1 30>`, `width-mm = 0x47`, `height-mm = 0x9C`,
`power-i2c-val = [12 12 43]`.

**Unit variance (verified from the tester log, 2026-12-19):** the log unit reports
`lcd_id=ID41 lcd_name=lcd_icnl9916c_inx_mipi_hd lcd_size=1600x720 logo_bpix=24`
in all 64 bootargs, and LK's sprdfb probe succeeds on
`lcd_icnl9916c_inx_mipi_hd` (`ld_hjc`/`hjc_cd` read-id fail).  The log also has
`rfboard.id=2`, `sprdboot.slot_suffix=_a` where the Q1 live dump had
`rfboard.id=1`, `slot_suffix=_b` — so C51 hardware ships with at least two panel
variants (FocalTech FT8057P-S / `ID23` and ChipOne ICNL9916C INX / `ID41`).
The fork already carries
`drivers/gpu/drm/panel/panel-chipone-icnl9916-720x1600.c`
(`chipone,icnl9916-720x1600-panel`,
`CONFIG_DRM_PANEL_CHIPONE_ICNL9916_720_1600`); the current board DTS uses the
FT8057P-S node.  The vendor Hulk overlay includes five panel DTSIs
(`icnl9916c_hjc_cd`, `icnl9916c_ld_hjc`, `icnl9916c_inx`, `ft8057p_ld`,
`ft8057p_s_ld`).

`vendor-kernel-5.15/arch/arm64/boot/dts/sprd/lcd/lcd_icnl9916c_inx_mipi_hd.dtsi`
gives the unit-2 panel parameters: 168 MHz pixel clock, `hfp/hbp` 72/176,
`vfp/vbp` 1020/248, hsync/vsync 4 (timing0), 4 lanes, RGB888, PHY bit clock
1,008,000 kbps, `width-mm`/`height-mm` 0x47/0x9c.  Its init table starts
`C1 00 f8 20 54 ...`; it has separate CABC off/UI/still/moving tables.  Panel
power is I2C4 address `0x3e` (registers `00 01 03`, values `14 14 43`), and the
DTSI has **no** reset GPIO or reset controller.

### Bootloader watchdog and `/memory` fixup (verified from the tester log)

- LK boots with `sprdboot.wdten=e551` in the cmdline and logs `wdt was enabled
  by miscdata`; it does not stop the hardware watchdog on a normal boot (only
  `Watch Dog Trace: WDG_TimerStop` in recovery/fastboot).
- After every one of the 190 `jump to kernel` events in the log the next boot
  reports `hw watchdog int raw status 0x8` (`SPRD_WDT_RST_RAW_BIT`) /
  `hw watchdog rst int pending` and `rst_mode=0x1b` (`(27)-(abnormal mode)`):
  the hardware watchdog is what resets the phone after the bootloader jumps.
- The kernel has no driver for it: `CONFIG_SPRD_WATCHDOG` is absent from the
  arm64 defconfig and `ums9230-hulk.fragment`.  The fork's
  `drivers/watchdog/sprd_wdt.c` matches `sprd,sp9860-wdt`; the fork
  `ums9230.dtsi` has `watchdog@644e0000` (`timeout-sec = <12>`, same as stock
  `0x0c`).  Its probe does **not** set `WDOG_HW_RUNNING`, so the watchdog core
  will not ping an already-running bootloader WDT just from enabling the config.
- In valid-FDT boots LK logs `/memory nodeoffset = 156108, ddr_base:
  0x80000000, ddr_size: 0xfffff000` and `androidboot.ddr_size=4096M`: LK does
  find and fix up `/memory` when the FDT is valid (invalid-FDT boots log
  `nodeoffset = -9`).
- Normal-boot `lcd_base` is `0x9caa8000` (matches our framebuffer region);
  `0x9cf0d000` appears with `sprdboot.mode=fastboot`.
- The Hulk dtbo entry actually applied in the log is `entry id 0x410000`,
  offset `0x246e03`, `size=0x17607` (95,751 B); our extracted
  `work/hulk.dtbo` is 94,965 B, but all five extracted `id4259840` revisions
  have the same 63-label `__fixups__` set.

### Touch (live identity, verified 2026-12-14)

SPI3 (`spi@20150000`) has one child at `reg = <0>`, `spi-max-frequency = <0x927c00>`
(9.6 MHz), `spi-cpha`, and the Oppo multi-IC compatible list
`omnivision_tcm-modules`, `chipone-tddi-modules`, `himax_mmi-modules`,
`focaltech,fts-modules`, `jadard,jdcommon-modules`.  On the running C51 the bound
driver is `fts_ts-modules`, the input device is named `fts_ts-modules` (input39) and
the vendor `focaltech_config.h` selects `_FT8057P` (chip ID `0x80570C28`).  A second
input device, `jiiov-keys` (input40), is the fingerprint key.

The live node also gives the wiring used by the port:

```
compatible = "focaltech,fts-modules";
spi-max-frequency = <9600000>;  spi-cpha;  reg = <0>;
focaltech,irq-gpio   = <&ap_gpio 144 0>;
focaltech,reset-gpio = <&ap_gpio 146 0>;
focaltech,display-coords = <0 0 719 1599>;
focaltech,max-touch-number = <10>;
```

`spi3.0` is the SPI client; the GPIO numbers above are AP GPIO 144 (IRQ) and 146
(reset), not the PMIC EIC.  The stock Android driver was `fts_ts-modules`; there is
no mainline FTS driver, so the vendor source is being ported on
`rmx3830/touch-live-wip` (see below).

**Vendor touch firmware selection (verified in vendor source, 2026-12-18).**
The stock `lcd_name` `lcd_ft8057p_s_ld_mipi_hd` matches `LCD_NAME_HK` in
`vendor-dt-modules-5.15/bsp/modules/kernel5.15/touchscreen/odm/focaltech_touch/focaltech_core.h`;
`focaltech_flash_spi.c` therefore selects `FTS_FW_NAME_PREX_WITH_REQUEST_HK` =
`focaltech_ts_fw_ft8057p_ld_hk` and builds the `request_firmware()` name
`focaltech_ts_fw_ft8057p_ld_hk.bin`.  That vendor-tree file is 258,048 B
(sha256 `33c7ca97432a5d62fc4237bf79e818cfffa8be312238cb87892ea6f230ef3dcd`).
The sibling `focaltech_ts_fw_ft8057p_ld.bin` (258,048 B, sha256
`21e0298d89c948d3d9d044225b304e75d461dcb5c6ae5bf6c317e6a311fd3ca5`) is the
LT-panel variant (`LCD_NAME_LT`).  The two test configs
`FT8057P_Latte_ScreenOn_Test.ini` and `FT8057P_Latte_ScreenOff_Test.ini`
(5172 B each) are also in that vendor directory.  The stock device's
`/vendor/firmware/` path for these files is inferred from `request_firmware()`
and has not been pulled; see Q49 in `PROGRESS.md`.

### SoC and memory

- CPUs: **8 cores, 2 clusters** — 6× `0xd05` (Cortex-A55) + 2× `0xd0a` (Cortex-A75),
  `cpu-map` present, `cpu@0..700`.
- `chosen/bootargs` is real and rich:
  `earlycon console=ttyS1,921600n8 loop.max_part=7 loglevel=1 kpti=0 init=/init
   root=/dev/ram0 rw swiotlb=1 rcu_nocbs=0-7 kvm-arm.mode=none`
  → **UART is ttyS1 @ 921600**; `root=/dev/ram0` (generic ramdisk boot).
- **Memory (Q6, verified on-device 2026-12-08):** the live
  `/proc/device-tree/memory@80000000/reg` is `<0x0 0x80000000 0x0 0xfffff000>` — 4 GiB
  starting at `0x80000000` with the **top 4 KiB excluded**. Read with
  `od -An -tx4` (little-endian `od` vs big-endian DT cells, so each word is byte-swapped).
  Cross-check: 4 GiB − `MemTotal` 3,851,880 KiB = ~334 MB reserved, which matches
  CMA 48 MB + TOS + logo 20 MB + modem.
- **ramoops/pstore: `0xfff80000`, size 256 KB** (`0x40000`), console/pmsg/record each 32 KB.
  This is the only crash channel available (no UART pads) — must be carried into the 7.1 DTS.
- `logobuffer@9e000000`: `0x9caa8000` length `0x13d8000` (≈20 MB) — boot logo
  framebuffer, useful for a very early framebuffer console. The bootloader log
  also names a `splashimage` at `0x97000000`; **the DTS uses `lcd_base`
  (`0x9caa8000`), not splashimage**.
- The final bootloader cmdline starts with
  `earlycon console=ttyS1,921600n8`, then the DT bootargs and the appended
  `androidboot.*`/`sprdboot.*` properties (see the full live line below).
- `dmabuf,cma`: size `0x03000000` (48 MB).
- Storage: **eMMC** `mmcblk0` + `mmcblk0boot0/1`; `by-name` map available
  (`boot_a` = `mmcblk0p36`, `avbmeta_rs_a/b` = p67/p68, …).
- On unit 2, `metadata` resolves to **`/dev/block/mmcblk0p55`** (tester
  `ls -l /dev/block/by-name/metadata`, 2026-12-19).

### Thermal zones (live: 23 zones)

| zones | names |
|---|---|
| CPU | `ap-thmzone`, `soc-thmzone`, `cputop0-tzone0`, `cputop1-thmzone`, `ank0-tzone1`, `ank1..ank5-thmzone`, `prometheus6/7-thmzone` |
| board | `skin-thmzone`, `board-thmzone`, `chg-thmzone`, `pa-thmzone`, `gpu-thmzone` |
| sensor | `osctsen-thmzone`, `outtsen-thmzone` |
| policy | `sprd_bcl`, `bcl-thmzone` |
| power | `sc27xx-fgu` (fuel gauge), `battery` |

The `ank*` / `prometheus*` names are Unisoc's per-cluster/DVFS sensors — they need the
vendor `sprd_bcl`/thermal driver, so a 7.1 port will expose far fewer zones initially.

### Root access, debugfs, and dmesg (verified 2026-12-08)

- **Root works when the user runs the command.** `su -c true` succeeds from Termux, so
  `scripts/collect-device-facts.sh` gets full root output when the user invokes it.
  This agent's own shell cannot escalate (Termux permission mode), so root-only reads must
  be run by the user via `!command`.
- **`/proc/cmdline` is root-only on this ROM** — unprivileged `cat` returns EACCES.
- **`debugfs` is not mounted by init.** `/sys/kernel/debug/clk/clk_summary` and
  `.../regulator/regulator_summary` do not exist until
  `mount -t debugfs debugfs /sys/kernel/debug`. The v2 collector performs that mount.
- **The dmesg ring is tiny**: measured twice — the oldest surviving line was at 68,000 s
  (long-running boot) and at **175 s** on a 3-minute-old boot. So the ring holds roughly
  2–3 minutes of log under normal charger/mmc spam and **boot messages are effectively
  unrecoverable**. For a 7.1 boot log, add `log_buf_len=4M` to the kernel cmdline — that is
  the only way to see early boot on this device.
- **`/sys/fs/pstore/` is world-readable** (`console-ramoops-0` 0444, `dmesg-ramoops-0`
  0444), so the *previous* boot's console and full log can be read without root. This is the
  only reliable crash channel.

### Panic hazard: never dump all clocks or regulators (verified 2026-12-08)

Reading `/sys/kernel/debug/clk/clk_summary` **panics this ROM**:

```
Comm: head
pc : _regmap_bus_reg_read+0x40/0x90
lr : _regmap_read+0xb0/0x24c
Kernel panic - not syncing: Asynchronous SError Interrupt
reg_esr_el1 = 00000000be000011     (EC 0x2f = SError)
```

`clk_summary` calls `clk_get_rate()` on every registered clock, which regmap-reads registers
in clock blocks whose power domain is off → external abort → SError. `regulator_summary`
does the same across all regulators and must be avoided too. The bootloader then reports
`ro.boot.bootreason = kernel_panic,asynchroomus_serror_interrupt` (the ROM misspells
"asynchronous"), and the device reboots.

Consequence for the port: any 7.1 clock/regulator code that reads a register in a
powered-down block will abort the same way. Gate reads on power-domain state rather than
assuming the block is clocked.

### USB (verified 2026-12-13)

- Stock DT has a MUSB controller at `usb@64900000`, compatible
  `sprd,qogirl6-musb`, IRQ 69, `dr-mode = "otg"`, and HS PHY
  `hsphy@64570000`, compatible `sprd,qogirl6-phy`; the PHY rail is
  `vddusb33`.
- The fork already carries the drivers: `drivers/usb/musb/sprd.c` +
  `sprd_dma.c` for `sprd,musb`, and `drivers/phy/phy-sprd-usb2.c` for
  `sprd,ums9230-hsphy`. `ums9230.dtsi` has both `hsphy` and `usb` nodes
  disabled, so the board enable is DTS plus `USB_MUSB_SPRD` /
  `PHY_SPRD_USB2` config, not a driver port.
- `rmx3830/full-wip` wires the graph link described under "Panel, backlight,
  input and USB role" below: `dr_mode = "otg"`, a `usb-role-switch` marker and
  a TCPM `usb-c-connector` endpoint.  The earlier `rmx3830/integration`,
  `rmx3830/pmic-extras` and public panel-preview images remain peripheral-only
  (`dr_mode = "peripheral"`).  The role link is build-verified, not
  hardware-verified.

### Fuel gauge and battery (verified 2026-12-13)

- Stock DT has `pmic_fgu: fgu@c00`, compatible
  `sprd,sc27xx-fgu`, `sprd,sc2730-fgu`; battery-detect is PMIC EIC GPIO 3,
  the ADC channels are `bat-temp` and `charge-vol`, and the calibration
  cell is `fgu_calib`.
- The fork already has the SC2730 fuel-gauge support in
  `drivers/power/supply/sc27xx_fuel_gauge.c` (`sprd,sc2730-fgu`). It also
  has the required PMIC ADC (`SC27XX_ADC`), eFuse (`NVMEM_SC27XX_EFUSE`)
  and PMIC EIC GPIO (`GPIO_PMIC_EIC_SPRD`) drivers.
- The C51 pack is ATL 4.45 V / 5000 mAh; the standard simple-battery
  values are in the stock
  `battery/HULK_REALME_ATL_4V45_5000mah.dtsi`.  The board DT keeps only
  the standard OCV/resistance properties; vendor charge/JEITA properties
  wait for a charger driver.

### Charger (live SGM41512, verified 2026-12-14)

The live DT, not the generic stock board dump, resolves the charger path:

```
/soc/ap-apb/i2c@0x200f0000/sgm41512@6B
  compatible = "oplus,sgm41512";
  reg = <0x6b>;
  interrupt-parent = <&ap_gpio>;
  interrupts = <0x85 0>;              /* AP GPIO 133 */
  sgm41512-irq-gpio = <&ap_gpio 0x85 0>;
  status = "okay";
```

I2C controller is `i2c@200f0000` (I2C2), the client is at address `0x6b`, and the
running driver is `sgm41512-charger` (`/sys/bus/i2c/devices/2-006b/driver` points at
it).  The vendor OPLUS charger stack (`oplus_chg`, a 2.6 MB module) is 5.15-only and
cannot be ported; the 1835-line vendor `sgm41512_chg.c` also depends on vendor
extcon/USB-PHY/syscon plumbing.  A minimal autonomous driver is therefore used for
the first bring-up: it programs the SGM41512 directly and exposes one power_supply,
without the OPLUS charger-manager policy engine.

The C51 battery parameters from the live DT are:

```
charge-full-design-microamp-hours = <4570000>;
fullbatt-voltage                   = <4373000>;   /* 0x42ba08 */
fullbatt-current                   = <120000>;    /* 0x1d4c0 */
charge-term-current-microamp       = <120000>;
voltage-min-design-microvolt       = <3455000>;   /* 0x34b818 */
constant-charge-voltage-max-microvolt = <4435000>; /* 0x43ac38 */
charge-dcp-current-microamp        = <2000000 2500000>;
charge-fchg-current-microamp       = <3250000 2000000>;
```

The first test deliberately uses **500 mA input, 1 A charge, 120 mA termination
and 4.2 V**, below the stock full-battery target, until charge safety and thermal
behaviour are verified.  The `chg-thermal` ADC zone is read-only and does not
control charging.

### PMIC RTC and Type-C/PD (verified 2026-12-13)

- Stock DT has `rtc@200`, compatible `sprd,sc2730-rtc`, `sprd,sc2731-rtc`,
  IRQ 1 on the SC2730 MFD; the fork has `CONFIG_RTC_DRV_SC27XX`.
- Stock DT splits the Type-C block into `typec@380` (`sprd,sc2730-typec`)
  and `pd@e00` (`sprd,sc2730-pd`); the fork's `sc2730.dtsi` combines them as
  `pmic_typec_pd: pd@e00` with regs `<0xe00>, <0x380>`.
- The fork has `CONFIG_TYPEC_SC27XX_PD` / `drivers/usb/typec/tcpm/sc27xx_pd.c`;
  TCPM gets a USB role switch only from the tcpc fwnode.  The earlier C51
  board DT did not provide one, so those images stayed peripheral-only even
  with Type-C/PD enabled.  `rmx3830/full-wip` now adds a `usb-c-connector`
  child with a graph endpoint to MUSB; this is build-verified only.
- No mainline SC2730 charger/fast-charger driver is present; the external
  SGM41512 at I2C2 0x6b is the charge path (see the live SGM41512 subsection).
- SoC thermal: the fork has `drivers/thermal/sprd_thermal.c`, matching
  `sprd,ums512-thermal` (the UMS9230 node lists it as a fallback). The fork's
  `ums9230.dtsi` already has `ap_thm0`/`ap_thm2` and the `thermal-zones`
  including CPU/GPU/ank trips; the board only needs the driver enabled.
- Poweroff/restart: `sprd-sc27xx-spi.c` creates a `sc2730-poweroff`
  platform device in its MFD cell list, so `CONFIG_POWER_RESET_SC27XX` is
  enough; the mainline driver uses `platform_device_id`, not a DT node.
- CPU DVFS: the fork has `drivers/cpufreq/sprd-cpufreq-v2.c` and the SoC dtsi
  has `cpufreq: cpufreq` (`sprd,cpufreq-v2`) disabled, with cluster 0/1 DVFS
  bins from the eFuse.  The driver reads the OPPs over the SMCCC DVFS calls
  and registers CPU cooling devices, so `CPU_FREQ`, `ARM_SPRD_CPUFREQ_V2` and
  `CPU_THERMAL` make the thermal cooling maps usable.
- PMIC LEDs: the stock board has `led-controller@180` with red/green LEDs;
  the fork's `sc2730.dtsi` describes the same `sprd,sc2730-bltc` /
  `sprd,sc2731-bltc` controller with red/green/blue channels.  The mainline
  `leds-sc27xx-bltc` driver is enough once `LEDS_CLASS` and
  `LEDS_SC27XX_BLTC` are enabled; it registers under `/sys/class/leds`.

### Panel, backlight, input and USB role (build-verified 2026-12-14)

- **Panel.** The C51 panel is FocalTech FT8057P-S, 720×1600, 4-lane DSI,
  168 MHz, 90 fps (`lcd_ft8057p_s_ld_mipi_hd`, `lcd_id=ID23`).  The driver is
  carried as `overlay/patches/0001-drm-panel-add-ft8057p-s.patch`, adds
  compatible `focaltech,ft8057p-s-720x1600-panel`, and compiles in CI run
  `49183743863`.  The board DTS wires no panel reset GPIO, so the driver
  relies on the bootloader having left the panel powered and out of reset.
- **Backlight.** The vendor HULK display DTS uses PWM channel 2, period
  40000 ns (25 kHz), with `sprd,brightness-scale = <1023>` and the 256-entry
  `brightness-levels` table copied into the board DTS.  The fork's PWM
  controller is `pwm@643f0000` (`sprd,ums9230-pwm`, `sprd,ums512-pwm`); the
  board uses the generic `pwm-backlight` driver, so the userspace node is
  `/sys/class/backlight/backlight`.
- **Keys.** The vendor HULK overlay defines power on PMIC EIC 1 (active low),
  volume-up on PMIC EIC 4 (active high) and volume-down on AP GPIO 124
  (active low).  These are now in `gpio-keys` with `KEY_POWER`,
  `KEY_VOLUMEUP` and `KEY_VOLUMEDOWN`; the mapping comes from the vendor DTS,
  not from the live C51 `/proc/device-tree`, and key delivery is untested.
- **Vibrator.** The fork's `sc2730.dtsi` already contains
  `vibrator@1b90` (`sprd,sc2730-vibrator`); the mainline
  `drivers/input/misc/sc27xx-vibra.c` driver compiles when
  `INPUT_SC27XX_VIBRA` is enabled.  No vibration has been observed.
- **USB role switch.** `full-wip` sets MUSB `dr_mode = "otg"` and adds a
  `usb-c-connector` child under the SC2730 TCPM node.  The connector endpoint
  points at the MUSB `usb_hs_ep`, and the `usb-role-switch` marker on the MUSB
  node lets `fwnode_usb_role_switch_get()` find the switch registered by
  `drivers/usb/musb/sprd.c`.  This follows the Reeder S19 Max Pro S pattern,
  but the C51 Type-C path is not hardware-verified.  VBUS boosting is absent,
  so host mode only works with a self-powered peripheral.
- **CI evidence.** Run `49183743863` built `panel-focaltech-ft8057p-s-720x1600.o`,
  `sprd_dpu.o`, `sprd_dsi.o`, `pwm-sprd.o`, `pwm_bl.o`, `gpio_keys.o`,
  `sc27xx-vibra.o`, `drivers/usb/roles/class.o` and the board DTB; the config
  gates for the new symbols passed.  The resulting local package is
  `out/full-test/kernel-test-full-rmx3830.zip` (sha256 `b3fdf8d8…`).

### Audio and PMIC ADC thermal (build-verified 2026-12-14)

- **Stock audio topology.** The stock board DTS has `sound@0` with compatible
  `unisoc,vbc-v4-codec-sc2730`, the PMIC analog codec at
  `audio-codec@1000` (`unisoc,sc2730-audio-codec`), the AGCP digital codec at
  `audio-codec@56750000` (`unisoc,audio-codec-dig-agcp`), the VBC at
  `vbc@56480000` (`unisoc,qogirl6-vbc`) and the AGDSP power domain. The stock
  card is disabled but documents the routing: headphone and external speaker
  from the HP pin, earpiece from the EAR pin, and mic/headset inputs.
- **Mainline wiring.** The fork card is `sprd,ums9230-audio-card`
  (`sound/soc/sprd/ums9230-card.c`); `sprd-card-common.c` parses child links
  named after the card's DAI links and reads their `codec` child.
  `rmx3830/audio-thermal-wip` enables `&sound` with IIS0 and IIS1 links:
  `sound-dai = <&dig_codec 0>, <&sc2730_codec 0>` and the IIS1 equivalents,
  both I2S/24-bit/frame-inverted. The DAPM routes are `Headphones` from
  `HPL_OUT`/`HPR_OUT`, `Speaker` from the same two outputs, and `Earpiece`
  from `EAR_OUT`. The stock board DTS has no separate speaker-amplifier GPIO.
- **Thermal sensors.** The stock board has `generic-adc-thermal` nodes on
  PMIC ADC channels 1 (board), 2 (PA) and 4 (charger), all with the same
  lookup table. `rmx3830/audio-thermal-wip` adds those nodes plus
  `board-thermal`, `pa-thermal` and `chg-thermal` zones. The charger zone is
  only a temperature readout; it does not enable charging.
- **CI evidence.** Run `49235239282` built `sc2730.o`, `ums9230-digital.o`,
  `sprd-card-common.o`, `ums9230-card.o`, `sprd-pcm-dma.o`, `sprd-mcdt.o`,
  `vbc-v4-dsp.o`, `thermal-generic-adc.o` and `sprd_thermal.o`; the CI DTB has
  the two IIS links, the enabled PMIC codec, the three ADC sensors and the
  three zones.  No playback or temperature reading has been observed on
  hardware.

### Touch driver port (build-verified 2026-12-15)

- **Source.** The vendor FTS tree
  (`vendor-dt-modules-5.15/bsp/modules/kernel5.15/touchscreen/odm/focaltech_touch`)
  is copied to `overlay/drivers/input/touchscreen/focaltech_ft8057p/`; it is
  not a hand-written driver.  `focaltech_config.h` selects `_FT8057P`
  (`0x80570C28`), matching the live input device.
- **Board node.** `&spi3` is enabled with one `touchscreen@0` child:
  `compatible = "focaltech,fts-modules"`, `reg = <0>`, 9.6 MHz,
  `spi-cpha`, IRQ AP GPIO 144, reset AP GPIO 146, 10 points,
  720x1600 coordinates.  This mirrors the live stock node's FocalTech
  properties, not the other four compatible strings on that node.
- **7.1 adaptations.** Add a small `include/linux/of_gpio.h` compatibility
  shim for `of_get_named_gpio_flags()` (the helper and header are gone),
  replace `PDE_DATA()` with `pde_data()`, use `kernel_read()` for the test
  ini, make the SPI `remove` callback return `void`, use
  `dev_get_drvdata()` on the SPI device, and drop the Android bootloader
  `lcd_name=` registration gate.  The vendor DRM panel-notifier block was
  already disabled in the source; no 7.1 replacement is needed for probe.
  Auto-upgrade and pinctrl are disabled for the first bring-up.
- **Build evidence.** CI runs `49528373045`, `49530197875`, the controller-enabled `49534663828` (`f6b4829`) and the base-fix `49537634556` (`10b16c3`) compiled `focaltech_core.o`,
  `focaltech_spi_v2.o`, `focaltech_esdcheck.o`, `focaltech_ex_fun.o`,
  `focaltech_ex_mode.o`, `focaltech_flash_spi.o`, `focaltech_gesture.o`,
  `focaltech_point_report_check.o`, `focaltech_test.o`,
  `focaltech_test_ft8057p.o` and `focaltech_test_ini.o`, and linked them
  into the Image.  The board DTB contains the SPI3 touch node.  The driver
  has **not** probed on hardware yet.  The controller-enabled build contains
  `CONFIG_PINCTRL=y`, `CONFIG_PINCTRL_SPRD_UMS9230=y`, `CONFIG_GPIO_SPRD=y`
  and `CONFIG_SPI_SPRD=y`, and builds `pinctrl-sprd-ums9230.o`, `gpio-sprd.o`
  and `spi-sprd.o`; without these the SPI3 bus and AP GPIO IRQ/reset pins
  could not exist.
- **GPIO shim.** The driver still uses legacy `gpio_request()`/`gpio_to_irq()`.
  The compatibility shim resolves the DT GPIO phandle with
  `gpio_device_find_by_fwnode()`, adds `gpio_device_get_base()` (the AP GPIO
  driver uses a dynamic base) and returns `-EPROBE_DEFER` if the controller is
  not registered yet.  If probe fails at GPIO/IRQ, check
  `/sys/kernel/debug/gpio` and the AP GPIO chip base before changing anything
  else.

### Charger driver port (build-verified 2026-12-15)

- **Part and wiring.** Live DT: SGM41512 at I2C2 `0x6b`, IRQ AP GPIO 133,
  compatible `oplus,sgm41512`; the running Android driver is
  `sgm41512-charger`.  The vendor `oplus_chg` stack is 2.6 MB of 5.15 GKI
  code and cannot be ported as-is; the standalone `sgm41512_chg.c` also
  depends on vendor extcon/PHY/syscon plumbing.
- **Minimal driver.** `overlay/drivers/power/supply/sgm41512.c` programs the
  chip directly and registers one `power_supply`.  It disables the watchdog
  and OTG boost, enables termination, and uses conservative first-test
  limits: 500 mA input, 1 A charge, 120 mA termination, 4.2 V.  The board
  DTS adds `charger@6b` under `&i2c2` with the AP GPIO 133 interrupt.
- **Build evidence.** CI runs `49530559484` and the controller-enabled
  `49534631215` (`54b2a30`) compiled `sgm41512.o`, passed the
  `CONFIG_CHARGER_SGM41512=y` gate and produced the Image + DTB.  The latter
  `.config` has `CONFIG_PINCTRL=y`, `CONFIG_PINCTRL_SPRD_UMS9230=y`,
  `CONFIG_GPIO_SPRD=y`, `CONFIG_I2C_SPRD=y` and `CONFIG_SPI_SPRD=y`, and its
  log builds `pinctrl-sprd-ums9230.o`, `gpio-sprd.o` and `i2c-sprd.o`; without
  them I2C2 and the AP GPIO 133 IRQ could not exist.  The power_supply name is
  `sgm41512-charger`; it exposes configured charge values, not battery
  voltage/current (the SC2730 FGU provides those).  The local test package is
  `out/charger-test/kernel-test-charger-rmx3830.zip` (sha256 `aa0146ee…`,
  37,892,772 B).  No charger probe, register read or charge cycle has been
  observed on hardware.
- **Combined test.** `rmx3830/full-live-wip` @ `3a36f77`, CI `49537675654`
  green (8m1s), combines both drivers and nodes on the panel/audio/thermal
  line.  Local package `out/full-live-test/kernel-test-full-live-rmx3830.zip`
  (sha256 `8ff48fc3…`, 37,958,057 B).

### Vendor reverse engineering — Marlin3 Lite SDIO WCN/GNSS (updated 2026-12-16)

- **Topology correction (verified 2026-12-16).** The C51 is **Marlin3 Lite
  SDIO** (`unisoc,marlin3lite_sdio`), **not** the integrated Marlin/SIPC part:
  - The authoritative live C51 DT has a `sprd-marlin3` node with
    `compatible = "unisoc,marlin3lite_sdio"`, `sdhci-name = <&sdio1>`,
    `enable-gpios = <&ap_gpio 116 ...>`, `reset-gpios = <&ap_gpio 177 ...>`,
    `m2-wakeup-ap-gpios = <&ap_gpio 53 ...>`,
    `m2-to-ap-irq-gpios = <&ap_gpio 52 ...>`, supplies `avdd12` (`vddwcn`),
    `avdd33` (`vddwifipa`) and `dcxo18` (`vddsim2`), clocks
    `clk_32k`/`source`/`enable` (`aon_clk AUX2`, `ext_32k`,
    `aon_gate AUX2_EB`), and children `gnss`, `sprd-mtty`,
    `sprd-fm` and `wlan` with `compatible = "sprd,sc2355-sdio-wifi"`.
  - Live `sdio1` (`sdio@201b0000`) is `status = "okay"` with
    `sprd,name = "sdio_wifi"`, `sprd,sdio-adma`, and `no-sd; no-mmc;` (an
    SDIO-only host); `sdio3` (`sdio@201d0000`) is
    `sprd,name = "sdio_emmc"` (eMMC, not WCN).
  - The real Hulk dtbo entries are 15..19 (board id `0x410000`), which use
    `unisoc,marlin3lite_sdio`.  Overlay entry 0 is a UIS7863 6H10 board and
    is not evidence for the C51.  Earlier session-20/commit claims that the
    C51 is `unisoc,integrate_marlin` + SIPC (including the
    `0x87000000`/`sprd,ctrl-*` analysis in `31efaa7`, `a9279fb`, `8be332a`)
    are retracted.
  - Vendor `sprd_wcn.c` maps `unisoc,marlin3lite_sdio` to
    `g_marlin3lite_sdio_data` and dispatches `marlin_probe()`, not the
    integrated `wcn_probe()` path.  The corrected mainline DTS keeps both
    `sdio1` and the `sprd-marlin3` node disabled until the SDIO boot/upload
    transport exists and is reviewed.
- **Live blobs pulled read-only.** From the rooted C51: `/odm/firmware/wcnmodem.bin`
  is 947,120 B (`0xe73b0`, sha256
  `cd5d7a50568c1e74f7ccc5bf12f5cecdee811cedf7caef384d729f6a84de102a`) and
  `/odm/firmware/gnssmodem.bin` is 595,970 B (`0x91802`, sha256
  `83b1b72834ad1f609cb7c745af4182204a229297ffa429760e2daa7bc581dbac`); Hulk INI
  files are `/odm/firmware/wifi_board_config_hulk.ini` (7,154 B, sha256
  `9ad75c4154f7fc3547f37f3f12f4c4e8da0f2d91505df5ecdb4a11e9be2e8545`) and
  `/odm/firmware/bt_configure_rf_hulk.ini` (3,115 B, sha256
  `b2bfbcf4e3b193baf7794724a27042035b6d63a4dd26a796824d94f60c34c3b6`).
  `/vendor/lib/modules` has unstripped `unisoc_wcn_bsp.ko` (1,311,272 B),
  `sprd_wlan_combo.ko` (2,237,080 B), `sprdbt_tty.ko` (161,424 B),
  `sprd_fm.ko` (217,944 B) and `unisoc_gnss_{common_ctl_all,dbg,pmnotify_ctl}.ko`;
  local copies live in ignored `work/re/wcn/`.  The stock vendor_boot ramdisk
  contains an **empty** `/odm/firmware` directory (no WCN/GNSS firmware there),
  and its `/lib/modules/focaltech_touch-modules.ko` is 424,496 B (sha256
  `3ee340c6fa7a2f988f9efa06db37fc138d018f00781739c5a9ba35dbead6158f`).  The
  complete manifest with hashes is in `firmware/manifest.json`.
- **Raw Cortex-M images, not wrapped.** `scripts/re/cortexm_fw.py info` shows
  both firmware files begin with a Cortex-M vector table (little-endian, Thumb
  pointers) and no ELF/secure-image magic.  WCN link base `0x00100000` (initial
  SP `0x001a0aa0`, reset `0x00100318`, 58 external IRQ vectors); GNSS link base
  `0x00050000` (SP `0x000a3fc0`, reset `0x00053c2c`, 52 IRQs).  WCN contains
  `nvic_fault.c`/`cm4_region` strings and both use the vendor CM4 debug register
  definitions, consistent with a Cortex-M4.
- **Versions in the blobs.** WCN strings at file offsets `0xdfa4`/`0xdfcc`/`0xe004`:
  `Platform Version:MARLIN3_20A_W25.02.3`, `Project Version:sc2355_marlin3_lite`,
  `01-08-2025 10:23:48`.  GNSS strings: `GNSS_20BL_` at `0x3b68` and
  `W24.46.1` at `0x3b7c`.
- **Load path.** Vendor `wcn_boot.c` requests `wcnmodem.bin` and
  `gnssmodem.bin` through `request_firmware()`; when the image does not carry
  `SEC_IMAGE_MAGIC`/`WCNM` wrappers, it writes the raw file bytes to the WCN
  system address (`CP_START_ADDR` `0x40500000` from `marlin3_base_glb.h`, max
  size `0xe7400`; `M3L_GNSS_CP_START_ADDR` `0x40A50000` from
  `umw2652_glb.h`).  The live C51 has no `/dev/block/by-name/wcnmodem` symlink,
  so the `/odm/firmware` firmware-class path is relevant.  `M3L_GNSS_FIRMWARE_MAX_SIZE`
  is `0x2b000` while the live raw GNSS file is `0x91802`; the raw path does not
  enforce that max (Q32).
- **Live DT memory windows.** The live `sprd-marlin3` dump child describes
  `sprd,btwf-ram = <0x100000 0xe7400 0x40400000>` (the last tuple cell is a
  type tag), matching system `CP_START_ADDR` `0x40500000..0x405e7400`; the
  GNSS dump child gives `gnss-iram = <0x40a50000 0x2b000>`,
  `gnss-dram = <0x40a80000 0x30000>` and `gnss-te-mem =
  <0x40e40000 0x30000>`.  These are WCN/GNSS system addresses used by the
  SDIO transport/register protocol, not a CPU-visible upload window.  The
  live node also reserves an 8 MiB `wcn-mem@87000000` `memory-region`; it is
  not the SDIO data path.
- **SDIO transport (verified in vendor source 2026-12-16).**
  - `sdiohal_main.c` registers the SDIO function driver with literal
    `{SDIO_DEVICE(0, 0)}`, i.e. vendor/device `0x0000:0x0000`, not a wildcard
    in mainline's `sdio_match_one()`.  The real SDIO vendor/device IDs
    reported by the stock phone are still unread (open question Q35); a new
    mainline driver must either use the measured IDs or explicitly bind with
    `SDIO_ANY_ID` only on the `sdio1` controller after review.
  - Vendor `sdiohal_dt_write_small_buf(0x40500000, ...)` writes the raw WCN
    image: `sdiohal_dt_set_addr()` writes the 32-bit system address little
    endian to function 0 FBR bytes `0x15c`, `0x15d`, `0x15e`, `0x15f`; the
    payload is then streamed to function 1 address `0x0f` with
    `sdio_memcpy_toio()` using a `SDIOHAL_BLK_SIZE = 840` block size.
  - `marlin_dt_write_firmware()` calls `sdiohal_dt_write_small_buf()` for
    `unisoc_wcn_sdio`; `alloc_write_buffer()` allocates 64 KiB scratch,
    falling back to 32 KiB.
  - `marlin_start_run()` reads 4 bytes at `0x40088288`, clears bit 0, writes
    it back, and re-reads it; GNSS uses `0x40bc8280` similarly.  Ready check
    `check_cp_ready()` reads the full `struct wcn_sync_info_t` at
    `0x405e73b0` up to 201 times (`i <= 200`) with 3–5 ms sleeps and checks
    `init_status == SYNC_ALL_FINISHED` (`0xf0f0f0ff`).
- **Firmware CALI/ready handshake (verified 2026-12-16; closes old Q-D).**
  Vendor `pre_btwifi_download_sdio()` runs `btwifi_download_firmware()` →
  `marlin_start_run()` → `marlin_write_cali_data()` → `check_cp_ready()`.
  `marlin_write_cali_data()` polls `get_sync_addr()` (`0x405e73b0`) up to 66
  times for `SYNC_CALI_WAITING` (`0xf0f0f0f1`), writes the 2-byte
  `tsx_dac_data` at the `struct wcn_sync_info_t` field offset (0x18; default
  `0xffff` from `marlin_tsx_cali_data_get()`), writes
  `SYNC_CALI_WRITE_DONE` (`0xf0f0f0f2`) to `0x405e73b0`, and only then can
  `check_cp_ready()` observe `0xf0f0f0ff`.
  The WCN blob confirms the firmware side at `0x00103db2` (entered by the
  `b.w 0x103db2` at `0x0010122a`): it writes `0xf0f0f0f0` then `0xf0f0f0f1`
  to CPU address `0x001e73b0` (system `0x405e73b0`), loops up to 0x96 times
  polling for `0xf0f0f0f2`, calls `0x00108d4c` after the host acknowledges,
  then writes `0xf0f0f0ff`.  Literal pool slots at file offsets `0x3dfc`,
  `0xe5c8`, `0xe5cc` hold `0x001e73b0`; `0x3e00` holds `0xf0f0f0f1`.
  Therefore a minimal transport that only uploads, clears reset, and polls
  `check_cp_ready()` will time out; it must implement this cali wait/ack.
- **Post-CALI firmware details (verified 2026-12-17; closes Q39/Q40).**
  The function at `0x00102eea` is a microsecond delay: it rejects values
  with `(time_in_us >> 10) != 0` (the literal string is in the image next to
  `os_api.c`) and waits for `26 * us` ticks from the `0x00102524(3)` timer.
  The CALI loop at `0x00103dc6..0x00103de2` writes `0xf0f0f0f1`, calls
  `0x00102eea(1000)` (1 ms) per iteration for at most `0x96` = 150 tries
  (~150 ms), then falls through to `0x00108d4c`.  The host's 66 polls at
  3–5 ms (~200–330 ms) therefore cover the firmware window.  `0x00108d4c`
  is the firmware's post-CALI platform/service initialization sequence
  (22 calls, including `marlin_fm_ctrl.c` init `0x001e2902`, clock/timer
  setup `0x0010b484`, and service init calls) run before it writes
  `0xf0f0f0ff`; it is not a host-visible register operation.
- **Function-0 AON PUB_INT_EN0 (verified 2026-12-17).** Vendor
  `sdio_pub_int_btwf_en0()` / `sdio_pub_int_gnss_en0()` are function-0 CMD52
  read-modify-writes of byte AON register `0x1c0` through
  `sdiohal_aon_readb()/writeb()` (`sdio_readb/writeb` on function 0).  Bits:
  0 `mem_save_bin`, 1 `wakeup_ack`, 2 `req_slp`, 3 `wifi_open`, 4 `bt_open`,
  5 `wifi_close`, 6 `bt_close`, 7 `gnss_cali_done`.  For the M3L
  (`unisoc_wcn_slp=true`) path vendor sets `0x7d` (`btwf_en0`) before WCN
  reset release and `0x80` (`gnss_en0`) before GNSS reset release.  The
  mainline driver mirrors both behind the default-off `pub_int_en0` gate
  and reads `0x1c0` in `sdio_readback`; no slave IRQ handler is implemented.
- **Power-on sequence (verified in `chip_power_on()`/`marlin_set_power()`).**
  Vendor `chip_power_on()` order: `marlin_avdd18_dcxo_enable(true)` (1.8 V
  `vddsim2`/`dcxo18`), `marlin_clk_enable(true)`, digital power
  (`vddwcn`/`dvdd12`), `marlin_chip_en()` pulse low 1 ms then high 1 ms,
  sleep 4–5 ms, release active-low reset high, `marlin_analog_power_enable()`
  (avdd12 1.2 V; includes a 4–5 ms delay), bound-PMIC `xtl` write, 50–60 µs,
  `wifipa_enable(1)` (avdd33 3.3 V; itself sleeps 4–5 ms first), bound-PMIC
  `wifipa` write, then rescan `sdio1` with timeout `CARD_DETECT_WAIT_MS =
  3000` ms.  The vendor first-boot `marlin_power_wq` (after 500 ms) calls
  `marlin_set_power(WCN_AUTO, true)`: first auto-download GNSS (for
  calibration backup), then BTWF, then power off; normal subsystem on-demand
  paths download BTWF (and GNSS for the GNSS/AUTO+N79 case).  The mainline
  driver models the regulator/clock/GPIO sequence behind default-off
  `auto_power`; its stage-2 SDIO transport performs upload, reset, CALI and
  ready polling when explicitly enabled, and mirrors `PUB_INT_EN0` behind
  the default-off `pub_int_en0` gate.  It still lacks the vendor PMIC
  bound-register writes and SDIO rescan.  Open items: exact PMIC bound
  writes needed on Hulk, real stock SDIO IDs, `mem_pd_save_bin`, GNSS
  calibration writeback/power-domain close, and GNSS upload mapping (Q32).
- **License / RE boundary.** The vendor kernel-side WCN source is
  `SPDX-License-Identifier: GPL-2.0-only`; the Cortex-M firmware blobs remain
  proprietary and are not redistributed.  The first clean-room 7.1 source is
  `overlay/drivers/misc/unisoc_wcn/unisoc_wcn_boot.c`, also GPL-2.0-only; it
  validates the raw vector images and implements the guarded stage-2 SDIO
  boot transport, GNSS readback/upload/start gates and the `pub_int_en0`
  AON pre-start mask write.
- **Firmware layout / Q32 (updated 2026-12-16, session 25).** WCN is
  `0xe73b0` B with the last nonzero byte at `0xe6c33`; its largest all-zero
  runs are `0xf000..0x1d000`, `0x84000..0x9e000` and `0xcc000..0xdc000`.
  GNSS is `0x91802` B; byte-level scan gives exactly three nonzero runs
  (gaps < 0x40 merged): `0x00000..0x2a5a4` (159,849 nonzero bytes),
  `0x53fc0..0x54443` (0x483 bytes of Thumb code starting
  `2d e9 f0 41 80 46 ...`; its start equals initial SP `0xa3fc0` minus link
  base `0x50000`), and `0x88000..0x91802` (38,914 bytes of printable ASCII
  `@id:` log/format strings).  All other bytes are zero, including
  `0x2a5a4..0x53fc0`, `0x54443..0x88000`.
  The live DT dump windows line up with a linear upload from system
  `0x40a50000`: file offsets `0x00000..0x2b000` land in `gnss-iram`
  `0x40a50000..0x40a7b000`; `0x40a50000 + 0x30000 == 0x40a80000`, so file
  offsets `0x30000..0x60000` land in `gnss-dram` `0x40a80000..0x40ab0000`
  with only the zero `0x5000` gap between the two windows.  The separate
  `gnss-te-mem` dump window is `0x40e40000` (size `0x30000`) and is not on
  the linear path.  `gnss_xrefs.json` has 166 LDR-literal string refs to 76
  unique addresses; every one of those addresses falls inside the two
  linear-dump windows above.  The `0x88000..0x91802` `@id:` tail has no
  direct LDR-literal string reference in that scan (it is a log-format
  dictionary, not Thumb code).  Vendor
  `gnss_download_firmware()` writes the whole `firmware->size` linearly from
  `0x40a50000` without enforcing `M3L_GNSS_FIRMWARE_MAX_SIZE = 0x2b000`.
  **Hardware-unverified:** whether writes through the zero gap and the
  `0x40ab0000+` tail are accepted/needed (Q32).  The driver now has
  default-off `gnss_upload`/`gnss_start` gates mirroring the vendor full
  linear upload and reset/bootstatus diagnostic; `gnss_readback` remains the
  pre-upload window check.
  **Firmware-side confirmation (2026-12-17):** GNSS function `0x0005f6ee`
  loads CPU literal `0x000abf4c` (file offset `0xfae8`) and checks
  `*(u32 *)0x000abf4c == 0x01314520` (literal at file offset `0xfaf0`),
  treating `0x01314520` as the CALI-done flag.  With CPU link base
  `0x00050000` mapped to system `0x40a50000` (delta `0x40a00000`),
  `0xabf4c + 0x40a00000 == 0x40aabf4c`, exactly vendor
  `M3L_GNSS_CALI_ADDRESS` (file offset `0x5bf4c`, inside `gnss-dram`).
  Bootstatus `0x40aabf6c` corresponds to file offset `0x5bf6c` (`CALI +
  0x20`); the bootstatus magic `0x12345678` appears as a literal at CPU
  `0x54670`.  This confirms the DRAM window mapping in the blob itself;
  hardware still must confirm the zero-gap and tail writes (Q32).
- **Function map (2026-12-16).** `scripts/re/cortexm_fw.py functions`
  discovers vector handlers plus Thumb BL/BLX targets.  WCN: 3554 entries,
  13,310 calls and 355 string refs; GNSS: 630 entries, 3290 calls and 166
  string refs.  Source-file string clusters give approximate code ranges,
  e.g. WCN `sdiom_cp.c` around `0x1072d2..0x107f64`, `scheduler.c` around
  `0x172b06..0x1730ba`; GNSS `BBController.c` around `0x59804..0x5bc54`.
  These ranges are entry-to-next-entry estimates, not exact function sizes.
- **Source-file map (2026-12-16).** `cortexm_fw.py files --suffix .c
  --suffix .h` groups the embedded source-file strings by code range.  WCN:
  11 files, `sdiom_cp.c` `0x107150..0x107fc4` (21 refs), `scheduler.c`
  `0x172be0..0x17386a` (18), `vdev_txrx.c` `0x135620..0x136f7c` (10),
  `marlin_fm_ctrl.c` `0x1e256a..0x1e2956` (10), plus `receive.c`,
  `qmu_tx.c`, `cmd_tx.c`, `wifi_scan.c`, `mcc.c`, `wifi_pm_arbitrary.c` and
  `machw_rx_dscr_if.h`.  GNSS: 14 files, `BBController.c`
  `0x59232..0x5c306` (29 refs), `AEController.c` `0x5705c..0x591a2` (28),
  `AEScheduler.c` `0x635d4..0x643a2` (12), `TEController.c`
  `0x6efc2..0x717be` (11), plus `BBIntService.c`, `Anti_Interference.c`,
  `TEMonitor.c`, `A2TController.c`, `MeasExtractor.c`, `TEAcqCtrl.c`,
  `SWTrackingLoop.c`, `Profile2D.c`, `ViterbiController.c` and
  `BBMacros.h`.
- **Reset path (2026-12-16).** GNSS reset `0x53c2c` branches to `0x50120`;
  `0x50120` loads SP `0xa3fc0`, calls `0x50a98`, then `0x50128` branches
  through the literal `0x76515`, so GNSS main is `0x76514`.  WCN reset
  `0x100318` branches to `0x100128`, which calls `0x100130` and `0x1002a2`
  in the early runtime/init path.
- **Initial string/xref map.** `python3 scripts/re/cortexm_fw.py xrefs ...`
  recovered 136 unique printable strings / 355 candidate LDR-literal refs in
  `wcnmodem.bin`, including `sdiom_cp.c`, `scheduler.c`, `vdev_txrx.c`,
  `wifi_scan.c`, `marlin_fm_ctrl.c`, `qmu_tx.c`, `cmd_tx.c`, `receive.c`,
  `mcc.c`; and 36 / 166 in `gnssmodem.bin`, including `BBController.c`,
  `AEController.c`, `AEScheduler.c`, `TEController.c`, `MeasExtractor.c`,
  `SWTrackingLoop.c`, `ViterbiController.c`.  The scanner is a candidate map
  (literal pools in data can create false positives); source filenames with
  clustered refs in code are reliable anchors.
- **Kernel source is available.** The matching WCN kernel modules source is in
  `vendor-dt-modules-5.15/bsp/modules/kernel5.15/wcn/` (256 files, including
  `wlan/wlan_combo`, `bluetooth/driver/tty-515`, `fm/driver`, `gnss/unisoc_gnss`
  and `bsp/unisoc_wcn_bsp`); the closed portions are the Cortex-M firmware and
  board configuration.  The pinned fork's `drivers/net/wireless/unisoc` is the
  unrelated integrated-SIPC WCN path, not the C51 Marlin3 Lite SDIO stack.
### Modem, SIPC and Trusty (stock DT topology, verified 2026-12-17)

- `sipc-virt` (`compatible = "unisoc,sipc-virt-bus"`) has `core@5`
  (`sprd,sipc`, label `sipc-lte`, `mboxes = <&mailbox 2 0>`, shared memory at
  `0x8e000000`) and `core@6` (`sprd,sipc`, label `sipc-pmsys`,
  `mboxes = <&mailbox 1 0>, <&mailbox 6 1>`, with a multi-entry
  `sprd,smem-info` including `0x88000000`).
- `modem@0` and `modem@1` are `unisoc,modem` nodes with PMU syscon bits named
  `shutdown`, `deepsleep`, `corereset`, `sysreset`, `getstatus` (and
  `dspreset` on `modem@1`).
- `mailbox@641c0000` is `unisoc,mailbox` with `inbox`, `outbox` and `common`
  register windows and GIC SPIs 82/83/84 named `inbox`, `outbox`,
  `oob-outbox`.
- `trusty` is `sprd,trusty-smc-v1` with `irq`, `virtio`, `log`, `sprd-tshm`
  and `tui` children. Reserved `sipc-mem@8e000000` is 9 MiB.
- No `sipa` node was found in this board DT; SIPA on the C51 is unverified.

### GPU (vendor Mali-Natt)

- **Live Hulk node.** `gpu@23100000`, compatible `sprd,mali-natt`,
  `reg = <0 0x23100000 0 0x100000>`, `gpu-supply = <&vddgpu>`, three
  interrupts all `<GIC_SPI 60 IRQ_TYPE_LEVEL_HIGH>` named `JOB`, `MMU`,
  `GPU`, `system-coherency = <31>`, `#cooling-cells = <2>`.
- **Resolved GPU DT resources (verified 2026-12-17).** `gpu-supply` is the
  SC2730 `DCDC_GPU` regulator (`vddgpu`); `topdvfs-controller` is
  `topdvfsctrl@64014000`; the GPU APB and DVFS APB syscons are
  `syscon@23000000` and `syscon@23014000`; the PMU syscon is
  `syscon@64020000`; the `gpu_bin` cell is `efuse@65014c00/gpu-bin@1b`. The
  stock node's clocks reference `aonapb-gate`, `gpu-clk` and `pll1`.
- **Live OPP table.** `384000 700000`, `512000 750000`, `614400 750000`,
  `768000 800000`, `850000 800000` (kHz/uV), matching the vendor
  `gpu-natt.dtsi` platform data.
- **Vendor driver identity.** `vendor-dt-modules-5.15/bsp/modules/kernel5.15/gpu/natt`
  is ARM Mali Kbase; `mali_kbase_core_linux.c` maps `GPU_ID_PRODUCT_TNAX` to
  the string `Mali-G57`.  This is a driver table, not a read of the C51's
  `GPU_ID` register; the actual product ID is still unverified (Q33).
- **Pinned fork GPU support.** `fork-base-src` @ `4a5b97b8` already carries a
  disabled `gpu@23100000` node in `ums9230.dtsi:756-771` with compatible
  `"sprd,ums9230-mali", "arm,mali-valhall-jm"`, `gpu_clk` core/mem/sys clocks,
  `power-domains = <&pmu UMS9230_POWER_DOMAIN_GPU_TOP>`, and the GPU core reset.
  `arm,mali-bifrost.yaml` lists `sprd,ums9230-mali`, and
  `drivers/gpu/drm/panfrost/panfrost_drv.c` matches both `arm,mali-valhall-jm`
  and `sprd,ums9230-mali` (`default_pm_rt_data`).  The SoC power-domain data
  is in `drivers/pmdomain/sprd/ums9230-pm-domains.h` (`SPRD_PM_DOMAINS`).
- **Overlay status (updated 2026-12-18).** `overlay/arch/arm64/configs/ums9230-hulk.fragment`
  now sets `CONFIG_DRM_PANFROST=y`, `CONFIG_SPRD_PM_DOMAINS=y`,
  `CONFIG_PM_DEVFREQ=y` and `CONFIG_PM_OPP=y`; the Hulk board DTS enables
  `&gpu` with `mali-supply = <&vddgpu>;` and no invented OPP table.  This is
  build-config/DTS work only; GPU probe, runtime product ID and OPP/coherency
  behavior remain unverified (Q33/Q44).
- **Same-SoC upstream reference.** The public `ums9230-mainline/linux` fork
  (branch `ums9230`) uses the same GPU node; its Reeder S19 Max Pro S board
  enables it with `mali-supply = <&vddgpu>; status = "okay";`.  The binding
  addition is commit `3c5123b3d38745495414621f9a60ad5d24933a42`, and the FOSDEM
  2026 Jolla C2 talk documents mainline UMS9230/T606 support.  These are
  references, not C51 hardware verification; see `docs/RESEARCH-GPU.md`.
- **Stock vs mainline properties.** Stock uses `gpu-supply`, vendor DVFS
  syscons, `system-coherency = <31>`, `gpu_bin` eFuse bits and an
  `operating-points` table; mainline Panfrost expects `mali-supply`, clocks,
  power domains and reset.  Panfrost devfreq also reads an optional
  `nvmem-cells`/`speed-bin` (stock uses `gpu_bin` eFuse `0x1b`, bits 3..5), but
  the fork's efuse cell/provider mapping still needs checking.  The Hulk DTS
  notes the fork describes T606 while the C51 is T612 (`UMS9230H`); GPU/CPU OPP
  and rail differences remain open.

### Camera / ISP

- **Live sensor slots.** Main `sensor-main@20` on i2c0 (`0x200d0000`):
  reset AP GPIO 44, `dvdd-gpios` 77, `sprd,phyid = 2`, supplies
  `vddcamio`/`vddcama0`/`vddcamd0`/`vddcammot`.  Sub `sensor-sub@20` on i2c1
  (`0x200e0000`): reset 41, `phyid = 0`.  Main2 `sensor-main2@43` on i2c1:
  reset 45, `phyid = 4`, `vddldo1` at 2.8 V.  Sub2 `sensor-sub2@6e` on i2c4
  (`0x20220000`): reset 114, motor 112, `avdd-gpios` 130, `phyid = 3`.
- **Same slots in the Hulk overlay.** `ums9230-hulk-overlay.dts` places main
  on i2c0/CSI0, sub and main2 on i2c1/CSI1, and sub2 on i2c4/CSI2, using the
  generic `sprd,sensor-main`, `sprd,sensor-sub`, `sprd,sensor-main2` and
  `sprd,sensor-sub2` compatibles.  It does not name the sensor models.
- **Camera pipeline.** Live DT has `isp@3a000000` (`sprd,isp`, two IRQs,
  0x100000 register window), `dcam@3e000000` (`sprd,qogirl6-cam`, three
  DCAM channels), `cpp@38000000`, the `mm_domain` power domain, CSI PHY
  nodes 0/1/2 and IOMMUs.  The vendor generic stack source is in
  `vendor-dt-modules-5.15/bsp/modules/common/camera` (CAM sys, DCAM/ISP
  core, CPP, flash, sensor core).  The pinned fork has many generic I2C
  sensor drivers but no Unisoc DCAM/ISP/CPP platform driver.
- **Flash.** Live PWM flash node is `sprd,flash-pwm-sgm3785` with
  `flash-en-gpios = <&ap_gpio 139 0>`; the Hulk overlay confirms the SGM3785
  flash IC on PWM channel 0.
- **Unresolved sensor identity (Q34).** I2C addresses alone (0x20/0x20/0x43/0x6e)
  are shared by many sensors; without the vendor sensor modules or camera HAL
  configuration the actual models cannot be verified.

### Jolla C2 / Reeder S19MPS reference deltas (verified 2026-12-19)

Source: `fork-base-src` @ `4a5b97b8`
`arch/arm64/boot/dts/sprd/ums9230-reeder-s19mps.dts` and the fork drivers.

- **Panel:** Reeder uses `panel@0 { compatible =
  "chipone,icnl9916-720x1600-panel"; reset-gpios = <&ap_gpio 50
  GPIO_ACTIVE_LOW>; backlight = <&backlight>; }` on `&dsi`.  The fork driver
  `panel-chipone-icnl9916-720x1600.c` is a **different panel variant** from
  the C51's stock `lcd_icnl9916c_inx_mipi_hd`: Jolla mode is clock 96 MHz,
  hdisplay 720, hsync_start +70, hsync_end +4, htotal +80, vdisplay 1600,
  vsync_start +180, vsync_end +4, vtotal +32, and its DCS init starts with
  `C1 00 20 20 b4 04 30 30 04 40 06 22 70 33 31 07 11 84 4c 00 93 13 63 00
  ...`; the C51 vendor dtsi
  `vendor-kernel-5.15/arch/arm64/boot/dts/sprd/lcd/lcd_icnl9916c_inx_mipi_hd.dtsi`
  has clock-frequency 168000000, hfp 72, hbp 176, vfp 1020, vbp 248
  (timing0; timing1 vfp 84), and C1 `00 f8 20 54 04 ac 48 04 40 06 22 70 30
  30 07 11 84 4c 00 93 13 63 00 ...`.  The fork driver calls
  `devm_reset_control_get_shared()` (requires `resets`) and
  `drm_panel_of_backlight()` (backlight mandatory), while the Reeder DT
  supplies only `reset-gpios`; the C51 panel dtsi has no reset GPIO
  (panel power/sequence via `sprd,power-i2c-bus = <4>`, addr `0x3e`).
- **Touch:** Reeder has `touchscreen@48` on `i2c3` with `compatible =
  "chipone,icnl9916"`, `interrupts-extended = <&ap_gpio 144 ...>`,
  `touchscreen-reset-gpios = <&ap_gpio 145 ...>`.  The C51 stock touch node
  is on SPI3 (GPIO 144 IRQ / 146 reset) and lists
  `chipone-tddi-modules` alongside `focaltech,fts-modules`; the mainline
  ChipOne driver (`drivers/input/touchscreen/chipone_icnl9916.c`) is I2C.
- **FGU:** Reeder sets `sprd,calib-resistance-micro-ohms = <4850>` and
  `power-supplies = <&bq25601_charger>`.  The mainline FGU driver
  (`drivers/power/supply/sc27xx_fuel_gauge.c`) requires
  `sprd,calib-resistance-micro-ohms` (probe error "failed to get fgu
  calibration resistance" if absent) and queries the charger via the
  power-supply core `power-supplies` list (`power_supply_core.c`
  `__power_supply_populate_supplied_from`).  For the C51 the stock merged
  DTB (`work/board-hulk.dtb` / `work/board-hulk.dts`) has
  `sprd,calib-resistance-micro-ohms = <0x1388>` (5000 uOhm),
  `sprd,comp-resistance-mohm = <4>`, `fgu-capacity-track`,
  `sprd,relax-counter-threshold = <0x244>`,
  `sprd,relax-current-threshold = <0x1e>`,
  `sprd,capacity-boot-calibration`, `sprd,capacity-sleep-calibration`,
  `sprd,capacity-charge-cycle`, `sprd,basp`.
- **SD card:** Reeder enables `&sdio0` with `vmmc-supply = <&vddsdcore>`,
  `vqmmc-supply = <&vddsdio>`, `cd-gpios = <&eic_async 35
  GPIO_ACTIVE_HIGH>`, bus-width 4, SDR104/SDR50 and PHY delays.  The stock
  C51 base DTB has `sdio0` enabled with the same supplies, `bus-width = 4`,
  `no-sdio`, `no-mmc`, `sd-uhs-sdr104`, `sd-uhs-sdr50`, PHY delays
  `sdr104 = <0x7f 0x73 0x72 0x72>`, `sdr50 = <0x6e 0x7f 0x01 0x01>`,
  `highspeed/legacy = <0x7f 0x1a 0x9a 0x9a>` and the vendor
  `sd-detect-pol-syscon = <0x10 0x444 0x04>`; stock Hulk overlay
  `fragment@10` (`work/hulk.dts`) adds `cd-gpios = <&eic_sync>, <0x23 0x00>`
  (eic_sync GPIO 35, active high).  Mainline `drivers/mmc/host/sdhci-sprd.c`
  sets `SDHCI_QUIRK_BROKEN_CARD_DETECTION` and does not implement the vendor
  syscon detect, but supports the `sprd,phy-delay-*` properties.
- **Audio/modem/cpufreq/vddkpled:** Reeder's `&sound` adds
  `pin-switches = "Speaker"` and `aux-devs = <&modem_dai>, <&speaker_amp>`
  plus a `voice-dai-link`, and enables `&modem`; C51 has no speaker amp in
  the stock DT.  Reeder's `&cpufreq { sprd,soc-version = <0x36303654>; }`
  is T606 and must not be copied to the T612 C51; the C51 value remains
  unverified.  Reeder's `&vddkpled { regulator-always-on; }` is not present
  in the stock C51 DTB.

## Toolchain reality in this workspace

`git`, `clang`, `make`, `gcc`, `dtc`, `fdtoverlay`, `unpack_bootimg`, `magiskboot`, `avbtool`
exist in Termux, but there is **no aarch64 cross toolchain** (`aarch64-linux-gnu-gcc` missing)
and building a 7.1 arm64 kernel inside Termux on-device is not practical. Builds belong on a
Linux x86_64 machine with Android's prebuilt clang (`aosp-clang`/`kernel-build-tools`).

