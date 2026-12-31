# PROGRESS

Living log. Newest entry on top. Update this file at the end of **every** working session —
see `AGENTS.md` for the rules.

Status legend: `DONE` · `WIP` · `BLOCKED` · `TODO`

Current date (UTC): **2027-01-01**

---

## Milestone board

The `M*` rows are the earlier mainline-port line, kept for history. The active
line is now `F*`: the pinned `ums9230-mainline/linux` fork plus our overlay.

| ID | Milestone | Status | Notes |
|---|---|---|---|
| S0 | Workspace, clones, forks, remotes | **DONE** | sparse clones + wired upstreams |
| S1 | Identify board variant from stock dump | **DONE** | `ums9230_hulk`, dtbo idx 0 |
| S2 | Live device facts (panel, RAM, touch, boot state) | **DONE** | all Q1–Q4 answered, read-only |
| M1 | 7.1 arm64 `defconfig` builds clean | **DONE** | CI green on `39b1ab47`: `Image` + dtb built, `ums9230-clk.o` compiled, **zero warnings** |
| M2a | `ums9230.dtsi` + board DTS in 7.1 | **DONE** | `5bbb8c59` + `1500825f` (memory) + `39b1ab47` (clock nodes); dtc-clean |
| M2b | Clock driver `ums9230-clk.c` → 7.1 | **WIP** | `2decf47f` driver compiles clean in CI; DTS nodes in place; probe untested on hardware |
| M2c | Pinctrl `qogirl6` → 7.1 | **DONE** | `67c8e67b`: 436-pin driver + core offsets + binding + DTS node; CI green, `pinctrl-sprd-qogirl6.o` compiled, zero warnings; pin groups deferred |
| M3 | First hardware boot (blind) | **WIP** | superseded by the fork line; PMIC/regulator compile evidence kept above |
| M4 | Peripherals (pmic→reg→sdhci→usb→display→touch) | **WIP** | eMMC, USB peripheral, FT8057P-S panel, FGU, RTC/Type-C/thermal, PMIC poweroff/LEDs, audio, touch and charger now have build/test packages; none of the new probes is hardware-verified |
| M5 | Vendor blobs (camera/modem/WCN/GPU) | **BLOCKED** | 5.15 GKI ABI, out of scope |
| F0 | Fork base pinned + overlay branch | **DONE** | `ums9230-mainline/linux` @ `4a5b97b8`; `overlay/` + pinned CI; branch `rmx3830/overlay` |
| F1 | Overlay repo online + first CI run | **DONE** | `CodeVortax/kernel-port` public; runs `48875587768`, `48877410113` and `48881680613` (6m38s) green; final artifacts: `Image` 7,922,176 B, DTB 42,648 B, `.config` 17,827 B |
| F2 | Image packing (boot/vendor_boot) | **DONE** | packed from run `48881680613` / commit `fb065d7`: `boot.img` 64 MiB (`d06e1d02…`), `vendor_boot.img` 100 MiB (`32cc739f…`); kernel + DTBO payloads hash-match; stock `init=/init` cmdline; unsigned |
| F3 | First hardware boot (framebuffer) | **TODO** | first-boot and fallback packages exist; panel preview published; **no hardware report yet** |
| F4 | Panel test preview (FT8057P-S) | **WIP** | branch `rmx3830/panel-ft8057p` @ `a960623`; CI `49107203449` green; public pre-release `panel-preview-49107203449`; unsigned, untested |
| F5 | eMMC + USB + FGU integration | **WIP** | branch `rmx3830/integration` @ `8217fa7`; CI `49149392205` green (12m30s); package 37,511,426 B, sha256 `a164df3b…`; untested |
| F6 | PMIC extras + CPU DVFS/LEDs | **WIP** | branch `rmx3830/pmic-extras` @ `1ae5810`; CI `49179821573` green (7m25s); package 37,621,695 B, sha256 `a0e9269a…`; untested |
| F7 | Full panel + PMIC + input image | **WIP** | branch `rmx3830/full-wip` @ `877b5cc`; CI `49183743863` green (7m49s); package 37,699,122 B, sha256 `b3fdf8d8…`; panel/backlight/keys/USB role untested |
| F8 | Audio + PMIC ADC thermal image | **WIP** | branch `rmx3830/audio-thermal-wip` @ `f01487f`; CI `49235239282` green (9m50s); package 37,858,130 B, sha256 `fe17975b…`; audio/thermals untested |
| F9 | FocalTech FT8057P touch image | **WIP** | branch `rmx3830/touch-live-wip` @ `10b16c3`; CI `49537634556` green; package `out/touch-test/kernel-test-touch-rmx3830.zip` 37,955,157 B, sha256 `c6847253…`; probe/touch events untested |
| F10 | SGM41512 charger image | **WIP** | branch `rmx3830/charger-live-wip` @ `54b2a30`; CI `49534631215` green; package `out/charger-test/kernel-test-charger-rmx3830.zip` 37,892,772 B, sha256 `aa0146ee…`; probe/charge cycle untested |
| F11 | Combined touch + charger image | **WIP** | branch `rmx3830/full-live-wip` @ `3a36f77`; CI `49537675654` green (8m1s); package `out/full-live-test/kernel-test-full-live-rmx3830.zip` 37,958,057 B, sha256 `8ff48fc3…`; both new probes untested |
| F12 | Vendor RE: Marlin3 Lite SDIO WCN/GNSS | **WIP** | branch `rmx3830/re-wcn`; topology corrected to **Marlin3 Lite SDIO** (`unisoc,marlin3lite_sdio`, `sdio1`, Hulk dtbo entries 15–19); raw Cortex-M images parsed at bases `0x00100000` (WCN) / `0x00050000` (GNSS); `cortexm_fw.py` has `vectors`/`find`/`layout`/`functions`/`files`/`path`; stage-2 polled SDIO boot transport (FBR sysaddr, 840-byte CMD53, upload, reset, CALI, ready) integrated into `overlay/drivers/misc/unisoc_wcn/` behind default-off gates and CI-green in run `49798598547`; guarded `gnss_readback`, `gnss_upload`/`gnss_start` and new `pub_int_en0` pre-start AON mask gate in place; firmware/RE evidence now confirms Q39 (1 ms CALI delay), Q40 (`0x108d4c` post-CALI platform init), and GNSS CPU-to-system CALI mapping (`0xabf4c` ↔ `0x40aabf4c`); DTS `sdio1`/WCN node still disabled; later local commits not yet CI-built or hardware-tested; cross-device port research in `docs/RESEARCH-VENDOR-BLOBS.md` |
| F13 | Vendor RE: Mali-G57 GPU | **WIP** | live node `sprd,mali-natt` @ `0x23100000`; vendor Natt maps `GPU_ID_PRODUCT_TNAX` to `Mali-G57`; pinned fork `4a5b97b8` already has disabled `gpu@23100000` (`sprd,ums9230-mali`, `arm,mali-valhall-jm`), binding entry, Panfrost OF match and `GPU_TOP` power domain; overlay now adds `&gpu` enable + Panfrost/PM-domain/devfreq/OPP config (F18); no hardware probe yet (Q33/Q44); research notes in `docs/RESEARCH-GPU.md`; cross-device E5 Panfrost comparison added |
| F14 | Vendor RE: camera/ISP | **BLOCKED** | generic vendor camera/ISP/CAM source exists in `vendor-dt-modules-5.15/bsp/modules/common/camera`; live sensor slots and CSI/ISP wiring recovered; actual sensor models and vendor camera HAL/modules are not in this workspace, so sensor bring-up cannot start yet |
| F15 | Vendor RE: modem/SIPC/Trusty | **TODO** | stock DT has `sipc-virt` LTE/pmsys cores, `modem@0/1`, `mailbox@641c0000`, Trusty and 9 MiB `sipc-mem@8e000000`; E5-7.2/MU300 modem ports are references only; no C51 port attempted and no `sipa` DT node found |
| F16 | Nura/Jolla C2 reference audit | **DONE** | `docs/RESEARCH-NURA.md`: same fork driver set (newer `v7.2-rc6-ums9230-0` tag; Reeder S19 Max Pro S DT is the working T606/UFS reference); Nura config misses only Panfrost/PM-domain/modem/camera/integrated-WCN bits vs our fragment; Jolla C2 U-Boot chainload uses `boot_a` header v4 + `u-boot.bin` + dummy initramfs, while C51 would need its own eMMC board port; Reeder WCN is integrated SIPC, not C51 Marlin3 Lite SDIO; Jolla C2 modified SPL firmware must not be flashed on C51 |
| F17 | C51 U-Boot chainload port + CI | **WIP** | new non-Reeder `ums9230-hulk` board DTS/defconfig/env/extlinux under `uboot/`; eMMC `sdio3`, SD `sdio0`, 720x1600 r8g8b8 simplefb at `0x9caa8000`, SD-first bootcmd, no UFS/Reeder `prodnv`; 24bpp video patch; CI workflow `.github/workflows/build-ums9230-uboot.yml` builds pinned `ums9230-mainline/u-boot` @ `c92e1b85` + overlay and wraps `u-boot.bin` in header-v4 `boot_a.img` with 4 KiB dummy initramfs; **CI green** in runs `50316240216` (kernel-port) and `50316054321` (standalone repo); single tester bundle releases `c51-test-bundle-20261218`/`c51-test-bundle-20261219`; **LK started the chainload image on hardware** in the 2026-12-19 18:08 log (`boot_a` kernel 436,984 B + 4,096 B ramdisk, `start_linux` PC `0x80080000`), but U-Boot console/SD/eMMC/framebuffer and kernel handoff are unverified (Q47) |
| F18 | GPU/PM-domain overlay enablement | **WIP** | `ums9230-hulk.fragment` adds `CONFIG_DRM_PANFROST=y`, `CONFIG_SPRD_PM_DOMAINS=y`, `CONFIG_PM_DEVFREQ=y`, `CONFIG_PM_OPP=y`; Hulk DTS enables `&gpu { mali-supply = <&vddgpu>; status = "okay"; };` with no invented OPP table; no hardware probe yet (Q33/Q44) |
| F19 | Firmware/blob manifest + extractor | **DONE** | `firmware/manifest.json` records WCN/GNSS/Hulk INI live pulls, FT8057P-S HK/LT firmware + test INIs, and 8 vendor 5.15 `.ko` inventory entries with sizes/sha256/verified-vs-assumed paths; `scripts/extract-firmware.py` verifies size+sha256, writes `/lib/firmware` and deterministic newc+gzip initramfs, skips non-installable vendor modules; `docs/FIRMWARE-MANIFEST.md`; no blobs committed |
| F20 | LK `/dtbo` overlay DTB compatibility | **DONE (static)** | `dtc -@` plus 63 overlay labels/phandles; stock overlay merges with `fdtoverlay` rc 0; overlay edits isolated in stubs, WCN overlay node disabled, mainline WCN/battery nodes separate; `check-hulk-dtb.py` CI/pack gate; hardware boot still Q47 |
| F21 | Second-pass boot-log findings | **DONE (analysis)** | Tester unit reports `lcd_id=ID41 lcd_name=lcd_icnl9916c_inx_mipi_hd` (not FT8057P-S); HW watchdog reset confirmed pending after 190/190 `jump to kernel`; LK does patch `/memory`; `0xc175` = malformed `sprd,sc-id` DTB rejection. Step-B log confirms LK started the chainload image; Step-C log confirms the final C images (kernel 13,146,624 B, vendor dt 65,885 B) were loaded and started on slot A at 20:11:27. Neither LK log has kernel output or pstore; the C artifact remains unresolved (Q56). Panel + WDT driver changes not yet built |
| F22 | Jolla C2 reference follow-ups (FGU/SD) | **DONE (static)** | FGU gets stock C51 `sprd,calib-resistance-micro-ohms = <5000>` (mainline driver probe requirement) and `power-supplies = <&sgm41512>`; `sdio0` enabled with stock C51 PHY delays/supplies and overlay `cd-gpios = <&eic_sync 35 ACTIVE_HIGH>`; DTB 66,201 B, 63 labels, `fdtoverlay` rc 0. ICNL9916C panel variant, ChipOne touch bus and modem/audio gaps audited in `docs/RESEARCH-NURA.md`; not built |
| F23 | Pstore diagnostic vendor_boot | **WIP** | `scripts/make-pstore-diag-vendor-boot.sh` replaces the stock vendor ramdisk `/init` with a wrapper that copies `/sys/fs/pstore/*` + dmesg to `/metadata/pstore-diag` before exec'ing `/system/bin/init`; CI workflow `.github/workflows/pstore-diag.yml` (run `50500723085`) published pre-release `c51-pstore-diag-bundle-20261219`: `c51-pstore-diag-bundle.zip` 38,039,353 B sha256 `799ccd17…`, boot `609a7d52…`, vendor_boot `3c7429c7…`; tester started it 3× but `/metadata/pstore-diag` is absent and pstore empty; `sysdumpdb.bin` has a 00:42 report but only a 5.15 GrayRavens Oops. `metadata` = `mmcblk0p55`; v2 repacker now scans sysfs for `PARTNAME=metadata`, creates the node, tries ext4 then f2fs, and `scripts/parse-sysdumpdb.py` extracts streams/strings (local v2 vendor_boot sha `fe031f93…`), not yet released or tested |
| F24 | Boot watchdog keepalive + unit-2 panel DTB | **WIP** | `CONFIG_WATCHDOG`/`CONFIG_SPRD_WATCHDOG` enabled; patch `0006` detects the LK-enabled counter, sets `WDOG_HW_RUNNING`, reloads it and adds a ping op; patch `0007` adds the ChipOne ICNL9916C-INX driver (168 MHz, C51 timing0, vendor init/CABC tables, optional reset, optional i2c4 0x3e power); `ums9230-hulk-icnl9916c.dtb` builds beside `ums9230-hulk.dtb`; static checks green, CI/hardware not run |
| F25 | Open-source WCN host scan/function-0 cleanup + license/docs | **WIP** | local branch `rmx3830/open-wcn` pushed to `origin`; WCN driver uses public `sdio_f0_readb()`/`sdio_f0_writeb()` with `MMC_QUIRK_LENIENT_FN0` (fake func0 removed, Q37 static), finds the `mmc_host` and calls `mmc_detect_change()` after power-on; patch `0008` clears `MMC_CAP_NEEDS_POLL` on SDIO-only `sdhci-sprd` hosts; root `LICENSE` (GPL-2.0-only), `docs/OPEN-SOURCE-VENDOR-BLOBS.md`, read-only `scripts/pull-firmware.py`; DTB/fdtoverlay/patch/script/static checks pass; CI run `51821173409` green including QEMU virt VM smoke test (driver registered, default-off params); hardware/WCN card scan still untested |
| F26 | WCN core + Mailbox R2/SIPC/modem compile wiring | **DONE (compile)** | `CONFIG_UNISOC_WCN_CORE` built in with boot driver and gated attach/detach + exports; mailbox R2/SIPC/read-only modem syscon drafts reviewed and compile-wired via patch `0009`, fragment and CI config checks; QEMU smoke checks core object; CI run `51955856907` green at `ca42fa3` (first run `51953700150` caught only the missing `mailbox_controller.h` include in SIPC); hardware/DT validation still pending |
| F27 | Open SC2355 SDIO WLAN combo over WCN core | **WIP** | imported the 76-file GPL-2.0 `wlan_combo` source tree (30 C files + 44 headers, 29 composite objects plus `wcn_wlan_compat.c`) under `overlay/drivers/net/wireless/unisoc/wlan_combo/`; patch `0010` wires fork `drivers/net/wireless/unisoc/{Kconfig,Makefile}`, fragment enables CFG80211/RFKILL/`CONFIG_UNISOC_WLAN_COMBO`, Hulk DTS adds `sprd,sc2355-sdio-wifi` child, and CI checks config/objects/QEMU registration (`unisoc-wlan-combo`); adapted to 7.1 cfg80211/netlink/locking/lifetime APIs (deferred ch-switch `wiphy_work`, RTNL+wiphy teardown, scan/sched-scan completion, static netdev ops, `CONFIG_UCLAMP_TASK=n`); WCN core exports attach generation/state and populates/reprobes the child; static audits: 2918 calls / 205 callback assignments with zero known mismatches plus 20 parser-unknowns manually reviewed, patch 0010 dry-run `PATCH0010_OK`; **not CI-built or hardware-tested yet**; branch `rmx3830/open-wcn` is now the canonical remote/default branch |

---

## Port progress by area

**First-boot readiness ~96% · daily driver ~33% · open-source WCN driver started (WIP, 0% hardware-verified)**

Rough estimates for the C51 scope, not a promise: `100%` means **built and
verified on this phone**. A green CI build counts as partial for hardware
rows; probe/boot evidence is what moves them. Update a row only when the
evidence changes.

| Part | % | State | What exists / what remains |
|---|---:|---|---|
| Overlay repo, CI, docs | 100 | **DONE** | public `CodeVortax/kernel-port`; run `48881680613` green; final `Image` + DTB + `.config` artifacts |
| Pinned fork base | 100 | **DONE** | `ums9230-mainline/linux` @ `4a5b97b8` (Linux 7.1.0-rc1), imported only |
| Board DTS (first-boot subset) | 99 | **WIP** | memory, UART1, `/chosen`, ramoops, eMMC, USB OTG role link, FGU battery table, Type-C/PD connector, display/panel, PWM backlight, power/volume keys, audio card, PMIC ADC thermistors, SPI3 FT8057P touch and I2C2 SGM41512 charger; full rail/OPP data and T612 specifics remain |
| Kernel config fragment | 99 | **WIP** | gates now cover PINCTRL/AP GPIO/I2C/SPI controllers plus SPI/ADI/MFD/regulator/simpledrm/fbcon/pstore, initramfs/LZ4/bootconfig/tmpfs/devtmpfs/NET/binder, eMMC/filesystems, USB gadget/role switch, FGU ADC/eFuse/EIC, RTC, Type-C TCPM, thermal, CPU DVFS, PMIC LEDs/poweroff, DRM panel/PWM backlight, gpio-keys, vibrator, input touchscreen, audio card/PMIC/digital codec and generic ADC thermal; probes untested |
| Framebuffer console | 70 | **WIP** | simpledrm fallback compiled, DT node disabled for the DRM fbdev console; DPU/DSI/FT8057P-S panel and PWM backlight compile and are in the CI DTB; not seen on hardware |
| `boot.img` / `vendor_boot.img` packing | 95 | **WIP** | packed from run `48881680613` and payload-hash-verified (kernel + DTBO); v4 addresses, 36 MB vendor ramdisk, 57 B bootconfig; unsigned and not flashed |
| First hardware boot | 0 | **TODO** | not attempted; needs the packed images and a user flash |
| PMIC / regulators (SC2730) | 70 | **WIP** | MFD + regulator + ADI build; RTC, Type-C TCPM, thermal and poweroff configs build; T612 rail values and probes untested |
| RTC / Type-C / thermal / poweroff / LEDs | 65 | **WIP** | RTC, LEDs and poweroff are config-only; Type-C enabled via `pmic_typec_pd`; SoC thermal + CPU cooling enabled; package CI `49179821573` green; no hardware probe |
| Charger / battery / fuel gauge | 65 | **WIP** | SC2730 FGU with C51 ATL OCV table; live SGM41512 at I2C2 0x6b identified (IRQ AP GPIO 133) and minimal autonomous driver build-green with pinctrl/AP GPIO/I2C2 actually enabled; conservative 500 mA/1 A/4.2 V limits; no charge cycle yet |
| Thermal / CPU DVFS | 60 | **WIP** | `sprd_thermal` + `sprd-cpufreq-v2` + `CPU_THERMAL` enabled; `audio-thermal-wip` adds board/PA/charger generic-adc-thermal zones on PMIC ADC 1/2/4; trip points/calibration and readings untested |
| Storage (eMMC) | 60 | **WIP** | `sdio3` enable + 8-bit/3.0 V/HS config and filesystem/SELinux/cgroup config in `rmx3830/emmc-wip`; CI `48932862567` green; package staged; not probed on hardware |
| USB | 55 | **WIP** | MUSB + UMS9230 HS PHY, `vddusb33` always-on; `full-wip` adds `dr_mode = "otg"`, MUSB role switch, TCPM connector graph and `USB_ROLE_SWITCH`; CI `49183743863` green; no VBUS boost; enumeration/role untested |
| Display (DPU/DSI) | 70 | **WIP** | FT8057P-S panel driver patch, DPU/DSI board wiring and simpledrm-off console on `full-wip`; panel + PWM backlight compile and are in the CI DTB; CI `49183743863` green; panel/backlight untested |
| Input (keys/vibrator) | 55 | **WIP** | `gpio-keys` uses the stock HULK mapping (power PMIC EIC1, vol-up EIC4, vol-down AP GPIO124); `sc27xx-vibra` enabled; both compile; no key event or vibration observed |
| Touch | 35 | **WIP** | live FT8057P on SPI3 (SPI3 controller now enabled), IRQ AP GPIO 144, reset AP GPIO 146 (AP GPIO/pinctrl now enabled); vendor FTS driver ported and build-green on `rmx3830/touch-live-wip`; probe/touch events untested; legacy GPIO shim now resolves the dynamic gpiochip base |
| Audio | 45 | **WIP** | `audio-thermal-wip` enables the UMS9230 DPCM card, IIS0/IIS1 -> UMS9230 digital + SC2730 PMIC codecs, with stock headphone/speaker/earpiece routes; all compile; no playback and no headset-jack driver |
| Modem / camera / WiFi / GPU | 17 | **WIP** | The C51's WCN is **Marlin3 Lite SDIO** (`unisoc,marlin3lite_sdio`): live `sprd-marlin3` node uses `sdhci-name = <&sdio1>` with `sprd,sc2355-sdio-wifi` child and live `sdio1` is `sdio_wifi`; `sdio3` is eMMC. The earlier integrated-Marlin/SIPC claim came from the wrong dtbo entry (UIS7863 entry 0) and is retracted. `unisoc_wcn_boot` has the stage-2 SDIO boot transport (FBR sysaddr via public function-0 helpers, func1 upload, reset release, CALI/ready), default-off `gnss_readback`, `gnss_upload`/`gnss_start` and `pub_int_en0` pre-start mask gates; branch `rmx3830/open-wcn` adds card scan via `mmc_detect_change()` after power-on and patch 0008 clears SDIO-only host polling, with `sdio1`/WCN enabled on that test branch; no hardware test yet. The open `wlan_combo` source tree is now imported over `unisoc_wcn_core` and statically audited for 7.1, but is not yet CI-compiled or hardware-probed (F27). Vendor SDIO transport and the `0xf0f0f0f1 -> 0xf0f0f0f2 -> 0xf0f0f0ff` cali/ready handshake are verified against source and firmware; firmware delay/Q40 role are resolved. GNSS firmware literal `0xabf4c` ↔ system `0x40aabf4c` confirms the DRAM window mapping, while zero-gap/tail writes (Q32) still need hardware. Full WCN service stack, Wi-Fi/BT/FM userspace and GNSS calibration/IRQ paths are unported; camera/modem/ISP unstarted; 5.15 GKI modules cannot load on 7.1. See `docs/OPEN-SOURCE-VENDOR-BLOBS.md`. |
| Userspace (postmarketOS) | 30 | **WIP** | stock vendor ramdisk runs; eMMC branch adds ext4/f2fs/erofs, loop/dm, SELinux and cgroups; no postmarketOS rootfs yet |

---

## 2027-01-01 — session 48: open SC2355 SDIO WLAN combo checkpoint + branch organization

**State:** Local WLAN/WCN work committed and pushed to `origin/rmx3830/open-wcn`
(the canonical/default branch after this session); no hardware validation and
no new CI result yet.  All WLAN code is WIP: 76 files (30 `.c`, 44 `.h`, plus
`Kconfig`/`Makefile`) under `overlay/drivers/net/wireless/unisoc/wlan_combo/`,
with `GPL-2.0-only`/`GPL-2.0` SPDX notices preserved.  No firmware blob, INI or
vendor `.ko` was added.  Local checks: `git diff --check` clean (after
whitespace cleanup in new files), patch `0010` `git apply --check`
`PATCH0010_OK` in the staged fork copy, all new files have SPDX tags, and no
new binary/INI files in the tree.  Not compiled in Termux (no cross toolchain);
the push triggers GitHub Actions, which has not been observed here.

- **WCN core bridge:** exported `unisoc_wcn_core_is_attached()`,
  `unisoc_wcn_core_is_enabled()` and `unisoc_wcn_core_attach_generation()`;
  increment the generation on each successful attach so the WLAN/RF session
  resets cleanly; populate WLAN child devices from `unisoc_wcn_boot` and
  depopulate them on remove; reprobe `sprd,sc2355-sdio-wifi` after core
  attach; extended `wcn_sipc_chn_info`/`union wcn_chn_config` shared ABI.
- **WLAN integration:** added `CONFIG_UNISOC_WLAN_COMBO` (bool, cfg80211 +
  WCN core), patch `0010` to source the new Kconfig/Makefile under the fork's
  existing `WLAN_VENDOR_UNISOC` block, fragment config/CI required-config
  checks/object checks/QEMU registration marker, and the Hulk DTS WLAN child
  node.  `wcn_wlan_compat.c` bridges WCN channels/attach state; PCIe/SIPC/
  SC2332 branches remain compile-only stubs; `CONFIG_UCLAMP_TASK` is
  explicitly disabled while `sched_setattr()` and the normal compat path stay
  active.
- **7.1 adaptations already in the tree:** cfg80211 ops and vendor replies,
  deferred channel-switch notification via per-vif `wiphy_work` (avoids RX
  workqueue/wiphy lock deadlock), RTNL+wiphy lock ordering for interface add/
  delete, `dev_close()` before wiphy mutex in teardown, netdev lifetime via
  `needs_free_netdev`, scan/scheduled-scan stop/result APIs with reqid, vif
  ref drain before work cancellation, NPI attribute validation, chr headers,
  debugfs teardown, and bounds/locking fixes in compiled `rtt.c` even though
  RTT remains disabled.
- **Static audits:** arity audit `2918` calls / zero known prototype
  mismatches; callback type audit `205` assignments / zero mismatches / 20
  parser-unknowns manually reviewed.  Remaining risk is compile/runtime
  behavior, not a known API mismatch.
- **Branch organization:** set `rmx3830/open-wcn` as the canonical GitHub
  default branch; removed obsolete/superseded remote/local branches whose
  content is contained in `open-wcn` (`overlay`, `audio-thermal-wip`,
  `emmc-wip`, `full-live-wip`, `full-wip`, `pmic-extras`, `re-wcn`,
  `wdt-icnl9916c-test`; the stale `overlay` snapshot was not a direct ancestor
  but had no unique file content left); kept unmerged feature snapshots
  (`charger-live-wip`, `fb-fallback`, `fgu-wip`, `integration`,
  `panel-ft8057p`, `touch-live-wip`, `usb-wip`) and the legacy
  `wcn-readback-test` package-release trigger branch.  README,
  `docs/OPEN-SOURCE-VENDOR-BLOBS.md` and `agy.md` now reflect the active branch
  and WIP status.

**WIP / next:** watch the triggered CI compile of patch `0010` + WLAN code and
fix compile errors; then request tester dmesg/pstore/UART for WCN boot/card
scan/function-0 (Q35/Q41/Q42) and user-supplied firmware/INI via the extractor;
only after WCN core attach works on hardware test cfg80211 probe/scan/assoc.

---

## 2026-12-26 — session 47: WCN core integration + mailbox/SIPC review and wiring

**State:** Pushed to `origin/rmx3830/open-wcn` at `ca42fa3`; no hardware
test.  This slice compiles the previously untracked WCN core and
modem-groundwork drafts by wiring them into Kconfig/Makefile/fragment/CI,
and fixes review findings.  Local checks: patches 0004+0009 apply cleanly to
the pinned fork files; workflow YAML parses; no overlay path overwrites a base
kernel file; `git diff --check` clean.  No kernel build is possible in Termux,
so GitHub Actions was the compile test: first run `51953700150` failed only on
the SIPC include below, and run `51955856907` is **green** on `ca42fa3`
(config checks, arm64 build and QEMU virt smoke all passed; package-release is
skipped outside the release branch).

- **WCN core integration:** added `CONFIG_UNISOC_WCN_CORE` (built-in bool,
  depends on `UNISOC_WCN_BOOT`, default y); split the WCN Makefile objects so
  a boot-only module build does not link core; gated boot attach/detach with
  `IS_ENABLED(CONFIG_UNISOC_WCN_CORE)`; exported core
  attach/detach/register/unregister APIs.  Fragment enables
  `CONFIG_UNISOC_WCN_CORE=y`; CI checks the config and QEMU smoke checks
  `/sys/module/unisoc_wcn_core/parameters/enable`.
- **Mailbox R2:** moved the untracked draft from `overlay/drivers/mailbox/`
  to `overlay/drivers/mailbox/unisoc/` so it cannot overwrite the kernel's
  base `Kconfig`/`Makefile`; added patch `0009` to source/enter that directory.
  Review fixes: set `txdone_irq = true` (vendor/SIPC completion model),
  computed OOB outbox window as `outbox_base + SPRD_MBOX_SPAN * id`, allocated
  mailbox chans before requesting IRQs, and used `udelay(1)` in `flush()`.
  Added `OF` dependency; Kconfig remains tristate and is compile-only in the
  current fragment.
