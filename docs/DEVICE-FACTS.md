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
memory@80000000 { reg = <0x0 0x80000000 0x2 0x0>; };
```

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

## Toolchain reality in this workspace

`git`, `clang`, `make`, `gcc`, `dtc`, `fdtoverlay`, `unpack_bootimg`, `magiskboot`, `avbtool`
exist in Termux, but there is **no aarch64 cross toolchain** (`aarch64-linux-gnu-gcc` missing)
and building a 7.1 arm64 kernel inside Termux on-device is not practical. Builds belong on a
Linux x86_64 machine with Android's prebuilt clang (`aosp-clang`/`kernel-build-tools`).

