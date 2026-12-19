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
  hardware units.  The fork already has
  `drivers/gpu/drm/panel/panel-chipone-icnl9916-720x1600.c`
  (`chipone,icnl9916-720x1600-panel`,
  `CONFIG_DRM_PANEL_CHIPONE_ICNL9916_720_1600`), while our board DTS/config
  use FT8057P-S.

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
