# Vendor-blob and cross-device port research

Date: **2026-12-17**
Status: research only. No kernel source, overlay DTS or config fragment was
changed for this research, and no C51 hardware test was run.

Question: which existing Unisoc vendor-blob ports and "gold notes" can inform
the C51 WCN/GNSS, Bluetooth, GPU and modem work?

## Sources and pins

Pins are branch heads observed on 2026-12-17, not releases.  Cited commits are
in the `e5-7.2` history unless stated otherwise.

| Source | Pin | Target | What it gives us |
|---|---|---|---|
| [`sprd-linux-devs/linux`](https://github.com/sprd-linux-devs/linux) | `e5-7.2` = `4becc355f6505274ffeec5f7901fe941dba75c7e`; `e5-6.18` = `b93bbc3a36fd3c1acae0e44b93d909f7fe942182` | Rongyue E5, UMS9621/qogirn6lite; Linux 7.2.11 (`e5-7.2`) and 6.18 (`e5-6.18`) | In-tree forward ports of Unisoc's Android 5.15 drivers: WCN, WLAN, BT, modem/SIPC/SIPA/Trusty, Panfrost. Closest public kernel reference to our 7.1.13 target. |
| [`Enceka/e5-linux`](https://github.com/Enceka/e5-linux) | `main` = `5ac9d504c984d47c46378c0373a1c49909e66e8d` | E5 build/notes | The "gold notes": `docs/FINDINGS.md` (WCN sections 8/8.5-8.7, GPU 20.7, BT, modem) and `docs/network-bringup.md`. Documentation, not a C51 fact source. |
| [`dikeckaan/mu300-linux`](https://github.com/dikeckaan/mu300-linux) | `main` = `71ac8d0d846291b6868703b8829dc014b9e0f970` | ZTE F50/MU300, UMS9620/T760; 6.18 and 7.3 | Out-of-tree port of 5.4 vendor modules with `mu300_compat.h`/`mu300_stubs.c`; WCN there is PCIe, but its README credits the **realme C51/C53 AndroidT kernel release** for Wi-Fi/BT/GPU drivers. Detailed modem, BT and GPU lab notes. |
| [`oppo-source/android_kernel_modules_and_devicetree_oppo_ums9230`](https://github.com/oppo-source/android_kernel_modules_and_devicetree_oppo_ums9230) | HEAD = `67acaaa5777b31003675a278b0e89c7e5c3647bb` | OPPO/realme UMS9230 modules + DT | Provenance of the `wlan_combo` source E5 imported; this is the same vendor source family as our `vendor-dt-modules-5.15`. |
| Codeberg [`ums9230-mainline/linux` issue #8](https://codeberg.org/ums9230-mainline/linux/issues/8) | n/a | Realme C35 attempt | Negative result: WCN was modelled as remoteproc `btwf`/`gnss` and failed with `can't start rproc btwf: -110`. Not the C51 Marlin3 Lite SDIO path. |

Cross-device hardware facts below are evidence, not C51 facts.  The C51's own
DT, firmware and vendor source stay authoritative until a hardware test says
otherwise.

## Bottom line

- **WCN:** the strongest lead is `sprd-linux-devs/linux` `e5-7.2`.  It runs a
  complete Marlin3 Lite SDIO WCN stack on Linux 7.2, matches the same
  `unisoc,marlin3lite_sdio` compatible, and its `sprd_wlan_combo` was imported
  from the OPPO UMS9230 source family.  Its WCN **core** is a different vendor
  snapshot from ours, so it is a porting reference, not a drop-in replacement.
- **USER_VARIANT:** an in-tree WCN build must define `FLAG_WCN_USER` (E5's
  `CONFIG_UNISOC_WCN_BSP_USER_VARIANT=y`).  Without it, a failed loopcheck can
  dump the chip and mark the SDIO card dead until reboot.
- **SDIO host:** E5 commit `026df1451491` (`mmc: sdhci-sprd: no card polling on
  SDIO-only controllers`) directly matches C51 `sdio1`, which the stock DT
  limits to SDIO with `no-sd; no-mmc`.
- **GNSS:** the full vendor stack retains calibration writeback, GNSS power
  domain close/reopen, memory power-down save, sleep-manager reset and the
  PUB_INT thread that our minimal driver does not.  E5 records a successful
  GNSS firmware download, but no GNSS fix/position validation.
- **GPU:** E5's Panfrost `sprd,mali-natt` glue works on UMS9621, but it is not a
  generic power-domain/regulator driver and cannot be enabled unchanged on
  C51.  The C51 qogirl6 vendor platform code uses a different register set.
  The fork's existing UMS9230 GPU_TOP power-domain + `mali-supply` path is the
  cheapest first probe; see `docs/RESEARCH-GPU.md`.
- **Modem:** C51 stock DT already describes SIPC (LTE and pmsys), two
  `unisoc,modem` nodes, the mailbox and Trusty.  E5-7.2 and MU300 contain real
  7.x modem/SIPA/SIPC ports that are worth auditing later, but nothing has
  been attempted on C51.

## WCN / WLAN / GNSS

### What the E5 port proves

- `drivers/unisoc_platform/sprdwcn/sprd_wcn.c` matches
  `unisoc,marlin3lite_sdio`; `g_marlin3lite_sdio_data` sets
  `.unisoc_wcn_sdio`, `.unisoc_wcn_slp` and `.unisoc_wcn_m3lite`.  The C51
  vendor `sprd_wcn.c` has the same compatible and match data.
- E5 brings the chip up over SDIO and gets `wlan0`/`p2p-dev-wlan0`; the relevant
  modules are `wcn_bsp.ko` and `sprd_wlan_combo.ko` (with `cfg80211`), plus
  `sprdbt_tty.ko` for Bluetooth.
- The E5 WLAN Makefile says explicitly:
  "Imported from `android_kernel_modules_and_devicetree_oppo_ums9230`
  (`bsp/modules/kernel5.15/wcn/wlan/wlan_combo`)".  Its
  `sc2355/sdio.c` differs from our C51 vendor copy by only **+9/-2** lines
  (debug logging around the station LUT and an `#if 0` remove prototype).
- The WCN core is not the same snapshot.  Raw `diff -u` at these pins:

  | File | C51 vendor | `e5-7.2` | Diff |
  |---|---|---|---|
  | `platform/wcn_boot.c` | 3886 lines / 101145 B | 3307 / 85138 | +201 / -692 |
  | `sdio/sdiohal_main.c` | 1619 / 39742 | 1390 / 33546 | +15 / -219 |
  | `sprd_wcn.c` | 340 / 8467 | 333 / 8244 | +13 / -20 |
  | `sleep/sdio_int.c` | 341 / 7789 | 347 / 8232 | +36 / -28 |
  | `platform/gnss/gnss.c` | 271 / 6453 | 242 / 5921 | +32 / -57 |
  | `wlan/sc2355/sdio.c` | 1238 / 33450 | 1245 / 33676 | +9 / -2 |

  These counts are not a semantic review.  They do say the WLAN transport is
  nearly the same while the WCN core is a genuinely different vendor snapshot:
  do not replace the C51 core with E5's without a file-by-file merge.

### Build variant: `FLAG_WCN_USER` is mandatory

E5 added `CONFIG_UNISOC_WCN_BSP_USER_VARIANT` because Android's lunch target is
what normally sets `TARGET_BUILD_VARIANT=user`; a hand-built kernel silently
gets the userdebug behaviour.  Its Kconfig help describes the consequence:
after a WCN assert, userdebug dumps the chip's memory and marks the SDIO card
dead, "which condemns every later `start_marlin()` until the next reboot, while
the user variant resets the chip and carries on".  The loopcheck ping alone can
trigger it.

The C51 vendor source has the same gate: `wcn/bsp/unisoc_wcn_bsp/Kbuild:45-46`
adds `-DFLAG_WCN_USER` for `TARGET_BUILD_VARIANT=user`, and
`platform/sysfs.c:1144` and `boot/wcn_integrate_boot.c:2126,2148` consume it
(the latter includes the qogirl6 reset-pad priority write).  Any C51 in-tree
port must set `FLAG_WCN_USER` explicitly.

### Config symbols for an in-tree WCN/WLAN port

From E5's Kconfig/Makefile, the relevant symbols are:

```config
CONFIG_UNISOC_WCN_BSP=y          # or m
CONFIG_SC23XX=y
CONFIG_SC2355=y
CONFIG_UNISOC_WCN_BSP_USER_VARIANT=y
CONFIG_UNISOC_WLAN_COMBO=m       # builds sprd_wlan_combo.ko
CONFIG_CFG80211=y               # dependency of UNISOC_WLAN_COMBO
CONFIG_BT_HCIUART_SPRD=y        # Bluetooth tty, if BT is included
```

E5's fragment adds `CONFIG_UNISOC_WCN_BSP_USER_VARIANT=y` and
`CONFIG_BT_HCIUART_SPRD=y`; the WCN/WLAN core selections come from its device
defconfig.  The exact C51 set still needs a build check.

### Firmware: use C51's blobs, respect the GNSS one-shot trap

C51's own firmware is in `/odm/firmware`: `wcnmodem.bin`, `gnssmodem.bin` and
the Hulk INIs (`wifi_board_config_hulk.ini`, `bt_configure_rf_hulk.ini`).  The
current Hulk cmdline already carries
`firmware_class.path=/odm/firmware,/vendor/firmware`; a postmarketOS rootfs
must either mount those partitions or install the files in `/lib/firmware`.

E5's notes (FINDINGS 8.1/8.5) document two traps worth repeating:

- the WCN core requests `wcnmodem.bin`, `gnssmodem.bin`, the board INI,
  calibration INI and `tsx_data`, and also reads factory data from Android
  paths such as `/mnt/vendor/wifimac.txt` and a writable
  `/mnt/vendor/wcn/connectivity_calibration_bak.ini`;
- `gnss_download_firmware()` calls `request_firmware("gnssmodem.bin")` **once**.
  On `-ENOENT` it sets a sticky `is_gnss_in_sysfs` flag and falls back to the DT
  partition path; every later retry skips the firmware loader.  E5 had to put
  the firmware in the early initramfs overlay, not just the root filesystem.
  The BT/Wi-Fi half waits up to 80 s for a filesystem; GNSS does not.

Do **not** reuse E5's firmware or INIs.  C51's chip is the same family but its
firmware build and board configuration are its own.

### SDIO host gap

C51 `sdio1` has `no-sd; no-mmc;` (plus `sprd,sdio-adma`) and is the SDIO-only
WCN controller.  E5's `026df1451491` clears `MMC_CAP_NEEDS_POLL` exactly when
both `MMC_CAP2_NO_SD` and `MMC_CAP2_NO_MMC` are set, because polling a
powered-off chip produced a register dump every second.  This is the first MMC
fix to apply before adding `broken-cd`.  The companion E5 commits
`40453811afbb` (`voltage-ranges` supply voltage) and `aa978eb7efb8` (r11p3 DLL
phase) are audit-if-needed, not assumed fixes.

For Q41 (840-byte blocks/SDR), E5's working stack carries the same vendor
`sdiohal` source (C51's `sdiohal.h` defines `SDIOHAL_BLK_SIZE 840`; the E5 copy
was not byte-checked for that constant).  This is cross-device evidence that
the SDIO core plus `sdhci-sprd` can operate the chip on UMS9621, but it is not
C51 timing verification.

### What the full stack adds over our stage-2 driver

The vendor WCN core (both C51's and E5's) contains code our minimal
`overlay/drivers/misc/unisoc_wcn/` deliberately left out:

- `gnss_powerdomain_open()` / `gnss_powerdomain_close()` and the
  re-power-on-after-calibration sequence;
- `marlin_read_cali_data()`, `marlin_write_cali_data()` and
  `gnss_write_cali_data()` (Q43);
- `mem_pd_save_bin()` (Q38);
- `slp_mgr_reset()` host sleep state (Q38);
- `sdio_pub_int_init()`/`sdio_pub_int_poweron()` plus the threaded
  `pub_int_handle_thread()` slave-IRQ handler.

The E5 full stack is therefore the reference for Q38/Q43 once the SDIO
transport gate passes.  It does not answer Q32: C51's GNSS memory map and the
writes through the `0x5000` gap / `0x40ab0000+` tail still need C51 hardware.

## Bluetooth

E5's WCN work includes the BT tty and HCI side:

- `71b8d4e79405` "unisoc: the Bluetooth tty of the WCN combo chips";
- `7c828b441e60` "Bluetooth: hci_uart: configure the Unisoc marlin3 BT core on
  ttyBT";
- `f80bd2035800` "Bluetooth: request only Role Switch and Sniff in the default
  link policy".

MU300's notes (FINDINGS 25) add the vendor init sequence: before the first HCI
Reset, send `0xFCA0` with the PSKey block, `0xFCA2` with the RF block and
`0xFCA1 00 00 01` (dual mode, enable).  Without PSKey upload the controller
reports a placeholder BD address.  The Marlin3 firmware advertises Hold/Park
in its LMP features but rejects them in `Write Default Link Policy Settings`;
only Role Switch + Sniff are safe.

C51's stock WCN node has a `sprd-mtty` child and ships `sprdbt_tty.ko`, so this
is the same architecture.  Port it after the WCN core and Wi-Fi work, using the
C51 `bt_configure_rf_hulk.ini` and a hardware test.

## GPU / Panfrost

Existing C51 GPU notes are in `docs/RESEARCH-GPU.md`.  New cross-device
evidence from the E5 port:

- `560d275fb9cc` adds Unisoc Mali-G57 support for `sprd,mali-natt`; E5 measured
  a working Panfrost G57 with `GPU_ID 0x90910010` (product `0x9091`, major 0,
  minor 1), shader-present `0x5` and L2-present `0x1`.
- E5 does **not** use a generic power domain, regulator or devfreq.  Its
  `sprd_mali_data` sets `num_supplies = 0`, `num_pm_domains = 0` and
  `no_devfreq = true`; `panfrost_sprd.c` replays the vendor syscon sequence.
  It requires `top_dvfs_cfg`, `gpu_sw_dvfs_ctrl`, `dcdc_gpu_pd`,
  `top_force_shutdown`, `gpll_cfg_frc_off`, `gpll_cfg_frc_on`,
  `clk_core_gpu_eb`, `gpu_top_state` and `sprd,gpu-dvfs-apb-syscon`.
- The C51 stock GPU node provides `top_dvfs_cfg`, `top-force-shutdown`,
  `gpu_top_state`, `gpu_core0_state`, `cur_st_st0`, `sprd,gpu-apb-syscon` and
  `sprd,gpu-dvfs-apb-syscon`, but not the Qogirn6l PMIC/GPLL properties.  E5's
  `panfrost_sprd.c` therefore cannot be enabled unchanged.
- C51's own vendor platform code is
  `vendor-dt-modules-5.15/bsp/modules/kernel5.15/gpu/sprd/natt/platform/qogirl6/mali_kbase_config_qogirl6.c`.
  It reads the stock syscon triples and drives `gpu_clk` source/core/mem/sys
  gates, polls `gpu_top_state`, `gpu_core0_state`, `cur_st_st0` and shader-ready
  bits, then sets the DVFS index.  That is the register source for a
  qogirl6-specific Panfrost glue if the simpler path fails.
- The fork's Reeder S19MPS board already enables
  `&gpu { mali-supply = <&vddgpu>; status = "okay"; };` and our Hulk DTS includes
  `sc2730.dtsi`, which defines `vddgpu`.  That is the cheapest probe test
  (Q44) and can read `GPU_ID` (Q33), but it tests the generic power-domain +
  `gpu_clk` path, not the vendor DVFS/OPP sequence.
- MU300's Android Kbase r40p0 also reports Mali-G57 r0p1 (`arch 9.0.9 r0p1`).
  E5 and MU300 agreeing is useful context, but neither proves the C51 T612's
  runtime ID.

## Modem / SIPC / SIPA / Trusty

### C51 stock DT topology (verified in `stock/vendor_boot/board.dts`)

- `sipc-virt` (`compatible = "unisoc,sipc-virt-bus"`) contains:
  - `core@5`, label `sipc-lte`, `mboxes = <&mailbox 2 0>`,
    `sprd,smem-info = <0x8e000000 0x8e000000 0x900000>`;
  - `core@6`, label `sipc-pmsys`, `mboxes = <&mailbox 1 0>, <&mailbox 6 1>`,
    and a multi-entry `sprd,smem-info` including `0x88000000`.
- `modem@0` and `modem@1` are `unisoc,modem` nodes with PMU syscon bits named
  `shutdown`, `deepsleep`, `corereset`, `sysreset`, `getstatus` (and
  `dspreset` on `modem@1`).
- `mailbox@641c0000` is `unisoc,mailbox`, with `inbox`, `outbox` and `common`
  register windows and GIC SPIs 82/83/84 named `inbox`, `outbox`,
  `oob-outbox`.
- `trusty` is `sprd,trusty-smc-v1` with `irq`, `virtio`, `log`, `sprd-tshm`
  and `tui` children.
- Reserved memory has a 9 MiB `sipc-mem@8e000000`.
- No `sipa` node was found in the stock board DT; SIPA on C51 is still
  unverified.

### Cross-device references

E5-7.2 has a complete 7.x port of the Unisoc modem stack:

- `64e1b3fc03f2` "unisoc: the modem stack from Unisoc's 5.15 tree, with its
  AP/CP IPC";
- `e329e1b591cb` "unisoc: modem: build the modem loader, CP dump, IQ and the
  SIPC ports";
- `9ffaf0cc447d` "unisoc: sipc: map the CP's no-map memory with
  `ioremap()`/`memremap()`";
- `1378a9de3f7d` "unisoc: the SIPA network stack: `sipa_eth`, `sipa_usb` and
  URSP";
- `3d115f3060e2` "net: sipa: preserve packet ownership and retry contracts";
- `1cb304589cd6` Trusty drivers; `c8a4fea10309` "trusty: keep Trusty running
  without the Android PSCI hooks"; `4becc355f650` "trusty: nop workqueue is
  per-CPU in 7.2".

MU300's lab notes add the practical failure modes: one reader at a time on the
modem AT tty and reopen it after a modem restart (13b), the mailbox can stop
after one slow delivery (13e), and shared memory with the modem must not be
mapped write-back (13d).  Its data bearer appears as `sipa_eth<cid-1>` and it
was tested on 5G NSA; C51 is a 4G LTE platform, so RIL/AT and firmware details
will differ.

### Status

No C51 modem port has been attempted.  The sensible order is to audit the C51
vendor SIPC/SIPA/Trusty source and channel layout against E5-7.2/MU300 first,
then port after boot, WCN and GPU are in a usable state.  Do not assume the E5
5G modem stack is C51-compatible just because the DT node names match.

## Other UMS9230 leads

These were discovered but **not inspected** in this session; treat them as
leads only:

- [`Logisite/kl4-bringup`](https://github.com/Logisite/kl4-bringup) - KL4
  (TECNO POP 9 / UMS9230) mainline bring-up toolkit with host scripts, DTS and
  rootfs overlay.
- [`kageheaven/kg5n-mainline`](https://github.com/kageheaven/kg5n-mainline) -
  Tecno Spark 8C (KG5n, UMS9230/T606) mainline + U-Boot build pipeline.
- [`fahrulseptiana/s681ln-mainline`](https://github.com/fahrulseptiana/s681ln-mainline) -
  itel S681LN (UMS9230/T616) mainline board port with DTS, panel, DPU/DSI and
  USB notes.
- [`ums9230-mainline`](https://codeberg.org/ums9230-mainline) - the Codeberg
  project that is the base of our pinned fork; issue #8 is the negative WCN
  result above.

## Recommended order

1. Keep the staged WCN hardware gates small: pre-upload SDIO readback first,
   then GNSS upload/start, then WCN upload/start.  Settle Q32/Q35/Q36/Q38/Q41/
   Q42 before loading a full vendor stack.
2. On a separate GPU test branch, enable `&gpu` with
   `mali-supply = <&vddgpu>`, `CONFIG_DRM_PANFROST=y` and
   `CONFIG_SPRD_PM_DOMAINS=y`; read Panfrost probe output and `GPU_ID`
   (Q33/Q44).  Keep the first-boot fallback GPU-off.
3. Apply the `sdhci-sprd` SDIO-only no-poll fix on the WCN branch, then test the
   full WCN core.  Use E5's stack as the API reference, keep the C51 vendor core
   as the base, and enable `FLAG_WCN_USER`.
4. Import the E5/OPPO UMS9230 `sprd_wlan_combo` port only after the SDIO core
   boots; its transport source is nearly identical to ours.
5. Add Bluetooth tty/HCI configuration and the PSKey/RF init after Wi-Fi.
6. Leave modem for a later session: audit C51's SIPC/SIPA/Trusty vendor source
   against E5-7.2 and MU300, then decide whether E5's modem loader is a usable
   base.

## Reproduce this research

```sh
./scripts/research.py local 'marlin3lite_sdio' --all-trees
./scripts/research.py fetch \
  'https://raw.githubusercontent.com/sprd-linux-devs/linux/e5-7.2/drivers/unisoc_platform/sprdwcn/Kconfig'
./scripts/research.py github 'android_kernel_modules_and_devicetree_oppo_ums9230' --kind repos
./scripts/research.py gpu
```

`scripts/research.py` is the stdlib research helper; see
`scripts/tools/README.md`.
