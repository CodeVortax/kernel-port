# C51 firmware and vendor-driver blob manifest

Machine-readable source of truth: `firmware/manifest.json`.
Extractor: `scripts/extract-firmware.py`.
Only metadata and the extractor are committed. Proprietary blobs stay in
ignored `work/`, the read-only `vendor-dt-modules-5.15/` reference tree, or a
tester-supplied directory.

## Read-only pull helper

`scripts/pull-firmware.py` is the owner-side partner to the extractor.  It
uses `adb exec-out` only (no push, mount, root remount or write) to read the
manifest's stock paths from a rooted stock phone, verifies each file's exact
size and SHA-256, and keeps it under ignored `work/re/wcn` by default:

```sh
adb devices
python3 scripts/pull-firmware.py
# Try the inferred touch firmware paths too (Q49), without treating failure as
# proof that the path is wrong:
python3 scripts/pull-firmware.py --include-unverified
```

Only `stock_path_verified` entries are attempted by default.  Vendor `.ko`
entries are skipped, an existing mismatched file is not overwritten without
`--force`, and a failed pull writes nothing to the phone.

## Extractor

```sh
# Print the inventory without needing any blobs:
python3 scripts/extract-firmware.py --list

# Build /lib/firmware layout + a gzip newc initramfs (default paths):
python3 scripts/extract-firmware.py \
  --out out/firmware-root \
  --initramfs out/firmware-initramfs.cpio.gz

# If the pulled blobs are outside the default candidates:
python3 scripts/extract-firmware.py --source-dir /path/to/pulled-firmware
```

The script:

- resolves each installable entry from `--source-dir` by basename first, then
  the manifest's `source_candidates`;
- verifies the exact byte size and SHA-256 before copying;
- writes `/lib/firmware` under `--out/lib/firmware` with mode `0644`;
- creates a deterministic newc cpio archive containing `lib/`, `lib/firmware/`
  and the installed entries; `.gz` suffix gzip-compresses it;
- skips `vendor_kernel_module` entries intentionally (5.15 GKI/Android ABI
  modules cannot load on Linux 7.1 and are inventoried only);
- fails on a missing or mismatched blob unless `--allow-missing` is passed.

The GNSS firmware is subject to a **one-shot request trap** in the vendor
driver: `gnss_download_firmware()` requests `gnssmodem.bin` once and on
`-ENOENT` sets a sticky fallback flag. Put the firmware overlay in the early
initramfs (`/lib/firmware/...`) or make it available before GNSS starts; do
not rely on a late rootfs mount. [Verified from vendor source and E5 research
in `docs/RESEARCH-VENDOR-BLOBS.md`.]

## Installable firmware/config entries (`/lib/firmware`)

