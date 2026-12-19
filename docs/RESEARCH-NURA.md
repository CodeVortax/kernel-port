# Nura / Jolla C2 UMS9230 references (checked 2026-12-18)

Sources:

- Linux fork: <https://codeberg.org/ums9230-mainline/linux>
  - branch `ums9230` @ `4a5b97b821b846f9a25a99a4fdcb3040fd910965` (our pinned fork)
  - tag `v7.2-rc6-ums9230-0` @ `355b158d4462ab9c4a1b5b2f4718536185cfdd64`
  - branch `ums9230-opencp` @ `fa65b6f6c5393c59838cc16a0909a30d76c02a97`
- Jolla C2 wiki: <https://wiki.nura.eco/wiki/Jolla_C2_(jolla-c2)>
- pmaports kernel package/config:
  <https://gitlab.nura.eco/nura/pmaports/-/tree/main/device/testing/linux-postmarketos-unisoc-ums9230>
- pmaports device package:
  <https://gitlab.nura.eco/nura/pmaports/-/tree/main/device/testing/device-jolla-c2>
- U-Boot fork: <https://codeberg.org/ums9230-mainline/u-boot>

## Linux fork

- The default branch tip is the same commit we pin (`4a5b97b8`, 7.1.0-rc1 +
  WIP Reeder S19 Max Pro S DT).  Nura's `linux-postmarketos-unisoc-ums9230`
  package instead uses tag `v7.2-rc6-ums9230-0` (base 7.2-rc6, August 2026)
  and its `ums9230` branch has an additional `ums9230-opencp` WIP branch.
- The UMS9230 driver set is the same as our pin: display (DPU/DSI), Panfrost
  GPU node, SC2730 PMIC/regulator/charger/FGU/RTC/Type-C, SDHCI/eMMC, MUSB +
  USB2 PHY, audio, touch, camera/ISP, modem remoteproc/SIPC, sensor hub,
  watchdog, IOMMU, etc.  The 7.2 tag is mostly a rebase; no new UMS9230 driver
  directory appears versus our pin (one extra binding file,
  `sprd,sc2730-regulator.yaml`, plus updated driver content).
- `ums9230-reeder-s19mps.dts` is the reference board for the Reeder S19 Max
  Pro S / Jolla C2.  Differences from the C51 (`ums9230-hulk`):
  - T606 vs C51 T612 (`UMS9230H`); Reeder sets
    `sprd,soc-version = <0x36303654>` for T606, which must not be copied to
    the C51.
  - UFS (`&ufs`) vs C51 eMMC on `sdio3`.
  - Integrated `sprd,ums9230-wcn` (SIPC `btwf`/`gnss` children, firmware
    `sprd/wcnmodem.bin`, `drivers/remoteproc/sprd_wcn.c`) vs C51 external
    Marlin3 Lite on `sdio1` (`unisoc,marlin3lite_sdio`, `unisoc_wcn_boot`).
  - Chipone ICNL9916 panel/touch vs C51 FT8057P-S (Q1 unit) or
    ICNL9916C-INX (tester unit, `lcd_id=ID41`) panel; see the 2026-12-19
    audit below for the variant and bus differences.
  - BQ25601 charger vs C51 SGM41512.
  - 720x1600, 8 GB RAM, buffer at `0x9e000000` vs C51 4 GB and
    `lcd_base = 0x9caa8000`.

## Kernel config

Nura's `config-postmarketos-unisoc-ums9230.aarch64` is a 7.2.0-rc6
postmarketOS config built with clang/lld and modules.  Our CI only builds
`Image` + DTB (no modules), so anything adopted must be `=y`.

Relevant differences from our generated `.config`:

| Option | Our C51 config | Nura config |
|---|---|---|
| `CONFIG_DRM_PANFROST` | not set | `=m` |
| `CONFIG_SPRD_PM_DOMAINS` | not set | `=y` |
| `CONFIG_PM_DEVFREQ` | not set | `=y` |
| `CONFIG_PM_OPP` | not set | `=y` |
| `CONFIG_DRM_SPRD` | `=y` | `=y` |
| `CONFIG_MMC_SDHCI_SPRD` | `=y` | `=y` |
| `CONFIG_USB_MUSB_SPRD` | `=y` | `=y` |
| `CONFIG_TYPEC_SC27XX_PD` | `=y` | `=y` |
| `CONFIG_ARM_SPRD_CPUFREQ_V2` | `=y` | `=y` |
| `CONFIG_SND_SOC_SPRD_UMS9230` | `=y` | `=m` |
| `CONFIG_SPRD_WATCHDOG` | not set | `=y` |
| `CONFIG_SPRD_MODEM_REMOTEPROC` | not set | `=m` |
| `CONFIG_VIDEO_SPRD_CAMSYS` / `ISP` | not set | `=m` |
| `CONFIG_WLAN_VENDOR_UNISOC` / `BT_SPRDSIPC` / `GNSS_SPRD` | not set | `=y/m` |

The GPU pieces are the most directly reusable for the C51:

- `ums9230.dtsi` already has `gpu@23100000` with
  `compatible = "sprd,ums9230-mali", "arm,mali-valhall-jm"`, GPU clocks,
  `GPU_TOP` power domain, reset, and the `gpu_bin` eFuse cell.
- Reeder's board DT enables it with just:
  ```dts
  &gpu {
      mali-supply = <&vddgpu>;
      status = "okay";
  };
  ```
- No GPU OPP table is present in the SoC/board DT; the wiki reports 3D
  acceleration "Works" on the Jolla C2 (T606).  For the C51 T612 the OPP/rail
  and coherency data are still unresolved (Q44), and the fork GPU node is
  still disabled in our overlay.

Jolla C2 wiki feature status (for context, not C51 facts):

- Works: internal storage, SD card, battery, display, touchscreen, 3D
  acceleration, sensors (accelerometer, ambient light, proximity), haptics,
  camera flash, Bluetooth.
- Partial: audio, camera, Wi-Fi, modem (calls/SMS/data with a modified oFono),
  USB OTG.
- Broken: GPS.

## U-Boot chainload and modified SPL

- U-Boot fork supports UMS9230 (`TARGET_UMS9230` Kconfig even says
  "UMS9230 (T606/T612/T616)") with UMS9230 clocks, SDHCI-SPRD, UFS-SPRD,
  serial, SPI-ADI, MUSB gadget, simple framebuffer/video console, fastboot,
  and `bootflow`/extlinux.
- pmaports `u-boot-jolla-c2` builds `reeder-s19mps_defconfig` and packages
  `u-boot.bin`.  `device-jolla-c2` builds an Android boot image (header v4)
  with `u-boot.bin` as payload and a 4 KiB dummy initramfs, and flashes only
  `boot_a`.  The stock bootloader chainloads U-Boot; U-Boot then scans
  `mmc`/`scsi` (UFS) and boots the real kernel/initramfs from eMMC/SD via
  extlinux.
- The Reeder U-Boot env reads Bluetooth/Wi-Fi MAC files from the UFS
  production partition (`scsi 0#prodnv /btmac.txt, /wifimac.txt`).  A C51 port
  would need its own env/bootcmd and board DTS (enable `sdio3` eMMC, memory,
  UART, USB, framebuffer at `0x9caa8000`, etc.); the Reeder board is UFS,
  T606, and uses the `0x9e000000` Jolla C2 framebuffer.
- The Jolla C2 wiki notes that its Sailfish mainline installer flashes a
  modified `u-boot-spl-16k-ufs-sign.bin` to the `splloader` partitions to
  disable secure-boot restrictions so other processors (modem) can boot.  That
  is Reeder/Jolla-C2 signed firmware; **do not flash it on the C51**.

## Local Nura repo audit (`~/nura-realme-c51`, 2026-12-19)