- **SIPC (`smsg`):** removed the uninitialized/unmapped ring side-write,
  completed TX via `mbox_chan_txdone()`/`mbox_flush()`, serialized RX cache
  reset in `ch_open`, added duplicate-destination `-EBUSY` check, and
  documented that only the 8-byte mailbox short-message path is implemented
  (no ring mapping/remote open/close/spipe/sbuf).  Added `OF` dependency and
  patch 0009 wiring for the directory.
- **Modem syscon helper:** added missing `linux/sprintf.h`/`linux/string.h`
  includes and fixed bool format argument; remains read-only on probe.
- **Fragment/CI:** enabled `CONFIG_MFD_SYSCON`, `CONFIG_UNISOC_MAILBOX_R2`,
  `CONFIG_UNISOC_SIPC`, `CONFIG_UNISOC_MODEM_LOADER`, `CONFIG_UNISOC_WCN_CORE`
  and added them to the CI required-config loop.  Current board DTS enables
  none of the mailbox/SIPC/modem nodes, so those drivers are compile-tested
  only.
- **Docs:** updated `agy.md` sections 16–18 and
  `docs/OPEN-SOURCE-VENDOR-BLOBS.md` with the current staging/limits.

- **CI result:** run `51953700150` compiled WCN boot/core but failed on an
  implicit `mbox_chan_txdone()` declaration in SIPC; fixed by including
  `<linux/mailbox_controller.h>` in `ca42fa3`.  Run `51955856907` then passed
  the arm64 build and QEMU virt smoke (including the new
  `unisoc-wcn-core object registered` marker).

**WIP / next:** CI is green; ask the tester for WCN dmesg/pstore/UART (card
scan, function-0, gate checks) and slot-B/COM5 confirmations.  Remaining code
work: WLAN service driver over the WCN core, mailbox RX FIFO/CPU-PM wake, SIPC
ring/smem + open/close handshake, staged modem control.

---

## 2026-12-25 — session 46: WCN core wired + Mailbox R2 driver drafted

- **WCN core:** Wired `unisoc_wcn_core_attach(wcn->dev)` / `unisoc_wcn_core_detach()` into `overlay/drivers/misc/unisoc_wcn/unisoc_wcn_boot.c` and added `unisoc_wcn_core.o` to `overlay/drivers/misc/unisoc_wcn/Makefile`; committed locally as `ccf0276` on `rmx3830/open-wcn` (not pushed, not yet CI-built).
- **Reverse-engineering notes:** Created `agy.md` (16 sections) consolidating UMW2652 vs SC2355 register maps, `sdio_int` bitfields, `bus_puh_t` packet framing, `wcn_sync_info_t`, `rf.h`/`gnss.h`/`slp_mgr.h`/`mem_pd_mgr.h`/`bufring.h`/`wcn_dump.h`, and modem mailbox/SIPC findings.
- **Modem prerequisite (Mailbox R2):** Verified UMS9230 uses `CONFIG_UNISOC_MAILBOX_R2=y` (`sprd_gki_sharkl6.fragment:267`) and `mailbox@641c0000` (`ums9230.dtsi:966`). Wrote minimal per-device Linux 7.1 controller `overlay/drivers/mailbox/unisoc-mailbox-r2.c` with `Kconfig` and `Makefile`. Patch `0009` to hook into the pinned fork's `drivers/mailbox/{Kconfig,Makefile}` and CI compile test are still pending.
- **Modem IPC layer (SIPC `smsg`):** Drafted minimal Linux 7.1 `overlay/drivers/misc/unisoc_sipc/{unisoc_sipc.h,unisoc_sipc.c,Kconfig,Makefile}` (`compatible = "sprd,sipc"`, 8-byte `unisoc_smsg`, `mbox_client` integration, `sprd,smem-info` parser, 256-entry RX cache). Ring-buffer `memremap`, Kconfig/Makefile patch hooks, and CI compile test are still pending.
- **Modem syscon controller:** Drafted minimal read-only `overlay/drivers/misc/unisoc_sipc/unisoc_modem_loader.c` (`CONFIG_UNISOC_MODEM_LOADER`, `compatible = "unisoc,modem"`, `syscon0..N`/`syscon-names` parser, `version`/`status` sysfs; no reset on probe).

## 2026-12-25 — session 45: CI build test + QEMU virt VM smoke test

**State:** The open source WCN work package was pushed to `origin/rmx3830/open-wcn`
and tested in GitHub Actions.  The first builds failed before compiling because
Codeberg's git upload-pack returned HTTP 504 packing the pinned kernel tree.
The workflow now downloads Codeberg's archive of the exact pinned commit and
verifies the extracted git tree hash
(`0e8c57bfd86e334962252a201fe6b8ac8f3a437b`) before applying the overlay.  The
resulting build is green: both `ums9230-hulk.dtb` and
`ums9230-hulk-icnl9916c.dtb` plus arm64 `Image` were built and the existing
check-hulk-dtb/LK overlay checks passed.  WCN `unisoc_wcn_boot.o` and patched
`sdhci-sprd.o` compiled without warnings; pre-existing focaltech touchscreen
missing-prototype warnings remain.

**VM/simulation test:** Added a QEMU `virt` boot smoke test to the CI workflow.
The runner is x86_64, so the initramfs must not use the host busybox; a small
freestanding arm64 init (`scripts/vm-sim-init.c`, raw Linux syscalls) mounts
proc/sys/dev, checks `/sys/bus/platform/drivers/unisoc-wcn-boot`, reads all
nine WCN module parameters, reports `/sys/firmware/devicetree/base/model`, and
powers the VM off.  The CI image enables PL011 console in CI only for this
boot test.

- CI run `51821173409` (commit `2da9187`, `workflow_dispatch`/push branch
  `rmx3830/open-wcn`) completed **success** at 2026-12-25 17:29:41 UTC.
  QEMU exited 0; guest reported `Linux version 7.1.0-rc1 ... Ubuntu clang
  18.1.3`, `VM_SIM_MODEL linux,dummy-virt`, `unisoc-wcn-boot driver registered`,
  and all nine parameters (`auto_power`, `sdio_transport`, `sdio_readback`,
  `pub_int_en0`, `gnss_readback`, `gnss_upload`, `gnss_start`,
  `upload_firmware`, `start_core`) as `N` (default off).
- Independently booted the same CI-built Image locally with Termux QEMU
  (`qemu-system-aarch64 -machine virt -cpu cortex-a53 -nic none -nographic`,
  freestanding initramfs) and observed the same markers and clean powerdown
  (`qemu rc=0`); local artifact downloaded from run `51819708398` was used
  before the final workflow re-run.
- CI build artifacts from run `51821173409` are available on the run page;
  the release job was correctly skipped because this is not the release branch.
  No tags/releases were created or changed.

### Limits / next

- QEMU `virt` has no Marlin3 Lite SDIO device model, so this VM test proves
  kernel boot, driver registration/linkage and default-off module gating; it
  does **not** execute `unisoc_wcn_scan_work()`, function-0 FBR/AON access, or
  firmware upload.  Hardware validation still needs the tester's dmesg/pstore
  from a flashed kernel, and vendor firmware remains owner-supplied/not stored
  in git.
- Existing hardware open items (panel visual artifact, pstore capture, WCN
  scan/readback) are unchanged.

## 2026-12-25 — session 44: open-source WCN host scan, function-0 cleanup, license/docs

**State:** The user asked what still needs work for vendor blobs and to make the
work open source.  This session finishes the static open-source WCN boot-stage
cleanup on local branch `rmx3830/open-wcn` (from `bef35c0`): public SDIO
function-0 access, SDIO card scan after WCN power-on, the SDIO-only
`sdhci-sprd` no-polling patch, root GPL-2.0 license and a read-only firmware
pull helper.  No kernel build (Termux has no cross toolchain), no CI run, no
hardware test, no flash and no push/release.  Full open-source remaining work
is mapped in `docs/OPEN-SOURCE-VENDOR-BLOBS.md`.

### Changed

- `overlay/drivers/misc/unisoc_wcn/unisoc_wcn_boot.c`:
  - removes the fake `struct sdio_func *func0`; sets
    `MMC_QUIRK_LENIENT_FN0` on the card in SDIO probe and uses public
    `sdio_f0_readb()` / `sdio_f0_writeb()` for FBR 0x15c..0x15f, AON
    PUB_INT_EN0 0x1c0 and CCCR abort 0x06 (Q37 resolved statically);
  - adds `unisoc_wcn_get_mmc_host()` (walks the `sdhci-name` platform device's
    children for the `mmcN` class device and pins its devref) and
    `unisoc_wcn_scan_work()` (retries 100 × 50 ms, then calls
    `mmc_detect_change(host, 0)`) and schedules it after successful
    `auto_power` when `sdio_transport` is enabled;
  - cancels the scan work and drops the host reference on remove.
- `overlay/patches/0008-mmc-sdhci-sprd-no-card-polling-sdio.patch` (new):
  `sdhci_sprd_probe()` clears `MMC_CAP_NEEDS_POLL` when the controller has
  both `MMC_CAP2_NO_SD` and `MMC_CAP2_NO_MMC`, matching E5 commit
  `026df1451491`; this is the first polling-free SDIO-only host path.
- `overlay/arch/arm64/boot/dts/sprd/ums9230-hulk.dts`: comment updated for
  the new scan path; `broken-cd` is kept as a polling fallback for kernels
  without patch 0008 (with patch it is cleared).
- `.github/workflows/build-ums9230-fork.yml`: after applying overlay patches,
  asserts `MMC_CAP2_NO_SD` is present in `sdhci-sprd.c`.
- `LICENSE` (new): GPL-2.0-only text for original repo code, scripts and
  docs; `README.md` now states the license and proprietary-firmware boundary.
- `docs/OPEN-SOURCE-VENDOR-BLOBS.md` (new): open drivers vs proprietary
  firmware table, what is open now, remaining work per WCN/GPU/camera/modem
  with Q references, owner reproduction commands and license rules.
- `docs/FIRMWARE-MANIFEST.md`, `README.md`: document the new helper.
- `scripts/pull-firmware.py` (new): read-only `adb exec-out ... cat` pull of
  the manifest's verified stock paths into ignored `work/re/wcn`, verifying
  exact size and SHA-256; skips vendor `.ko` files, never writes to the phone.

### Verification (static, no build)

- `git diff --check` clean; no `func0`/`sdio_writeb()`/`sdio_readb()` usage
  remains in the WCN driver.
- `patch -p1 --dry-run` applies patch 0008 to a clean
  `fork-base-src/drivers/mmc/host/sdhci-sprd.c` from `git show HEAD`.
- `gcc -E -nostdinc -undef -D__DTS__` + `dtc -@` builds both
  `ums9230-hulk.dtb` and `ums9230-hulk-icnl9916c.dtb`; both have 63 overlay
  labels and `fdtoverlay` with `work/hulk.dtbo` exits 0.
- `python3 -m py_compile scripts/pull-firmware.py`; fake-adb pull test
  verifies `wcnmodem.bin` byte-for-byte and rejects a wrong-size output;
  YAML parsing of `.github/workflows/build-ums9230-fork.yml` succeeds.
- Limits: the kernel code has not been compiled or run.  `Q35`, `Q38`, `Q41`,
  `Q42`, `Q45`, `Q56` and the rest of the WCN hardware path remain open.

### Next (CI/hardware)

1. When Codeberg fetch recovers, run CI on `rmx3830/open-wcn`; confirm patch
   0008 builds and `CONFIG_UNISOC_WCN_BOOT=y` compiles with no warnings.
2. Tester: package a readback image with the WCN cmdline gates, capture
   dmesg/pstore and report `SDIO card ... found`, `requesting SDIO card scan`
   and the readback registers (Q35/Q38/Q41/Q42/Q56).
3. Then continue with GNSS calibration/power-domain close (Q43) or the first
   open WLAN/BT core merge (Q45) using hardware evidence; keep firmware blobs
   owner-supplied through `scripts/pull-firmware.py` + `extract-firmware.py`.

---

## 2026-12-20 — session 43: boot watchdog keepalive, pstore v2, unit-2 panel DTB

**State:** Prepared the watchdog keepalive, the early-pstore capture fix and a
second board DTB for the ChipOne ICNL9916C-INX panel.  No kernel build (Termux
has no cross toolchain), no hardware test, no flash and no push/release.

### Changed

- `overlay/arch/arm64/configs/ums9230-hulk.fragment`: adds
  `CONFIG_WATCHDOG`, `CONFIG_WATCHDOG_HANDLE_BOOT_ENABLED`,
  `CONFIG_SPRD_WATCHDOG` and
  `CONFIG_DRM_PANEL_CHIPONE_ICNL9916C_INX_720_1600`.
- `overlay/patches/0006-watchdog-sprd-handle-boot-enabled.patch` (new):
  `sprd_wdt_probe()` checks `SPRD_WDT_CNT_EN_BIT`; if LK already started the
  timer it sets `WDOG_HW_RUNNING`, reloads the DT timeout and clears stale
  reset/interrupt bits.  Adds a `ping` op so the watchdog core keeps the
  boot-enabled timer alive until userspace opens `/dev/watchdog`.
- `overlay/patches/0007-drm-panel-add-chipone-icnl9916c-inx.patch` (new):
  adds `panel-chipone-icnl9916c-inx-720x1600.c`,
  `CONFIG_DRM_PANEL_CHIPONE_ICNL9916C_INX_720_1600` and its Makefile entry.
  The driver uses the C51 vendor parameters (168 MHz, hfp/hbp 72/176,
  vfp/vbp 1020/248, 4 lanes RGB888, 1.008 Gbps HS), the exact vendor init and
  CABC tables, optional `reset-gpios`/`resets`, and optional I2C4 0x3e power
  writes.  `probe()` succeeds without any reset source.
- `overlay/patches/0005-dts-rename-hulk-overlay-target-labels.patch`:
  regenerated to also update `ums9230-reeder-s19mps.dts` (`&hsphy`, `&usb`,
  `i2c2` alias) for the renamed `hsphy_main`/`usb_main`/`i2c2_main` labels;
  without this the fork's `dtbs` target fails on the Reeder board.
- `overlay/arch/arm64/boot/dts/sprd/ums9230-hulk.dts`: labels the DSI panel
  node `dsi_panel` so the variant DTB can override only its compatible.
- `overlay/arch/arm64/boot/dts/sprd/ums9230-hulk-icnl9916c.dts` (new):
  includes the FT8057P-S board DTS, switches the panel to
  `chipone,icnl9916c-inx-720x1600-panel`, enables `i2c4` and points the panel
  at `panel-power-i2c = <&i2c4>` / address `0x3e`.
- `.github/workflows/build-ums9230-fork.yml`: builds both DTBs with `-@`
  (`DTC_FLAGS_<target-stem>`, i.e. no `.dtb` suffix), verifies both root
  properties and both 63-label overlay symbol sets, gates the watchdog and
  ICNL9916C configs, and uploads both DTBs.
- `scripts/make-pstore-diag-vendor-boot.sh`: the wrapper now finds
  `metadata` from `/sys/block/mmcblk0/mmcblk0p*/uevent`
  (`PARTNAME=metadata`), `mknod`s the device from sysfs when needed, falls
  back to `mmcblk0p55`, mounts ext4 then f2fs, dumps pstore + dmesg +
  `/proc/cmdline`, syncs and unmounts before `exec /system/bin/init`.
- `scripts/parse-sysdumpdb.py` (new): offline scanner for the raw 10 MiB
  sysdumpdb image (zlib/gzip streams, kernel version, panic/watchdog strings,
  per-stream text output).
- `docs/PSTORE-DIAG.md`, `docs/DEVICE-FACTS.md`: v2 wrapper behaviour,
  sysdumpdb parsing and the ICNL9916C-INX vendor parameters.

### Verification (static, no build)

- Patches apply sequentially (`0001 -> 0005 -> 0006 -> 0007`) in a subset
  tree: 0001 shifts the panel Kconfig/Makefile context for 0007, and 0005
  now also renames the Reeder DTS references so the fork's `dtbs` target no
  longer fails on `ums9230-reeder-s19mps.dts`.  Base files came from the
  sparse `fork-base-src` via `git show`.
- `gcc -E ... -D__DTS__` + `dtc -@` builds both
  `ums9230-hulk.dtb` (66,261 B) and `ums9230-hulk-icnl9916c.dtb` (66,330 B);
  only the pre-existing dtsi warnings appear.
- `check-hulk-dtb.py --symbols-file` passes on both (63 labels); with
  `--overlay work/hulk.dtbo`, `fdtoverlay` exits 0 on both (merged trees
  143,797 B / 143,870 B).
- `fdtget` confirms `sprd,sc-id = "ums9230 1000 1000"` on both, the FT8057P-S
  compatible on `ums9230-hulk.dtb`, the ICNL9916C-INX compatible on
  `ums9230-hulk-icnl9916c.dtb`, and `i2c4` `okay` only in the latter.
- `sh -n` on the repacker and on the extracted `/init` wrapper;
  `python3 -m py_compile scripts/parse-sysdumpdb.py`; the parser was also run
  on a synthetic dump containing a zlib-compressed kernel log; `git diff
  --check` is clean.

### Next (build/test)

1. Let CI build both DTBs; check `CONFIG_SPRD_WATCHDOG=y` and
   `CONFIG_DRM_PANEL_CHIPONE_ICNL9916C_INX_720_1600=y` in the uploaded
   `.config`.
2. Unit 2 (ID41): package with the ICNL DTB, e.g.
   `scripts/package-wcn-test.sh --kernel Image --dtb ums9230-hulk-icnl9916c.dtb --vendor-boot vendor_boot.img`.
   Unit 1 (ID23) keeps `ums9230-hulk.dtb`.  Flash only `boot`/`vendor_boot`.
3. After boot, check `dmesg | grep -iE 'watchdog|icnl9916'`, the panel output
   and `/sys/class/watchdog/watchdog0/state`; the expected result is no reset
   after the former watchdog interval.
4. Rebuild the pstore diagnostic vendor_boot with the v2 repacker, flash it
   with the matching boot image, then pull `/metadata/pstore-diag` and any
   `sysdumpdb` dump; parse the latter with `scripts/parse-sysdumpdb.py`.

---

## 2026-12-19 — session 42: Step-B/Step-C LK logs; both image handoffs started

**State:** Reviewed `step-B-uboot-log.txt` (14,070,673 B, 252,144 lines) and
`step-C-uboot-log.txt` (14,136,306 B, 253,051 lines), with their 16 MiB
zero-padded raw siblings. Both are LK stored logs, not UART/U-Boot captures:
266 LK sections each, zero `U-Boot`, `bootflow`, `extlinux` or
`Linux version 7.` lines. The tester's artifact photo is from the C work.

### Verified

- Unit under test is unit 2 (`lcd_id=ID41`,
  `lcd_icnl9916c_inx_mipi_hd`, `rfboard.id=2`), slot `_a`.
- Step-B log: at `2026-12-19_18-08:13` LK loaded header-v4 `boot_a` with
  kernel 436,984 B and dummy ramdisk 4,096 B (the U-Boot chainload
  `boot_a.img`) and logged
  `[start_linux] start linux at PC:0x80080000, dt_addr:0x9df00000`.
  This closes the "does LK chainload U-Boot" half of Q47; U-Boot's own
  SD/eMMC/framebuffer/kernel behavior is still unverified.
- Step-C log: at `2026-12-19_20-11-27` LK loaded `boot_a` kernel
  13,146,624 B + zero ramdisk and `vendor_boot` ramdisk 36,140,521 B / dt
  65,885 B, then started Linux at the same PC/dt address. These are exactly
  the final bundle sizes (kernel sha256 `f16fdcee…`, vendor DTB
  `0a398eca…`). **The final C images were loaded and started on hardware.**
- The 20:10:42 cycle before C loaded the stock 44,050,944 B kernel; the
  20:11:24 LK entry reports a pending hardware-watchdog reset
  (`raw rst_mode is 2040`, `rst_mode==40`, `hw watchdog rst int pending`).
- After C start the next LK record has RTC 1970, `hw_rst_mode==80`, raw
  reset mode 0 and no watchdog pending, but the circular log wraps into older
  records; C's reset cause is not established.
- At `20:16:11` a download-mode boot wrote slot-B `boot_b`, `dtbo_b`,
  `vbmeta_b`, `vendor_boot_b` and rebooted; confirm it was a stock restore
  and keep vbmeta untouched.
- Unit 2 slot-A stock sizes (`boot` kernel 44,050,944 B; `vendor_boot`
  ramdisk 36,175,139 B / dt 135,107 B) differ from the unit-1 `~/bo` dump;
  take a fresh unit-2 backup before treating them as identical.
- All 8 minidump `Linux version` lines are 5.15.211 GrayRavens builds; no
  7.1 version or pstore record is present.
- New log `uboot-log (1).txt` (14,246,347 B, 254,172 lines) shows the
  diagnostic bundle was actually started: at `2026-12-20_00-32:25`,
  `00-37:28` and `00-42:31` LK loaded kernel 13,146,624 B and vendor_boot
  ramdisk 32,136,922 B / dt 65,885 B (the CI diagnostic ramdisk), with
  `start_linux` at `0x80080000`. The 00:37 and 00:42 boots report
  `bootcause="Reboot due to sysdump finish"`, i.e. a crash dump was taken.
- `diagnostic-list.txt` contains `NO_DIAG_DIRECTORY` and an empty
  `/sys/fs/pstore` listing. The wrapper therefore either never reached init,
  or could not mount metadata (it runs before Android init creates
  `/dev/block/by-name`), so no `/metadata/pstore-diag` exists. The empty
  pstore does **not** prove the kernel produced no log.
- `sysdumpdb.bin` (10,485,760 B) was pulled. It contains a
  `dump_report.txt` timestamped `2026-12-20_00-42-27`, but the decompressed
  kernel-log sections are a **5.15.211 GrayRavens** Oops
  (`kfree`/`security_task_free`, module-version mismatch messages), not a
  7.1 log. `metadata-partition.txt` confirms
  `/dev/block/by-name/metadata -> /dev/block/mmcblk0p55`.
- The repacker was updated to fall back to `/dev/block/mmcblk0p55` when
  `by-name` is absent. Local v2 vendor_boot sha256 is
  `fe031f93fb15869fad3b1817c0d608e8c2dbd9de37c10a20463823c522f9fdc3`;
  it is not released yet.

**Prepared:** `scripts/make-pstore-diag-vendor-boot.sh` (with
`docs/PSTORE-DIAG.md`). It repacks an existing `vendor_boot.img` after
replacing the stock vendor-ramdisk `/init` with a wrapper that copies
`/sys/fs/pstore/*`, `dmesg` and `/proc/cmdline` to `/metadata/pstore-diag`
before exec'ing the real `/system/bin/init`. Local output
`out/pstore-diag/vendor_boot.img` is 100 MiB, sha256
`ad3d56b5b629a605e4392c60ba2d475e8c7e19d5697a9f7acaee458f39172512`, built from the
final Step-C vendor_boot; the CI bundle was later started on hardware (see
above), while this local copy was not flashed.

**Published:** source-only pre-release
`c51-pstore-diag-20261219` (tag `ae6e390`) with the repacker and
`PSTORE-DIAG.md`, then the CI-built full bundle
`c51-pstore-diag-bundle-20261219` from workflow run `50500723085`:
`c51-pstore-diag-bundle.zip` is 38,039,353 B, sha256
`799ccd17088ea9b5017ed0ba72cd0b153f36f1f7556fc8ca1c6b9ec506615248`; inside,
`boot.img` is `609a7d52…` and diagnostic `vendor_boot.img` is `3c7429c7…`.
The bundle workflow downloads the matching Step-C images, repacks the
vendor_boot, and creates an immutable pre-release; it never flashes.

**WIP:** The photo (slot A) shows the LK Android splash at the bottom with
garbled text-like bands across the top third. It is consistent with the 7.1
early display path (or a broken framebuffer console), but both LK logs end at
the kernel handoff. A repeat C run with COM5 at 921600 8N1 received 0 bytes.
The diagnostic vendor_boot started 3× and the last two boots ended in
`Reboot due to sysdump finish`, but `/metadata/pstore-diag` does not exist and
pstore is empty; the wrapper either did not reach init or could not mount
metadata before `by-name` existed. Our branch still has only the FT8057P-S
panel driver while this unit is ICNL9916C INX (Q53/Q56).

**Next:** either read pstore from TWRP first, or cut a v2 diagnostic bundle
from the updated repacker and retest. If `/metadata/pstore-diag` appears,
pull it; if it still does not, the kernel likely dies before init and we need
a different early-log path. Then fix the specific display/panel/watchdog
fault. No kernel/DTS change in this session; docs and the diagnostic repack
script only.

---

## 2026-12-19 — session 41: Nura repo TODO + timeline, safe vbmeta default

**State:** Worked in `~/nura-realme-c51` as requested.  Added
`docs/TODO.md` (decision gates D1–D5, build hygiene, first boot, pmaports,
hardware, 7.1 convergence, daily-driver gaps) and `docs/TIMELINE.md`
(P0–P6 with 2026-12-19 → 2027-03-31 target windows, exit gates, critical
path and slip risks).  Linked both from that repo's README/STATUS/BUILD.

**Safety change:** `tools/build-init-boot.sh` no longer patches vbmeta by
default.  `PATCH_VBMETA=1` is an explicit, test-only opt-in; the default
build validates the stock init_boot as header v4 and leaves verification
enabled.  This matches the kernel-port rule (never flash or disable vbmeta)
and is untested on hardware.

**Cross-link:** this repo's `README.md` now lists the Nura repo, and
`docs/RESEARCH-NURA.md` points at its TODO/timeline.  No kernel, DTS or
config change in this session; no release.  Nura commit `558864a`; both
repos pushed (`rmx3830/wcn-readback-test`, `main`).

---

## 2026-12-19 — session 40: local Nura repo audit + AP EIC config fix

**State:** User pointed at `~/nura-realme-c51` (`CodeVortax/nura-realme-c51`
@ `12bd5e7`), a pre-existing vendor-5.15 Nura skeleton.  Audited it; no
device access, no flash, no build.  It takes the opposite approach (stock
5.15 kernel + vendor `.ko`s + `init_boot` + patched vbmeta) and nothing has
booted.  Adopted its vendor module load order as an in-tree checklist and
found a real gap from session 38: the new sdio0
`cd-gpios = <&eic_sync 35 ...>` needs `CONFIG_GPIO_EIC_SPRD`, which the
fragment did not enable.  Added it.

### Findings

- Mainline has no `sprd-bc1p2`, `sprd_usbpinmux`, `phy-sprd-commonphy` or
  `phy-sprd-qogirl6` drivers (USB PHY is `phy-sprd-usb2`); `MMC_HSQ` is
  selected by `MMC_SDHCI_SPRD`; `mmc_swcq` is vendor-only.  All other
  stock modules have mainline equivalents already enabled in the fragment.
- Nura's vbmeta patch (`flags=3`), `misc` BCAB slot-switch helper and
  `init_boot` flashing flow are explicitly **not** reused; our workflow
  stays fastboot-only with vbmeta untouched.
- Its `tools/initramfs/init` (USB NCM + telnet + `/dev/watchdog` ping) is
  a candidate userspace milestone once our kernel boots, after adapting
  away from the vendor module assumptions.
- Details recorded in `docs/RESEARCH-NURA.md`.

---

## 2026-12-19 — session 39: publish `c51-test-bundle-20261219` (was draft)

**State:** User asked to publish the release.  The GitHub release had been
left in draft state (`publishedAt: null`, tag not on remote).  All five
uploaded assets were verified against local `out/tester-bundle-20261219/`
sha256 first, then release id `488592665` was PATCHed to `draft=false,
prerelease=true`.  Verified `refs/tags/c51-test-bundle-20261219` ->
`e71edb49807f6e2e609d5bf6be1108715c6fa945`, anonymous API HTTP 200, and all
five asset digests unchanged.  `c51-test-bundle-20261218` and rolling
`wcn-readback-test` were not touched.  No kernel/DTB rebuild; local commits
`d67a3cc` and `a73c74b` remain unpushed.

---

## 2026-12-19 — session 38: Jolla C2/Reeder reference follow-up (FGU, SD, panel, touch)

**State:** User asked what else can be adapted from the discovered Jolla C2
(Reeder S19 Max Pro S, `ums9230-reeder-s19mps.dts`) port.  No device access,
no flashing, no kernel/CI build, nothing published.  Two verified gap fixes
were added to the board DTS (FGU calibration/supply, SD card node); the
panel/touch differences were audited and recorded for the next build.

### Adapted from Jolla C2 (verified against our stock dump)