| Installed name | Stock path | Size | SHA-256 | Status / notes |
|---|---|---:|---|---|
| `wcnmodem.bin` | `/odm/firmware/wcnmodem.bin` | 947120 | `cd5d7a50568c1e74f7ccc5bf12f5cecdee811cedf7caef384d729f6a84de102a` | **Verified** live read-only pull; Marlin3 Lite WCN (Wi-Fi/BT) Cortex-M firmware. |
| `gnssmodem.bin` | `/odm/firmware/gnssmodem.bin` | 595970 | `83b1b72834ad1f609cb7c745af4182204a229297ffa429760e2daa7bc581dbac` | **Verified** live read-only pull; Marlin3 Lite GNSS firmware; one-shot request trap above. |
| `wifi_board_config_hulk.ini` | `/odm/firmware/wifi_board_config_hulk.ini` | 7154 | `9ad75c4154f7fc3547f37f3f12f4c4e8da0f2d91505df5ecdb4a11e9be2e8545` | **Verified** live pull; `hw_param.c` selects `SYSTEM_WIFI_CONFIG_FILE_HULK`. |
| `bt_configure_rf_hulk.ini` | `/odm/firmware/bt_configure_rf_hulk.ini` | 3115 | `b2bfbcf4e3b193baf7794724a27042035b6d63a4dd26a796824d94f60c34c3b6` | **Verified** live pull/path; exact driver request site not found in vendor source (open question). |
| `focaltech_ts_fw_ft8057p_ld_hk.bin` | assumed `/vendor/firmware/focaltech_ts_fw_ft8057p_ld_hk.bin` | 258048 | `33c7ca97432a5d62fc4237bf79e818cfffa8be312238cb87892ea6f230ef3dcd` | **C51 selected variant.** Source file verified in vendor tree; stock `/vendor/firmware` path **assumed** (not pulled). C51 `lcd_name=lcd_ft8057p_s_ld_mipi_hd` matches `LCD_NAME_HK`, so the driver requests the `_hk` name. |
| `focaltech_ts_fw_ft8057p_ld.bin` | assumed `/vendor/firmware/focaltech_ts_fw_ft8057p_ld.bin` | 258048 | `21e0298d89c948d3d9d044225b304e75d461dcb5c6ae5bf6c317e6a311fd3ca5` | LT-panel variant (`lcd_ft8057p_ld_mipi_hd`), not used by C51; inventory completeness only. Stock path assumed. |
| `FT8057P_Latte_ScreenOn_Test.ini` | assumed `/vendor/firmware/FT8057P_Latte_ScreenOn_Test.ini` | 5172 | `c8fd1251d62fe18efd1f151bb6527f4360b797bce42693c7252359162cf7ce69` | Vendor test config from `FTS_SELF_TEST_INI`; source verified, stock path assumed. |
| `FT8057P_Latte_ScreenOff_Test.ini` | assumed `/vendor/firmware/FT8057P_Latte_ScreenOff_Test.ini` | 5172 | `5ac7c59c859cb02634d3764f36f854896037a4a42cf0062c3f310039edbfd816` | Vendor test config from `FTS_SELF_BLACK_TEST_INI`; source verified, stock path assumed. |

`firmware/manifest.json` records the source candidates, evidence, and
assumptions per entry. The live C51 also has `firmware_class.path=/odm/firmware,
/vendor/firmware`; the sample extlinux cmdline adds `/lib/firmware` first.

### Verified source locations

- WCN/GNSS/INI live pulls: `work/re/wcn/` (ignored; also copied in
  `work/handoff-rmx3830-re/blobs/` where present).
- The stock `vendor_boot` ramdisk has an **empty** `/odm/firmware` directory
  and does not contain the firmware files. [Verified by LZ4-uncpio audit of
  `stock/vendor_boot/vendor_ramdisk00`; only vendor modules such as
  `lib/modules/focaltech_touch-modules.ko` are inside.]
- Touch firmware/INI files are in the vendor reference tree:
  `vendor-dt-modules-5.15/bsp/modules/kernel5.15/touchscreen/odm/focaltech_touch/`.
  The vendor driver uses `request_firmware()` with names
  `focaltech_ts_fw_ft8057p_ld_hk.bin` (HK panel) and
  `focaltech_ts_fw_ft8057p_ld.bin` (LT panel), plus the two test INI names.
- **Assumption:** the stock phone's `/vendor/firmware/` path for the touch
  files is inferred from `request_firmware()` and the stock
  `firmware_class.path`; a device pull of `/vendor/firmware` would confirm it
  (open question, Q49 below).

## Vendor driver blobs (inventory only; not installed)

All are 5.15 GKI/Android-ABI `.ko` files and must not be loaded on Linux 7.1.
They are recorded for provenance and because the eventual mainline drivers/WCN
stack need to match their behavior.

