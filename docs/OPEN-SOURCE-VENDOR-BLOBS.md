# Open-source vendor-blob plan (RMX3830 / UMS9230 Hulk)

Date: **2027-01-01**
Status: **open-source WCN boot/core and WLAN combo code is present; no vendor stack works on hardware yet**.

This document is the public map for replacing the phone's 5.15 Android vendor
modules with in-tree Linux 7.1 drivers.  It separates what is open source from
what can never be open source, states what still has to be built, and explains
how a C51 owner can reproduce the build without redistributing proprietary
firmware.

## 1. The rule: open drivers, user-supplied firmware

The kernel side is open source and stays in this repository or in patches
applied to the pinned `ums9230-mainline/linux` fork.  The code is
`GPL-2.0-only` unless a file has another SPDX tag (see `LICENSE`).

The firmware blobs are **not** open source and are **not** committed here:

| Blob | Why it is needed | Open-source status |
|---|---|---|
| `wcnmodem.bin` | Marlin3 Lite WCN Cortex-M firmware (Wi-Fi/BT/FM) | proprietary Unisoc/Realme firmware; no source available |
| `gnssmodem.bin` | Marlin3 Lite GNSS Cortex-M firmware | proprietary; no source available |
| `wifi_board_config_hulk.ini`, `bt_configure_rf_hulk.ini` | board calibration/configuration | proprietary; no source available |
| FocalTech FT8057P touch firmware/INI | touch controller firmware | proprietary; no source available |
| `*.ko` in `/vendor/lib/modules` | Android 5.15 GKI modules | cannot load on 7.1; not a port target |

`firmware/manifest.json` records only metadata: names, sizes, SHA-256 digests
and the stock paths.  `scripts/extract-firmware.py` verifies those digests and
builds a `/lib/firmware` overlay or initramfs from files already on the
owner's own phone.  The build must never require the repository to contain
those blobs.

The stock WCN blobs live in `/odm/firmware` on the C51 and are read-only
inputs.  The current boot command line already searches
`/odm/firmware,/vendor/firmware`; a postmarketOS rootfs can install the
extractor output into `/lib/firmware` instead.

## Status snapshot (2027-01-01)

These are rough engineering estimates, not commitments; `100%` in an
open-source track means **implemented, built, and verified on C51 hardware**.
No track has reached that bar yet, and the tester-dependent hardware gates
dominate every date estimate.

Overall project estimates (same basis as `PROGRESS.md`): **first-boot readiness
~96%**, **daily-driver readiness ~33%**.  Rough open-source replacement track
estimates:

| Track | Code/static % | Hardware-verified % | Evidence / gap |
|---|---:|---:|---|
| WCN boot + SDIO transport | 55 | 0 | power/reset/FBR/func-0 upload transport and card-scan path exist; slots/upload/function-0 unverified (Q35/Q41/Q42) |
| WCN service core + open SC2355 SDIO WLAN combo | 35 | 0 | core/mailbox/SIPC grounding compile-green in run `51955856907`; 76-file WLAN combo imported and static-audited for 7.1, first CI compile pending; requires user firmware/INI |
| BT / FM / GNSS services | 5 | 0 | only guarded GNSS boot upload/start gates exist; no BT HCI/FM/GNSS service stack or userspace |
| GPU (Panfrost) | 35 | 0 | config + DT node enable only; no GPU_ID probe, OPP/DVFS or runtime validation (Q33/Q44) |
| Modem / SIPC / Trusty | 15 | 0 | Mailbox R2 + short-message SIPC + read-only modem syscon compile-only; no ring/smem/open-close, Trusty unstarted (Q46) |
| Camera / ISP | 5 | 0 | blocked on sensor identities and missing vendor userspace (Q34) |

Rough **overall open-source vendor-blob replacement ~25%** (mostly code/static
work; under 5% hardware-verified).  These percentages are a planning metric,
not a measured completion score.

Dependency-driven timeline (no calendar promise):