- **FGU (`&sc2730_fgu`).** Jolla/Reeder adds
  `sprd,calib-resistance-micro-ohms = <4850>` and
  `power-supplies = <&bq25601_charger>`.  The mainline driver
  (`drivers/power/supply/sc27xx_fuel_gauge.c`) fails probe without the
  calibration property and reads the charger state through the power-supply
  core using `power-supplies`.  For the C51 the stock merged DTB
  (`work/board-hulk.dtb`, `work/board-hulk.dts`) has
  `sprd,calib-resistance-micro-ohms = <0x1388>` (5000 uOhm, not 4850) and
  the board charger is the SGM41512 on i2c2 0x6b.  `ums9230-hulk.dts` now
  sets `sprd,calib-resistance-micro-ohms = <5000>` and
  `power-supplies = <&sgm41512>`; the SGM41512 driver registers
  `sgm41512-charger`.
- **SD card (`&sdio0`).** Jolla/Reeder enables `sdio0` with
  `vddsdcore`/`vddsdio`, 4-bit bus, UHS SDR104/SDR50 and `cd-gpios`.  Our
  board DTS previously left `sdio0` disabled even though the stock C51 DTB
  enables it.  Added `&sdio0` with the C51 stock PHY delays
  (sdr104 `<0x7f 0x73 0x72 0x72>`, sdr50 `<0x6e 0x7f 0x01 0x01>`,
  highspeed/legacy `<0x7f 0x1a 0x9a 0x9a>`), `no-sdio`/`no-mmc`,
  `sd-uhs-sdr104`/`sd-uhs-sdr50`, and
  `cd-gpios = <&eic_sync 35 GPIO_ACTIVE_HIGH>` taken from stock Hulk overlay
  `fragment@10` (Jolla uses `eic_async` 35; the controller differs on C51).

### Audited from Jolla C2, not copied (differences/open)

- **Panel.** The Jolla C2 driver `panel-chipone-icnl9916-720x1600.c`
  (`chipone,icnl9916-720x1600-panel`,
  `CONFIG_DRM_PANEL_CHIPONE_ICNL9916_720_1600`) is the same IC family as the
  tester's `lcd_icnl9916c_inx_mipi_hd`, but it is a **different panel
  variant**: Jolla uses a 96 MHz clock, hfp/hbp 70/80, vfp/vbp 180/32 and
  its own init sequence (C1 `00 20 20 b4...`); the C51 stock panel is
  168 MHz, hfp/hbp 72/176, vfp/vbp 1020/248 (timing0) and init C1
  `00 f8 20 54...` plus CABC commands.  The Jolla init table cannot be
  copied; its driver skeleton is a template for a C51 ICNL9916C-INX driver
  generated from
  `vendor-kernel-5.15/arch/arm64/boot/dts/sprd/lcd/lcd_icnl9916c_inx_mipi_hd.dtsi`.
  The Jolla driver also requires a reset controller (`resets`), while its
  Reeder DT supplies only `reset-gpios`; the C51 stock panel dtsi has no
  reset GPIO (panel power via i2c4 0x3e).  Not built this session.
- **Touch.** Jolla uses `chipone_icnl9916.c` on i2c3 0x48; the C51 stock
  touch node is SPI3 (GPIO 144 IRQ / 146 reset) with a multi-compatible
  string and a `chipone-tddi-modules` entry.  The mainline driver is I2C, so
  not directly reusable; the tester IC-panel unit's touch IC is still
  unconfirmed (open question).
- **Audio/modem.** Jolla's sound node has `pin-switches = "Speaker"`,
  `aux-devs = <&modem_dai>, <&speaker_amp>` and a voice DAI link.  The C51
  has no speaker amp in the stock DT (verified earlier); modem/SIPC nodes
  and `modem_dai` remain for F15.
- **`&cpufreq` `sprd,soc-version`** stays unset: Jolla's `0x36303654` is
  T606; the C51 T612 value is unknown.
- **`&vddkpled` always-on** is Jolla-specific (proximity sensor), not in
  the stock C51 DTB; skipped.

### Validation

- Built the board DTB with `cpp` + `dtc -@` from the pinned fork dtsi +
  patch 0005 + updated board DTS: 66,201 B, 63 overlay labels/phandles;
  `check-hulk-dtb.py --overlay work/hulk.dtbo` and
  `--symbols-file scripts/tools/hulk-dtbo-symbols.txt` pass; `fdtoverlay`
  merge 143,749 B rc 0.  The merged tree keeps
  `sprd,calib-resistance-micro-ohms = <0x1388>`,
  `power-supplies = <&sgm41512>` and sdio0
  `cd-gpios = <&eic_sync 35 GPIO_ACTIVE_HIGH>` with the C51 delays.
  `git diff --check` clean.  No kernel rebuild, no release; CI still
  blocked on the Codeberg fork fetch failure.

### Next

- Build a C51 ICNL9916C-INX panel driver (init/timings from the vendor
  dtsi) or ship both FT8057P-S and ICNL9916C DTBs once the tester unit's
  `/proc/cmdline` `lcd_id` is confirmed.
- Add `CONFIG_SPRD_WATCHDOG=y` plus a probe patch setting
  `WDOG_HW_RUNNING` (or stopping the bootloader WDT).
- Ask the tester for the IC-panel unit's touch controller and pstore/log
  from the published `c51-test-bundle-20261219` ladder.

---

## 2026-12-19 — session 37: second-pass log review (panel variant, WDT, Q7/Q51)

**State:** User asked for another look at the same
`/storage/emulated/0/Download/Telegram/uboot-log.txt` (sha256 `a267f1d3…`,
identical to `work/uboot-log.txt`, 251,422 lines).  No device access, no
flashing, no rebuild, nothing published.  Three open questions answered and
one panel mismatch found.

### New findings (verified from the log and source)

- **Q51 answered:** the two `0xc175` (49,525 B) DTB loads are an earlier DTB
  whose root `sprd,sc-id` was malformed: LK logs `Property sprd,sc-id is not
  formatted correctly` → `No matching DTB could be found` → `load dt error!`
  → `panic (caller …): kernel_dtb_parse thread is error` → LK register dump
  (`elr 0x0`).  They are rejected-DTB panics, not successful boots.
- **Q7 answered:** in valid-DTB boots LK logs `/memory nodeoffset = 156108,
  ddr_base: 0x80000000, ddr_size: 0xfffff000` (plus
  `androidboot.ddr_size=4096M`), so LK does find and fix up `/memory` when
  the FDT is valid (failing boots show `nodeoffset = -9`).  The
  `no auto memory region, no need fixup memory region` line is about the
  base-DTB memory-region step and appears before the dtbo merge.
- **Q52 evidence (watchdog reset now proven, cause of ~5 min reset still to
  measure):** every boot cmdline carries `sprdboot.wdten=e551`; LK logs `wdt
  was enabled by miscdata` 134×; LK stops the WDT only in recovery/fastboot
  (`Watch Dog Trace: WDG_TimerStop`).  All **190/190** `jump to kernel`
  events are followed on the next boot by `hw watchdog int raw status 0x8`
  (161×, = `SPRD_WDT_RST_RAW_BIT`) / `hw watchdog rst int pending`,
  `rst_mode=0x1b` (27, `(27)-(abnormal mode)`) and `Boot failure triggered by
  reboot`.  So the phone is reset by the hardware watchdog after LK jumps.
  Our kernel has no watchdog driver for it: `CONFIG_SPRD_WATCHDOG` is not in
  the arm64 defconfig or `ums9230-hulk.fragment`; the fork's
  `drivers/watchdog/sprd_wdt.c` matches `sprd,sp9860-wdt` and the fork dtsi
  has `watchdog@644e0000` with `timeout-sec = <12>` (stock `0x0c`).
  Important: enabling the driver alone is **not** enough — `sprd_wdt_probe()`
  never sets `WDOG_HW_RUNNING`, and the watchdog core only pings a
  boot-enabled WDT when `watchdog_hw_running()` is true (the
  `WATCHDOG_HANDLE_BOOT_ENABLED` default-y path is gated on that bit).  A
  small probe patch (detect `SPRD_WDT_CNT_EN_BIT` and set `WDOG_HW_RUNNING`,
  or stop it explicitly) is needed; exact LK/miscdata timeout vs the DT's 12 s
  is still unknown.
- **Panel mismatch (new, Q53):** every one of the 64 bootarg instances in
  this log reports `lcd_id=ID41 lcd_name=lcd_icnl9916c_inx_mipi_hd
  lcd_size=1600x720 logo_bpix=24`, and LK's sprdfb probe logs
  `lcd_icnl9916c_inx_mipi_hd read id success` (the `ld_hjc` and `hjc_cd`
  variants fail read-id).  The live device dump behind Q1
  (`lcd_id=ID23`, `lcd_ft8057p_s_ld_mipi_hd`, `rfboard.id=1`,
  `slot_suffix=_b`) does not match this log unit (`rfboard.id=2`,
  `slot_suffix=_a`) — likely two different C51 hardware units.  Our board DTS
  panel node is `focaltech,ft8057p-s-720x1600-panel` and the fragment only
  enables `CONFIG_DRM_PANEL_FOCALTECH_FT8057P_S_720_1600`; the fork already
  carries `panel-chipone-icnl9916-720x1600.c` (`chipone,icnl9916-720x1600-panel`,
  `CONFIG_DRM_PANEL_CHIPONE_ICNL9916_720_1600`).  The tester unit will not
  bring up the panel with the current DTB/config.
- **Overlay revision:** the device applies `entry id 0x410000, offset
  0x246e03, size 0x17607` (95,751 B, 64×), larger than the 94,965 B extract
  in `work/hulk.dtbo`.  All five extracted `id4259840` revisions have the
  identical 63-label `__fixups__` set, so the symbol gate still matches; the
  newer size is recorded as residual risk (Q55).
- **Misc:** `setup log index fail!` also appears in a valid stock-DTB boot
  (benign, not part of the FDT failure chain).  Normal-boot `lcd_base` is
  `0x9caa8000` (matches our framebuffer region); `0x9cf0d000` appears with
  `sprdboot.mode=fastboot`, `0` early.  There are zero `U-Boot`/`bootflow`/
  `extlinux` lines and zero `Linux version 7.` lines in this log (only the
  5.15 minidump headers): step B was not exercised and no 7.1 kernel output
  was ever captured.

### Checks run

- `sha256sum`, `grep -c`, `sed` context reads, `fdtget -p /__fixups__` on all
  five `overlay-*-id4259840-rev0.dtb` extracts plus `work/hulk.dtbo`;
  `git -C fork-base-src show` on `sprd_wdt.c`, watchdog Kconfig/core,
  `panel-chipone-icnl9916-720x1600.c`; `git ls-tree` panel drivers.

### Next (not built)

- Switch the board DTS panel compatible to `chipone,icnl9916-720x1600-panel`
  and enable `CONFIG_DRM_PANEL_CHIPONE_ICNL9916_720_1600` (or keep both DTBs),
  after confirming with the tester which `lcd_id` the unit under test reports.
- Add the watchdog driver config plus the probe `WDOG_HW_RUNNING` fix so the
  kernel pings the bootloader-enabled WDT; keep `Q52` timeout open until a
  boot log with earlycon shows the reset is gone.

---

## 2026-12-19 — session 36: publish `c51-test-bundle-20261219`

**State:** User asked to publish.  Pushed `e71edb4` to
`origin/rmx3830/wcn-readback-test` and created a new immutable pre-release,
**[c51-test-bundle-20261219](https://github.com/CodeVortax/kernel-port/releases/tag/c51-test-bundle-20261219)**,
targeting full commit `e71edb49807f6e2e609d5bf6be1108715c6fa945`.
`c51-test-bundle-20261218` and rolling `wcn-readback-test` were not modified.

### Published assets (remote digests verified)

| asset | sha256 |
|---|---|
| `START-HERE.md` | `c2594feffe51489e02c821624eea1f4fccf01bd21512d1cd0ea19688b721b4a5` |
| `step-B-chainload-boot.zip` | `67623bd44edc9e669cdaa4440ef14ac6ef68f31c4d8c244531eb7a43687c78bb` |
| `step-C-kernel-test.zip` | `3398f1b08aec3a755ab9807f6a0d6541c5cf13712be41c609984419dcb935259` |
| `sd-card-payload.zip` | `2f9e3411775cc269387b4e3411eee215d8fecab1d109941a804c8fa471954ace` |
| `SHA256SUMS` | `29ac0e3d3a25c29a22226a18f919607cdeb9d6897a3c465281b9fd4e5771da5b` |

`gh release create` timed out while uploading the 39 MB step-C asset; the
release existed with the other four assets, and `gh release upload` completed
step C afterwards.  Remote asset digests, sizes and `state=uploaded` were
re-checked against the local files; all five match.

### Next

- Tester runs the ladder from the new `START-HERE.md`, active slot first,
  never touching vbmeta, and sends the full bootloader log + pstore output
  after B and C.  Q47, Q51 and Q52 remain open.

---

## 2026-12-19 — session 35: LK `/dtbo` overlay symbol fix + boot-log reconciliation

**State:** Statically fixed the second LK FDT failure: the stock Hulk
`/dtbo` overlay could not apply to our DTB because it had no `__symbols__`.
No device access, no flashing, no release was published.  The existing
published step-C DTB predates this fix and must not be used as a boot test.
Kernel/U-Boot hardware behavior remains unverified (Q47).

### Done

- **Root cause (verified):** stock LK applies `work/hulk.dtbo` (94,965 B, 63
  `__fixups__` labels) after selecting the base DTB.  Our DTB was built
  without `dtc -@`, had no `/__symbols__`, and libfdt returned
  `FDT_ERR_NOTFOUND`; LK then hit `FDT_ERR_BADMAGIC`, `/memory nodeoffset =
  -9`, and jumped to Linux with an invalid tree.  A stock base + the same
  overlay reproduces `work/board-hulk.dtb` exactly (211,107 B, sha256
  `3d214e19…`).
- **DTB fix:** `DTC_FLAGS_ums9230-hulk.dtb := -@`;
  `overlay/patches/0005-dts-rename-hulk-overlay-target-labels.patch` renames
  the fork's live `spi3`, `i2c2`, `usb` and `hsphy` labels to `*_main` (and
  updates the USB `phys` reference); the board DTS uses the renamed labels and
  provides stub targets for overlay-only nodes.  The stock overlay's WCN node
  at `/sprd-marlin3` stays `disabled` (it sets `enable-gpios` active-low);
  the live WCN node is `/sprd-marlin3-mainline` with active-high enable.  The
  battery node is now `/battery-mainline`, so the overlay cannot replace its
  charge voltage.  Panel, PMIC FGU/PD/Type-C/FCHG, pinctrl, PWM, USB/PHY and
  touch/charger overlay targets are isolated in stubs.
- **Validation:** `dtc -@` builds a 65,821 B DTB with all 63 labels and
  phandles; `fdtoverlay -i ... -o ... work/hulk.dtbo` returns 0 and produces a
  143,423 B merged tree.  `scripts/tools/check-hulk-dtb.py` checks a supplied
  overlay or `scripts/tools/hulk-dtbo-symbols.txt`; CI runs it and
  `scripts/pack-fork-images.sh` refuses to pack a DTB that fails it.
- **Comparison:** `docs/DTB-COMPARISON.md` records stock-vs-ours merged
  `/chosen`, UART1, `/memory`, `/reserved-memory` and ramoops differences.
  UART1 base address is the same `0x200b0000` (stock reg size `0x100`, ours
  `0x1000`; stock has `source-base`, ours does not).  Stock `/memory` is
  nominal 8 GiB; ours is 4 GiB minus 4 KiB (live value).  Reserved-memory
  overlaps and stock-only/ours-only carveouts are listed node by node.
- **Boot-log reconciliation:** interval-based counting around each reported
  DTB size gives 44 `0xc1a0` + 2 `0xc23d` loads, all with the overlay failure,
  versus 18 stock `0x20f83` loads with none; two `0xc175` loads are
  unclassified (Q51).  The eight `kernel_crash` minidumps are all
  5.15.211-GrayRavens-Zenithed-V5-S-KSUN builds (four init panics; four recent
  `-ns` RCU/`kfree` Oopses), not our Linux 7.1; details in
  `docs/BOOT-LOG-ANALYSIS.md`.
- **U-Boot DTB handoff audit:** `uboot/board/unisoc/ums9230-hulk/ums9230-hulk.env`
  scans SD then eMMC, and `uboot/extlinux/extlinux.conf` has
  `fdt /boot/sprd/ums9230-hulk.dtb`; the Linux handoff uses that SD DTB, not
  LK's merged FDT.  U-Boot's own control FDT may still come from LK, so this
  does not make step B hardware-safe (Q47).
- **Watchdog config check:** `CONFIG_SPRD_WATCHDOG` is not set by the arm64
  `defconfig` or `overlay/arch/arm64/configs/ums9230-hulk.fragment`, and no
  mainline driver was found for the PMIC `sprd,sc2730-wdt` node.  The AP
  watchdog node in our DTB therefore has no enabled driver; whether the
  bootloader-enabled watchdog is what resets the phone remains an assumption
  (Q52), not a proven cause.
- **Kernel provenance reconciled:** `out/kernel` is
  `7.1.0-rc1-g4a5b97b821b8-dirty`, built 2026-12-17 18:03 UTC, sha256
  `22c9d3b1…`; the published WCN package's kernel is the newer
  2026-12-18 14:41 UTC build, sha256 `f16fdcee…`.  Do not use `out/kernel`
  for the new package.
- **Local corrected package (unpublished):**
  `out/wcn-overlay-symbols-fix/kernel-test-wcn-readback-rmx3830.zip`,
  sha256 `3398f1b08aec3a755ab9807f6a0d6541c5cf13712be41c609984419dcb935259`;
  `boot.img` `609a7d52…` (same newer kernel),
  `vendor_boot.img` `fa3c82a68bddff1c711a4ad46a41e291c681a73ccfe87182d2644c4fcf8c9e4f`;
  the embedded DTBO is sha256 `0a398eca…` and vendor ramdisk/bootconfig are
  byte-identical to the old package.

### Static checks run

- `patch -p1` of patch 0005 against the pinned fork DTSI; `cpp` + `dtc -@`;
  `check-hulk-dtb.py` with both the symbol list and `work/hulk.dtbo`;
  `fdtoverlay` merge; `fdtget` property comparisons; `git diff --check`.

### Unverified / next

- Hardware boot of the corrected DTB, chainload, SD/eMMC, framebuffer and WCN
  probes: all still unverified (Q47).  Q7 (whether LK rewrites `/memory`) and
  Q51 (the two `0xc175` loads) remain open.
- CI retry is needed when Codeberg is reachable; the branch runs
  `50362598204`/`50365948580` failed before build with a remote fetch error.
- Publish a new immutable pre-release tag only on request; leave
  `c51-test-bundle-20261218` and the rolling `wcn-readback-test` untouched.
  Tester must not flash the old step-C DTB.

---

## 2026-12-18 — session 34: single C51 tester bundle release `c51-test-bundle-20261218`

**State:** Built one tester download bundle as a new immutable pre-release tag,
`c51-test-bundle-20261218`, on `CodeVortax/kernel-port`. No device access and no
flashing. U-Boot/kernel/SD behavior remains **unverified** (Q47); the bundle
only packages the existing CI-built/test images and instructions.

### Done

- **U-Boot artifact provenance** — downloaded
  `CodeVortax/uboot-rmx3830` CI run `50316054321` artifact
  `ums9230-hulk-uboot-chainload-59becd289a37f91ab5582ecf3853b1c862c39497`.
  Build commit is `59becd289a37f91ab5582ecf3853b1c862c39497`; the only later
  commit is README-only `254f049`, so no rebuild was needed. Re-ran
  `scripts/verify-uboot-chainload.py`: header v4, kernel 436,984 B, 4096-byte
  zero dummy initramfs at offset 442,368, total 446,464 B. File hashes match
  the artifact `SHA256SUMS` (`boot_a.img` `2f3561a9…`, `u-boot.bin`
  `e56c35cf…`).
- **Release assets** — built locally under ignored
  `out/tester-bundle-20261218/`; top-level `SHA256SUMS` plus:
  - `START-HERE.md` — 12,092 B, sha256 `0c7e443ab18a18a50f477da1e03495917ae8da61a9f11efd0d7c58541faa0c7b`.
  - `step-B-chainload-boot.zip` — 429,532 B, sha256 `67623bd44edc9e669cdaa4440ef14ac6ef68f31c4d8c244531eb7a43687c78bb`; contains `boot_a.img`, `u-boot.bin`, `extlinux.conf` (derived from the artifact with `initrd` removed because no initramfs is bundled), and `README.md` with exact B steps.
  - `step-C-kernel-test.zip` — 39,015,888 B, sha256 `31a6afa34b07f4b2656a84927c55814e77f7fa1c102a8edf32917c529284050e`; byte-identical copy of current `kernel-test-wcn-readback-rmx3830.zip` (`boot.img` `609a7d52…`, `vendor_boot.img` `e8d0f53e…` with fixed DTB).
  - `sd-card-payload.zip` — 6,326,406 B, sha256 `a82be1fd3008602ef8f96f4ec497c1a2680160320e49cd3240cd6b2e6e801daa`; contains `/boot/Image` (CI run `50316240094`, sha256 `f16fdcee…`), `/boot/sprd/ums9230-hulk.dtb` (fixed DTB, sha256 `ed0fe297…`; `fdtget` confirms `sprd,sc-id = "ums9230 1000 1000"` and copied stock strings), `/boot/extlinux/extlinux.conf` (no initrd), and `README.md` with layout/source.
- **No extra payloads** — no additional stock partition dumps, standalone
  firmware blobs, or Reeder/Jolla SPL files were added. Step C is the
  explicitly requested current WCN package: its `vendor_boot.img` carries the
  stock vendor ramdisk + fixed board DTBO, as documented in the package README.
- **START-HERE.md** — top vbmeta rule with 2026-12-18 crash reason; 6-line
  pass summary; exact order; active-slot backup commands for boot/vendor_boot/
  vbmeta (read-only; stop if names differ) and restore commands; B/C exact
  fastboot commands, expected screen/output marked assumption, bootloop restore;
  each step ends with the required send-log/photo sentence; data request
  checklist includes log retrieval method, trimmed `fastboot getvar all`,
  optional root/adb Q49/Q50 commands, and U-Boot `mmc list`/`mmc info`/`bdinfo`/
  `fdt addr`.
- **Tester message** — `docs/TESTER-MESSAGE.md` has exactly the 6-line paste
  message linking `https://github.com/CodeVortax/kernel-port/releases/tag/c51-test-bundle-20261218`.
- **Docs updated** — `docs/TESTING.md` now has the release asset table with
  hashes, active-slot backup including read-only vbmeta, release paths for B/C,
  and the ready-made SD payload section (no initrd); `PROGRESS.md` this entry.
  `docs/DEVICE-FACTS.md` unchanged (no new device fact).
- **Release** — new immutable pre-release tag
  `c51-test-bundle-20261218` at
  `https://github.com/CodeVortax/kernel-port/releases/tag/c51-test-bundle-20261218`
  with assets `START-HERE.md`, `step-B-chainload-boot.zip`,
  `step-C-kernel-test.zip`, `sd-card-payload.zip`, `SHA256SUMS`; no existing
  release/tag modified.

### Static checks run

- `unzip -l` on all three zips; `sha256sum -c SHA256SUMS` top-level and
  `sha256sum -c SHA256SUMS.txt` inside step-C package.
- `fdtget -t s` on packed SD DTB for `sprd,sc-id`, `cpuinfo_hardware`,
  `soc-module`, `soc-manufacturer`.
- `scripts/verify-uboot-chainload.py` on `boot_a.img`; `unzip -p`/`file`
  compare embedded `Image`/DTB hashes.
- `git diff --check`.

### Unverified / next

- Hardware behavior remains unverified: stock LK chainload of U-Boot, U-Boot
  SD/eMMC/framebuffer/24bpp, extlinux/Linux start, LK DTB acceptance with the
  fixed DTB (Q47). Do not claim any of it boots.
- Tester runs ladder in START-HERE, re-checks active slot, never touches vbmeta,
  and sends full bootloader log + photo + data checklist after B/C. Q49/Q50
  optional root/adb commands are included in START-HERE.

---

## 2026-12-18 — session 33: C51 LK DTB root fix + vbmeta/failure-ladder docs

**State:** Fixed the C51 DTB rejection seen in the tester's slot-A
`post-restore-uboot-log.txt`.  No device was attached or touched and nothing
was flashed.  The branch CI fetch from Codeberg failed externally before build,
so the test package was rebuilt locally from the existing CI-built `Image` plus
the locally built fixed DTB, verified, and uploaded to the rolling release;
hardware remains unverified (Q47).

### Done

- **Stock root vs overlay root** — `fdtget` on
  `stock/vendor_boot/board.dtb` gives stock `sprd,sc-id` = string
  `"ums9230 1000 1000"`, `sprd,board_id` absent, `cpuinfo_hardware` =
  `"Unisoc ums9230"`, `soc-module` = `"UMS9230"`, `soc-manufacturer` =
  `"Spreadtrum"`, `model` = `"Spreadtrum UMS9230 1H10 SoC"`, `compatible` =
  `"sprd,ums9230"`.  Pre-fix overlay had only `model`/`compatible` plus the
  inherited `interrupt-parent`/`#address-cells`/`#size-cells`; all three
  stock informational strings and `sprd,sc-id` were missing.  Stock LK report
  showed it accepts `ums9230 1000 1000` even though its control DT says
  `ums9230 hulk 1000`; the Linux DTB must copy the stock string, not the
  control-DT string.
- **Overlay DTS fix** — `overlay/arch/arm64/boot/dts/sprd/ums9230-hulk.dts`
  now carries exact stock root strings `sprd,sc-id = "ums9230 1000 1000"`,
  `cpuinfo_hardware = "Unisoc ums9230"`, `soc-module = "UMS9230"`,
  `soc-manufacturer = "Spreadtrum"`; `sprd,board_id` is intentionally left
  absent (stock has no such property; LK logs `<null>`).  Board-specific
  `model`/`compatible` are kept.  Local `cpp`+`dtc`+`fdtget` check passes
  (root property values verified).
- **CI DTB gate** — `.github/workflows/build-ums9230-fork.yml` installs
  `device-tree-compiler` and, after building, runs
  `fdtget -t s ... / sprd,sc-id` and fails unless it equals
  `"ums9230 1000 1000"`; it also checks the three copied stock strings.
  `scripts/pack-fork-images.sh` refuses to pack a DTB with a wrong/missing
  `sprd,sc-id` when `fdtget` is available; package-release installs
  `device-tree-compiler` for that check.
- **Testing docs rewrite** — `docs/TESTING.md` now has a prominent
  **DO NOT modify, flash or disable vbmeta** rule with the 2026-12-18
  evidence (spurious `vbmeta_a` edit → stock-LK AVB instruction abort, PC 0x0,
  ESR 0x8600000d, EL2, 5 times; device unlocked and LK skips verification), the
  root-property comparison table, and a three-rung failure ladder:
  (A) stock images baseline, (B) chainload boot image only with STOCK
  vendor_boot and untouched vbmeta (safest first test), (C) our boot + our
  fixed-DTB vendor_boot with untouched vbmeta.  Slot rule now explicitly says
  re-check `fastboot getvar current-slot` and flash the active `boot_a`/`boot_b`
  (tester was slot A; live 2026-12-08 was slot B), with backup commands,
  per-rung exact fastboot commands/restore steps, and "send the full bootloader
  log" after every step.
- **Package instructions** — `scripts/package-wcn-test.sh` `test.txt` and
  `README.md` now repeat the vbmeta rule, active-slot rule, exact flash
  commands, and active-slot restore.  Fixed unescaped backticks in the
  unquoted README heredoc (commit `e1c7c61`); the bug made local packaging
  invoke `fastboot getvar` while no device was attached (waited/killed, no
  flash), and the generator is now non-interactive.
- **Device facts** — `docs/DEVICE-FACTS.md` records the stock root property
  set, `sprd,sc-id` rejection, and vbmeta/AVB crash evidence.
- **Earlier CI result fixed in stale lines**: kernel overlay run
  `50316240094` and U-Boot run `50316240216` both completed **success**
  (`50316240094` was still marked in progress in session 32).
- **CI fetch outage (external, verified from failed logs)** — run
  `50362598204` (push `13cba70`) and dispatch run `50365948580` (`e1c7c61`)
  both failed before building at the Codeberg fork fetch:
  `remote: aborting due to possible repository corruption on the remote side`
  / `early EOF` / `fetch-pack: invalid index-pack output`; the package-release
  job was skipped.  The new CI `fdtget` gate exists in the workflow but was not
  exercised by those failed fetches.
- **Local package rebuild + verification** — used the CI-built kernel `Image`
  from run `50316240094` (`f16fdcee8d16...`), the locally preprocessed/compiled
  fixed DTB (`ed0fe2977874...`, change vs old CI DTB is only the four root
  properties), and the stock vendor ramdisk/bootconfig from the existing
  package.  Result: `out/wcn-readback-dtb-fix/kernel-test-wcn-readback-rmx3830.zip`
  sha256 `31a6afa34b07...` (39,015,888 B), `boot.img` sha256
  `609a7d52006b...` (unchanged), `vendor_boot.img` sha256
  `e8d0f53e5674...`.  Unzipped the package, unpacked `vendor_boot.img`
  (`dtb` 49,789 B one-entry DTBO, FDT 49,725 B at offset 64) and ran `fdtget`:
  root `sprd,sc-id = "ums9230 1000 1000"`, `cpuinfo_hardware = "Unisoc
  ums9230"`, `soc-module = "UMS9230"`, `soc-manufacturer = "Spreadtrum"`.