Repo: [`CodeVortax/nura-realme-c51`](https://github.com/CodeVortax/nura-realme-c51)
@ `12bd5e7` (548 KB: docs, pmaports skeleton, tools).  Planning lives in
[`docs/TODO.md`](https://github.com/CodeVortax/nura-realme-c51/blob/main/docs/TODO.md)
and
[`docs/TIMELINE.md`](https://github.com/CodeVortax/nura-realme-c51/blob/main/docs/TIMELINE.md)
(phases P0–P6, 2026-12-19 → 2027-03-31 targets).  It predates this port and takes the opposite approach:
boot the **stock 5.15 vendor kernel** and load the vendor `.ko` files from
the stock `vendor_boot` ramdisk via a Nura `init_boot`; nothing has booted,
and it patches vbmeta (`flags=3`), which this project must not do.  Still
useful:

- **In-tree driver checklist.** `pmaports/.../modules-initfs` records the
  stock load order: `clk-sprd`, `ums9230-clk`, `spi-sprd-adi`,
  `sprd-pmic-spi`, `sc2730-regulator`, `gpio-sprd`, `gpio-eic-sprd`,
  `sdhci-sprd`, `mmc_hsq`, `mmc_swcq`, `sprd-bc1p2`, `sprd_usbpinmux`,
  `phy-sprd-commonphy`, `phy-sprd-qogirl6`, `musb_hdrc`, `musb_sprd`.
  Mainline equivalents exist for clock/ADI/PMIC/regulator/GPIO/SDHCI/
  MUSB/PHY; there is **no** mainline `sprd-bc1p2`, `sprd_usbpinmux`,
  `phy-sprd-commonphy` or `phy-sprd-qogirl6` (USB PHY is `phy-sprd-usb2`);
  `MMC_HSQ` is selected by `MMC_SDHCI_SPRD`; `mmc_swcq` is vendor-only.
- **Found gap:** `gpio-eic-sprd` is required by the new C51 sdio0
  `cd-gpios = <&eic_sync 35 ...>`; `CONFIG_GPIO_EIC_SPRD` was missing from
  `ums9230-hulk.fragment` and is now added.  (The PMIC EIC config
  `CONFIG_GPIO_PMIC_EIC_SPRD` was already there for the FGU.)
- **Boot facts corroborated:** header-v4 offsets (kernel `0x8000`, ramdisk
  `0x5400000`, tags `0x100`, DTB `0x1f00000`), `init_boot` 8 MB,
  vendor ramdisk ~36 MB, stock kernel `5.15.189-android13-8`, A/B BCAB
  block at `misc`+2048 (A prio 14/tries 1, B prio 15/tries 1/successful 1,
  booted B), bootloader unlocked/orange.  These are Nura's read-only
  observations, not re-verified here; our `docs/DEVICE-FACTS.md` already
  has the image/offset facts.
- **Initramfs idea (later):** `tools/initramfs/init` starts USB NCM +
  telnet on `172.16.42.1` and pings `/dev/watchdog`; could become a
  userspace milestone once our kernel boots, but it assumes the vendor
  module set and a stock-kernel cmdline.
- **Do not reuse:** `tools/build-init-boot.sh` patches vbmeta
  (`flags=3`); `tools/nura-slot.sh` writes the `misc` BCAB block and
  switches slots.  Our workflow stays fastboot-only, vbmeta untouched,
  tester-driven.

## Relation to the 2026-12-17 WCN readback failure

The tester's second attempt hit `vbmeta_a: VERIFICATION_DISABLED` followed by
an instruction abort at EL2, PC `0x0`, permission fault level 1, before any
Linux handoff.  That is not a WCN/SDIO failure.  Things worth checking with the
pending bootloader log:

- The stock C51 `boot.img` is header v4 with an empty cmdline; our packed
  image is header v4 with a non-empty cmdline.  Our `vendor_boot.img` DTBO
  container structurally matches stock (`0xd7b7ab1e` one entry, id/rev 0,
  page_size 2048, FDT at offset 64), but our vendor cmdline is much longer.
- The second attempt also modified `vbmeta_a` (the C51 has separate
  `avbmeta_rs_a/b` partitions); the first attempt with stock vbmeta only
  bootlooped.  We need the exact vbmeta procedure and log before blaming the
  kernel or DTBO.
- A U-Boot chainload port is a possible fallback/test-boot path if the stock
  bootloader's vendor_boot/DTBO handoff is the problem, but it still goes
  through the stock bootloader loading `boot_a`, so it is not proven to avoid
  the EL2 issue.
- No device was written or flashed during this research.

## Follow-up audit: what maps to the C51 (2026-12-19)

Checked against `fork-base-src` @ `4a5b97b8`
(`ums9230-reeder-s19mps.dts`, its drivers) and our stock dump
(`work/board-hulk.dtb` / `work/board-hulk.dts`, `work/hulk.dts`).

| Jolla C2 piece | C51 equivalent / verdict |
|---|---|
| `panel@0` compatible `chipone,icnl9916-720x1600-panel` + driver in fork | Same IC family as the tester unit's `lcd_icnl9916c_inx_mipi_hd`, but a **different variant** (Jolla 96 MHz / hfp 70 / hbp 80 / vfp 180 / vbp 32 / init `C1 00 20 20 b4...`; C51 168 MHz / hfp 72 / hbp 176 / vfp 1020 / vbp 248 / init `C1 00 f8 20 54...` + CABC). Reuse driver skeleton, generate C51 tables from `lcd_icnl9916c_inx_mipi_hd.dtsi`. Jolla driver needs `resets` (DT has only `reset-gpios`) and a `backlight`; C51 vendor panel dtsi has no reset GPIO. |
| `touchscreen@48` `chipone,icnl9916` on i2c3, IRQ 144, reset 145 | C51 stock touch is on SPI3, GPIO 144 IRQ / 146 reset, multi-compatible incl. `chipone-tddi-modules`. Fork ChipOne driver (`chipone_icnl9916.c`) is I2C-only; not reusable without SPI work. Tester unit's touch IC unconfirmed. |
| `&sc2730_fgu` `power-supplies = <&bq25601_charger>` and `sprd,calib-resistance-micro-ohms = <4850>` | Mainline FGU requires the calibration property; C51 stock merged DTB value is 5000 (`0x1388`), charger is SGM41512 (`sgm41512-charger`). **Adapted** in `ums9230-hulk.dts`: `power-supplies = <&sgm41512>`, `sprd,calib-resistance-micro-ohms = <5000>`. |
| `&sdio0` `vddsdcore`/`vddsdio`, 4-bit, UHS SDR104/SDR50, `cd-gpios = <&eic_async 35 ...>` | C51 stock enables `sdio0` with same supplies but different PHY delays (`0x7f 0x73 0x72 0x72`, `0x6e 0x7f 0x01 0x01`, `0x7f 0x1a 0x9a 0x9a`) and `cd-gpios = <&eic_sync 35 GPIO_ACTIVE_HIGH>` via stock overlay fragment@10. **Adapted** in `ums9230-hulk.dts` with the C51 values. |
| Sound card `aux-devs = <&modem_dai>, <&speaker_amp>`, `pin-switches = "Speaker"`, voice DAI link | C51 stock has no speaker amp; modem DAI/voice pieces are for F15 (modem not ported). |
| `&modem` / SIPC modem remoteproc | Fork dtsi has `modem@65003400` and SIPC; C51 port not started (F15). |
| `&cpufreq { sprd,soc-version = <0x36303654>; }` | T606 value; do not copy to T612 C51 (unknown). |
| `&vddkpled { regulator-always-on; }` | Jolla proximity-sensor rail; not in the stock C51 DTB, skipped. |
| `backlight` pwm-backlight (`pwms = <&pwm 2 40000>`) | Already adopted in the C51 board DTS (same channel/period). |
| `&gpu { mali-supply = <&vddgpu>; }`, `&hsphy { phy-supply = <&vddusb33>; }`, `&pmic_typec_pd` connector PDOs, `&usb` role-switch graph | Already present in the C51 board DTS. |
| U-Boot chainload (`reeder-s19mps_defconfig`, header-v4 `boot_a`, extlinux) | Already ported for C51 as `ums9230-hulk` (eMMC `sdio3`, SD `sdio0`, `0x9caa8000` framebuffer, no UFS/prodnv); nothing new needed from Reeder. |
