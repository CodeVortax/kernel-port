# PROGRESS

Living log. Newest entry on top. Update this file at the end of **every** working session —
see `AGENTS.md` for the rules.

Status legend: `DONE` · `WIP` · `BLOCKED` · `TODO`

Current date (UTC): **2026-12-08**

---

## Milestone board

| ID | Milestone | Status | Notes |
|---|---|---|---|
| S0 | Workspace, clones, forks, remotes | **DONE** | sparse clones + wired upstreams |
| S1 | Identify board variant from stock dump | **DONE** | `ums9230_hulk`, dtbo idx 0 |
| S2 | Live device facts (panel, RAM, touch, boot state) | **DONE** | all Q1–Q4 answered, read-only |
| M1 | 7.1 arm64 `defconfig` builds clean | **TODO** | needs x86_64 host + AOSP clang |
| M2a | `ums9230.dtsi` + board DTS in 7.1 | **TODO** | port from vendor `ums9230/ums9230.dtsi` (1444 L) |
| M2b | Clock driver `ums9230-clk.c` → 7.1 | **TODO** | vendor file is 2435 L; `ums512-clk.c` is template |
| M2c | Pinctrl `qogirl6` → 7.1 | **TODO** | vendor file is 976 L |
| M3 | First hardware boot (blind) | **TODO** | blocked on M1–M2 |
| M4 | Peripherals (pmic→reg→sdhci→usb→display→touch) | **TODO** | SC2730 already upstream |
| M5 | Vendor blobs (camera/modem/WCN/GPU) | **BLOCKED** | 5.15 GKI ABI, out of scope |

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
| ~~Q1~~ | ~~Which panel?~~ **ANSWERED: `lcd_ft8057p_s_ld_mipi_hd`** (FT8057P-S, 720×1600, 4 lane, 168 MHz, 90 fps; `lcd_id=ID23`) | — |
| ~~Q2~~ | ~~Bootloader unlocked?~~ **ANSWERED: yes** — `verifiedbootstate=orange`, `flash.locked=0`, `veritymode=disabled` | — |
| ~~Q3~~ | ~~eMMC or UFS?~~ **ANSWERED: eMMC** (`mmcblk0`, `sdhci-sprd`, no `drivers/ufs`) | — |
| ~~Q4~~ | ~~RAM size?~~ **ANSWERED: 4 GB** (`MemTotal` 3,851,880 kB) | — |
| Q5 | Which `dmesg`/`sysdump` details does root reveal (clocks, DSI PHY, PMIC rails)? | M2 tuning — user must run `!` commands |

Resolve Q1/Q3/Q4 from the device (`getprop`, `/proc/device-tree`, `dmesg`) — see `AGENTS.md`.