| Phase | Work | Estimate |
|---|---|---|
| P0: prove the 7.1 target | CI compile-fix loop for patch `0010` + WLAN combo; tester obtains a 7.1 dmesg/pstore/UART capture (Q56) | hours-to-sessions for CI; waits on tester for hardware log |
| P1: WCN boot on hardware | validate SDIO IDs/card scan/function-0 upload, then WCN core attach with user-supplied `wcnmodem.bin` + INIs | days-to-weeks, depends on tester logs and firmware availability |
| P2: Wi-Fi | cfg80211 probe, firmware download, scan/associate, AP/P2P/power checks | weeks after P1; depends on open driver compile/runtime fixes |
| P3: remaining stacks | BT/FM/GNSS services + userspace, GPU runtime/OPP, modem/SIPC ring/control, camera/ISP | weeks-to-months, blocked in part on Q34/Q46 and missing vendor userspace facts |

## 2. What is already open source in this repo

| Piece | Where | State |
|---|---|---|
| Marlin3 Lite WCN/GNSS boot driver | `overlay/drivers/misc/unisoc_wcn/unisoc_wcn_boot.c` | GPL-2.0-only; clean-room power sequencing, raw image validation, SDIO boot transport with post-power-on card scan, guarded WCN/GNSS upload/start and PUB_INT_EN0 gates; no hardware run yet |
| Open WCN service core | `overlay/drivers/misc/unisoc_wcn/unisoc_wcn_core.{c,h}` | compact SDIO packet/channel/mbuf core built in with the boot driver; attach after boot succeeds and default-off via `unisoc_wcn_core.enable=0`; exports attach state/session generation and populates/reprobes the WLAN child; compile-green in run `51955856907`, not a BT/FM stack |
| Open SC2355 SDIO WLAN combo | `overlay/drivers/net/wireless/unisoc/wlan_combo/`, patch `0010` | 76-file GPL tree (30 C files + 44 headers) adapted to 7.1 cfg80211/netlink/locking/lifetime APIs over `unisoc_wcn_core`; Kconfig/fragment/DT/CI wired; static audits pass (2918 calls / 205 callbacks, zero known mismatches) but first CI compile and hardware probe are pending; needs user-supplied firmware/INI |
| Mailbox R2 + SIPC smsg + modem syscon | `overlay/drivers/mailbox/unisoc/`, `overlay/drivers/misc/unisoc_sipc/`, patch `0009` | compile-wired staged drivers: Mailbox R2 controller, 8-byte short-message SIPC transport, read-only `unisoc,modem` syscon parser; no board DT nodes enabled and no hardware test yet |
| SDIO-only host fix | `overlay/patches/0008-mmc-sdhci-sprd-no-card-polling-sdio.patch` | clears `MMC_CAP_NEEDS_POLL` when DT has both `no-sd` and `no-mmc`; the WCN driver now calls `mmc_detect_change()` after power-on |
| Function-0 SDIO access | same WCN driver | uses public `sdio_f0_readb()`/`sdio_f0_writeb()` with `MMC_QUIRK_LENIENT_FN0` on the card; fake `struct sdio_func` removed (Q37) |
| Board DTS / config fragment | `overlay/arch/arm64/boot/dts/sprd/`, `overlay/arch/arm64/configs/` | `sdio1` and WCN node enabled for the gated readback test; `sprd,sc2355-sdio-wifi` child enabled; Panfrost GPU node/config enabled; `CONFIG_UCLAMP_TASK` explicitly disabled for the WLAN driver |
| Panel, touch, charger, watchdog | `overlay/patches/0001..0007`, `overlay/drivers/` | open kernel drivers/patches exist and compile in CI; still awaiting hardware validation |
| Firmware metadata + read-only pull + extractor | `firmware/manifest.json`, `scripts/pull-firmware.py`, `scripts/extract-firmware.py` | metadata only; the pull helper reads verified stock paths over `adb` without writing to the phone; the extractor verifies size/hash and builds `/lib/firmware`; no blobs committed |
| CI and packaging | `.github/workflows/`, `scripts/` | compile-only build on GitHub Actions; tester does all flashing |

The 5.15 vendor modules (`unisoc_wcn_bsp.ko`, `sprd_wlan_combo.ko`,
`sprdbt_tty.ko`, `sprd_fm.ko`, the GNSS modules) are never loaded by 7.1.
They are useful only as readable GPL behaviour references.

## 3. What still needs work

Ordered by dependency.  `Q*` references are the open questions in
`PROGRESS.md`.