- **Release updated** — uploaded the rebuilt package to the rolling
  pre-release `https://github.com/CodeVortax/kernel-port/releases/tag/wcn-readback-test`
  (asset `kernel-test-wcn-readback-rmx3830.zip`, 39,015,888 B, digest
  `sha256:31a6afa34b07...` matching local); release notes record the DTB fix
  and the external Codeberg CI outage.
- **Standalone U-Boot repo updated** — pushed `254f049` to
  `CodeVortax/uboot-rmx3830` `main`: README now records the successful CI runs,
  Q48/vbmeta rule, separate stock-DTB `sprd,sc-id` fix, and active-slot rule
  (tester slot A; no vbmeta edit).

### Static checks run

- Local overlay DTS preprocess + `dtc` (base include from `fork-base-src`),
  `fdtget -t s` confirms `sprd,sc-id=ums9230 1000 1000` and the copied strings.
- `sh -n scripts/package-wcn-test.sh`, `sh -n scripts/pack-fork-images.sh`,
  PyYAML parse of both fork/U-Boot workflows.
- Local package build with existing CI `Image` + fixed DTB; unzip +
  `unpack_vendor_boot.py` + `dd skip=64` + `fdtget -t s` on packed `board.dtb`.
- `git diff --check`.

### WIP / next

- Tester: run failure ladder A → B → C, re-check active slot each time, do not
  touch vbmeta, send full bootloader log after each rung.  Q47/Q48 status:
  Q48 explained (vbmeta-flag-triggered LK NULL call); separate DTB sc-id bug
  fixed; Q47 (chainload/SD/eMMC/framebuffer) still hardware-unverified.
- Rebuilt package DTB property is verified and the release asset is updated;
  CI build remains blocked by the external Codeberg fetch failure (rerun when
  Codeberg recovers to exercise the new `fdtget` gate end-to-end).

---

## 2026-12-18 — session 32: C51 U-Boot port, GPU enablement, firmware manifest + testing docs

**State:** Implemented deliverables A–E in the overlay repo. Nothing was
flashed and no device command was run. U-Boot/GPU hardware behavior remains
unverified; static checks and local script runs pass.

### Done

