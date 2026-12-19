# C51 U-Boot/LK log analysis (`work/uboot-log.txt`)

Source: the tester's concatenated bootloader log, 266 numbered sections and
many interleaved boot fragments.  The log itself is large and ignored; only
conclusions and reproducible commands are kept here.

## DTB load intervals (verified 2026-12-19)

The log is concatenated out of order and some lines start mid-line, so this
counts intervals between lines that report a loaded DTB:

```text
offset = 0x2279040 size=0xc1a0      (our 49,568-byte DTB build)
offset = 0x2279040 size=0xc23d      (our 49,725-byte DTB build)
offset = 0x2281040 size=0x20f83     (stock-sized DTB)
offset = 0x2279040 size=0xc175      (unidentified 49,525-byte DTB)
```

For each reported size, count tokens in the following interval until the next
reported size:

| loaded DTB size | intervals | `fdt_overlay_apply()` | `FDT_ERR_NOTFOUND` | lines with `FDT_ERR_BADMAGIC` |
|---|---:|---:|---:|---:|
| `0xc1a0` | 44 | 1 per interval | 1 per interval | 30 per interval |
| `0xc23d` | 2 | 1 per interval | 1 per interval | 30 per interval |
| `0x20f83` (stock) | 18 | 0 | 0 | 0 |
| `0xc175` | 2 | 0 | 0 | 0 |

An earlier section-based count reported 45 failing sections (42 at `0xc1a0`,
2 at `0xc23d`, 1 paired with a GrayRavens kernel line).  The interval recount is
46 DTB loads (44 + 2); the difference comes from two `0xc1a0` size lines that
start mid-line in the concatenated file.  Both methods agree on the
correlation: every identified `0xc1a0`/`0xc23d` load is followed by the overlay
failure, and every stock-sized `0x20f83` load is not.

The two `0xc175` loads have no nearby overlay error, but their identity and
outcome are unknown (truncated log); do not count them as successful boots.

Failure sequence in an affected interval:

```text
fdt_overlay_apply(): FDT_ERR_NOTFOUND
merge_bootargs: cann't find chosenbootargs and bootargs_ext merge failed
image is not a fdt
setup log index fail!
fdt_chosen_bootargs_append: FDT_ERR_BADMAGIC   (repeated)
/memory nodeoffset = -9, ddr_base: 0x80000000, ddr_size: 0xfffff000
ERROR: device tree must have /memory node ...
```

This is why there is no earlycon output from these boots: LK jumps to Linux
with a corrupt FDT.  It does not by itself prove the final reset mechanism;
watchdog avoidance is still an assumption.

## Minidumps (8 `kernel_crash` blocks)

All eight identify a **5.15.211-GrayRavens-Zenithed-V5-S-KSUN** kernel, not
Linux 7.1:

| # | build | time | panic | task | PC symbol | stack summary |
|---|---|---|---|---|---|---|
| 1 | `...-KSUN` | 2026-11-09 21:54:29 | Attempted to kill init! exitcode=0x00007f00 | `[init, 1]` | `sysdump_panic_event+0x218/0x8ec [sysdump]` | `do_exit` -> `panic` -> sysdump notifier |
| 2 | `...-KSUN` | 2026-11-09 22:52:08 | same | `[init, 1]` | same | same |
| 3 | `...-KSUN` | 2026-12-04 21:53:24 | same | `[init, 1]` | same | same |
| 4 | `...-KSUN` | 2026-12-05 03:31:33 | same | `[init, 1]` | same | same |
| 5 | `...-KSUN-ns` | 2026-12-19 00:38:41 | Oops: Fatal exception in interrupt | `[rcuop/0, 16][kthreadd, 2]` | `kfree+0x8c/0x3e0` | `security_task_free` -> `__put_task_struct` -> `delayed_put_task_struct` -> `rcu_do_batch` -> `rcu_nocb_cb_kthread` |
| 6 | `...-KSUN-ns` | 2026-12-19 00:38:53 | same | same | same | same |
| 7 | `...-KSUN-ns` | 2026-12-19 00:39:05 | same | same | same | same |
| 8 | `...-KSUN-ns` | 2026-12-19 00:39:17 | same | same | same | same |