### WCN / GNSS (Marlin3 Lite SDIO)

1. **Hardware-verify the open boot driver.**  Boot the current test image with
   `unisoc_wcn_boot.auto_power=1 unisoc_wcn_boot.sdio_transport=1
   unisoc_wcn_boot.sdio_readback=1` and capture dmesg/pstore.  This answers
   Q35 (real SDIO IDs), Q41 (840-byte CMD53/SDR), Q42 (enable GPIO polarity)
   and confirms the new card-scan path works after patch 0008.
2. **Verify the full upload/start sequence.**  Enable `gnss_upload`,
   `gnss_start`, `pub_int_en0`, `upload_firmware`, `start_core` one stage at a
   time.  Q32 (GNSS 0x5000 gap/tail), Q36 (PMIC bound registers), Q38
   (`mem_pd_save_bin`, `slp_mgr_reset`) and Q43 (GNSS calibration writeback
   and power-domain close/reopen) remain open.
3. **Compile and hardware-probe the WCN service core + WLAN combo.**  The
   compact open WCN service core (function-1 packet transport, wake/public IRQ
   handlers, channel/mbuf API) is built with the boot driver and attaches only
   after a successful boot handshake, gated by `unisoc_wcn_core.enable=1`
   (default off).  The open SC2355 SDIO WLAN combo driver is now imported over
   that core (`CONFIG_UNISOC_WLAN_COMBO=y`) and adapted statically to 7.1, but
   its first CI compile is still pending and it has not probed on hardware.
   Keep `FLAG_WCN_USER` / `CONFIG_UNISOC_WCN_BSP_USER_VARIANT` behavior in mind
   so a failed loopcheck resets the chip instead of killing the SDIO card
   until reboot (see `docs/RESEARCH-VENDOR-BLOBS.md`).  E5-7.2 is the closest
   working 7.x reference, but its WCN core is a different vendor snapshot; a
   file-by-file runtime comparison and C51 hardware testing are required
   (Q45/Q57).  User-supplied `wcnmodem.bin` +
   `wifi_board_config_hulk.ini` are required through the extractor, never
   committed to git.
4. **Wi-Fi/BT/FM userspace plumbing.**  With `cfg80211` built in, bring up
   the WLAN scans/association and board ini paths first; then add BT HCI tty
   (`CONFIG_BT_HCIUART_SPRD`) and FM, testing each separately.  Never copy E5
   firmware or INIs; use C51's files through the extractor.
5. **Only after 1–4:** test sleep/resume, the PUB_INT slave-IRQ thread and
   GNSS position/fix.  Do not mark Wi-Fi/GNSS "working" from a firmware
   upload alone.

### GPU (Mali-G57 / Panfrost)

1. Boot the existing `CONFIG_DRM_PANFROST=y` + `&gpu` node on C51 and capture
   dmesg (`GPU_ID`, power-domain and regulator probe).  This answers Q33/Q44.
2. If the generic `sprd,ums9230-mali` node does not probe, add only the
   minimum qogirl6/T612 glue justified by hardware register reads and vendor
   source; do not invent OPP tables or clock values.
3. Add T612 GPU OPP/DVFS data only after reading the stock tables/fuse values.

### Camera / ISP

Blocked on facts: the live DT only has generic `sprd,sensor-*` slots and the
sensor models are unknown (Q34).  Once the sensor models and CSI/ISP wiring are
known, port the sensor drivers to V4L2 in-tree; ISP/3A code is mostly vendor
userspace and may remain unavailable in a pure mainline userspace.

### Modem / SIPC / Trusty

Staged compile-only groundwork exists: a Mailbox R2 controller (`UNISOC_MAILBOX_R2`),
an 8-byte short-message SIPC transport (`UNISOC_SIPC`) and a read-only
`unisoc,modem` syscon parser (`UNISOC_MODEM_LOADER`), wired through patch
`0009` and the board config fragment, and CI run `51955856907` compiles them
on arm64.  No board DT mailbox/SIPC/modem node is enabled yet, and none of
these have run on hardware.  The SIPC driver carries
only the mailbox short-message path (no shared-memory ring mapping, spipe/sbuf
or remote open/close handshake), and the modem syscon driver never resets or
power-gates on probe.  The stock DT already describes `sipc-virt` (LTE/pmsys
cores), `modem@0/1`, the mailbox and Trusty.  Next: compile-verify the current
slice, then audit the E5-7.2 and MU300 SIPC/SIPA/modem ports, confirm the C51
memory windows and whether SIPA exists (Q46), enable DT nodes and add a staged
probe.  Keep the modem firmware as a user-supplied extracted binary.