- **U-Boot C51 port (`uboot/`)** — new non-Reeder files:
  - `uboot/arch/arm/dts/ums9230-hulk.dts`: includes `ums9230.dtsi` only (no
    `sc2730.dtsi`, avoiding Reeder's `bat` reference), eMMC `sdio3` 8-bit
    non-removable HS, SD `sdio0` 4-bit `broken-cd`, UART1 `serial1:921600n8`,
    memory `<0x0 0x80000000 0x0 0xfffff000>`, aliases `mmc0=sdio3`,
    `mmc1=sdio0`, `mmc2=sdio1`, simplefb at `0x9caa8000` 720x1600 stride 2160
    `r8g8b8`.  Local `cpp` + `dtc` compile passes (no phandle errors); checked
    with `fdtget`.
  - `uboot/configs/ums9230-hulk_defconfig`: Reeder UMS9230 base settings plus
    `CONFIG_TARGET_UMS9230=y`, `BOOTSTD_DEFAULTS`, `CONFIG_VIDEO_BPP24=y`,
    `VIDEO_LOGO=n`, `OF_BOARD_SETUP=n`; UFS/SCSI/Reeder prodnv path removed;
    64 MiB `SYS_BOOTM_LEN`.
  - `uboot/board/unisoc/ums9230-hulk/Makefile` (no board C code) and
    `ums9230-hulk.env`: `preboot=sspi 0 00`, SD-first
    `bootcmd=bootflow scan -lb mmc1; bootflow scan -lb mmc0`, dual
    `serial,vidconsole` stdout/stderr, Reeder address layout.
  - `uboot/patches/0001-video-add-24bpp-framebuffer-support.patch`: adds
    `VIDEO_BPP24` enum/Kconfig, 24bpp `VNBYTES`/`VNBITS`, 3-byte console and
    video-uclass paths, simplefb `r8g8b8` parsing, fdt_simplefb 24bpp.
  - `uboot/extlinux/extlinux.conf`: sample bootflow config with
    `/boot/Image`, `/boot/sprd/ums9230-hulk.dtb`, optional initrd, current C51
    test cmdline.
- **U-Boot build/CI scripts** — `scripts/prepare-uboot-tree.sh` applies the
  overlay and patch to a pinned fork checkout; `scripts/build-uboot-chainload.sh`
  creates a 4 KiB zero dummy initramfs and invokes
  `scripts/tools/mkbootimg.py --header_version 4 --pagesize 4096` to produce
  `boot_a.img`; `scripts/verify-uboot-chainload.py` checks magic, header
  version 4, 1584-byte header, kernel payload, 4096-byte zero dummy initramfs
  and exact image size.  Tested locally with a fake U-Boot payload (header
  and payload checks pass).
- **U-Boot CI** — `.github/workflows/build-ums9230-uboot.yml` fetches
  `https://codeberg.org/ums9230-mainline/u-boot` at
  `c92e1b8524374036dfae542c15391ef84e791cbd`, verifies config/control-DT
  properties, builds with `ARCH=arm CROSS_COMPILE=aarch64-linux-gnu-`,
  packages `u-boot.bin`/`u-boot.dtb`/`boot_a.img`/`dummy-initramfs`/
  `extlinux.conf`/checksums/build log.  YAML parsed locally.  CI later ran and
  passed in kernel-port run `50316240216` (and standalone repo run
  `50316054321`).
- **Linux GPU/PM-domain enablement** — fragment now has
  `CONFIG_DRM_PANFROST=y`, `CONFIG_SPRD_PM_DOMAINS=y`,
  `CONFIG_PM_DEVFREQ=y`, `CONFIG_PM_OPP=y`; `ums9230-hulk.dts` enables `&gpu`
  with `mali-supply = <&vddgpu>; status = "okay";` and no invented OPP table.
  Integrated WCN node remains disabled; external Marlin3 Lite SDIO node stays
  enabled for the readback-test branch.
- **Firmware manifest + extractor** — `firmware/manifest.json` (schema 1) lists
  8 installable files (WCN/GNSS firmware, Hulk INIs, FT8057P HK/LT firmware,
  two test INIs) with verified live-pull/vendor-source paths, sizes, sha256,
  and 8 non-installable 5.15 vendor `.ko` inventory entries (including
  `focaltech_touch-modules.ko` from vendor_boot ramdisk).  Local extractor run
  installed all 8 files, produced `out/firmware-initramfs.cpio.gz`, and skipped
  vendor modules; `--list`, `cpio -it` and `gzip -dc` checks pass.
  `docs/FIRMWARE-MANIFEST.md` documents the inventory, assumptions and GNSS
  one-shot `request_firmware()` trap.  Stock `/vendor/firmware` path for the
  touch files remains an assumption (Q49); `bt_configure_rf_hulk.ini` request
  site is unknown (Q50).
- **Testing docs** — `docs/TESTING.md` gives exact chainload/artifact steps,
  active-slot note (live C51 is `_b`; flash `boot_b` or matching slot), SD-card
  extlinux payload layout, diagnostic U-Boot commands, evidence to report,
  recovery via stock boot image, and a prominent EL2 caveat: the 2026-12-17
  `vbmeta_a: VERIFICATION_DISABLED` → EL2 PC `0x0` abort happened before Linux
  and this chainload still goes through the stock bootloader, so it does not
  claim to fix Q48.  (Superseded by session 33: Q48 explained as stock-LK
  vbmeta-flag crash; separate DTB `sprd,sc-id` bug fixed; docs rewritten with
  the failure ladder and vbmeta rule.)
- **Published standalone U-Boot repo** — created
  <https://github.com/CodeVortax/uboot-rmx3830>, pushed `main` at `59becd2`
  (`arm: ums9230-hulk: add Realme C51 U-Boot chainload port`) with the overlay
  files, scripts, README and its own build workflow; CI run `50316054321`
  succeeded in 1m21s and uploaded artifact
  `ums9230-hulk-uboot-chainload-59becd289a37f91ab5582ecf3853b1c862c39497`
  (411,143 B).  The new repo is mirrored from `uboot/` here; no blobs or
  kernel sources were added to it.
- **CI after push** — kernel-port run `50316240216` (`ums9230-hulk U-Boot
  chainload`) succeeded, confirming the pinned fork + overlay build, control-DT
  `fdtget` checks, header-v4 `boot_a.img` and verifier in CI.  Kernel overlay
  run `50316240094` (`ums9230-hulk (fork overlay)`) later completed
  **success** (not still in progress).
- **Device facts** — `docs/DEVICE-FACTS.md` updated with FT8057P-S HK selection
  evidence, live WCN/GNSS/INI hashes, empty vendor_boot `/odm/firmware`, vendor
  `focaltech_touch-modules.ko` hash, and GPU overlay status.

### Static checks run

- `python3 -m json.tool firmware/manifest.json`, extractor `--list` and full
  extraction + `cpio -it` on generated gzip initramfs.
- U-Boot hulk DTS preprocessed with `cpp` and compiled with `dtc`; `fdtget`
  verified `stdout-path`, framebuffer format/size/reg, aliases, memory,
  SPI-ADI compatible.
- `scripts/prepare-uboot-tree.sh` tested against a temp git repo with pinned
  U-Boot base files (patch apply-check passes; only new C51 files plus six
  video files changed); `scripts/build-uboot-chainload.sh` +
  `scripts/verify-uboot-chainload.py` tested with a fake payload; workflow YAML
  loaded with PyYAML.

### WIP / next

- U-Boot CI has now run successfully (`50316240216` / standalone
  `50316054321`); download the artifact and test on hardware.
- User flash/test: U-Boot chainload on C51, SD/eMMC detection, framebuffer
  24bpp console, extlinux boot; report full bootloader/U-Boot log.
- Q48 is now explained in session 33 (vbmeta-flag-triggered LK NULL call),
  separate from the DTB `sprd,sc-id` rejection fixed in session 33; Q47
  chainload hardware remains open.
- GPU/Panfrost and firmware/WCN runtime remain hardware-unverified
  (Q33/Q44/Q35–Q45/Q47).  Q49/Q50 added for touch stock path and BT INI site.

---

## 2026-12-18 — session 31: check Nura/Jolla C2 kernel config and U-Boot

**State:** Audited the Nura (Jolla C2 / Reeder S19 Max Pro S) UMS9230 work.
It uses the same `ums9230-mainline/linux` fork we pin (`4a5b97b8`) and has a
newer `v7.2-rc6-ums9230-0` tag; its drivers are the same set already in our
fork.  Notes are in `docs/RESEARCH-NURA.md`.

### Done

- Confirmed the codeberg `ums9230` branch tip is our pinned `4a5b97b8`; the
  Nura kernel package uses tag `v7.2-rc6-ums9230-0` (`355b158d`, 7.2-rc6
  base) with the Reeder S19 Max Pro S / Jolla C2 DT.  No new UMS9230 driver
  directory versus our pin.
- Compared Nura's postmarketOS config with our generated config: our notable
  gaps are `CONFIG_DRM_PANFROST`, `CONFIG_SPRD_PM_DOMAINS`, `CONFIG_PM_DEVFREQ`,
  `CONFIG_PM_OPP` plus the unported modem/camera/integrated-WCN blocks.  The
  Reeder GPU is just `&gpu { mali-supply = <&vddgpu>; status = "okay"; }` +
  Panfrost + PM domains; the wiki reports 3D acceleration works on T606.
- Confirmed the Jolla C2 WCN is integrated `sprd,ums9230-wcn` over SIPC
  (`sprd_wcn` remoteproc), not the C51's external Marlin3 Lite SDIO path.
- Audited the U-Boot fork: chainloads from the stock bootloader via an
  Android boot v4 image in `boot_a` containing `u-boot.bin` and a 4 KiB dummy
  initramfs, then boots kernel/initramfs from eMMC/SD using bootflow/extlinux.
  U-Boot supports UMS9230 clocks, SDHCI, UFS, serial, SPI-ADI, MUSB gadget,
  simple video console and fastboot.  The Jolla C2 port needs modified
  `u-boot-spl-16k-ufs-sign.bin` SPL firmware for secure-boot restrictions;
  that signed Reeder firmware is not for the C51.
- No hardware was touched; out/refs holds blob-filtered reference clones
  (ignored).

### Limits / open

- The WCN readback test still has not reached Linux on hardware (EL2 abort
  after the tester's vbmeta edit); Q47/Q48 added for the bootloader log and
  possible C51 U-Boot chainload/control-boot path.
- U-Boot would need a C51 Hulk port (eMMC `sdio3`, framebuffer at
  `0x9caa8000`, own env/bootcmd; Reeder env assumes UFS prodnv).  No port
  started.
- Q44 (T612 GPU OPP/coherency) remains open; Reeder's T606
  `sprd,soc-version` must not be copied to C51.

---

## 2026-12-17 — session 30: automatic WCN test-package release

**State:** Moved WCN test packaging into CI and published a rolling pre-release,
so the tester package no longer has to be uploaded by hand.

### Done

- Commit `3455d7c` adds `scripts/tools/unpack_vendor_boot.py` (minimal
  vendor_boot v4 ramdisk/DTB/bootconfig extractor, checked against
  `out/usb-test/vendor_boot.img` and `out/usb-stock/vendor_boot/`) and
  `scripts/package-wcn-test.sh` (unpack base vendor_boot, run
  `pack-fork-images.sh`, generate `test.txt`/`README.md`/checksums, zip).
- The existing fork workflow now has a `package-release` job for
  `rmx3830/wcn-readback-test`.  It downloads the Image/DTB artifacts, gets the
  stock vendor ramdisk from the pinned public `panel-preview-49107203449`
  release, assembles the readback-only package, and clobbers the asset on the
  rolling pre-release tag `wcn-readback-test`.
- CI run `50131564735` completed successfully (build 7m6s, package job 27s).
- Release: <https://github.com/CodeVortax/kernel-port/releases/tag/wcn-readback-test>
  asset `kernel-test-wcn-readback-rmx3830.zip` (38,923,240 B).
- No device was accessed or flashed.

### Limits / open

- The stock vendor ramdisk is not in the repository, so the CI base is the
  existing public test release.  If that release is removed, the automation
  needs a new pinned base.
- The asset is unsigned and readback-only; the hardware report is still
  pending.
- The release tag is rolling: every push to the test branch that changes
  `overlay/**` or the workflow replaces the same asset.

---

## 2026-12-17 — session 29: first WCN SDIO readback test image

**State:** Built the first WCN hardware-test image and packaged it for the
tester.  This is a readback-only test: the driver powers the chip and reads
registers; firmware upload, core start and GNSS start are off.

### Done

- Branch `rmx3830/wcn-readback-test`, code commit `6e6cd2b`: enabled `sdio1`
  and the Marlin3 Lite WCN node, added `broken-cd`, and set
  `unisoc_wcn_boot.auto_power=1 sdio_transport=1 sdio_readback=1` on the
  cmdline.  All upload/start/PUB_INT gates remain off.
- CI run `50119814429` completed successfully (Image + DTB, 6m59s).  Downloaded
  the artifacts and packed them with `scripts/pack-fork-images.sh`:
  `out/wcn-readback-test/{boot.img,vendor_boot.img,test.txt,README.md}`.
- Tester package: `out/kernel-test-wcn-readback-rmx3830.zip` (38,923,240 B,
  sha256 `7080634ff32876b0e67c2ed17969eb9dc45b021017a93b91c0c6caaf711bf60e`).
  `boot.img` sha256 `a18ad838…`, `vendor_boot.img` sha256 `8d08a454…`.
- The kernel cmdline and the DT `/chosen/bootargs` both carry the test gates.

### Limits / open

- No hardware report yet.  The tester still has to flash and return the log.
- `broken-cd` is deliberate: the SDIO-only no-poll fix is not in this build,
  so SDHCI timeout/register dumps are possible until the card is detected.
- This test does not bring up Wi-Fi, BT, GNSS, modem, camera or GPU.
- Next after the log: if the card is found and readback works, build the GNSS
  upload gate; if not, fix rescan/no-poll and SDIO probe first.

---

## 2026-12-17 — session 28: vendor-blob port research (E5/MU300/OPPO UMS9230)

**State:** Researched public Unisoc vendor-blob ports to inform the C51
WCN/GNSS, BT, GPU and modem work.  No kernel source, overlay DTS or config
fragment was changed; this session is docs only.  No hardware test was run.

### Done

- Pinned sources (branch heads observed 2026-12-17):
  `sprd-linux-devs/linux` `e5-7.2` @ `4becc355f6` (UMS9621, Linux 7.2.11) and
  `e5-6.18` @ `b93bbc3a36`; `Enceka/e5-linux` @ `5ac9d504c9`;
  `dikeckaan/mu300-linux` @ `71ac8d0d84`; OPPO UMS9230 modules/DT @
  `67acaaa577`.
- **WCN:** E5-7.2 has a complete in-tree Marlin3 Lite SDIO stack with the same
  `unisoc,marlin3lite_sdio` match.  Its `sprd_wlan_combo` was imported from
  `android_kernel_modules_and_devicetree_oppo_ums9230`; `sc2355/sdio.c`
  differs from C51's vendor copy by only +9/-2.  The WCN core is a different
  snapshot (`wcn_boot.c` +201/-692; `sdiohal_main.c` +15/-219), so it is a
  reference, not a drop-in replacement.
- **WCN build variant:** both E5 and C51 vendor Kbuild gate assert/carddump
  policy and the qogirl6 reset-pad priority write on `FLAG_WCN_USER`.  E5's
  `CONFIG_UNISOC_WCN_BSP_USER_VARIANT=y` is the model for a hand build.
- **SDIO host:** E5 `026df1451491` clears `MMC_CAP_NEEDS_POLL` when a controller
  is SDIO-only; C51 `sdio1` has `no-sd; no-mmc;`, so it directly matches.
- **GNSS:** E5 notes document the one-shot `gnssmodem.bin` request and sticky
  fallback flag; firmware must exist before WCN probes.  The full vendor stack
  retains GNSS power-domain close/reopen, calibration read/write, mem_pd save,
  slp_mgr reset and the PUB_INT thread that our stage-2 driver lacks.  E5
  records a successful GNSS download, but no GNSS fix validation.
- **GPU:** E5 Panfrost `sprd,mali-natt` glue works on UMS9621 G57
  (`GPU_ID 0x90910010`) but is a non-generic syscon replay requiring Qogirn6l
  PMIC/GPLL properties absent from C51's DT.  C51's qogirl6 vendor platform
  code uses different syscon/clock resources.  The fork's existing GPU_TOP +
  `mali-supply` path remains the first probe.
- **Modem:** C51 stock DT has SIPC LTE/pmsys cores, `modem@0/1`, mailbox and
  Trusty plus 9 MiB SIPC memory.  E5-7.2 has a complete modem/SIPA/SIPC/Trusty
  port and MU300 has detailed modem failure notes; neither is a C51 port.
- Added `docs/RESEARCH-VENDOR-BLOBS.md`; extended `docs/RESEARCH-GPU.md`;
  added the SDIO caps, resolved GPU phandles and modem/SIPC/Trusty topology to
  `docs/DEVICE-FACTS.md`; linked the new doc from `README.md`.

### Limits / open

- E5 is UMS9621 and MU300 is UMS9620; neither is C51 UMS9230H.  All hardware
  constants, firmware and GPIO/rail details must be re-verified on C51.
- No WCN, GPU or modem hardware test was run.  Q32/Q33/Q35/Q36/Q38/Q41/Q42/
  Q43/Q44 remain open; Q45/Q46 were added for full-stack WCN and modem
  portability.
- Next: staged WCN SDIO gates, then a GPU probe branch; full WCN port only
  after the SDIO gate; modem audit last.

---

## 2026-12-17 — session 27: add research helper, verify GPU/Panfrost upstream wiring

**State:** Added a reusable research/search tool and used it to verify the
Mali-G57/Panfrost path.  No kernel source, overlay DTS or config fragment was
changed; GPU remains disabled in the C51 build.  Also confirmed CI run
`50049111344` for `aa3b6a1` completed successfully.

### Done

- **`scripts/research.py` added** (stdlib-only, executable, works in Termux):
  - `local` — `rg` over `overlay/`, `docs/`, `scripts/` and `fork-base-src/`
    by default; `--all-trees` adds vendor/stock/mainline-7.1; supports
    `--tree`, `--glob`, `--max`, `--context`, `--files`, `--literal`, `--save`;
  - `code` — public Sourcegraph stream API (upstream kernel code search);
  - `github` — GitHub repository/issue API search;
  - `wiki` — Wikipedia API search;
  - `fetch` — URL fetch with readable-text extraction, `--grep`, `--raw`,
    `--out`;
  - `web` — Brave (`BRAVE_SEARCH_API_KEY`) / SearXNG (`SEARX_URL` or
    `--searx`) JSON search, with keyless DuckDuckGo instant-answer + Wikipedia
    fallback; plain Bing/DDG scraping was tested and rejected because they are
    blocked/poisoned from Termux;
  - `gpu` — curated local + Codeberg/Mesa research report;
  - `serve` — localhost-only browser UI on `127.0.0.1:8765`.
  - Tested `py_compile`, `--help`, local/code/wiki/github/fetch/web/gpu and
    the `serve` HTML + `/api/search` endpoint.
- **GPU research recorded in `docs/RESEARCH-GPU.md`.**
  - Pinned fork `4a5b97b8` already has the disabled `gpu@23100000` node in
    `ums9230.dtsi` with `"sprd,ums9230-mali", "arm,mali-valhall-jm"`, `gpu_clk`
    core/mem/sys gates, `GPU_TOP` power domain and core reset.
  - `arm,mali-bifrost.yaml` already lists `sprd,ums9230-mali`;
    `panfrost_drv.c` matches both `arm,mali-valhall-jm` and
    `sprd,ums9230-mali`; `drivers/pmdomain/sprd/` has the UMS9230 GPU_TOP PM
    domain (`SPRD_PM_DOMAINS`).
  - Codeberg `ums9230-mainline/linux` branch `ums9230` (same UMS9230 SoC)
    uses the same node and enables it on Reeder S19 Max Pro S with
    `mali-supply = <&vddgpu>`; binding commit `3c5123b3…`; FOSDEM 2026 Jolla C2
    talk and Mesa Panfrost docs confirm G57/Valhall v9 support.
  - Overlay gap: Hulk DTS has no `&gpu` enable; fragment has neither
    `CONFIG_DRM_PANFROST=y` nor `CONFIG_SPRD_PM_DOMAINS=y` (fork defconfig has
    `CONFIG_DRM_PANFROST=m`; CI builds `Image`/`dtbs` only, so `=m` is not
    loaded). Stock C51 uses `sprd,mali-natt`, `gpu-supply`, vendor DVFS
    syscons, OPP 384–850 MHz and `gpu_bin`; T612 (`UMS9230H`) OPP/rail data is
    still unrepresented.
- Updated `docs/DEVICE-FACTS.md` GPU section, `scripts/tools/README.md`,
  `README.md`; generated ignored `work/research/gpu-report.md`.
- Added Q44 for the GPU overlay/config+probe question; Q33 (runtime GPU_ID)
  remains open.

### Limits / open

- No GPU DT/config changes were applied and no hardware was touched.
- `scripts/research.py web` needs `BRAVE_SEARCH_API_KEY` or `SEARX_URL` for
  full web results; keyless fallback only gives DuckDuckGo instant answers
  and Wikipedia. `code`/`local`/`fetch` cover kernel source research.
- Next GPU step is a dedicated test branch enabling `&gpu` +
  `CONFIG_DRM_PANFROST=y` + `CONFIG_SPRD_PM_DOMAINS=y`, keeping first-boot
  fallback GPU-off, then reading Panfrost probe/GPU_ID on hardware.
- This session's tool/docs commit is local only (not pushed); `git diff
  --check` and `python3 -m py_compile scripts/research.py` are clean.

---

## 2026-12-17 — session 26: resolve Q39/Q40, confirm GNSS CALI mapping in blob, add PUB_INT_EN0 gate

**State:** Continued the clean-room Marlin3 Lite vendor-blob work.  Closed the
firmware delay and post-CALI init questions from disassembly, confirmed the
GNSS CPU-to-system CALI mapping in the blob, added a default-off
`pub_int_en0` pressure-test gate mirroring the vendor slp PUB_INT_EN0 writes,
and refreshed docs/analysis.  DTS nodes remain disabled; no hardware touched.

### Done

- **Q39 resolved (delay unit).** WCN function `0x00102eea` is a microsecond
  delay: it rejects `us >> 10 != 0` (literal string
  `(time_in_us >>10) == 0` next to `os_api.c` at CPU `0x102f20`) and waits
  for `26 * us` ticks from `0x00102524(3)`.  The CALI loop at
  `0x00103dc6..0x00103de2` calls `0x00102eea(1000)` = 1 ms per poll, max
  `0x96` = 150 tries (~150 ms), so the host's 66 polls at 3–5 ms
  (~200–330 ms) cover it.
- **Q40 resolved (post-CALI init).** `0x00108d4c` is the firmware's
  post-CALI platform/service initialization sequence (22 calls incl.
  `marlin_fm_ctrl.c` init `0x001e2902`, clock/timer setup `0x0010b484`, and
  other service inits) run before writing `0xf0f0f0ff`; it is not a
  host-visible register operation.
- **GNSS CALI mapping confirmed in firmware (Q32 narrowed).** GNSS function
  `0x0005f6ee` loads CPU literal `0x000abf4c` (file offset `0xfae8`) and
  checks `*(u32 *)0x000abf4c == 0x01314520` (literal file offset `0xfaf0`).
  With CPU link base `0x50000` -> system `0x40a50000` (delta `0x40a00000`),
  `0xabf4c + 0x40a00000 == 0x40aabf4c`, exactly the vendor
  `M3L_GNSS_CALI_ADDRESS` at file offset `0x5bf4c` inside `gnss-dram`.
  Bootstatus `0x40aabf6c` maps to file offset `0x5bf6c` (`CALI + 0x20`);
  `0x12345678` is a literal at CPU `0x54670`.  Zero-gap and tail writes
  still need hardware confirmation.
- **New default-off `pub_int_en0` gate** (`0444`) in
  `overlay/drivers/misc/unisoc_wcn/unisoc_wcn_boot.c`:
  - mirrors vendor function-0 CMD52 AON read-modify-write of register
    `0x1c0` (`REG_PUB_INT_EN0`), reading back and logging before/after;
  - sets mask `0x7d` (bits 0 `mem_save_bin`, 2 `req_slp`, 3 `wifi_open`,
    4 `bt_open`, 5 `wifi_close`, 6 `bt_close`) before WCN reset when
    `upload_firmware` + `start_core` are enabled;
  - sets bit 7 `gnss_cali_done` before GNSS reset when `gnss_upload` +
    `gnss_start` are enabled;
  - `sdio_readback` additionally reads `0x1c0` (read-only) and logs it;
  - updated Kconfig, config-fragment/DTS comments and module ready logs.
- Updated `scripts/re/handoff_analysis.py` (adds `0x102eea` range and
  GNSS literal-mapping scan) and `docs/DEVICE-FACTS.md`; `git diff --check`
  clean and regenerated ignored handoff dumps.

### Limits / open

- Local commits only (branch is now ahead of `origin/rmx3830/re-wcn`); push
  is still waiting for an explicit request, then CI must compile these gates.
- Hardware test still required for Q32/Q35/Q36/Q38/Q41/Q42.  Suggested staged
  runs (DTS overlay enables `sdio1` + WCN node with `broken-cd`):
  1. `auto_power=1 sdio_transport=1 sdio_readback=1` (read-only incl.
     AON `0x1c0`);
  2. GNSS readback/upload/start with `pub_int_en0` on/off to compare;
  3. WCN upload/start with `pub_int_en0=1` to test the vendor slp mask.
- Still unimplemented: GNSS CALI/efuse writeback across a chip power cycle,
  `gnss_powerdomain_close()`/reopen, slave IRQ handler, `slp_mgr_reset()`
  host sleep state, and `mem_pd_save_bin()` CP handshake (Q43/Q38).

---

## 2026-12-16 — session 25: mirror vendor GNSS blob boot path behind default-off gates

**State:** Continued vendor-blob work on the Marlin3 Lite GNSS side.  Refined
the GNSS image/window analysis, added default-off `gnss_upload` and
`gnss_start` gates to `unisoc_wcn_boot`, and refreshed the RE handoff
generator/docs.  DTS nodes remain disabled; no hardware was touched and the
new code has not been built yet.

### Done

- **GNSS blob layout tightened from the raw image:**
  - exact nonzero runs are `0x00000..0x2a5a4` (159,849 nonzero bytes),
    `0x53fc0..0x54443` (0x483-byte Thumb block; start equals initial SP
    `0xa3fc0` minus base `0x50000`) and `0x88000..0x91802` (38,914 bytes of
    printable `@id:` log/format strings); everything else is zero;
  - live DT windows line up with a linear write from system `0x40a50000`:
    offsets `0x0..0x2b000` -> `gnss-iram 0x40a50000..0x40a7b000`, and
    `0x40a50000 + 0x30000 == 0x40a80000`, so offsets `0x30000..0x60000`
    -> `gnss-dram 0x40a80000..0x40ab0000` (the zero `0x5000` file gap is the
    only hole); `gnss-te-mem 0x40e40000` is a separate dump window;
  - all 166 LDR-literal string refs (76 unique addresses) in
    `gnss_xrefs.json` fall inside those two linear windows; the `@id:` tail
    has no direct LDR-literal reference in that scan;
  - updated `scripts/re/handoff_analysis.py` and regenerated the ignored
    handoff analysis dumps (`gnss_q32_layout.txt`).
- **New default-off `gnss_upload` gate** (requires `sdio_transport`):
  requests `gnssmodem.bin` (DT `gnss-firmware-name` overridable), refuses a
  signed `BTHD` wrapper, caps the C51 image at `0x91802`, validates the raw
  vector table, opens the GNSS domain if needed, and writes the full raw file
  linearly to `0x40a50000` exactly like vendor `request_firmware` path.
- **New default-off `gnss_start` gate** (requires successful `gnss_upload`):
  clears bit 0 of GNSS reset `0x40bc8280`; polls the CALI flag
  `0x01314520` at `0x40aabf4c` 15 x 100 ms, reads the 12-byte efuse at
  `0x40aabf40` when CALI is valid, then polls bootstatus magic `0x12345678`
  at `0x40aabf6c` 125 x 20 ms.  All post-start accesses are read-only.
- **Order and state:** GNSS runs before WCN in `boot_work` matching vendor
  first-power-on order; GNSS domain-open state is tracked and cleared on
  power-off/remove; gates log "would ..." when disabled; updated Kconfig,
  config-fragment comment, DTS comment and `docs/DEVICE-FACTS.md`.
- `git diff --check` clean.

### Limits / open

- Local commit only so far; push to trigger CI for the new gates.  No
  hardware run yet.
- Suggested staged hardware tests (DTS overlay must enable `sdio1` + WCN
  node with `broken-cd`; power-cycle between boots):
  1. pre-upload window read: `auto_power=1 sdio_transport=1 gnss_readback=1`
     (`gnss_upload=0 gnss_start=0 upload_firmware=0 start_core=0`);
  2. GNSS upload only: add `gnss_upload=1`, keep `gnss_start=0`; a failure log
     gives the exact system address/offset that cannot be written (Q32);
  3. GNSS reset/state diagnostic: `auto_power=1 sdio_transport=1
     gnss_upload=1 gnss_start=1` (keep WCN upload/start off).
- Q32 still open on hardware: whether the `0x5000` zero gap and the
  `0x40ab0000+` tail writes are accepted/needed.  GNSS calibration writeback,
  `sdio_pub_int_gnss_en0()` and `gnss_powerdomain_close()` are not implemented
  (new Q43).

---

## 2026-12-16 — session 24: CI green; add guarded GNSS domain-open/window probe

**State:** The pushed stage-2 WCN driver passed the actual fork CI build.
Added a new default-off `gnss_readback` module parameter to resolve Q32 on
hardware without enabling GNSS upload/start.  DTS nodes remain disabled; no
hardware was touched.

### Done

- **CI verified:** pushed run `49798598547` completed **success** after
  Codeberg recovered (the session-23 failure/stall was transient fetch
  infrastructure).  The stage-2 driver and `CONFIG_MMC` dependency compile on
  the pinned 7.1 fork.
- **New `gnss_readback` gate** (default `false`, `0444`) in
  `overlay/drivers/misc/unisoc_wcn/unisoc_wcn_boot.c`:
  - after SDIO func1 is up, mirrors vendor `gnss_powerdomain_open()`:
    reads `PD_GNSS_SS_AON_CFG4` `0x4083c0c8`, clears `FORCE_DEEP_SLEEP`
    `BIT(3)`, writes it back, then polls `CHIP_SLP` `0x4083c00c` up to 3
    times at 3–6 ms for `GNSS_SS_PWRON_FINISH` `BIT(12)` or
    `GNSS_PWR_FINISH` `BIT(13)`;
  - unlike vendor, aborts with `-ETIMEDOUT` if the power-up bits never set,
    so it does not read while the domain is gated;
  - if up, reads 16-byte probe points at system `0x40a50000 +` offsets
    `0x00000`, `0x2b000`, `0x30000`, `0x53fc0`, `0x60000`, `0x88000`,
    `0x917f0` (stops at first I/O error).  It writes no GNSS window bytes
    and performs no GNSS reset/upload/start;
  - runs only when explicitly enabled; logs the disabled gate otherwise.
- Refreshed Kconfig title/help, config-fragment comment and DTS comment to
  describe the integrated transport and gates; `sdio1` and the WCN node
  remain `disabled`.
- `git diff --check` clean.  This new probe has not been compiled yet (local
  commit; push to trigger CI).

### Limits / open

- Hardware test still required for Q32/Q35/Q36/Q38/Q41/Q42; test command line
  for the readback probe: `auto_power=1 sdio_transport=1 gnss_readback=1`
  (keep `upload_firmware=0 start_core=0`, GNSS upload still disabled).
- New probe changes `PD_GNSS_SS_AON_CFG4` only through the verified vendor
  open sequence and does not implement vendor `gnss_powerdomain_close()`;
  power-cycle between boots.

---

## 2026-12-16 — session 23: integrate stage-2 polled SDIO boot transport

**State:** Imported Claude's stage-2 draft driver and Kconfig into
`overlay/drivers/misc/unisoc_wcn/` and fixed the review issues before
compile/hardware validation.  DTS remains unchanged (`sdio1` and the WCN
node are still disabled); no hardware was touched.

### Done

- **Imported stage-2 transport.** `unisoc_wcn_boot.c` now has the polled
  SDIO transport: function-0 FBR system-address writes (`0x15c..0x15f`),
  function-1 CMD53 at address `0x0f` with 840-byte blocks/64 KiB bounce
  (32 KiB fallback), `wcnmodem.bin` upload to `0x40500000` capped at
  `0xe73b0` with signed `BTHD` refusal, reset release at `0x40088288`,
  CALI handshake at sync+`0x18`/`0x405e73b0`, and 201-poll ready check.
  All hardware paths stay behind default-off module parameters
  (`auto_power`, `sdio_transport`, `sdio_readback`, `upload_firmware`,
  `start_core`); GNSS upload/start remains absent.
- **Kconfig** now depends on `MMC`.
- **Fixes applied after review:**
  - call `sdio_disable_func()` if block-size setup fails after enable;
    precheck `host->max_blk_size >= 840` and log host/func block sizes
    (`Q41` test data);
  - serialize instance binding/removal with a global mutex and reject SDIO
    probes after platform removal; schedule boot work under the instance
    lock;
  - platform `remove()` now detaches the SDIO function via
    `device_release_driver()` before devres state is freed, preventing a
    UAF on platform-unbind-while-SDIO-bound;
  - `sdio_remove()` warns if `sdio_disable_func()` fails.
- `git diff --check` clean. No local build (Termux has no cross toolchain);
  push triggers the overlay CI build, then hardware testing still requires a
  user-flashed local DT overlay with `broken-cd` as documented in Q38.
- Pushed `rmx3830/re-wcn` to `origin` and removed the handoff ZIP from
  scope (it remains the pre-integration stage-1 package).
- **CI status:** push-triggered run `49798598547` failed in the
  `Fetch fork at pinned SHA` step before applying the overlay (Codeberg
  connection reset/HTTP 503, exit 128); a rerun got past the failure and was
  still stuck in the same fetch step with no compiler result as of
  13:03 UTC.

### Limits / open

- Q37 stub works on current 7.1 but remains an upstream-quality cleanup;
  Q38 card detect/rescan and skipped vendor pre-start steps; Q39/Q40 CALI
  delay/`0x108d4c`; Q41 `sdhci-sprd` 840-byte/SDR support; Q42 GPIO polarity.
- Next: obtain a successful CI run once the pinned fork fetch succeeds; fix
  any kernel-build errors; build a local test overlay enabling the WCN node +
  `sdio1` with `broken-cd`, then run the user hardware steps one gate at a
  time with GNSS disabled.

---

## 2026-12-16 — session 22: review Claude stage-2 SDIO boot transport draft

**State:** Read `/storage/emulated/0/Alarms/STAGE2-SDIO-NOTES.md`,
`Kconfig`, `unisoc_wcn_boot.c` (1,296 lines) and
`0001-misc-unisoc_wcn-add-minimal-polled-SDIO-boot-transpo.patch`.  The draft
is outside the repo, was not integrated, and has not been built or tested on
hardware.

### Done

- **Patch consistency.** In a temporary copy of the current stage-1 overlay
  files, `patch -p1` applies cleanly and reproduces the staged full driver and
  Kconfig byte-for-byte.  The patch is rooted at kernel-tree
  `drivers/misc/unisoc_wcn/...`, while this repo stages them under
  `overlay/drivers/misc/unisoc_wcn/...`; integration must map/apply to the
  overlay paths.
- **Q37 checked against Linux 7.1 source.** Mainline `sdio_writeb()` /
  `sdio_readb()` call `mmc_io_rw_direct(func->card, ..., func->num, ...)` and
  dereference only `func->card`/`func->num` (plus NULL check).  Thus the
  zeroed stub `func0` with `card = func1->card` and `num = 0` reaches
  function-0 FBR addresses `0x15c..0x15f`; unlike `sdio_f0_writeb()` there is
  no `0xf0..0xff` restriction.  This works on the current 7.1 tree but relies
  on core-private helper semantics, so it is fragile for upstream quality.
- **Vendor constants/order rechecked.** `sdiohal_dt_set_addr()` writes four
  FBR bytes LSB-first; `max_bytes()` ceiling is 512 in byte mode; function-1
  chunking matches vendor `sdiohal_dt_write()`; `marlin_start_run()` reads,
  clears bit 0, writes and reads back `0x40088288`; `check_cp_ready()` polls
  201 times; CALI polls 66 times; signed wrapper magic is
  `SEC_IMAGE_MAGIC=0x42544844`; upload cap `0xe73b0` stops before sync area
  `0x405e73b0`.
- **Remaining defects/risks found before integration:**
  1. If `sdio_enable_func()` succeeds but `sdio_set_block_size(840)` fails,
     `unisoc_wcn_sdio_probe()` frees buffers without calling
     `sdio_disable_func()`.
  2. Platform `remove` cancels work, powers off and drops `host_np` but does
     not unbind the SDIO function; unbinding the platform device while SDIO
     remains bound leaves `func1`/SDIO drvdata pointing at devm-freed `wcn`
     (UAF risk on later SDIO remove).
  3. Block size 840 requires `host->max_blk_size >= 840`; `sdhci-sprd`
     support for 840-byte blocks/SDR modes is still unverified (Q41).
  4. No card rescan/card-detect hook exists; local test overlay must enable
     both nodes and add `broken-cd` to `sdio1` (Q38).
  5. Vendor pre-start extras for the `unisoc_wcn_slp=true` M3L path
     (`sdio_pub_int_btwf_en0()`, `slp_mgr_reset()`, `check_cp_clock_mode()`,
     `mem_pd_save_bin()`) are skipped.  `slp_mgr_reset()` is host state, but
     `mem_pd_save_bin()` interacts with the CP and remains an untested risk.
  6. CALI failure is logged and ready polling still runs, consistent with the
     firmware's 150-poll fall-through at `0x103dd2..0x103de2`; firmware delay
     unit and `0x108d4c` role remain unknown (Q39/Q40).
  7. GNSS upload/start remains absent/disabled (Q32); `enable-gpios` polarity
     remains Q42.
- No build or CI run was requested/performed; no device or hardware was
  touched.

### Limits / next actions

- Stage-2 is directionally sound, cautious about gates/firmware bounds and
  matches vendor flow, but is unbuilt and hardware-unverified.
- Fix error/lifecycle paths, then integrate into overlay only when requested;
  compile on an x86_64 host/CI, then have the user test in staged gates
  (`auto_power` + `sdio_transport`, readback, upload, reset/CALI/ready) with a
  local DT overlay (`broken-cd`) and GNSS still disabled.

---

## 2026-12-16 — session 21: Marlin3 Lite SDIO topology correction, cali handshake, handoff refresh

**State:** corrected the WCN topology from the erroneous integrated-SIPC branch
to the authoritative live C51 SDIO DT, verified Claude's re-baseline against
vendor source, found the missing firmware/host CALI handshake, and rebuilt the
handoff with precomputed disassembly.  No hardware was touched, no packages
were published and nothing was pushed.

### Done

- **Topology correction (verified from live DT / dtbo / vendor source).**
  Live `sprd-marlin3` is `unisoc,marlin3lite_sdio`, `sdhci-name = <&sdio1>`,
  GPIOs 116/177/53/52, supplies `vddwcn`/`vddwifipa`/`vddsim2`, clocks
  `aon_clk AUX2`/`ext_32k`/`aon_gate AUX2_EB`, child `wlan` =
  `sprd,sc2355-sdio-wifi`; live `sdio1` is `sdio_wifi` and `sdio3` is eMMC.
  Real Hulk dtbo entries 15–19 (board id `0x410000`) use
  `unisoc,marlin3lite_sdio`; entry 0 is UIS7863 and was misread.  Vendor
  `sprd_wcn.c` dispatches `unisoc,marlin3lite_sdio` to
  `g_marlin3lite_sdio_data`/`marlin_probe()`.  Superseded/retracted:
  session 19/20 integrated claims and commits `31efaa7`, `a9279fb`, `8be332a`.
- **Code restored/corrected locally.** `overlay/drivers/misc/unisoc_wcn/unisoc_wcn_boot.c`
  and `Kconfig` are back on the Marlin3 Lite SDIO stage-1 path; `overlay/arch/arm64/boot/dts/sprd/ums9230-hulk.dts`
  has the corrected `sdio1`/`sprd-marlin3` nodes (both `status = "disabled"`,
  no upload transport yet).  The DTS was syntax-checked with `dtc` against a
  copy of the preprocessed board DTS (only pre-existing base warnings).
- **Vendor SDIO constants/order verified.** Power order in `chip_power_on()`;
  `sdiohal_ids = {SDIO_DEVICE(0,0)}` is literal 0:0 (not wildcard in
  mainline `sdio_match_one()`); FBR sysaddr writes `0x15c..0x15f`; payload
  streamed to func 1 address `0x0f` with 840-byte blocks; `marlin_dt_write_firmware()`
  uses `sdiohal_dt_write_small_buf(0x40500000,...)`; `write_buffer_size` is
  64 KiB with 32 KiB fallback; start register `0x40088288` (GNSS
  `0x40bc8280`); ready poll at `0x405e73b0` up to 201 tries at 3–5 ms.
- **Found the missing CALI handshake (Q-D answered).** Vendor
  `pre_btwifi_download_sdio()` calls `marlin_write_cali_data()` before
  `check_cp_ready()`: it waits for `0xf0f0f0f1` (`SYNC_CALI_WAITING`), writes
  `tsx_dac_data` (2 bytes at sync+0x18, default `0xffff`), writes
  `0xf0f0f0f2` (`SYNC_CALI_WRITE_DONE`), then waits for `0xf0f0f0ff`.
  WCN blob at `0x103db2` (via `b.w 0x103db2` at `0x10122a`) writes
  `0xf0f0f0f0` → `0xf0f0f0f1`, polls for `0xf0f0f0f2`, calls `0x108d4c`, then
  writes `0xf0f0f0ff` to CPU `0x1e73b0` = system `0x405e73b0`.
- **Q32 updated (still open).** GNSS `0x53fc0..0x54443` is real Thumb code
  (0x483-byte extent), not junk; initial SP `0xa3fc0` minus link base
  `0x50000` equals `0x53fc0`; `0x2b000..0x30000` and `0x60000..0x88000` are
  zero; tail `0x88000..0x91802` is printable log text.  Claude's
  `[0,0x2b000)+[0x30000,0x60000)` segmentation remains inferred/unverified;
  GNSS upload stays disabled/capped.
- **RE tooling/docs.** Added `vectors` to `cortexm_fw.py`, added
  `scripts/re/handoff_analysis.py`, generated precomputed WCN/GNSS dumps
  (`*_info/vectors/layout/files/boot_path`, full `*_functions_disasm.txt`,
  `gnss_q32_layout.txt`, `analysis/README.txt`), and updated
  `docs/DEVICE-FACTS.md` and `work/handoff-rmx3830-re/START-HERE.md` with
  verified SDIO facts and open questions.  Refreshed staging driver/docs/DTS
  and regenerated `/sdcard/rmx3830-re-handoff-for-claude.zip` (+ `.sha256`).

### Limits / open

- No hardware test; no WCN SDIO transport, upload, core start or cali/ready
  implementation in the mainline driver yet.  `sdio1` and the WCN node remain
  disabled for boot safety.
- Open: Q32 GNSS map; Q35 real stock SDIO vendor/device IDs; Q36 whether Hulk
  needs PMIC bound-register writes and any extra pre-start writes; external
  Claude still lacks Capstone (now served by precomputed text dumps).
- Local `rmx3830/re-wcn` changes not pushed/CI-run.

### Next actions

1. Have Claude use the refreshed handoff to draft the minimal SDIO transport
   (probe/rescan `sdio1`, FBR sysaddr + func1 writes, reset/start/cali/ready)
   gated by off-by-default module parameters; keep GNSS upload disabled.
2. User runs read-only stock-phone checks if available: SDIO vendor/device IDs
   (`/sys/bus/sdio/devices/*/vendor`, `device`, `modalias`) for Q35.
3. Review/compile patch on host or CI only when explicitly requested; then
   hardware test by user.

---

## 2026-12-16 — session 20: extend RE to GPU, WiFi and camera (partially superseded)

**State:** continued the vendor reverse-engineering line.  The WCN firmware
tooling now recovers function entries and call targets, and the same evidence
gathering was applied to the GPU and camera stacks.  No new hardware was
touched.

### Done

- **`scripts/re/cortexm_fw.py` extended** with `find` (hex patterns),
  `layout` (zero runs, entropy, last nonzero byte) and `functions` (vector
  handlers + Thumb BL/BLX targets, per-entry string refs and call counts, JSON
  export).
- **WCN firmware map.** WCN: 3554 function entries, 13,310 BL/BLX calls, 355
  string refs.  Largest mapped regions include `sdiom_cp.c` code around
  `0x001072d2..0x00107f64`, `scheduler.c` around `0x00172b06..0x001730ba`,
  `cmd_tx.c` around `0x00143f96..0x00146c1c` and `receive.c` around
  `0x0012d19e..0x0012d48c`.  GNSS: 630 entries, 3290 calls, 166 string refs;
  `BBController.c`/`AEController.c`/`TE` code clusters at
  `0x00057344..0x00061e94` and the version function at
  `0x00061a04..0x00061e94`.
- **GNSS image layout (Q32 evidence).** (Corrected in session 21) `0x0..0x2b000`
  is IRAM-sized; `0x2b000..0x30000` is zero; `0x30000..0x60000` contains a
  real 0x483-byte Thumb code block at `0x53fc0..0x54443` (not just small
  data), `0x60000..0x88000` is zero and `0x88000..0x91802` is printable ASCII
  debug/log text.  The loader's exact write length is still unconfirmed and
  GNSS upload stays disabled/capped.
- **GPU.** Live Hulk DT: `gpu@23100000`, compatible `sprd,mali-natt`,
  `gpu-supply = <&vddgpu>`, 3 × GIC SPI 60 IRQs (`JOB`/`MMU`/`GPU`), OPPs
  384/512/614.4/768/850 MHz.  The vendor `gpu/natt` stack is ARM Mali Kbase;
  `mali_kbase_core_linux.c` maps `GPU_ID_PRODUCT_TNAX` to `Mali-G57`.  The
  pinned 7.1 fork already contains Panfrost with `arm,mali-bifrost` and
  Bifrost G5x support, but the overlay has no GPU node or
  `CONFIG_DRM_PANFROST` yet.
- **WiFi — RETRACTED by session 21.** This session incorrectly concluded the
  C51 was the integrated Marlin/SIPC path from dtbo entry 0 (a UIS7863 6H10
  overlay).  The authoritative live C51 DT and Hulk entries 15–19 use
  `unisoc,marlin3lite_sdio` on `sdio1` with a `sprd,sc2355-sdio-wifi` child;
  `sdio3` is eMMC.  Wi-Fi/BT/GNSS, if/when brought up, travel over SDIO, not
  SIPC.  See session 21.
- **Camera.** Vendor `common/camera` source exists (CAM sys, DCAM/ISP, CPP,
  flash, sensor core).  Live DT sensor slots: main `0x20` on i2c0 (reset GPIO
  44, dvdd 77, CSI PHY 2), sub `0x20` on i2c1 (reset 41, CSI PHY 0), main2
  `0x43` on i2c1 (reset 45, CSI PHY 4), sub2 `0x6e` on i2c4 (reset 114, mot
  112, avdd 130, CSI PHY 3).  The fork has many generic I2C sensor drivers but
  no Unisoc DCAM/ISP/CPP platform driver.

### Follow-up

- Pushed `rmx3830/re-wcn` at `9ada84c`; CI `49662837467` is green.
- Pushed the integrated resource-name fix at `8be332a`; CI `49665065337` is
  green (8m13s).
- Fixed the integrated-node resource names: `merlion-chip-en-gpios` /
  `merlion-rst-gpios` and `vddwcn` / `vddwifipa` / `dcxo1v8` are now accepted
  alongside the SDIO-era `enable` / `reset` / `avdd12` / `avdd33` names.
  Without this the driver would never bind the C51 node because it required
  `enable-gpios` and `reset-gpios`.
- Finished the integrated WCN stage-1 WIP already in the tree: the DT RAM
  window is mapped, the `sprd,ctrl-*` tables are parsed and walked, and
  `wcnmodem.bin` upload is gated behind `upload_firmware=0`.  Upload does not
  start the Cortex-M core and SIPC is still not connected.
- Fixed the `layout` command's all-zero-image formatting edge case.
- Created a self-contained handoff package for external Claude review at
  `/sdcard/rmx3830-re-handoff-for-claude.zip` (2.5 MiB, sha256
  `1a571464bc7e8035711f0fff6866a3558de57be09a45e513a7f11307cfaa06d4`).
  It contains `START-HERE.md` (full prompt), the two closed firmware blobs,
  the unstripped vendor `.ko` modules and Hulk INI files, live/stock/mainline
  DTS references, the stage-1 driver, the GPL vendor WCN source tree,
  the `cortexm_fw.py` tool and its xref/function JSON output, and the
  `DEVICE-FACTS.md`/`PROGRESS.md` of that session.  **The session-20 ZIP is
  stale and must not be used**; session 21 regenerated it with the corrected
  SDIO topology and precomputed disassembly dumps.
- Added `path` to the RE helper (function-level call tree).  GNSS reset
  follows `0x50120 -> 0x50a98 -> 0x50128`, then the literal branch at
  `0x50128` loads `0x76515`, i.e. main starts at `0x76514`; WCN reset follows
  `0x100128 -> 0x100130 -> 0x1002a2`.
- Added `functions files` to the RE helper: it groups embedded source-file
  strings into address ranges. WCN resolves 11 source files, led by
  `sdiom_cp.c` `0x107150..0x107fc4` (21 refs) and `scheduler.c`
  `0x172be0..0x17386a` (18); GNSS resolves 14, led by
  `BBController.c` `0x59232..0x5c306` (29) and `AEController.c`
  `0x5705c..0x591a2` (28).

### Limits / WIP

- Sensor model names are still unknown; the live DT uses generic
  `sprd,sensor-*` compatibles and the vendor sensor `.ko`/HAL is not in this
  workspace.
- The GPU product ID and Panfrost compatibility are not verified on hardware;
  the C51 OPP table reaches 850 MHz / 800 mV, so power/clock/regulator wiring
  must be checked before enabling it.
- WiFi/BT/GNSS are still blocked on the WCN SDIO transport and memory-power
  handshake; the stage-1 source does not upload firmware.
- No packages, publishes or device commands.  The new RE tool changes and docs
  are local.

### Next actions

1. Wire the Mali-G57 DT node and `CONFIG_DRM_PANFROST`, then check Panfrost probe/GPU_ID on hardware.
2. Obtain the C51 camera sensor modules/HAL config to resolve Q34 before porting DCAM/ISP.
3. Continue the WCN SDIO direct-write/boot handshake and keep GNSS upload disabled until Q32 is closed.

---

## 2026-12-15 — session 19: first clean-room Marlin3 Lite WCN source

**State:** moved from firmware analysis to an original in-tree 7.1 source for
the WCN boot stage.  This is deliberately a small, reviewable driver rather
than a copy of the 5.15 vendor stack.

### Done

- **New source.** `overlay/drivers/misc/unisoc_wcn/` contains
  `unisoc_wcn_boot.c`, `Kconfig` and `Makefile`; patch
  `overlay/patches/0004-misc-add-unisoc-wcn-boot.patch` wires it into
  `drivers/misc`.  Config gate: `CONFIG_UNISOC_WCN_BOOT=y` in the board
  fragment and the CI required-config list.
- **What the driver does.** It binds `unisoc,marlin3lite_sdio`, acquires the
  board `dcxo18`/`dvdd12`/`avdd12`/`avdd33` supplies, `clk_32k`/`source`/
  `enable` clocks and enable/reset/wakeup/IRQ GPIOs, parses the three PMIC
  bound-chip tuples, and implements the observed power sequence
  (`dcxo18 -> clocks -> dvdd12 -> chip enable -> reset release -> avdd12 ->
  avdd33`) with a reverse teardown path.  Hardware power-up is behind
  `auto_power=0` until the SDIO transport exists.
- **Firmware validation.** It requests `wcnmodem.bin` and `gnssmodem.bin`,
  checks the Cortex-M initial SP and Thumb reset vector against the link base
  and image extent, enforces the Marlin3 Lite WCN window `0xe7400`, and logs
  the embedded version/project tags (`MARLIN3_…`, `sc2355_marlin3_lite`,
  `GNSS_…`, `W24.46.1`).  It does **not** upload the images to the WCN core.
- **Legal basis recorded.** The vendor kernel-side WCN source is
  `GPL-2.0-only`; this file is an original reduced implementation, keeps the
  GPL-2.0-only identifier, and no proprietary firmware blob is committed.
  Firmware analysis copies remain in ignored `work/re/wcn/`.

### Limits / WIP

- Not compile-tested yet: no branch push/CI run for this change.  The patch
  applies cleanly to the pinned fork's `drivers/misc/Kconfig`/`Makefile` and
  the board DTS builds to a DTB with `dtc` with no new warnings, but no kernel
  object has been built.
- **Transport correction (2026-12-15) — RETRACTED 2026-12-16.** This session
  temporarily changed the driver to `unisoc,integrate_marlin` (integrated WCN
  over SIPC) from the wrong dtbo entry 0.  Session 21 restored Marlin3 Lite
  SDIO (`unisoc,marlin3lite_sdio`, `sdio1`) based on the authoritative live
  C51 DT and Hulk entries 15–19; the `sprd,ctrl-*`/`0x87000000` path is not
  C51 hardware.

### Next actions

1. Compile the branch in CI, fix any 7.1 API errors, then add the C51 board
   node with the live supplies/clocks/GPIOs.
2. Port the minimal SDIO direct-write/boot handshake (`sdiohal` address/data
   window -> CP memory upload -> reset release -> sync word) before enabling
   `auto_power`.
3. Keep GNSS upload disabled until Q32 is resolved on hardware.

---

## 2026-12-15 — session 18: start vendor reverse engineering (Marlin3 Lite WCN/GNSS)

**State:** stopped treating the vendor stack as only a documentation matrix and
started the hardest implementation work: binary RE of the closed Unisoc WCN
subsystem.  First target is **Marlin3 Lite WCN** (Wi-Fi/BT/FM/GNSS), because it
is the highest-value closed stack and the vendor drop has the kernel-side WCN
source plus symbol-bearing `.ko` files to anchor the firmware analysis.

### Done

- **Read-only extraction from the running C51.** Copied `/odm/firmware/wcnmodem.bin`
  (947,120 B), `gnssmodem.bin` (595,970 B), the Hulk Wi-Fi/BT INI files and the
  unstripped `/vendor/lib/modules/{unisoc_wcn_bsp,sprd_wlan_combo,sprdbt_tty,sprd_fm,unisoc_gnss_*}.ko`
  into ignored `work/re/wcn/`; no device writes.
- **Firmware format identified.** Both blobs are raw little-endian Cortex-M
  vector-table images (not ELF, not `SEC_IMAGE_MAGIC`, no `WCNM` wrapper):
  WCN links at `0x00100000` (SP `0x001a0aa0`, reset `0x00100318`, 58 external
  IRQ vectors); GNSS links at `0x00050000` (SP `0x000a3fc0`, reset `0x00053c2c`,
  52 IRQs).  WCN strings: `MARLIN3_20A_W25.02.3`, `sc2355_marlin3_lite`,
  `01-08-2025 10:23:48`.  GNSS strings: `GNSS_20BL_`, `W24.46.1`.
- **Loader path mapped from vendor source.** `request_firmware("wcnmodem.bin")` /
  `request_firmware("gnssmodem.bin")` raw-byte paths write directly to the WCN
  system addresses (`CP_START_ADDR` `0x40500000`, `M3L_GNSS_CP_START_ADDR`
  `0x40A50000`); `/dev/block/by-name/wcnmodem` is absent on the live C51, so
  the `/odm/firmware` request_firmware path is the relevant one.
- **RE tool started.** Added `scripts/re/cortexm_fw.py` (Capstone): parses the
  vector table, disassembles, and scans Thumb LDR-literal references against
  printable literal slots.  Initial run recovered 136 unique strings / 355
  candidate refs from `wcnmodem.bin` (e.g. `sdiom_cp.c`, `scheduler.c`,
  `vdev_txrx.c`, `wifi_scan.c`, `marlin_fm_ctrl.c`, `qmu_tx.c`, `cmd_tx.c`) and
  36 / 166 from `gnssmodem.bin` (`BBController.c`, `AEController.c`,
  `AEScheduler.c`, `TEController.c`, `SWTrackingLoop.c`, `ViterbiController.c`).
- **Vendor module state confirmed.** `/vendor/lib/modules` WCN modules are not
  stripped and expose symbols; the matching kernel-side source is already in
  `vendor-dt-modules-5.15/bsp/modules/kernel5.15/wcn` (256 files: WLAN combo,
  BT TTY, FM, GNSS, `unisoc_wcn_bsp`).

### WIP / next

- Continue tracing the WCN boot/SDIO handshake and use the vendor source as the
  porting base for a minimal in-tree 7.1 loader/driver; do not try to load the
  5.15 `.ko` blobs.
- `M3L_GNSS_FIRMWARE_MAX_SIZE` is `0x2b000` in `umw2652_glb.h`, but the raw
  `gnssmodem.bin` is `0x91802`; the `request_firmware` raw path writes
  `firmware->size` without that max check.  Confirm the real GNSS SRAM/window
  before implementing the port.
- No new packages, no publishes, no device commands; existing touch/charger
  validation packages remain staged.

---

## 2026-12-15 — session 17: enable real controllers and build combined full-live image

**State:** the first green touch/charger builds were compiling the drivers but
silently leaving out the controllers they need.  The config fragment selected
`CONFIG_PINCTRL_SPRD_UMS9230` without its parent `CONFIG_PINCTRL`, and never
selected `CONFIG_GPIO_SPRD`, `CONFIG_I2C_SPRD` or `CONFIG_SPI_SPRD`; the CI gate
printed those symbols but did not require them.  The resulting `.config` had
`# CONFIG_PINCTRL is not set` and `# CONFIG_GPIO_SPRD is not set`, so AP GPIO
133/144/146 and the I2C2/SPI3 adapters could not exist at runtime.

### Done

- **Controller config fix.** On `rmx3830/charger-live-wip`, `rmx3830/touch-live-wip`
  and `rmx3830/full-live-wip`, enable `CONFIG_PINCTRL`, `CONFIG_PINCTRL_SPRD`,
  `CONFIG_PINCTRL_SPRD_UMS9230`, `CONFIG_GPIO_SPRD`, `CONFIG_I2C`,
  `CONFIG_I2C_SPRD` and `CONFIG_SPI_SPRD`.  Add CI gates for pinctrl, AP GPIO,
  I2C/SPI controllers and `CONFIG_INPUT_TOUCHSCREEN` so this cannot regress.
- **Touch latest.** `rmx3830/touch-live-wip` @ `10b16c3`, CI `49537634556`
  green.  The compatibility shim now resolves the DT phandle through
  `gpio_device_find_by_fwnode()` and adds `gpio_device_get_base()` instead of
  assuming the AP GPIO base is 0; `gpio-sprd` uses a dynamic base.  Local
  package `out/touch-test/kernel-test-touch-rmx3830.zip` (37,955,157 B,
  sha256 `c68472537688a08def6abdd49a1ce159c1e908f314bc59dd757a68fc8f060e19`).
- **Charger latest.** `rmx3830/charger-live-wip` @ `54b2a30`, CI
  `49534631215` green.  Includes the current-register rounding fix (`f4ff973`)
  and the controller config.  Local package
  `out/charger-test/kernel-test-charger-rmx3830.zip` (37,892,772 B, sha256
  `aa0146ee00317c433b370342bef97ae9a4fdbfac6886df203ef8d84ddd05e0bc`).
  The driver's power_supply name is `sgm41512-charger`; it exposes configured
  charge values, not battery voltage/current (the FGU provides those).
- **Combined image.** New branch `rmx3830/full-live-wip` @ `3a36f77` combines
  the touch driver/SPI3 node and the charger driver/I2C2 node on top of the
  panel/audio/thermal/PMIC line.  CI `49537675654` is green (8m1s).  Its
  artifact `.config` contains `CONFIG_PINCTRL=y`, `CONFIG_GPIO_SPRD=y`,
  `CONFIG_I2C_SPRD=y`, `CONFIG_SPI_SPRD=y`,
  `CONFIG_TOUCHSCREEN_FOCALTECH_FT8057P=y` and
  `CONFIG_CHARGER_SGM41512=y`; the build log shows `pinctrl-sprd-ums9230.o`,
  `gpio-sprd.o`, `i2c-sprd.o`, `spi-sprd.o`, the FTS objects and
  `sgm41512.o`.  Local package
  `out/full-live-test/kernel-test-full-live-rmx3830.zip` (37,958,057 B,
  sha256 `8ff48fc30fa11828fa9086ef6124a63384c8da6596659f6311a3daaf4bdb0d99`).

### Limits / WIP

- No hardware probe, touch event or charge cycle has been observed.  The
  packages are unsigned, local-only and unflashed.
- The touch driver still uses legacy `gpio_request()`/`gpio_to_irq()`, but the
  compatibility shim now translates the AP GPIO phandle to its dynamic
  gpiochip base instead of assuming base 0.  Probe/IRQ behaviour is still
  unverified on hardware.
- The charger's JEITA/termination/thermal behaviour is unverified; keep the
  500 mA input / 1 A charge / 4.2 V test limits.
- The separate touch/charger packages remain the isolation tests; full-live is
  the combined image.

### Next actions

1. Flash `full-live` (or the separate packages) with the known-good fallback
   ready; record dmesg, touch events and charger/FGU values.
2. Check pinctrl/AP GPIO/I2C/SPI probe lines first; then SGM41512 probe at
   `2-006b`/`sgm41512-charger` and FTS probe at `spi3.0`/`fts_ts-modules`.
3. Record touch coordinates/multi-touch and one unplugged -> plugged ->
   unplugged charge cycle; stop if hot or if termination never occurs.
4. Update Q30/Q31 and the hardware-verification board with the results.

---

## 2026-12-15 — session 16: live charger and touch identity, both drivers build-green

**State:** no hardware report yet, but the two remaining first-class peripherals
now have build-green drivers and local test images. The live C51 DT resolved the
charger (SGM41512 at I2C2 0x6b) and confirmed the touch part (FocalTech FT8057P
on SPI3); both are ported rather than guessed.

### Done

- **Live DT facts.** Read `/proc/device-tree` with
  `dtc -I fs -O dts` and recorded the charger, battery and touch nodes in
  `docs/DEVICE-FACTS.md`. The charger is `charger@6b` under `i2c@200f0000`
  (I2C2), compatible `oplus,sgm41512`, IRQ AP GPIO 133; the running driver is
  `sgm41512-charger`. The touch client is `spi3.0`, driver `fts_ts-modules`,
  input device `fts_ts-modules`, chip type `_FT8057P` (`0x80570C28`), IRQ AP
  GPIO 144, reset AP GPIO 146, 10 points, 720x1600.
- **Charger branch.** `rmx3830/charger-live-wip` @ `f4ff973` adds a minimal
  `overlay/drivers/power/supply/sgm41512.c` plus the Kconfig/Makefile patch,
  the `&i2c2`/`charger@6b` node and `CONFIG_CHARGER_SGM41512=y`. CI
  `49530559484` is green (the earlier `49268406516` run proved the same
  driver; `f4ff973` only fixes current-register rounding). First-test limits are deliberately conservative:
  500 mA input, 1 A charge, 120 mA termination, 4.2 V; the stock full-batt
  target is 4.373 V. The vendor OPLUS charger-manager stack is not portable.
- **Touch branch.** `rmx3830/touch-live-wip` @ `8c600a2` copies the vendor FTS driver to
  `overlay/drivers/input/touchscreen/focaltech_ft8057p/`, adds the SPI3 touch
  node, Kconfig/Makefile patch and `CONFIG_INPUT_TOUCHSCREEN=y` /
  `CONFIG_TOUCHSCREEN_FOCALTECH_FT8057P=y`. CI `49530197875` is green and
  the log shows all FTS objects linking. 7.1 fixes: `of_get_named_gpio_flags`
  shim, `pde_data()`, `kernel_read()`, void SPI `remove`, `dev_get_drvdata()`,
  no bootloader `lcd_name=` gate; auto-upgrade/pinctrl disabled for bring-up.
  `8c600a2` also fixes the IRQ debug format and a NULL `irq_desc` deref.
- **Docs.** `docs/DEVICE-FACTS.md` now has the live touch identity, the live
  SGM41512 wiring/battery values and build evidence for both ports.
- **Packages.** Local only, not published:
  `out/charger-test/kernel-test-charger-rmx3830.zip` (37,860,171 B, sha256
  `9ac7e95c1496430a99846f779f81d56f4206dfc27eba0e8821c7b47ddc53658b`) and
  `out/touch-test/kernel-test-touch-rmx3830.zip` (37,927,584 B, sha256
  `25d95dd6949c2b5c0a0da57f639393ba391571b22bb4ff5f0dbae1c750245619`).

### Limits / WIP

- **No hardware probe or charge cycle.** The charger driver has never touched
  the SGM41512; the touch driver has never read the chip ID or delivered a
  touch event. Both images are unsigned and unflashed.
- **Touch risk.** The driver still uses legacy `gpio_request()`/`gpio_to_irq()`;
  the compatibility shim returns the controller-local pin and assumes the
  UMS9230 AP GPIO legacy base is 0. If probe fails, check the GPIO base and
  `/sys/kernel/debug/gpio` first.
- **Charger safety.** JEITA, termination and thermal behaviour are unverified.
  Keep the 4.2 V/1 A limits until a full plug/unplug test is recorded.
- **Audio/panel/keys/USB/eMMC/FGU** remain inherited but untested. The touch
  branch includes audio/thermal; the charger branch includes audio/thermal too.
  Neither package includes the other's new driver.

### Next actions

1. Flash the touch package and record `spi3.0`, `fts_ts-modules`, input device
   and touch events; fix GPIO/IRQ/chip-ID errors from dmesg.
2. Flash the charger package and record `/sys/class/power_supply/`, SGM/FGU
   voltage/current/temp and one plug/unplug cycle; stop if hot.
3. Only after both probes work, build a combined `full-live` image.
4. Keep the known-good fallback image; do not publish either local package
   without an explicit request.

---

## 2026-12-14 — session 15: audio card and PMIC ADC thermistors

**State:** another build-green test branch, still **no hardware report**. It
adds the UMS9230 audio card with the SC2730 PMIC codec and three board-level
PMIC ADC thermal zones on top of the full panel/PMIC/input image. Unsigned and
unflashed.

### Done

- **Branch.** `rmx3830/audio-thermal-wip` starts at `rmx3830/full-wip` and adds
  `f01487f` (audio + thermal DTS/config/gates). CI `49235239282` is green in
  9m50s; no build warnings.
- **Audio.** Enabled `SOUND`, `SND`, `SND_SOC`, `SND_SOC_SPRD`,
  `SPRD_AGDSP`, `SND_SOC_SPRD_UMS9230`, `SND_SOC_SPRD_VBC_V4_DSP`,
  `SND_SOC_SC2730` and `SND_SOC_UMS9230_DIGITAL`. The board `&sound` node is
  now `okay` with `model = "rmx3830"` and two backends:
  - `IIS0` -> `<&dig_codec 0>, <&sc2730_codec 0>`
  - `IIS1` -> `<&dig_codec 1>, <&sc2730_codec 1>`
  Both use I2S, frame inversion and `sprd,fixed-fmt = <24>`. The DAPM routes
  follow the stock C51 card: headphone and speaker from `HPL_OUT`/`HPR_OUT`,
  earpiece from `EAR_OUT`. The stock board DTS has no separate speaker-amp
  GPIO, so no external amplifier node is added.
- **PMIC ADC thermals.** Added generic-adc-thermal sensors on PMIC ADC channels
  1 (board), 2 (PA) and 4 (charger), using the stock lookup table, plus
  `board-thermal`, `pa-thermal` and `chg-thermal` zones under the existing
  `/thermal-zones`. Enabled `CONFIG_GENERIC_ADC_THERMAL`. The charger zone is
  a read-only sensor; it does not enable charging.
- **CI verification.** The build log contains `sc2730.o`,
  `ums9230-digital.o`, `sprd-card-common.o`, `ums9230-card.o`,
  `sprd-pcm-dma.o`, `sprd-mcdt.o`, `vbc-v4-dsp.o`, `thermal-generic-adc.o` and
  `sprd_thermal.o`; the CI DTB has the `sound` node with both IIS links, the
  enabled PMIC codec, the three sensors and the three zones. All new config
  gates passed.
- **Package.** `out/audio-test/kernel-test-audio-thermal-rmx3830.zip`
  (37,858,130 B, sha256 `fe17975bc75a752e45b19a4ff0bafb6d15e4e0d4283722afd25e04028f031d4e`)
  built from CI `49235239282`; `test.txt` inside covers the audio card,
  playback, PMIC ADC zones and the previous panel/PMIC tests. Local only.

### Limits

- No hardware has run this branch. The audio card may probe but stay silent,
  the speaker path is the least certain, and no headset-jack driver is wired.
- The PMIC ADC thermistor lookup table is copied from the stock board; the
  channels/values are not measured on this phone.
- `chg-thermal` exists only as a readout; charger detection/charging is still
  absent (Q22).
- Panel/backlight, keys, vibrator and USB role are inherited from `full-wip`
  and remain untested.

### Next actions

1. Check `/proc/asound/cards` and the `sound/snd/asoc/sc2730/ums9230` dmesg
   lines; report whether the card probes.
2. Try headphone/earpiece/speaker playback only after recording the card state;
   if silent, capture the DAPM route/control state.
3. Read the new `board-thermal`, `pa-thermal` and `chg-thermal` zones.
4. Keep the full-wip and earlier fallback packages available; if audio breaks
   boot, use the non-audio `full-wip` image.

---

## 2026-12-14 — session 14: panel, backlight, keys, vibrator and USB role

**State:** a new build-green combined branch, still **no hardware report**. This
is the first image that carries the panel and the PMIC/eMMC/USB/FGU work
together. It also adds the PWM backlight, the stock power/volume keys, the
PMIC vibrator and a Type-C-to-MUSB role-switch link. Unsigned and unflashed.

### Done

- **Branch.** `rmx3830/full-wip` starts at `rmx3830/pmic-extras` and adds
  `35e8789` (FT8057P-S patch carried under `overlay/patches/`, applied by CI
  before the build) and `877b5cc` (DTS/config for display, backlight, keys and
  USB role). CI `49183743863` is green in 7m49s; no build warnings.
- **Panel.** The existing FT8057P-S driver patch is applied in CI; `&disp`,
  `&dpu` and `&dsi` are enabled, the panel node is a child of `&dsi`, and the
  framebuffer console moves to DPU/DSI by disabling the `simple-framebuffer`
  DT node. The framebuffer region stays at `0x9caa8000`/`0x13d8000` and now
  carries `iommu-addresses = <&dpu …>`.
- **Backlight.** Added a `pwm-backlight` node on PWM channel 2, period 40000 ns
  (25 kHz), using the vendor HULK brightness table. Enabled `PWM`,
  `PWM_SPRD`, `BACKLIGHT_CLASS_DEVICE` and `BACKLIGHT_PWM`.
- **Keys.** Added `gpio-keys` with the vendor HULK mapping: power on PMIC EIC
  1 (active low), volume-up on PMIC EIC 4 (active high), volume-down on AP
  GPIO 124 (active low). Enabled `INPUT_KEYBOARD`, `KEYBOARD_GPIO` and
  `INPUT_EVDEV`.
- **Vibrator.** Enabled `INPUT_MISC` + `INPUT_SC27XX_VIBRA`; the fork's
  `sc2730.dtsi` already has `vibrator@1b90` (`sprd,sc2730-vibrator`).
- **USB role switch.** Changed `&usb` to `dr_mode = "otg"`, added the
  `usb-role-switch` marker and a `usb_hs_ep` graph endpoint. Added a
  `usb-c-connector` child under `&pmic_typec_pd` with the graph endpoint to
  `usb_hs_ep`, so TCPM can drive the MUSB role switch. Enabled
  `USB_ROLE_SWITCH`. There is still no VBUS boost, so host mode is only
  useful with a self-powered device.
- **CI verification.** The build log shows `panel-focaltech-ft8057p-s-720x1600.o`,
  `sprd_dpu.o`, `sprd_dsi.o`, `pwm-sprd.o`, `pwm_bl.o`, `gpio_keys.o`,
  `sc27xx-vibra.o` and `drivers/usb/roles/class.o`; the CI DTB has the panel,
  connector, backlight, keys, PWM and `dr_mode = "otg"` nodes. All new config
  gates passed.
- **Package.** `out/full-test/kernel-test-full-rmx3830.zip`
  (37,699,122 B, sha256 `b3fdf8d847b5d1843b67159293e1e971e640b3cd8b0e9aaa56c64814eb87c862`)
  built from CI `49183743863`; `test.txt` inside covers panel/backlight, keys,
  vibrator, USB role, RTC/thermal/CPUfreq/LEDs and the restore path. Local only.

### Limits

- No hardware has run this branch. The panel may stay black or hang the DPU,
  and the backlight table may not match the panel's actual curve.
- The key GPIO mapping is from the vendor HULK overlay, not from the live
  `/proc/device-tree`; pinctrl/mux state is unverified.
- The USB role link is wired like the Reeder board, but the C51 Type-C path is
  unproven. Without VBUS boosting, host mode has no power for a bus-powered
  device. Charger detection/charging is still absent (Q22).
- Touch, audio, camera, WiFi/BT, modem and GPU remain out of scope; eMMC HS200/
  HS400 and T612-specific OPP/rail data are still not enabled.
- `full-wip` is a test line; the known-good fallback image must stay available.

### Next actions

1. Flash this package only after the earlier eMMC/PMIC images have been
   reported, or use it with the fallback ready. Record the first visible panel
   lines and the exact dpu/dsi/panel/backlight dmesg errors.
2. Press power/volume keys and check `getevent -l`; test the vibrator if a
   force-feedback tool exists.
3. Check `/sys/class/usb_role/` and `/sys/class/typec/` before and after cable
   attach; test host mode only with a self-powered device.
4. If the panel path works, add touch and charger next; if it panics, keep
   `full-wip` out of the default line and use the panel branch for debugging.

---

## 2026-12-14 — session 13: PMIC extras, CPU DVFS and LEDs

**State:** another build-green line; **still no hardware report**. The new image
is the integration image plus the SC2730 RTC, Type-C/PD, UMS9230 SoC thermal
sensors, PMIC poweroff/restart, CPU DVFS and PMIC LEDs. Unsigned and unflashed,
like the others.

### Done

- **Branch.** `rmx3830/pmic-extras` starts at `rmx3830/integration` and adds
  `23fd551` (RTC + Type-C/PD), `eeacd4b` (SoC thermal), `14956f9`
  (poweroff/restart), `7359223` (CPU DVFS + cooling), `8f2d9d7` (PMIC LEDs)
  and `1ae5810` (`NEW_LEDS` fix). CI `49179821573` is green (7m25s); the
  earlier extra runs `49151774732`, `49152606476` and `49177710048` were
  green. `49179562018` failed the gate before `NEW_LEDS` was added.
- **RTC.** Enabled `CONFIG_RTC_CLASS` + `CONFIG_RTC_DRV_SC27XX`; the fork's
  `sc2730.dtsi` already has `rtc@200` (`sprd,sc2730-rtc`).
- **Type-C/PD.** Enabled `CONFIG_TYPEC`, `CONFIG_TYPEC_TCPM` and
  `CONFIG_TYPEC_SC27XX_PD`, and set `&pmic_typec_pd` to `okay`. TCPM gets a
  role switch only from the tcpc fwnode; the C51 DT has none, so **USB stays
  peripheral-only** even though the Type-C port is probed.
- **Thermal.** Enabled `CONFIG_THERMAL`, `CONFIG_THERMAL_OF` and
  `CONFIG_SPRD_THERMAL`; the fork's `ap_thm0`/`ap_thm2` nodes match
  `sprd,ums512-thermal`, and the SoC dtsi already carries the thermal zones.
  `CPU_THERMAL` now supplies the CPU cooling devices used by those maps.
- **Poweroff/restart.** Enabled `CONFIG_POWER_RESET` +
  `CONFIG_POWER_RESET_SC27XX`. The SC27xx MFD already creates the
  `sc2730-poweroff` platform device; the mainline driver registers sys_off
  handlers, so no extra DT node is needed.
- **CPU DVFS.** Enabled `CONFIG_CPU_FREQ`, `schedutil`,
  `CONFIG_ARM_SPRD_CPUFREQ_V2` and `CONFIG_CPU_THERMAL`, and set the SoC
  `cpufreq` node to `okay`. The driver reads the cluster DVFS bins from the
  eFuse and builds the OPP table over the SMCCC DVFS calls; CPU cooling is now
  available to the thermal zones.
- **PMIC LEDs.** Enabled `CONFIG_NEW_LEDS`, `CONFIG_LEDS_CLASS` and
  `CONFIG_LEDS_SC27XX_BLTC`; the fork's `sc2730.dtsi` already describes the
  red/green/blue breathing-light channels. The first gate run `49179562018`
  failed because `NEW_LEDS` is the parent menu symbol; `1ae5810` fixes it.
- **CI verification.** The merged `.config` has all CPUfreq/thermal/Type-C/
  poweroff/LED symbols `=y`; `board.dts` from the CI DTB has `rtc@200`,
  `pd@e00`, `led-controller@180`, both thermal controllers and `cpufreq` with
  `status = "okay"`; no new build warnings.
- **Package.** `out/kernel-test-pmic-extras-rmx3830.zip`
  (sha256 `a0e9269a…`, 37,621,695 B), built from CI `49179821573` with the
  stock vendor ramdisk; `unzip -t` clean. Local only.

### Limits

- No charger/Type-C role switch: FGU reports battery, Type-C can report cable/PD
  state, but the phone still cannot charge under 7.1.
- CPU DVFS depends on the secure monitor's DVFS SMC calls and the eFuse DVFS
  bins; a probe failure here would leave the CPU at its boot frequency.
- Thermal cooling maps now have CPU cooling devices via `CPU_THERMAL`, but
  the trip points/calibration are still the fork's defaults, not measured C51
  values.
- `poweroff`/`reboot` are expected to use the PMIC handlers; not tested.
- PMIC LEDs are a low-risk regmap test; the blue channel may not be wired on
  the C51 even though the fork DT exposes it.
- eMMC/USB/FGU are included from the integration branch; the panel is not.

### Next actions

1. Hardware report for the panel preview remains the first gate; nothing new
   can be validated until the tester flashes one image.
2. If the integration image works, try the PMIC-extras image for RTC,
   `/sys/class/typec/`, thermal zones, LEDs and `poweroff`/`reboot`.
3. Record any probe errors (`sc27xx-pd`, `sprd_thermal`, `sc27xx-rtc`,
   `sc27xx-bltc`, `sc27xx-poweroff`) with the exact dmesg line.
4. Charger is still the main missing power feature; the live DT/dtbo is needed
   to identify the actual charger path (Q22). Touch is still unported.

---

## 2026-12-13 — session 12: panel preview, eMMC, USB, fuel gauge and integration

**State:** five build/test lines are staged and build-green; **no new hardware
report yet**. Every image is unsigned and unflashed. The panel preview is public;
the eMMC, USB, FGU and integration packages are local until the user asks to
publish them.

### Done

- **Panel / FT8057P-S.** `rmx3830/panel-ft8057p` (`a960623`) carries the
  FT8057P-S panel driver as `overlay/patches/0001-drm-panel-add-ft8057p-s.patch`,
  DSI/DPU board wiring, the panel config fragment and the CI patch step. CI
  `49107203449` is green (build 9m36s, pack/publish 21s). Public pre-release
  `panel-preview-49107203449` has the CI-built
  `kernel-test-rmx3830-panel-ft8057p.zip` (sha256 `3603690a…`, 35,513,756 B)
  and the known-good first-boot fallback `kernel-test-rmx3830.zip`
  (sha256 `73c4a84b…`, 35,464,222 B). The panel image disables simpledrm so the
  DRM fbdev console should use the panel; the stock Android vendor ramdisk is
  used, so init may still stop after the log (no eMMC driver in that image).
- **eMMC.** `rmx3830/emmc-wip` (`783d4c2`) enables `sdio3` (8-bit, 3.0 V VCC,
  high-speed only, HS200/HS400 deferred), adds the 48 MiB CMA pool, and enables
  MMC, ext4/f2fs/erofs, loop/dm, SELinux and cgroups for the stock Android
  ramdisk. CI `48932862567` is green. Local package
  `out/kernel-test-emmc-rmx3830.zip` (sha256 `6d05540e…`).
- **USB.** `rmx3830/usb-wip` (`2886ff6`) enables the MUSB controller and UMS9230
  HS PHY, keeps `vddusb33` always-on because the mainline PHY does not consume
  `phy-supply`, and selects `CONFIG_USB_CONFIGFS_F_FS` (the hidden
  `CONFIG_USB_F_FS` is selected indirectly). CI `49124075652` is green; the DTB
  has `usb@64900000` and the HS PHY `okay`. Peripheral-only; OTG/Type-C role
  switching is not wired. Local package `out/kernel-test-usb-rmx3830.zip`
  (sha256 `90b3af2c…`).
- **Fuel gauge / battery.** `rmx3830/fgu-wip` (`7364ffa`) enables the SC2730
  FGU with the C51 ATL 4.45 V / 5000 mAh OCV and resistance tables, PMIC ADC,
  eFuse calibration and PMIC EIC battery-detect GPIO. The first CI run
  `49147637686` failed the config gate because `GPIOLIB` was unset and the EIC
  symbol was dropped; `CONFIG_GPIOLIB=y` fixed it. CI `49147908429` is green.
  Local package `out/kernel-test-fgu-rmx3830.zip` (sha256 `df403ab4…`).
- **Integration.** `rmx3830/integration` (`8217fa7`) starts from
  `rmx3830/emmc-wip` and cherry-picks the USB and FGU work, so one image has
  eMMC + USB peripheral + fuel gauge. CI `49149392205` is green (12m30s); the
  merged DTB has `mmc@201d0000`, `usb@64900000` with `dr_mode = "peripheral"`,
  and `fuel-gauge@c00` all `okay`; the config gate passed. Local package
  `out/kernel-test-integration-rmx3830.zip` (sha256 `a164df3b…`, 37,511,426 B).
- **Docs.** `docs/DEVICE-FACTS.md` now records the eMMC, USB and FGU facts
  (stock nodes, fork drivers and remaining gaps). This PROGRESS entry is the
  first one to list the panel, USB and FGU work together.

### Packages staged

| Test | Branch / CI | Package sha256 | Notes |
|---|---|---|---|
| Panel preview | `rmx3830/panel-ft8057p` / `49107203449` | `3603690a…` (public) | FT8057P-S, simpledrm off; stock vendor ramdisk; no eMMC |
| First-boot fallback | same release | `73c4a84b…` (public) | known-good framebuffer image |
| eMMC | `rmx3830/emmc-wip` / `48932862567` | `6d05540e…` | 8-bit HS eMMC + Android filesystem/SELinux config |
| USB | `rmx3830/usb-wip` / `49124075652` | `90b3af2c…` | peripheral-only MUSB + HS PHY |
| Fuel gauge | `rmx3830/fgu-wip` / `49147908429` | `df403ab4…` | FGU + C51 battery table |
| Integration | `rmx3830/integration` / `49149392205` | `a164df3b…` | eMMC + USB + FGU; CI green; untested |

### WIP / blocked

- **All hardware verification is pending.** No panel, eMMC, USB or FGU probe
  report yet; the 36 MB stock ramdisk is Android, so later images may stop or
  reboot after the kernel log.
- Unsigned-image acceptance by the bootloader is still unverified; the device is
  unlocked (`verifiedbootstate=orange`), but no 7.1 image has been flashed.
- USB is peripheral-only. Type-C/OTG role switching and the SC2730 charger are
  not ported; FGU can report battery data but cannot charge.
- Camera/WiFi/modem/GPU stay blocked on 5.15 vendor blobs.

### Next actions

1. User flashes the panel preview (`boot.img` + `vendor_boot.img`) and reports
   the last visible lines / a photo and whether the phone stays alive.
2. If the panel works, test the eMMC package or the integration package next;
   keep the first-boot fallback handy.
3. Integration is build-green; use it for the combined eMMC + USB + FGU test
   instead of flashing three separate images.
4. After eMMC, decide on the USB/FGU packages and whether to publish any of the
   local builds. Do not publish without an explicit request.
5. Charger/Type-C is the next missing power feature; touch is still unported.

### Decisions

- Keep panel, eMMC, USB and FGU on separate branches; `rmx3830/integration` is
  the combined test line and does not change the existing packages.
- The panel release remains the only public pre-release; local packages are
  test artefacts, not releases.
- No device writes or flashing were performed in this session.

---

## 2026-12-12 — session 11 (continued): first-boot cmdline + initramfs fixes

**State:** first-boot images packed and verified; user flash is next.

- Restored the stock `init=/init root=/dev/ram0 rw` (the overlay had replaced
  the bootargs and dropped them) and replaced `loglevel=1` with
  `ignore_loglevel`; the image cmdlines mirror the DTS.
- The merged `.config` had `BLK_DEV_INITRD`, `RD_LZ4`, `BOOT_CONFIG`,
  `TMPFS`, `DEVTMPFS` and `NET` unset; the stock ramdisk is LZ4 legacy, so it
  could never be unpacked. The fragment + CI gate now require them. Binder
  also needs `NET` in 7.1; gate run `48881229718` caught the silent drop.
- Final CI run `48881680613` green (6m38s): `Image` 7,922,176 B, DTB
  42,648 B, `.config` 17,827 B. Repacked from it: `boot.img` sha256
  `d06e1d02…`, `vendor_boot.img` `32cc739f…`, DTBO `f9a09f55…`; kernel and
  DTBO payloads hash-match the source `Image`/DTB (full hashes in
  `docs/PORTING-PLAN.md` §2a).
- **Next:** user flashes `out/first-boot/{boot,vendor_boot}.img`; expect the
  log on the bootloader framebuffer. The stock Android init may still stop
  after the log (no eMMC and no Android base configs); capture it and move to
  eMMC.

## 2026-12-11 — session 11: framebuffer, ADI bus, packaging scripts, repo online

### Done

- Filled the framebuffer from the bootloader log: `framebuffer-region@9caa8000`
  (`lcd_base`, size `0x13d8000`, `no-map`) and a `/chosen/framebuffer`
  simple-framebuffer at 720x1600, stride 2160, format `r8g8b8`. DTS checked
  with `cpp`+`dtc` against the fork: exit 0, only the five pre-existing fork
  warnings. Merged DTB read back: `chosen/framebuffer`, UART1 okay,
  DPU/DSI/display-subsystem disabled, and the framebuffer region does not
  overlap any of the fork's reserved-memory.
- Verified the 7.1 source path the framebuffer depends on: simpledrm accepts
  `memory-region` (`of_reserved_mem_region_to_resource`) and `"r8g8b8"` is in
  `SIMPLEFB_FORMATS`; `/chosen` children are instantiated by
  `of_platform_default_populate_init` via `of_get_compatible_child()`. The
  fork's Reeder board uses the same framebuffer/memory-region pattern.
- Bootargs: the stock `/chosen/bootargs` keeps `init=/init root=/dev/ram0 rw`
  (plus `firmware_class.path`, `loop.max_part=7`, `printk.devkmsg=on`,
  `ftrace_dump_on_oops`, `swiotlb=1`, `dummy_hcd.num=0`,
  `rcupdate.rcu_expedited=1`, `rcu_nocbs=0-7`); the earlier overlay had
  replaced the line and dropped `init`, which would have left the stock
  ramdisk with no init. It now adds `console=tty0`,
  `console=ttyS1,921600n8`, `ignore_loglevel` (replacing `loglevel=1`),
  `log_buf_len=4M`, `clk_ignore_unused` and `pd_ignore_unused`.
  `earlycon` is free because `SERIAL_SPRD_CONSOLE` selects
  `SERIAL_EARLYCON`.
- Config audit: the merged `.config` still had `BLK_DEV_INITRD`, `RD_LZ4`,
  `TMPFS`, `DEVTMPFS`, `BOOT_CONFIG` and `NET` unset; the stock vendor
  ramdisk is LZ4 legacy (`02214c18`), so the kernel would have ignored it and
  panicked after the log. The fragment now sets `BLK_DEV_INITRD`,
  `BLK_DEV_RAM`, `BOOT_CONFIG` (selects INITRD), `RD_GZIP`, `RD_LZ4`,
  `TMPFS`, `DEVTMPFS`, `NET`, `ANDROID_BINDER_IPC` and `ANDROID_BINDERFS`;
  `DEVTMPFS_MOUNT` stays off because Android init mounts it. The CI gate
  asserts the set; run `48881229718` failed the new gate because binder was
  dropped without `NET` (7.1 binder has netlink), which led to
  `CONFIG_NET=y`.
- Fragment: added the SC2730 bus chain. The first Actions run
  (`48874275091`) proved the Codeberg SHA fetch works from the runner, then
  failed at the new config gate: `SPI_SPRD_ADI`, `MFD_SC27XX_PMIC` and
  `REGULATOR_SC2730` all sit under `if SPI_MASTER` and were dropped. The
  fragment now sets `SPI`, `SPI_MASTER`, `HWSPINLOCK`, `SPI_SPRD_ADI`,
  `MFD_SC27XX_PMIC`, `REGULATOR_SC2730`; the Verify step also prints the
  dependency state.
- CI now asserts `SPI_SPRD_ADI`, `MFD_SC27XX_PMIC`, `REGULATOR_SC2730` and
  `DRM_FBDEV_EMULATION`.
- `scripts/mkdtbo.py`: reproduces the stock one-entry DTBO wrapper
  **byte-for-byte** from the stock FDT (32 B header + 32 B entry including
  `custom[4]` + FDT at offset 64, `page_size` 2048).
- `scripts/pack-fork-images.sh`: builds `boot.img` + `vendor_boot.img` with
  `mkbootimg`; passes `--base 0` (the tool's `0x10000000` default would break
  the stock load addresses), reuses the stock vendor ramdisk/bootconfig and
  offsets, and zero-pads to 64 MiB / 100 MiB so the stale vendor AVB footer
  cannot survive a short flash. It does not sign anything.
- Docs: `PORTING-PLAN` §2a updated (live-cmdline evidence, `--base 0`, the
  32-byte DTBO entry, zero-padding) and the stale session-4 "next actions"
  replaced with the current fork/overlay line.
- Meta repo now has `origin = https://github.com/CodeVortax/kernel-port`
  and is pushed on `rmx3830/overlay`, so the CI workflow can actually run.
- CI: run `48875587768` is **green** (4m37s). The artifact contains
  `Image` (6,783,488 B, valid ARM64 `Image`) and `ums9230-hulk.dtb`
  (42,400 B); `build.log` has no `warning:`/`error:` lines. The config
  artifact was empty because `actions/upload-artifact@v4` skips dotfiles by
  default (`.config`); fixed with `include-hidden-files: true`. Follow-up run
  `48877410113` is green (5m51s) and uploads `.config` (17,028 B).
- Final CI run `48881680613` is green (6m38s): `Image` 7,922,176 B, DTB
  42,648 B, `.config` 17,827 B; the new initramfs/bootconfig/NET/binder gate
  passes (the Image grew from 6.78 MB to 7.92 MB with the userspace config).
- F2 packing: `scripts/pack-fork-images.sh` ran **in Termux** through the
  bundled AOSP `scripts/tools/mkbootimg.py` (only the optional GKI import is
  guarded). Packed `out/first-boot/boot.img` (64 MiB, sha256 `d06e1d02…`)
  and `vendor_boot.img` (100 MiB, `32cc739f…`) from run `48881680613` /
  commit `fb065d7`. `unpack_bootimg` matches the stock v4 layout: 7,922,176 B
  kernel, 0 ramdisk, 4096 page, 36,140,521 B vendor ramdisk, 42,712 B DTBO,
  57 B bootconfig, addresses `0x8000` / `0x5400000` / `0x100` / `0x1f00000`;
  the kernel and DTBO payloads hash-match the source `Image`/DTB. Not
  AVB-signed; zero-padded to the stock partition sizes.

### Verified / discovered

- The live `/proc/cmdline` starts with the DT `/chosen/bootargs`; the
  vendor_boot vendor_cmdline (`console=ttyS1,115200n8 bootconfig bootconfig`)
  is **not** in it. The DT is the reliable cmdline base.
- The stock `/chosen/bootargs` contains `init=/init root=/dev/ram0 rw`;
  replacing the property without those flags leaves the ramdisk with no init.
  The overlay now preserves the stock flags.
- The stock vendor ramdisk is LZ4 legacy (`02214c18`); the merged 7.1
  `.config` had `BLK_DEV_INITRD`/`RD_LZ4`/`BOOT_CONFIG`/`TMPFS`/`DEVTMPFS`/
  `NET` unset. 7.1 binder has no `ANDROID` menuconfig but depends on `NET`.
- Stock `boot.img`: the 49,789,440 B kernel ends at 49,795,072; a 16 KiB
  vendor signature block follows; AVB `vbmeta` (2368 B) at 49,811,456;
  partition padded to 64 MiB. Header signature size is 0.
- Stock `vendor_boot.img`: AVB `vbmeta` (2240 B) at 36,290,560; padded to
  100 MiB. Load addresses are `0x8000` / `0x5400000` / `0x100` / `0x1f00000`
  (i.e. base 0).
- The DTBO `dt_table_entry` is 32 bytes (`dt_size`, `dt_offset`, `id`, `rev`,
  `custom[4]`), not 16. A 16-byte entry puts the FDT at 0x30 and is malformed.
- `mkbootimg`'s `--base` default is `0x10000000`; the stock vendor_boot
  addresses imply `--base 0`.

### Next

1. ~~First Actions run~~ **done** — run `48875587768` green; the Codeberg
   SHA fetch works and the artifact has `Image` + `ums9230-hulk.dtb`.
2. ~~Pack on the x86_64 host~~ **done** — images in `out/first-boot/`
   (`boot.img`, `vendor_boot.img`), unsigned; see the F2 packing bullet.
3. First boot (user flashes the F2 images): expect the kernel log on the
   bootloader framebuffer via simpledrm; the stock LZ4 ramdisk can now be
   unpacked and `/init` runs. If the picture is garbled, try
   `format = "a8r8g8b8"` with `stride = <2880>`. If the screen goes black
   after the log, the stock Android init has no eMMC/Android base configs;
   capture the log and move to eMMC.
4. Then SC2730 regulators, eMMC (`sdio3` node + rails), USB, thermal, and
   the FT8057P-S panel/DPU.

### Open questions

- Unsigned AVB acceptance is still unverified (device is unlocked and verity
  is disabled, but no test yet).
- The stock Android init may still stop/reboot after the kernel log: the
  minimal 7.1 config lacks the Android base set
  (`CGROUPS`, `SECURITY_SELINUX`, `EXT4_FS`/`F2FS_FS`, `BLK_DEV_LOOP`) and
  there is no eMMC yet. The kernel can now unpack the ramdisk and run
  `/init`; the log is the first-boot deliverable. Fallback: a tiny busybox
  initramfs (host-side).
- Codeberg reachability from GitHub Actions: **resolved** — run
  `48874275091` fetched the pinned SHA successfully. (A local Termux fetch
  timed out on the slow link; that was not representative.)

---

## 2026-12-09 — session 10: fork base cloned, overlay branch, packaging facts

- Cloned the canonical fork `ums9230-mainline/linux` (branch `ums9230`, tip
  `4a5b97b8`, 7.1.0-rc1) as a blobless+sparse clone in `fork-base-src/`
  (68 MB, 4,363 files; no worktree on mainline). `scratch/drm-test` deleted.
  `rmx3830/linux-7.1` untouched at `8cda2bac`.
- New meta branch `rmx3830/overlay`, commit `4116c47`: board DTS
  `overlay/arch/arm64/boot/dts/sprd/ums9230-hulk.dts` (live 4 GiB memory,
  ramoops, display/DPU/DSI disabled, simple-framebuffer placeholders, UART1
  console), `ums9230-hulk.fragment`, and a fork-pinned CI workflow (SHA in
  env). Not pushed. DTS checked with cpp+dtc against the fork tree: exit 0,
  only pre-existing fork warnings.
- Packaging facts in `docs/PORTING-PLAN.md` §2a: boot v4 raw `Image` + empty
  cmdline; vendor_boot v4 with a one-entry DTBO and vendor cmdline
  `console=ttyS1,115200n8 bootconfig bootconfig`; both AVB-signed/padded.
  The bootloader rewrites the final cmdline (live adds `prj_name` etc.), so
  `clk_ignore_unused pd_ignore_unused` must also go into the image cmdline.
- Next: fill the simple-framebuffer placeholders from `uboot_log_hits.txt`;
  run CI once and check Codeberg reachability from GitHub Actions (fallback:
  host a depth-1 source tarball as a release asset).

---

## 2026-12-08 — session 9: SC2730 PMIC + regulator port (M3 head start)

While CI validated the M2c pinctrl run (green), started the M3 head start.

- Upstream survey (7.1): ADI bus driver `drivers/spi/spi-sprd-adi.c` exists and
  lists `sprd,ums9230-adi` / `sprd,ums512-adi` → the UMS9230 reaches the SC2730
  PMIC through the UMS512-compatible ADI driver that is already upstream.
- Ported `drivers/regulator/sc2730-regulator.c` (+Kconfig/Makefile): SC2730 has
  its own register space (0x1800) and LDO/DCDC register layout vs SC2731. Same
  shape as the already-7.1-clean `sc2731-regulator.c`. Commit `b7c20841`.
- DTS: added `adi_bus: spi@6420000` + `sc2730_pmic: pmic@0` + `power-controller@1800`
  regulator subtree (from vendor sc2730 dtsi) into `ums9230.dtsi`. Commit
  `87bd66d0`. dtc: **OK** (benign warnings only). dtc 1.8.1 rejects `&label { }`
  nested in a subnode, so the subtree is a plain nested node.
- CI: run for `87bd66d0` was **green**, but the new regulator driver was *not*
  actually compiled — the `REGULATOR_SC2730` symbol silently dropped out of
  `.config` because its Kconfig `depends on MFD_SC27XX_PMIC || COMPILE_TEST` was
  unmet. Fixed by enabling `MFD_SC27XX_PMIC` in the workflow. New run on
  `5c847053` must now show `CC drivers/regulator/sc2730-regulator.o`.
- CI run on `5c847053` (after enabling the MFD): **failed** in the new
  `sc2730-regulator.c` — `static int sc2730_regulator_remove()` vs 7.1's
  `void (*remove)(struct platform_device *)`. Fixed in `e427e327`.
  Next run must go green and compile the object.
- The push of the fix commit (`e427e327`) did **not** trigger a new run because
  the workflow `paths` filter did not include `drivers/regulator/**` or
  `drivers/pinctrl/sprd/**`. Added both to the filter (`8cda2bac`); run
  `48140238610` is building with the fix now.
- **Run `48140238610` (head `8cda2bac`) → GREEN**: `CONFIG_MFD_SC27XX_PMIC=y`,
  `CONFIG_REGULATOR_SC2730=y`, `CC drivers/regulator/sc2730-regulator.o`,
  zero warnings, dtb 12970 B. **M3 head start (SC2730 PMIC + regulator) compiles.**

### Next

1. CI verdict on run for `87bd66d0` (must compile the new regulator + dtb).
2. Port the remaining sc2730 sub-device drivers (rtc/wdt/eic/charger/fg/led/
   bltc) — M4 work.
3. Display (no mainline `sprd,display-subsystem`/`sprd,sharkl3-*` for UMS9230 yet).

---

## 2026-12-08 — session 8: M2c ported (pinctrl QOGIRL6) + clock binding

### Done

- **Clock binding** `abb223b3`: `sprd,ums9230-clk.yaml` documents all 15 controller
  compatibles (modeled on `sprd,ums512-clk.yaml`), closing the `dtbs_check` debt.
- **Pinctrl port** `67c8e67b`: `drivers/pinctrl/sprd/pinctrl-sprd-qogirl6.c`, 436 pins,
  ~965 lines, plus Kconfig/Makefile, the `sprd,qogirl6-pinctrl.yaml` binding, the
  `pinctrl@64710000` node and a CI config entry.

### The API delta, derived not guessed

`pinctrl-sprd-sc9860.c` is **byte-identical** in both trees, which is a strong signal that
the driver-side surface is stable. The real deltas were in the shared header and core:

1. `sprd_pinctrl_core_probe()` lost `common_pin_offset`/`misc_pin_offset` and mainline now
   hardcodes **SC9860's** `0x20`/`0x4020`. QOGIRL6 needs `0x40`/`0x440`, so the offsets are
   now read from `sprd,common-pin-offset` / `sprd,misc-pin-offset` with the old values as
   defaults — SC9860 boards are unaffected and its driver file is untouched.
2. The pin descriptor encoding moved (`NUM_OFFSET` 22→20, `TYPE` 18→16, `BIT` 10→8,
   `WIDTH` 6→4) and `reg` narrowed from 5 bits to 4. **QOGIRL6's highest register index is
   exactly 15**, so it fits the narrower field — but with zero margin. Flagged in the commit.
3. `driver_register()` refuses a second driver named `sprd-pinctrl` on the same bus, and
   SC9860 owns that name, so the new one is `sprd-qogirl6-pinctrl`.

### Deliberate non-change

**No pin groups are wired up yet.** The bootloader already muxes the console UART, and a
wrong group before the first boot would cost the only console we have. The controller node
alone is inert (probe only ioremaps and builds tables — no register reads, so none of the
SError hazard from Q8).

### Next

1. **CI verdict: GREEN** (`48113099985`) — `CC drivers/pinctrl/sprd/pinctrl-sprd-qogirl6.o`,
   `CONFIG_PINCTRL_SPRD_QOGIRL6=y`, zero warnings in the whole build. M2c is done.
2. Derive real pin groups from `ums9230-hulk-overlay.dts` + the 436 pin names, starting with
   the console UART and eMMC.
3. PMIC/regulators (SC2730 already upstream) — needed before anything that talks to a rail.

---

## 2026-12-08 — session 7: Q8 solved — the panic was our own clk_summary read

### Root cause (definitive)

The user asked me to run the collector myself. It ran, and the phone panicked again. The
previous boot's console was still in `pstore` (world-readable, no root needed) and names the
exact fault:

```
Comm: head
pc : _regmap_bus_reg_read+0x40/0x90
lr : _regmap_read+0xb0/0x24c
Kernel panic - not syncing: Asynchronous SError Interrupt
reg_esr_el1 = 00000000be000011        (EC 0x2f = SError)
```

`head` was reading `clk_summary`. That file makes the clock framework call `clk_get_rate()`
on **every** registered clock, so the vendor driver regmap-reads registers inside a clock
block whose power domain is off → external abort → asynchronous SError → panic. The
bootloader records `ro.boot.bootreason = kernel_panic,asynchroomus_serror_interrupt`.

So my earlier statement ("nothing I ran can reboot it") was wrong in substance: the script
was read-only, but reading *all* clocks is not a passive act on this ROM.
`regulator_summary` is the same trap.

Side effect worth knowing: the script's writes died with the kernel, which is why
`work/device-facts.txt` still held the previous run's content — a clean demonstration that
nothing is journalled before a panic, even though the script had truncated and rewritten it.

### Fixed

- `scripts/collect-device-facts.sh`: `clk_summary` and `regulator_summary` are now opt-in
  behind `--dump-clocks`, with the panic reason printed when skipped. A default run is
  verified panic-free (303 lines collected).
- `pstore` capture is now unprivileged and copies `console-ramoops-*` / `dmesg-ramoops-*`
  into `work/` (`work/pstore-console-ramoops-0.txt`, `work/pstore-dmesg-ramoops-0.txt`).

### New device facts (see DEVICE-FACTS.md)

- **The dmesg ring holds only ~175 s.** On a 3-minute-old boot the oldest line was at
  175.7 s, so early boot is unrecoverable. A 7.1 boot log needs `log_buf_len=4M` on the
  cmdline.
- `pstore` is world-readable; it is the only practical crash channel.
- Root works from this agent's shell (`su -c` succeeded), confirming the earlier "root is
  blocked" note was simply wrong.

### Next

1. **Do not** run `--dump-clocks` on the daily phone again; if clock rates are needed,
   bisect one subtree at a time (Q9) and expect reboots.
2. Undocumented clock bindings (15 compatibles) are the next real debt before `dtbs_check`.
3. M2c (pinctrl `qogirl6`) or PMIC (SC2730 already upstream).


## 2026-12-08 — session 6: M1 closed in CI, first real compile

### Done

- **Both CI runs green** — `48076350298` on `c0496a38` and `48077268808` on `39b1ab47`.
  **M1 is DONE**: the 7.1 arm64 tree builds with our additions.
  - `CC drivers/clk/sprd/ums9230-clk.o` succeeded, and the whole build log contains
    **zero** `warning:` lines. `WERROR` was deliberately off, so this is a real clean
    compile, not a masked one.
  - `Image`: `Linux kernel ARM64 boot executable Image, little-endian, 4K pages`.
  - `ums9230-hulk.dtb`: DT blob v17, 9,147 bytes.
- This is the first time **anything** in this port has been compiled. M2b's static checks
  are now backed by a real compiler.

### Event: the phone rebooted (Q8)

- It rebooted during session 5, while this agent was running **host-side commands only**:
  `git`, `gh` API calls, `dtc`, `cpp`, `grep`. Nothing here can reboot a device — there is no
  adb/fastboot access and nothing writes to the phone. The reboot also killed the session
  server (the background log watcher died with "server restarted"), which is why the CI
  result had to be fetched again.
- Treat as unexplained until evidence says otherwise. The reboot is also an opportunity:
  right after a boot, `dmesg` holds a **complete** boot log and `/sys/fs/pstore` may hold the
  *previous* boot's console — both were unrecoverable before.

### Changed

- `scripts/collect-device-facts.sh` v3: full dmesg to `work/dmesg-boot.txt`,
  `ro.boot.bootreason` (the bootloader's own reason string), and a pstore/ramoops scan
  (`console-ramoops*`, `dmesg-ramoops*`, `/proc/last_kmsg`).

### Next

1. User runs the collector → reboot reason + real boot-time clock rates.
2. Add `Documentation/devicetree/bindings/clock/sprd,ums9230-clk.yaml`; the 15 compatibles are
   undocumented and `dtbs_check` will flag them.
3. M2c (pinctrl `qogirl6`) or PMIC (SC2730 already upstream).


## 2026-12-08 — session 5: CI wired up, Q6 answered, memory node corrected

### Done

- **Pushed to the fork** `origin` = `CodeVortax/linux`, branch `rmx3830/linux-7.1`
  (3 commits: M2a, M2b, CI). The clone is shallow + blob-filtered, but the push worked
  because the base commit already exists on the remote — only the new objects were sent.
- **CI added** `.github/workflows/build-ums9230.yml`:
  `ubuntu-24.04`, distro clang + lld, `make ARCH=arm64 LLVM=1`; `defconfig` +
  `ARCH_SPRD`/`SPRD_UMS9230_CLK`/`SERIAL_SPRD(_CONSOLE)`/pstore; **`WERROR` off** so real
  compile errors are not hidden behind unrelated warnings; uploads `Image`, the dtb,
  `build.log` and `.config`.
  - Note: the kernel's own `.gitignore` starts with `.*`, so `.github/` is ignored and the
    workflow had to be `git add -f`'d.
  - **First run (48074218524) failed at 2m24s — my bug, not the code**: a single dtb path
    passed as a make goal is re-prefixed by kbuild's `subdir-y` recursion, giving
    `No rule to make target 'arch/arm64/boot/dts/arch/arm64/boot/dts/sprd/ums9230-hulk.dtb'`.
    Switched to `dtbs`. Toolchain + config steps were fine and `dtc` had already built.
- **`scripts/collect-device-facts.sh`** created (v1) and run by the user → 262 lines of
  facts in `work/device-facts.txt`. It is read-only: no partition writes, no reboot.
  v2 written after the run: root `/proc/cmdline`, mounts `debugfs` for `clk_summary`, and
  drops the 5-second mmc/charger spam that drowned the first `dmesg` grep.
- **Q6 answered and the DTS corrected.** Live
  `/proc/device-tree/memory@80000000/reg` = `<0x0 0x80000000 0x0 0xfffff000>`
  (od prints little-endian, DT cells are big-endian — each word is byte-swapped).
  So: 4 GiB at `0x80000000` with the **top 4 KiB excluded**; the stock DT's 8 GB is
  nominal. `ums9230-hulk.dts` now declares `0xfffff000` instead of `0x1_00000000`, with the
  derivation in a comment. `dtc` re-checked clean.
- **Facts added to `DEVICE-FACTS.md`**: live memory reg, 23 thermal zones, panel porch
  timings (hfp/hbp/hsync 172/32/8, vfp/vbp/vsync 1349/34/10, `panel_fps` 60.22), and a
  corrected "root access / debugfs / dmesg" section (the old text claimed `su` never works).

- **Clock nodes added** `39b1ab47`: the 14 `glbreg` syscons + 3 standalone clock controllers
  (`ap_clk`, `mm_clk`, `aon_clk`) in `ums9230.dtsi`, plus fixed `rco_100m`/`dphy_250m`/
  `dphy_333m3`. Each controller is a child of its syscon because
  `sprd_clk_regmap_init()` takes the regmap from a `"syscon"`-compatible parent. Vendor
  `#reset-cells` dropped (no mainline Unisoc reset driver), and the vendor node-name typo
  `clock-controller@300100000` fixed to `@30010000`. All 15 compatibles in the driver's
  `of_match` are present in the resulting dtb; `cpp`+`dtc` clean.

### What the device run proved (and disproved)

- `su` **works** when the *user* runs it. The earlier "root is blocked" note was wrong for
  user-run commands — only this agent's own shell cannot escalate.
- `debugfs` is **not mounted** by init, so `clk_summary`/`regulator_summary` were absent,
  not denied.
- The dmesg ring had already wrapped (~19 h uptime), so **no boot-time messages can be
  recovered** on a running phone. Boot facts must come from the stock DTB/bootconfig.

### Next

1. Re-run CI after the `dtbs` fix → this is the real M1 verdict and the first compile of
   `ums9230-clk.c`.
2. User re-runs `bash scripts/collect-device-facts.sh` (v2) to capture `clk_summary` and
   validate the ported PLL factor tables against the live rates.
3. Add `Documentation/devicetree/bindings/clock/sprd,ums9230-clk.yaml` — the ported driver's
   15 compatibles are currently undocumented, which `dtbs_check` will flag once it is run.
4. Then M2c (pinctrl `qogirl6`) or the PMIC (SC2730 is already upstream).


## 2026-12-08 — session 4: M2a done, M2b ported, docs de-staled

### Done

- **Docs fixed** (they had drifted from reality):
  - `README.md` claimed the vendor clones were sparse with a short path list. They are not —
    `git sparse-checkout list` says "this worktree is not sparse", `vendor-kernel-5.15` is
    1.5 GB and `vendor-dt-modules-5.15` is 150 MB. Only `mainline-7.1` (211 MB) is sparse, and
    the documented path list was missing `drivers/mfd`, `drivers/regulator`, `drivers/rtc`.
    Replaced with a verified table + how to tell.
  - `docs/PORTING-PLAN.md` §1/§4 still described M0 as a future action and M1 as next.
    Refreshed; also dropped the stale `ufs` stage from the M4 chain (SoC has no UFS).
- **M2a committed** `5bbb8c59` on `rmx3830/linux-7.1`:
  - `arch/arm64/boot/dts/sprd/ums9230.dtsi` — CPU topology (6×A55 + 2×A75, `cpu-map`),
    idle states, PSCI, arch timer, per-cluster PMU (`cortex-a55-pmu`/`cortex-a75-pmu` with
    `interrupt-affinity`), GIC-v3 @ `0x10000000`, UART0/1/2 @ `0x200a/b/c0000`, `ext_26m`/`ext_32k`.
  - `arch/arm64/boot/dts/sprd/ums9230-hulk.dts` — 4 GB @ `0x80000000`, `stdout-path`
    `serial1:921600n8`, ramoops @ `0xfff80000` (256 KB, 32 KB record/console/pmsg).
  - `Documentation/devicetree/bindings/arm/sprd/sprd.yaml` — `sprd,ums9230-hulk` + `sprd,ums9230`.
  - Makefile entry `ums9230-hulk.dtb`.
  - Verified: `cpp` + `dtc` compile clean (no default-check warnings), YAML parses.
- **M2b ported** `2decf47f`: `drivers/clk/sprd/ums9230-clk.c` (2194 L), Kconfig
  `SPRD_UMS9230_CLK`, Makefile, and `include/dt-bindings/clock/sprd,ums9230-clk.h` (371 IDs).
  The API delta was derived by diffing the **vendor vs mainline `ums512-clk.c`** rather than
  guessed; see `DEVICE-FACTS.md` for the table. Mechanically transformed with a script, then
  hand-checked.

### Verified statically (no cross toolchain here — this is not a compile test)

- `dtc` accepts the board DT; the roundtrip shows the expected paths/values.
- `ums9230-clk.c`: braces and parens balance; the three PLL factor arrays have exactly
  `PLL_FACT_MAX` (11) entries; **299/299** sprd macro call sites match the 7.1 macro arities;
  all **15** clock descriptors are reachable from `of_match`; all 356 real `CLK_*` IDs used by
  the driver are defined in the binding header.

### WIP / known gaps

- `ums9230-clk.c` has **not been compiled** (M1 blocker). Expect ordinary build fallout.
- The clock driver cannot probe yet: the DTS has no clock-controller nodes, and adding them
  needs the `glbreg`/syscon nodes from the vendor `glbreg.dtsi`. That is the next commit.
- **Reset support is missing by design**: mainline `struct sprd_clk_desc` has no reset fields,
  `drivers/clk/sprd/` has no `reset.c`, and `drivers/reset/` has **no Unisoc driver at all**.
  Reset consumers (`resets = <&apapb_gate ...>`) will need a separate port.
- Memory node is declared as 4 GB from `MemTotal`, but the live `/proc/device-tree/memory@80000000/reg`
  was never read (the stock DT says 8 GB and the bootloader may patch it). Now Q6.

### Next actions

1. Add the clock-controller/syscon nodes to `ums9230.dtsi` (from vendor `glbreg.dtsi`), so
   the ported clock driver actually probes.
2. M2c: port `pinctrl-sprd-qogirl6.c` (976 L) + its binding.
3. M1 on an x86_64 host — this is now the gate on everything: two un-compiled commits.
4. Q5/Q6 root reads from the user (below).

---

## 2026-12-08 — session 3: live device inspected (read-only)

### Done

- Inspected the **running** phone via `/proc/device-tree`, `/sys/class/display`, `/proc/meminfo`,
  `getprop`. No writes to any partition, no reboot, nothing flashed. Confirmed the running kernel
  is `5.15.178-android13-8-gabf75819a85e-ab569` (Aug 2025) — i.e. a **modified** image, not the
  stock `-ab1926` from the dump. Treated the device as the source of truth anyway.
- **All four open questions closed:**
  - Q1 panel → **`lcd_ft8057p_s_ld_mipi_hd`** (FT8057P-S, 720×1600, 4 lanes, 168 MHz, 90 fps),
    from `/sys/class/display/panel0/of_node` and confirmed by `lcd_id=ID23`/`lcd_name=`.
  - Q2 bootloader → **unlocked**: `verifiedbootstate=orange`, `flash.locked=0`,
    `veritymode=disabled`, plus `androidboot.selinux=permissive`, `secure_type=0`.
  - Q3 storage → eMMC (`mmcblk0`, `boot_a=mmcblk0p36`).
  - Q4 RAM → **4 GB** (`MemTotal` 3,851,880 kB). Active slot `_b`.
- Touch IC identified: FocalTech (`fts_ts-modules` input39) inside the Oppo multi-IC
  `omnivision_tcm@0` container on SPI3.
- SoC confirmed: **6× Cortex-A55 + 2× Cortex-A75** (parts `0xd05`/`0xd0a`), `cpu-map` present.
- Captured the exact **ramoops region** `0xfff80000` / 256 KB (32 KB console+pmsg+record) and
  the boot **logobuffer** `0x9caa8000` (20 MB) — both needed in the 7.1 DTS for blind debugging.
- Bootargs captured verbatim (`earlycon … console=ttyS1,921600n8`, `root=/dev/ram0`,
  `swiotlb=1`, `rcu_nocbs=0-7`, `prj_name=22716`, `sprdboot.flash=emmc`).
- All of it written into `docs/DEVICE-FACTS.md` under "Live device".

### Blocked

- `su -c ...` is refused by this agent's permission mode, so root-only reads (full `dmesg`,
  `sysdump`, deeper PMIC/clock state) need the user to run them (`!command`). Recorded as Q5.

### Next actions

1. Ask the user for a few root reads (Q5): `dmesg | grep -iE "clk|dsi|phy|pmic|sdhci"`,
   `cat /sys/kernel/debug/clk/clk_summary` (first 50 lines), `lsmod`.
2. M2a: draft `arch/arm64/boot/dts/sprd/ums9230.dtsi` for 7.1 using the live DT as the spec
   (CPUs, GIC, ttyS1 @ 921600, ramoops `0xfff80000`, memory 4 GB at `0x80000000`).
3. M2b: port `ums9230-clk.c`, then pinctrl-qogirl6.

---

## 2026-12-08 — session 2: stock dump analysed, project initialised

### Done

- **M0/S1 resolved — the board is `hulk`.** From `vendor_boot.img` bootconfig:
  `androidboot.hardware=ums9230_hulk`, `androidboot.dtbo_idx=0`. No guessing needed anymore.
- Learned the `dtb` field of `vendor_boot.img` is an **Android DTBO image**, not a raw FDT
  (magic `0xd7b7ab1e`); extracted the FDT at offset 64 (134,767 B) and decompiled with `dtc`.
  Base DT says `model = "Spreadtrum UMS9230 1H10 SoC"`, `compatible = "sprd,ums9230"`.
  The Realme board file is `ums9230-hulk-overlay.dts` (`sprd,ums9230-hulk`,
  HULK_REALME_ATL/GUANYU 5000 mAh batteries, Hulk charger).
- Stock kernel identified: `5.15.178-android13-8-g1e62f652da31-ab1926`, built with
  Android clang 14.0.7 (r450784e), `#1 SMP PREEMPT Fri Dec 5 06:34:42 UTC 2025`.
  Stock `boot.img` kernel is 49.8 MB, `vendor_boot.img` vendor ramdisk 36.1 MB.
- Stock artefacts unpacked into `stock/` (`boot/`, `vendor_boot/`, incl. `board.dts`).
- **Full vendor-kernel checkout completed: 1.5 GB**, sparse filter disabled. All of
  `drivers/**` is now local (needed `git show` no more).
- Built the **merged hulk device tree**: overlay preprocessing + `dtc` (132 fragments, no
  errors) then `fdtoverlay` onto the stock base. `work/board-hulk.dts` (303 KB). Recipe is
  `scripts/merge-dts.sh`. Known limitation recorded: `fdtoverlay` skips root-level props.
- Answered **Q3 (storage = eMMC)** — `drivers/mmc/host/sdhci-sprd.c`, and there is **no
  `drivers/ufs`** in the vendor tree at all. Also located display: it is
  `drivers/unisoc_platform/sprd_disp/` (dpu/dsi/dphy/trusty), not `drivers/gpu/drm`.
- Project tree turned into a git repo (`kernel-port` itself) with `.gitignore` excluding the
  three kernel trees and the large stock binaries. Initial commit `aaac6bd`.

### WIP

- Nothing running in the background. The vendor checkout is finished.

### Decisions

- Board target fixed to **`ums9230-hulk`**; no need to support other UMS9230 variants.
- Debug plan: no UART pads on this phone → rely on `pstore`/`ramoops` + framebuffer console.
- Keep vendor `.ko` modules out of the plan; a 7.1 kernel must build everything it needs
  in-tree.
- Derived DT artefacts (`work/`) are regenerable and stay out of git; the recipe is committed.

### Next actions

1. On an x86_64 host: M1 (defconfig build) with AOSP clang — nothing blocks it now.
2. M2a: write `arch/arm64/boot/dts/sprd/ums9230.dtsi` for 7.1 from `work/board-hulk.dts`,
   keeping only mainline-bindable nodes (GIC, timers, PSCI, UART, memory).
3. M2b: port `drivers/clk/sprd/ums9230-clk.c` (2435 L) — highest-value file, use
   `ums512-clk.c` as the 7.1 API template.
4. Ask the user for panel/touch/RAM details (Q1, Q4) from the running device.

---

## 2026-12-08 — session 1: workspace setup

- `~/kernel-port` created; three clones (vendor kernel, vendor DT/modules, mainline 7.1.13).
- Forks confirmed/created on **CodeVortax**: `android_kernel_realme_ums9230`,
  `android_kernel_modules_and_devicetree_realme_ums9230` (both already existed), `linux`
  (new fork of `gregkh/linux` — `linux-stable/linux-stable` does not exist).
- `upstream`/`realme` remotes are fetch-only (push URL `DISABLE`).
- Branch `rmx3830/linux-7.1` created on `linux-7.1.y` @ `81d39240` (Linux 7.1.13).
- Established that mainline has **no UMS9230/qogirl6 support** (no clk, no pinctrl, no DTS),
  while the **SC2730 PMIC family is already upstream**.
- Scripts: `sync-upstream.sh`, `build.sh`, `diff-vendor-vs-mainline.sh`.
- Docs: `README.md`, `docs/DEVICE-FACTS.md`, `docs/PORTING-PLAN.md`.

---

## Open questions

| # | Question | Blocks |
|---|---|---|
| ~~Q1~~ | ~~Which panel?~~ **ANSWERED for unit 1 (RF board 1): `lcd_ft8057p_s_ld_mipi_hd`** (FT8057P-S, 720×1600, 4 lane, 168 MHz, 90 fps; `lcd_id=ID23`). **Tester log unit (RF board 2): `lcd_icnl9916c_inx_mipi_hd` (`lcd_id=ID41`)** — see Q53 | — |
| ~~Q2~~ | ~~Bootloader unlocked?~~ **ANSWERED: yes** — `verifiedbootstate=orange`, `flash.locked=0`, `veritymode=disabled` | — |
| ~~Q3~~ | ~~eMMC or UFS?~~ **ANSWERED: eMMC** (`mmcblk0`, `sdhci-sprd`, no `drivers/ufs`) | — |
| ~~Q4~~ | ~~RAM size?~~ **ANSWERED: 4 GB** (`MemTotal` 3,851,880 kB) | — |
| ~~Q6~~ | ~~What does `/proc/device-tree/memory@80000000/reg` say on the live device?~~ **ANSWERED: `<0x0 0x80000000 0x0 0xfffff000>`** — 4 GiB at `0x80000000`, top 4 KiB excluded. The stock DT's 8 GB is nominal; the bootloader trims it. DTS patched to match. | — |
| Q5 | Root allows `dmesg`/`lsmod`/`/proc/cmdline`, but **`debugfs` is unmounted** and the **dmesg ring has wrapped** (19 h uptime). Remaining: actual `clk_summary` / `regulator_summary` contents. | M2b validation — `scripts/collect-device-facts.sh` v2 mounts debugfs; needs one more user run |
| ~~Q7~~ | ~~Does the bootloader patch our 7.1 DTS `/memory` node, or only the stock one?~~ **ANSWERED (2026-12-19 log):** in valid-DTB boots LK logs `/memory nodeoffset = 156108, ddr_base: 0x80000000, ddr_size: 0xfffff000` and `androidboot.ddr_size=4096M`; failing-FDT boots log `nodeoffset = -9`. LK does find/fix up `/memory` when the FDT is valid; whether it rewrites our 7.1 node is still to confirm on hardware once the DTB is valid | — |
| ~~Q8~~ | ~~Why did the phone reboot?~~ **ANSWERED: it was the collector script.** `/sys/kernel/debug/clk/clk_summary` → `_regmap_bus_reg_read` → **Asynchronous SError panic** on a powered-off clock block. `regulator_summary` is the same hazard. Both are now opt-in (`--dump-clocks`), and the default run is panic-free (verified). | — |
| Q9 | Which clock block is powered off and aborts on read? (The panic gives `pc`/`lr` but not the clock name.) Determines which blocks our 7.1 clock driver must gate. | M2b/M3 — needs a bisected `clk_summary` per subtree, best done in a scratch boot, not on the daily phone |
| Q10 | Does the FT8057P-S panel driver bring up the panel and show the DRM fbdev console? | Panel preview `49107203449`; user flash/report |
| Q11 | Does `sdio3` probe the eMMC and expose `mmcblk0` / partitions? | eMMC package `48932862567`; user flash/report |
| Q12 | Does the MUSB/HS-PHY peripheral enumerate on a host (and with which gadget)? | USB package `49124075652`; user report, `lsusb` |
| Q13 | Does the SC2730 FGU probe and report plausible voltage/capacity without a charger driver? | FGU package `49147908429`; user report, `/sys/class/power_supply` |
| Q14 | Does the bootloader accept the unsigned 7.1 `boot.img` / `vendor_boot.img`? | first flash — no 7.1 image has been booted yet |
| Q15 | Does the combined eMMC + USB + FGU image boot and keep all three probes? | integration run `49149392205`; user flash/report |
| Q16 | Does the SC2730 RTC probe and report a sane date/time? | PMIC-extras run `49152606476`; user report, `/sys/class/rtc/rtc0` |
| Q17 | Does TCPM register the SC2730 Type-C port, and does the new connector graph switch the MUSB role? | `full-wip` run `49183743863`; user report, `/sys/class/typec/`, `/sys/class/usb_role/` |
| Q18 | Do the UMS9230 thermal zones register and report plausible temperatures? | PMIC-extras run; user report, `/sys/class/thermal/` |
| Q19 | Do `poweroff` and `reboot` reach the SC2730 sys_off handlers? | PMIC-extras run; user test |
| Q20 | Does the PMIC-extras image boot with all feature blocks enabled? | package `a0e9269a…`; user flash/report |
| Q21 | Does `sprd-cpufreq-v2` probe and expose sane CPU OPPs/governor? | package `a0e9269a…`; `/sys/devices/system/cpu/cpufreq/`, user report |
| Q23 | Does `leds-sc27xx-bltc` register the PMIC LED channels? | package `a0e9269a…`; `/sys/class/leds`, user report |
| Q24 | Does the DPU/DSI/FT8057P-S path bring up the panel and the DRM fbdev console, and does PWM channel 2 light the backlight? | `full-wip` package `b3fdf8d8…`; user photo/dmesg, `/sys/class/drm/`, `/sys/class/backlight/` |
| Q25 | Do the stock HULK key GPIOs and the SC2730 vibrator produce input/vibration events? | `full-wip` package; `getevent -l`, `/sys/class/input/` |
| Q26 | Does the Type-C connector graph actually switch MUSB between device and host roles? | `full-wip` package; `/sys/class/usb_role/`, cable attach/detach; host test needs a self-powered device |
| Q27 | Does the UMS9230 audio card probe with the IIS0/IIS1 -> digital/SC2730 codec links, and does headphone/earpiece/speaker playback work? | `audio-thermal-wip` package `fe17975b…`; `/proc/asound/cards`, dmesg, playback test |
| Q28 | Do the PMIC ADC board/PA/charger thermal zones report plausible temperatures? | `audio-thermal-wip` package; `/sys/class/thermal/thermal_zone*/type` and `temp` |
| Q29 | Which headset-jack driver/path does the C51 need? The stock node is `unisoc,headset`; the fork has no matching driver. | audio follow-up; live DT/jack GPIO and ADC channel |
| ~~Q22~~ | ~~Which charger path does the C51 actually use?~~ **ANSWERED: SGM41512 at I2C2 0x6b, IRQ AP GPIO 133, compatible `oplus,sgm41512`; minimal autonomous driver build-green** | charge safety/termination/JEITA still need Q31 |
| Q30 | Does the ported FT8057P FTS driver probe on SPI3 (chip ID `0x80570C28`), and does it deliver correct single/multi-touch events? | `rmx3830/touch-live-wip` package; `spi3.0`, input device, `getevent -l`, dmesg |
| Q31 | Does the SGM41512 accept the 500 mA/1 A/4.2 V settings, charge the battery, terminate and stay within thermal limits? | `rmx3830/charger-live-wip` package; power_supply values, dmesg, USB meter, thermal zones |
| Q32 | `gnssmodem.bin` is `0x91802` B, larger than `M3L_GNSS_FIRMWARE_MAX_SIZE` `0x2b000`; the raw `request_firmware` path writes `firmware->size` without a max check. What is the actual GNSS SRAM/window on C51? | WCN/GNSS 7.1 loader port; verified blob layout exact nonzero runs `0x0..0x2a5a4`, `0x53fc0..0x54443` (Thumb block) and `0x88000..0x91802` (`@id:` log table); live DT windows align with linear base `0x40a50000` (`0x0..0x2b000` IRAM, `0x30000..0x60000` DRAM at `0x40a80000`); firmware function `0x5f6ee` loads CPU `0xabf4c` and checks `0x01314520`, matching system `0x40aabf4c` (file offset `0x5bf4c`) and bootstatus file offset `0x5bf6c`; all 166 LDR-literal string refs fall inside those windows; `@id:` tail has no direct LDR-literal ref. Hardware still must confirm writes through the 0x5000 gap and `0x40ab0000+` tail. Default-off `gnss_readback`, `gnss_upload` (full linear raw upload) and `gnss_start` (reset + CALI/efuse/bootstatus reads) gates are in the driver; hardware test pending |
| Q33 | Which Mali product ID does the C51 GPU report at runtime? The live node is `sprd,mali-natt`; the vendor driver maps `GPU_ID_PRODUCT_TNAX` to Mali-G57, but the hardware GPU_ID has not been read. | Panfrost GPU bring-up |
| Q34 | Which camera sensor models are at main `0x20` (i2c0), sub `0x20` (i2c1), main2 `0x43` (i2c1) and sub2 `0x6e` (i2c4)? The live DT only gives the generic `sprd,sensor-*` slots. | camera/ISP bring-up; need `/vendor/lib/modules` sensor modules or camera HAL config |
| Q35 | What SDIO vendor/device IDs does the Marlin3 Lite function report on stock Android? Vendor `sdiohal_ids` is literal `SDIO_DEVICE(0,0)`, not a wildcard. | mainline SDIO driver ID table; read `/sys/bus/sdio/devices/*/{vendor,device,modalias}` on the stock phone |
| Q36 | Does Hulk require the vendor PMIC `wcn_avdd12_bound_xtl`/`wcn_wifipa_bound_xtl` bound-register writes, and are there additional pre-start writes beyond the verified start register `0x40088288` and CALI/ready sync handshake? | minimal mainline SDIO boot/transport implementation |
| ~~Q37~~ | ~~Stage-2 uses a zeroed fake `struct sdio_func` (`card` set, `num=0`) for function-0 CMD52 FBR writes. Linux 7.1 `sdio_writeb()`/`sdio_readb()` only use `card`/`num`, so the integrated stage-2 code works now, but relies on core-private helper behavior; upstream-quality path should export a small core helper or be documented.~~ **ANSWERED (static 2026-12-25):** fake `func0` removed; SDIO probe sets public `MMC_QUIRK_LENIENT_FN0` and the driver uses public `sdio_f0_readb()`/`sdio_f0_writeb()` for FBR 0x15c..0x15f, AON 0x1c0 and CCCR abort 0x06 | — |
| Q38 | How should `sdio1` detect/rescan the newly powered WCN card without a local `broken-cd` overload? Also, are the skipped vendor pre-start calls (`sdio_pub_int_btwf_en0`, `slp_mgr_reset`, `check_cp_clock_mode`, `mem_pd_save_bin`) needed for M3L boot? | **Host scan path implemented 2026-12-25 (static):** WCN driver finds the `mmc_host` and calls `mmc_detect_change()` after power-on; patch 0008 clears `MMC_CAP_NEEDS_POLL` on SDIO-only `sdhci-sprd`; still needs CI/hardware validation. `sdio_pub_int_btwf_en0` is mirrored by default-off `pub_int_en0` (mask `0x7d`), `slp_mgr_reset` is host-only state, `check_cp_clock_mode` is logging/rail check, `mem_pd_save_bin` remains unimplemented; E5's full WCN stack keeps `slp_mgr_reset`, `mem_pd_save_bin` and `sdio_pub_int_*` (Q45) |
| ~~Q39~~ | ~~What is the unit of the firmware delay at `0x102eea(1000)`, and does the host's 66-poll CALI wait overlap the firmware's 150-poll wait for `0xf0f0f0f2`?~~ **ANSWERED:** `0x102eea` is a microsecond delay (`26 ticks/us`; string `(time_in_us >>10) == 0`), so `1000` = 1 ms; 150 tries ≈ 150 ms, covered by host 66 × 3–5 ms (~200–330 ms) | — |
| ~~Q40~~ | ~~What is the role of firmware function `0x108d4c` called after the CALI wait fall-through?~~ **ANSWERED:** post-CALI platform/service init sequence (22 calls, incl. `marlin_fm_ctrl.c` init `0x1e2902`, clock/timer setup `0x10b484`) before writing `0xf0f0f0ff`; not a host-visible register operation | — |
| Q41 | Does Linux 7.1 `sdhci-sprd` support 840-byte blocks and SDR104/SDR50 on `sdio1` with the DT phy-delay values? | SDIO transport hardware test; E5's working Marlin3 Lite stack uses the same vendor SDIOHAL source (C51 defines `SDIOHAL_BLK_SIZE 840`; E5's copy was not byte-checked), so the SDIO core/sdhci-sprd can operate the chip on UMS9621, but C51 timing is still untested |
| Q42 | Which polarity does the C51 WCN `enable-gpios` (AP GPIO 116) have in the live DT vs mainline overlay, and does the stage-1 sequence drive the physical enable correctly? | WCN power-on hardware test |
| Q43 | Does a clean GNSS boot need vendor `sdio_pub_int_gnss_en0()` (slp path), GNSS calibration writeback (`gnss_write_data()`), or `gnss_powerdomain_close()`/reopen sequencing? | GNSS upload/start hardware bring-up; `sdio_pub_int_gnss_en0()` is now mirrored by default-off `pub_int_en0` (bit7 `0x80`), and firmware/DT confirm CALI at `0x40aabf4c`; GNSS calibration writeback across a power cycle and `gnss_powerdomain_close()`/reopen remain unimplemented and hardware-unverified; E5's full vendor stack retains these paths, but E5 only validated the GNSS firmware download, not a GNSS fix |
| Q44 | Does the C51 GPU probe with the fork's `sprd,ums9230-mali` node once the overlay enables `&gpu`, `CONFIG_DRM_PANFROST=y` and `CONFIG_SPRD_PM_DOMAINS=y`? Does T612 need an explicit GPU OPP table or coherency setup? | F13 GPU bring-up; test branch package + dmesg/GPU_ID (also Q33); cross-device E5 Panfrost comparison is in `docs/RESEARCH-GPU.md` and its glue is not directly reusable |
| Q45 | How much of the E5-7.2 WCN stack can be ported to C51 without losing Qogirl6-specific vendor paths, and does the full stack (PUB_INT thread, GNSS power-domain close, calibration writeback, mem_pd/slp_mgr) replace the remaining stage-2 gaps? | F12 WCN bring-up; E5-7.2 is a working cross-device reference, but the WCN core differs and C51 hardware tests are still required |
| Q46 | Can C51's SIPC modem/Trusty stack use the E5-7.2/MU300 modem ports, and does C51 use SIPA? | F15 modem bring-up; C51 stock DT has SIPC LTE/pmsys, `modem@0/1`, mailbox and Trusty, but no SIPA node was found and no C51 port exists yet |
| Q47 | Does the C51 stock bootloader chainload a U-Boot `boot_a` v4 image, and can the C51 U-Boot port read the eMMC (`sdio3`) / SD card? | **Chainload start verified 2026-12-19:** LK loaded the Step-B `boot_a` (kernel 436,984 B + 4,096 B ramdisk) and logged `start_linux` at PC `0x80080000`. U-Boot's own bootflow/extlinux/eMMC/SD/framebuffer output is not in the LK storage log, so those remain open. The tester says he has only run Step C; the artifact report belongs to C (Q56) |
| ~~Q48~~ | ~~What caused the 2026-12-17 WCN readback test EL2 abort at PC `0x0` after `vbmeta_a: VERIFICATION_DISABLED`?~~ **EXPLAINED (2026-12-18):** the tester's `vbmeta_a` flag edit triggered a stock-LK AVB NULL function-pointer call (`blr x3`, `x3=0`, EL2 PC 0x0, ESR 0x8600000d; 5 occurrences); device is unlocked and LK logs `Device Status is unlock, skip boot image verify`, so no vbmeta edit is needed. Separate bug: without the vbmeta edit, LK rejected our old vendor_boot DTB because root `sprd,sc-id` was missing (`Property sprd,sc-id is not formatted correctly` / `No matching DTB could be found` / kernel_dtb_parse panic, 34 times). Overlay now carries stock string `ums9230 1000 1000`; CI checks it. | Leave vbmeta untouched; retest failure ladder in `docs/TESTING.md` (Q47 chainload hardware still open) |
| Q49 | Are the stock C51 touch firmware/test INI files really at `/vendor/firmware/focaltech_ts_fw_ft8057p_ld_hk.bin` and `FT8057P_Latte_*.ini`? | Need read-only pull/list of `/vendor/firmware` from the phone; vendor source confirms the filenames and HK variant, but stock device path is inferred from `request_firmware()` and `firmware_class.path` |
| Q50 | Where does the vendor stack request/use `bt_configure_rf_hulk.ini`? | Live `/odm/firmware` path and content hash are verified, but no request site was found in the available vendor source; needs vendor/source search or runtime `strace`/log |
| ~~Q51~~ | ~~What are the two `0xc175` (49,525 B) DTB loads that show no nearby overlay error?~~ **ANSWERED (2026-12-19):** earlier DTB with malformed root `sprd,sc-id`; LK logs `Property sprd,sc-id is not formatted correctly` / `No matching DTB could be found` / `load dt error!` / `panic … kernel_dtb_parse thread is error` (elr 0x0). Rejected-DTB panics, not successful boots | — |
| ~~Q52~~ | ~~Does the bootloader-enabled watchdog reset the phone on Linux boot without `CONFIG_SPRD_WATCHDOG`?~~ **ANSWERED (evidence, 2026-12-19):** `sprdboot.wdten=e551` and `wdt was enabled by miscdata` in every boot; 190/190 `jump to kernel` events are followed by `hw watchdog int raw status 0x8` / `hw watchdog rst int pending` / `rst_mode=0x1b` (27 abnormal). Kernel has no driver; enabling `CONFIG_SPRD_WATCHDOG` alone is not enough because `sprd_wdt_probe()` never sets `WDOG_HW_RUNNING` | Exact timeout/observed delay still to measure after the driver+probe fix |
| Q53 | Confirm the unit under test: log unit reports `lcd_id=ID41 lcd_name=lcd_icnl9916c_inx_mipi_hd`, `rfboard.id=2`, slot `_a`; the earlier Q1 dump was `lcd_id=ID23` FT8057P-S, `rfboard.id=1`, slot `_b` | Panel DTS/config choice for the tester package: our branch has no ICNL9916C DRM panel driver yet (only FT8057P-S), so we must port the INX init sequence from vendor `lcd_icnl9916c_inx_mipi_hd.dtsi` or ship separate DTBs; the Step-B log reconfirms ID41/rfboard 2/slot A |
| Q54 | What watchdog timeout does LK program from miscdata (`timeout-sec` in DT is 12 s, stock also 12 s; observed reset interval not measured from this log) | Watchdog timeout / reset-delay expectations once the driver keeps it alive |
| Q55 | The device applies Hulk dtbo entry `0x410000` at offset `0x246e03`, size `0x17607` (95,751 B), larger than our 94,965 B extract. All five extracted `id4259840` revisions share the same 63 fixup labels; unknown whether the 95,751 B revision adds child nodes/properties | Residual overlay-compat risk; verify against a fresh `/dtbo` dump if the fixed DTB still logs FDT overlay errors |
| Q56 | What produced the visual artifact in the tester's photo (7.1 display path: DPU/DSI/panel/backlight, or something earlier), and how far did the 7.1 kernel get? | Step-C LK log confirms the final C images were loaded and started. COM5 at 921600 8N1 got **0 bytes**. The diagnostic vendor_boot started 3×; the last two boots say `Reboot due to sysdump finish`, but pstore stayed empty and `/metadata/pstore-diag` is absent. `sysdumpdb.bin` (10 MiB) was pulled: it has a `dump_report.txt` at 00:42:27 but the decompressed kernel log is a **5.15.211 GrayRavens** Oops, not 7.1. `metadata` is `mmcblk0p55`; a v2 repacker now falls back to that path (local vendor_boot sha `fe031f93…`, not released). Need a TWRP pstore read or v2 retest. Our branch has only the FT8057P-S panel driver while this unit is ICNL9916C INX (Q53), a suspect but not verified |
| Q57 | Does the imported open SC2355 SDIO WLAN combo build against Linux 7.1 and bind to the attached `unisoc_wcn_core` transport? | F27; static audits (2918 calls, 205 callbacks, zero known mismatches) and patch 0010 dry-run pass, but the first CI compile after import is pending and no hardware probe has run. Requires CI green, WCN boot/SDIO/card-scan validation (Q35/Q41/Q42/Q45), user-supplied `wcnmodem.bin`/`wifi_board_config_hulk.ini` via the extractor, and later cfg80211 probe/scan/assoc testing |

Resolve Q5 (clock rates) and Q8 (reboot cause) with `scripts/collect-device-facts.sh`; Q7
needs an actual boot of the 7.1 kernel.