Rows 1-4 name a build dated 2026-08-19; rows 5-8 name a distinct `-ns` build
dated 2026-12-18.  Rows 5-8 are recent, but the version string still says
5.15.211, so they are not evidence that our Linux 7.1 kernel crashed.  They may
be another tester kernel; do not attribute them to this package without a 7.1
version string or matching build provenance.

## Second-pass findings (2026-12-19)

### Watchdog reset evidenced at every boot start

- Every boot cmdline contains `sprdboot.wdten=e551`; LK logs
  `wdt was enabled by miscdata` 134 times.  `dswdt` is enabled in 30 boots and
  disabled in 104.
- LK stops the watchdog only in recovery/fastboot (`Watch Dog Trace:
  WDG_TimerStop`, 39×).
- All **190/190** `jump to kernel` events are followed on the next boot by:
  `hw watchdog int raw status 0x8` (161×, `SPRD_WDT_RST_RAW_BIT`),
  `hw watchdog rst int pending` (237×), `rst_mode=0x1b` (27,
  `(27)-(abnormal mode)`) and `Boot failure triggered by reboot` (159×).
- Therefore the bootloader-enabled hardware watchdog is what resets the phone
  after LK jumps; Linux has no `sprd_wdt` driver (`CONFIG_SPRD_WATCHDOG` is
  not set).  The exact timeout programmed by LK/miscdata is not printed; the
  DT says 12 s.

### Panel identity of the log unit

- All 64 bootarg instances: `lcd_id=ID41 lcd_name=lcd_icnl9916c_inx_mipi_hd
  lcd_size=1600x720 logo_bpix=24`.
- LK sprdfb probe: `lcd_icnl9916c_inx_mipi_hd read id success`; the `ld_hjc`
  and `hjc_cd` variants fail read-id (`attach panel … failed, try next` 126×).
- The earlier live Q1 dump (`lcd_id=ID23`, `lcd_ft8057p_s_ld_mipi_hd`,
  `rfboard.id=1`, `slot_suffix=_b`) differs from this unit (`rfboard.id=2`,
  `slot_suffix=_a`), so the two dumps probably come from two different C51
  hardware units.  Our board DTS/config use FT8057P-S; branch
  `rmx3830/linux-7.1` has no ICNL9916C DRM panel driver yet
  (`git cat-file -e` finds no `panel-chipone-icnl9916*` file). The vendor
  5.15 tree has the INX init sequence in
  `arch/arm64/boot/dts/sprd/lcd/lcd_icnl9916c_inx_mipi_hd.dtsi`.

### LK `/memory` fixup and malformed-DTB rejection

- Valid stock-DTB boots log `/memory nodeoffset = 156108, ddr_base:
  0x80000000, ddr_size: 0xfffff000` (and `androidboot.ddr_size=4096M`), so LK
  does locate and fix up `/memory` when the FDT is valid; failed-overlay boots
  log `nodeoffset = -9`.
- The two `0xc175` (49,525 B) DTB loads are an earlier DTB missing the root
  `sprd,sc-id`: `Property sprd,sc-id is not formatted correctly` → `No
  matching DTB could be found` → `load dt error!` → `panic (caller 0x9defffff):
  kernel_dtb_parse thread is error` → LK register dump (`elr 0x0`).  They are
  rejected-DTB panics, not successful boots.

### Other log facts

- `setup log index fail!` also occurs in a valid stock-DTB boot, so it is
  benign and not part of the FDT failure chain.
- `lcd_base` is `0x9caa8000` in normal boot (matches our framebuffer region);
  `0x9cf0d000` appears with `sprdboot.mode=fastboot`; `0` appears early.
- The device applies Hulk dtbo entry `0x410000` at offset `0x246e03`,
  `size=0x17607` (95,751 B, 64×) while our local `work/hulk.dtbo` is 94,965 B.
  All five extracted `overlay-*-id4259840-rev0.dtb` files have the identical
  63-label `__fixups__` set, so the symbol gate still matches.
- No `U-Boot`, `bootflow`, `extlinux` or `Linux version 7.` lines exist in
  this log: step B was not exercised and no 7.1 kernel output was captured.

## Step-B log (`step-B-uboot-log.txt`, 2026-12-19 18:08)