### Shared bring-up gates (not vendor-blob-specific, but they gate every test)

- Q56: get a 7.1 kernel log/pstore or console capture; the Step-C visual
  artifact is still unexplained.
- Q53/Q54: validate the ICNL9916C-INX unit-2 panel DTB and watchdog timeout.
- Confirm U-Boot chainload SD/eMMC/framebuffer/handoff behaviour (Q47).

## 4. How an owner reproduces the firmware side

```sh
# 1. On a rooted stock phone (read-only; never writes to the device), pull
#    the manifest's verified stock paths into ignored work/re/wcn:
adb devices
python3 scripts/pull-firmware.py
# Try the inferred touch firmware paths too (Q49); failures do not prove a
# path wrong because the touch files may live only in a vendor ramdisk:
#   python3 scripts/pull-firmware.py --include-unverified

# 2. Verify/build the firmware overlay from the pulled or own copies:
python3 scripts/extract-firmware.py --list
python3 scripts/extract-firmware.py \
  --source-dir work/re/wcn \
  --out out/firmware-root \
  --initramfs out/firmware-initramfs.cpio.gz

# 3. On an x86_64 host with clang/lld, apply the overlay and build:
#    see .github/workflows/build-ums9230-fork.yml and scripts/build.sh.
#    Termux cannot compile the kernel; dtc/py_compile/sh -n are the local
#    checks that work here.

# 4. Read-only on the phone, collect the current SDIO IDs and kernel facts:
adb shell 'for d in /sys/bus/sdio/devices/*; do echo "== $d"; cat "$d/vendor" "$d/device" "$d/modalias"; done'
```

The pull helper only runs `adb exec-out ... cat <path>`, verifies every file's
size and SHA-256 against the manifest, skips vendor `.ko` entries, and refuses
to keep a mismatched file.  The firmware extractor refuses wrong sizes/hashes,
skips all vendor `.ko` entries, and produces a deterministic cpio archive.  No
blob is ever added to git; `.gitignore` excludes `work/` and build output.

## 5. Licensing and redistribution boundaries

- Kernel drivers, patches, scripts and docs in this repo: **GPL-2.0-only**
  unless a file says otherwise (the bundled `scripts/tools/mkbootimg.py`
  retains its Apache-2.0 header).
- Linux kernel-derived files keep their original GPL-2.0 / `GPL-2.0-only`
  SPDX identifiers.
- Proprietary Realme/Unisoc/FocalTech firmware is **not** licensed by this
  repository and is never redistributed in releases or commits.  A packaged
  test image that contains a vendor ramdisk is a tester convenience built
  from the owner's own stock image, not an open-source release of the blob.
- Publishing a release or tagging a version does not change the license of
  any third-party vendor file.

## 6. Immediate next session checklist

1. Watch the CI run triggered by the 2027-01-01 push of branch
   `rmx3830/open-wcn` (canonical/default branch) and fix the first compile
   errors in patch `0010` + `wlan_combo`; do not claim WLAN support from a
   static audit.
2. Ask the tester for a 7.1 dmesg/pstore/UART capture (Q56) showing WCN
   `SDIO card ... found`, function-0/readback lines and the WCN boot/core
   attach result; record results in `docs/DEVICE-FACTS.md` and close
   Q35/Q38/Q41/Q42 where evidence allows.
3. Collect the owner-side C51 firmware/INI files with the read-only
   `scripts/pull-firmware.py` and build the `/lib/firmware` overlay with
   `scripts/extract-firmware.py`; never add blobs to git.
4. Only after CI is green and WCN attach works on hardware, test WLAN
   `cfg80211` probe/scan/association and record the exact attempts; then
   proceed to GNSS calibration writeback/power-domain close (Q43), BT/FM,
   modem/SIPC and GPU runtime work in dependency order.