| Module | Stock path | Size | SHA-256 | Verified source |
|---|---|---:|---|---|
| `unisoc_wcn_bsp.ko` | `/vendor/lib/modules/unisoc_wcn_bsp.ko` | 1311272 | `adf95696cfa85710d436b28ac6ad4622c8be278eb486441818905e4ae4cb27b7` | live `/vendor/lib/modules`; local `work/re/wcn/unisoc_wcn_bsp.ko` |
| `sprd_wlan_combo.ko` | `/vendor/lib/modules/sprd_wlan_combo.ko` | 2237080 | `7cd1a6a6d0ba3cd450f2305b8367746bebded131c1c0f94d821dafcc162a86c9` | live `/vendor/lib/modules`; local `work/re/wcn/sprd_wlan_combo.ko` |
| `sprdbt_tty.ko` | `/vendor/lib/modules/sprdbt_tty.ko` | 161424 | `9b69ff19b2d5d9d7d29da56aca93236c7d7660c0ca062816285e8c2d3586bc4e` | live `/vendor/lib/modules`; local `work/re/wcn/sprdbt_tty.ko` |
| `sprd_fm.ko` | `/vendor/lib/modules/sprd_fm.ko` | 217944 | `7c28f65d48c28b985c20d23ecc17b0359afe7f74b961015bfe2b3243d6ec73cf` | live `/vendor/lib/modules`; local `work/re/wcn/sprd_fm.ko` |
| `unisoc_gnss_common_ctl_all.ko` | `/vendor/lib/modules/unisoc_gnss_common_ctl_all.ko` | 54312 | `fa1aed626d0ac693063af414e8113691e0b3eaf935d8c16451925c8861afe5a1` | live `/vendor/lib/modules`; local `work/re/wcn/unisoc_gnss_common_ctl_all.ko` |
| `unisoc_gnss_dbg.ko` | `/vendor/lib/modules/unisoc_gnss_dbg.ko` | 37320 | `b1303e6eaa28e0fc0276077656565afadaece42eaa9af9e95cb7a17379d234fe` | live `/vendor/lib/modules`; local `work/re/wcn/unisoc_gnss_dbg.ko` |
| `unisoc_gnss_pmnotify_ctl.ko` | `/vendor/lib/modules/unisoc_gnss_pmnotify_ctl.ko` | 15904 | `4ca59e9f8ecc20001909f0b0eb5de3c7e4a61d458af270caf0353f1f384cfcc6` | live `/vendor/lib/modules`; local `work/re/wcn/unisoc_gnss_pmnotify_ctl.ko` |
| `focaltech_touch-modules.ko` | `/lib/modules/focaltech_touch-modules.ko` inside `vendor_boot` ramdisk | 424496 | `3ee340c6fa7a2f988f9efa06db37fc138d018f00781739c5a9ba35dbead6158f` | extracted from `stock/vendor_boot/vendor_ramdisk00` (see ignored `out/usb-stock`/local extraction) |

The vendor tree's in-tree FocalTech module also embeds FT8057P firmware
strings (`focaltech_ts_fw_ft8057p_ld`, `_hk`, and the test INI names), matching
the source files above. [Verified by strings inspection of the extracted
module.] Linux 7.1 uses the in-tree port at
`overlay/drivers/input/touchscreen/focaltech_ft8057p/`, not this module.

### Not yet inventoried / open items

- **Q49:** Confirm the stock device path of the touch firmware and test INIs by
  pulling `/vendor/firmware` from the phone (read-only). `scripts/pull-firmware.py
  --include-unverified` now tries these manifest paths and verifies hashes; a
  failure does not prove the path wrong (the stock vendor ramdisk has no
  `/odm/firmware`, and touch files may be embedded only in the module). Until
  confirmed, their stock paths are assumptions above.
- **Q50:** Driver for `bt_configure_rf_hulk.ini`: live path/content verified,
  but the request site was not found in the available vendor source.
- Camera sensor firmware/HAL blobs and modem firmware are not in this
  workspace; sensor models themselves are unknown (Q34). No claims are made
  for them here.
- The postmarketOS/rootfs side must mount `/odm` or install these files into
  `/lib/firmware`; the early initramfs from this extractor covers the GNSS
  one-shot trap. Wi-Fi/Bluetooth/GNSS functionality still requires the
  external Marlin3 Lite SDIO driver work and hardware testing (Q35–Q45).