Source: `/storage/emulated/0/Download/Telegram/step-B-uboot-log.txt`
(14,070,673 B, 252,144 lines; sibling `step-B-uboot_log.bin` is a 16 MiB
zero-padded raw storage image with LF endings, while the `.txt` is the CRLF
text conversion). This is LK's stored boot log, not a UART capture: it has
266 LK sections and contains no U-Boot or Linux console output.

Verified from the 18:08 cycle (unit 2: `lcd_id=ID41`,
`lcd_icnl9916c_inx_mipi_hd`, `rfboard.id=2`, slot `_a`):

- At `2026-12-19_18-08-13` LK loaded header-v4 `boot_a` with
  `bootimage: generic kernel size is 436984` and
  `generic ramdisk size is 4096`, then logged
  `[start_linux] start linux at PC:0x80080000, dt_addr:0x9df00000`.
  Those payload sizes match the `step-B-chainload-boot.zip` asset
  `boot_a.img` (kernel 436,984 B = `u-boot.bin`; 4,096 B dummy initramfs).
  **LK successfully started the U-Boot chainload image** (Q47 partial).
- The log still has zero `U-Boot`, `bootflow`, `extlinux` and
  `Linux version 7.` strings. Because this is LK storage, the absence of
  U-Boot/kernel output here neither proves nor disproves that U-Boot found
  the SD payload or loaded the 7.1 kernel.
- The next recorded boot is `2026-12-19_18-10-00` (~107 s later). It enters
  `AUTODLOADER_REBOOT` / USB download mode, writes the full `vendor_boot_a`
  image (`0x6400000` = 104,857,600 B), and reboots; the log ends during that
  reboot. This is a flash/restore event, not a boot result.
- All 8 minidump `Linux version` lines are 5.15.211 GrayRavens builds. There
  is no 7.1 version string and no pstore data. The reported visual artifact
  (a screen photo described as a graphical glitch, not text) therefore cannot
  be attributed to the 7.1 kernel from this log alone.
- Unit 2 slot-A stock image sizes logged repeatedly are `boot` kernel
  44,050,944 B and `vendor_boot` ramdisk 36,175,139 B / vendor dt 135,107 B.
  These differ from the unit-1 `~/bo` stock dump (49,789,440 B;
  36,140,521 B / 134,831 B); take a fresh unit-2 backup before assuming the
  unit-1 stock images are byte-identical.

To resolve the artifact: the tester clarified (2026-12-19) that the artifact
photo came from **Step C** (our 7.1 kernel), slot A, and that he has only run
C. The 18:08 Step-B chainload cycle in this file is therefore not the artifact
run, and this LK log contains no 7.1 kernel output or pstore data.

However, the photo shows the LK Android splash at the bottom with dense,
garbled text-like bands across the top third, which is also what a broken
U-Boot framebuffer console drawing over the untouched LK splash would look
like. Because the supplied log is a Step-B chainload (`boot_a` kernel
436,984 B), confirm the flashed file before attributing the photo to C:
`boot_a.img` is 446,464 B, while the Step-C `boot.img` is 67,108,864 B
(kernel 13,146,624 B). Diagnosing C needs the exact image hashes, a fresh LK
log from that C boot, and `/sys/fs/pstore/*` after the artifact/reset, plus a
screen description (static noise, bands, partial logo, readable text, etc.).

## Step-C log (`step-C-uboot-log.txt`, 2026-12-19 20:11)

Source: `/storage/emulated/0/Download/Telegram/step-C-uboot-log.txt`
(14,136,306 B, 253,051 lines; sibling `step-C-uboot_log.bin` is the 16 MiB
zero-padded raw storage image). Like the Step-B file it is LK's stored log,
not a kernel/UART capture: 266 LK sections, zero `U-Boot`, `bootflow`,
`extlinux` or `Linux version 7.` lines.

Verified from the C cycle:

- Unit 2 again: `lcd_id=ID41`, `lcd_name=lcd_icnl9916c_inx_mipi_hd`,
  `rfboard.id=2`, slot `_a`.
- At `2026-12-19_20-11-27` LK loaded header-v4 `boot_a` with
  `generic kernel size is 13146624`, `generic ramdisk size is zero`, and
  `vendor_boot` ramdisk 36,140,521 B / vendor dt 65,885 B, then logged
  `[start_linux] start linux at PC:0x80080000, dt_addr:0x9df00000`.
  These are exactly the final `c51-test-bundle-20261219`
  `step-C-kernel-test.zip` sizes; local payload hashes are
  `f16fdcee8d16e1e864b8d3de9e4561b28a27beaeb073d32b378b130731adc76f`
  (kernel) and
  `0a398eca1bfc7b5977c9704b3925095222b8e2c051c3d3900824905ea095635e`
  (vendor DTB). **Step C was loaded and started on hardware.**
