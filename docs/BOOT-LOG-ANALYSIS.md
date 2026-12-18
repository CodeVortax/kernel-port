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
