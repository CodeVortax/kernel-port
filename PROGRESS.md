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
| M1 | 7.1 arm64 `defconfig` builds clean | **TODO** | needs x86_64 host + AOSP clang |
| M2a | `ums9230.dtsi` + board DTS in 7.1 | **TODO** | port from vendor `ums9230/ums9230.dtsi` (1444 L) |
| M2b | Clock driver `ums9230-clk.c` → 7.1 | **TODO** | vendor file is 2435 L; `ums512-clk.c` is template |
| M2c | Pinctrl `qogirl6` → 7.1 | **TODO** | vendor file is 976 L |
| M3 | First hardware boot (blind) | **TODO** | blocked on M1–M2 |
| M4 | Peripherals (pmic→reg→sdhci→usb→display→touch) | **TODO** | SC2730 already upstream |
| M5 | Vendor blobs (camera/modem/WCN/GPU) | **BLOCKED** | 5.15 GKI ABI, out of scope |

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
- Project tree turned into a git repo (`kernel-port` itself), with `.gitignore` excluding the
  three cloned kernel trees and the multi-hundred-MB stock binaries.
- Started the **full checkout** of `vendor-kernel-5.15` (sparse disabled) — see WIP below.

### WIP

- `vendor-kernel-5.15`: full (non-sparse) working tree being fetched. Wide `drivers/**`
  checkout pulls a large amount of blob data on a slow link; if it stalls, re-enable sparse
  with `git sparse-checkout set ...` and use `git show HEAD:path` to read single files.

### Decisions

- Board target fixed to **`ums9230-hulk`**; no need to support other UMS9230 variants.
- Debug plan: no UART pads on this phone → rely on `pstore`/`ramoops` + framebuffer console.
- Keep vendor `.ko` modules out of the plan; a 7.1 kernel must build everything it needs
  in-tree.

### Next actions

1. Finish the full vendor checkout (background) and confirm `drivers/gpu`, `drivers/mmc`,
   `drivers/regulator`, `drivers/thermal` are present.
2. Generate a *merged* hulk DT (`base dtb + hulk overlay` via `fdtoverlay`) and keep it as the
   reference for the 7.1 DTS: `stock/vendor_boot/board.dts` + overlay.
3. On an x86_64 host: M1 (defconfig build) with AOSP clang.
4. Then M2b — port `ums9230-clk.c`, it is the key file.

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
| Q1 | Which panel is on this exact C51? (hulk overlay carries 7 panel candidates) | display bring-up |
| Q2 | Does this unit boot an unlocked/unsigned `boot.img`? (KernelSU-patched image suggests unlocked BL) | M3 |
| Q3 | Which storage: eMMC via `sdhci-sprd` or UFS? | storage bring-up |
| Q4 | RAM variant (3/4/6 GB) — base DT says 8 GB, overlays fix it | memory node in DTS |

Resolve Q1/Q3/Q4 from the device (`getprop`, `/proc/device-tree`, `dmesg`) — see `AGENTS.md`.