- The preceding 20:10:42 cycle loaded the stock 44,050,944 B kernel; the
  20:11:24 LK entry reports a pending hardware-watchdog reset
  (`raw rst_mode is 2040`, `rst_mode==40`, `hw watchdog rst int pending`)
  before C is loaded.
- After C `start_linux` the next LK record has RTC `1970-01-01`, `hw_rst_mode==80`,
  `raw reg_rst_mode is 0` and no watchdog pending. The log is a circular
  store that then wraps into older records, so this cannot establish C's
  reset cause. There is no 7.1 kernel output or pstore record in the file.
- At `20:16:11` a download-mode boot wrote slot-B `boot_b`, `dtbo_b`,
  `vbmeta_b` and `vendor_boot_b` and rebooted. This should be confirmed as a
  stock restore; vbmeta must not be modified or disabled.

The photo (LK Android splash at the bottom, garbled text-like bands at the
top) is consistent with the 7.1 kernel's early display path, but the LK log
ends at the kernel handoff. The missing evidence is the COM5/UART capture or
`/sys/fs/pstore/*` from the C run; without it the artifact cannot be assigned
to a specific driver.

## Diagnostic bundle log (`uboot-log (1).txt`, 2026-12-20 00:32-00:42)

Source: `/storage/emulated/0/Download/Telegram/uboot-log (1).txt`
(14,246,347 B, 254,172 lines; LK stored log). No `Linux version 7.` lines; all
8 `Linux version` lines are 5.15.211 GrayRavens minidumps.

- The CI diagnostic bundle was started three times: at
  `2026-12-20_00-32-25`, `00-37-28` and `00-42-31` LK loaded kernel
  13,146,624 B and vendor_boot ramdisk **32,136,922 B** / dt **65,885 B**
  (the diagnostic ramdisk), then logged `start_linux` at `0x80080000`.
- The 00:37 and 00:42 boots report `bootcause="Reboot due to sysdump
  finish"`, and the log shows `sysdumpdb total size is 10485760 bytes` plus
  many `sysdumpdb_write` records. A crash dump exists even though pstore is
  empty.
- `diagnostic-list.txt` contains `NO_DIAG_DIRECTORY` and an empty
  `/sys/fs/pstore` listing. The wrapper either never reached init or could
  not mount metadata: it runs before Android init creates
  `/dev/block/by-name`, so the `by-name/metadata` path may not exist yet.
  Empty pstore is therefore not proof that the kernel logged nothing.

Next evidence: pull the `sysdumpdb` partition from Android (root) or read
pstore from TWRP, and make the wrapper locate the metadata partition without
relying on `by-name` (for example by starting ueventd briefly first).

The tester pulled `sysdumpdb.bin` (10,485,760 B) and
`metadata-partition.txt`. The latter gives
`/dev/block/by-name/metadata -> /dev/block/mmcblk0p55`. The sysdumpdb contains
a `dump_report.txt` timestamped `2026-12-20_00-42-27`, but its decompressed
kernel-log sections are a **5.15.211 GrayRavens** Oops
(`kfree`/`security_task_free`, module-version mismatch messages), not a 7.1
log. So the dump did not recover our kernel's crash. The repacker now tries
`by-name/metadata` first and falls back to `mmcblk0p55`; a v2 vendor_boot was
built locally (sha256 `fe031f93…`) but not released.

Follow-up (tester, 2026-12-19): repeated Step C with COM5 already open before
the reboot (`921600 8N1`, no flow control), kept recording through the reboot
and for about a minute afterwards, and received **0 bytes**. After restoring
the previous partitions and booting Android, `/sys/fs/pstore` was empty (no
`console-ramoops-0` or `dmesg-ramoops-0`). This is still no kernel console:
an empty pstore after Android has booted cannot distinguish an early kernel
hang from Android clearing/moving the records. Read pstore before Android
init (e.g. TWRP), or search Android's dropbox/ramdump storage, and confirm
what COM5 actually is before treating it as the C51 UART.
