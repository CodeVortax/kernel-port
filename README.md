# kernel-port — Realme C51 (RMX3830 / Unisoc UMS9230) to Linux 7.1

Working area for porting a newer mainline kernel to the Realme C51.
Source basis: Realme open source drop `RMX3830export_15.F.98` (Linux 5.15.178).

The active line is now the pinned **`ums9230-mainline/linux`** fork
(Linux 7.1.0-rc1) plus a small overlay: this repo carries only the C51 board
DTS, a config fragment, the CI workflow and docs. The older `mainline-7.1`
port is kept as a backup, not as the build target.

## Progress

**First-boot readiness ~96% · daily driver ~33% · open-source WCN driver started (no hardware-verified blob stack yet).**

Per-part percentages with evidence and what remains are in
[`PROGRESS.md`](PROGRESS.md#port-progress-by-area).  CI has produced `Image` +
both board DTBs; the first-boot `boot.img`/`vendor_boot.img` are packed and
header-verified.  The open WCN boot driver, watchdog keepalive, pstore v2 and
unit-2 panel DTB are built per branch, but the current WCN host-scan cleanup is
local-only pending CI and the tester's kernel console/pstore capture is still
pending.

Open-source policy and the vendor-firmware boundary are documented in
[`docs/OPEN-SOURCE-VENDOR-BLOBS.md`](docs/OPEN-SOURCE-VENDOR-BLOBS.md):
kernel drivers are GPL-2.0-only, while proprietary firmware (WCN/GNSS/touch)
is never committed and is pulled/extracted from an owner's phone by
`scripts/pull-firmware.py` + `scripts/extract-firmware.py`.

## Layout

| Path | What it is | Remote |
|---|---|---|
| `overlay/` | C51 board DTS + config fragment, copied onto the fork by CI | this repo (`kernel-port`) |
| `uboot/` | C51 U-Boot board DTS/defconfig/env, 24bpp video patch and extlinux sample | mirrored in `CodeVortax/uboot-rmx3830` |
| `firmware/` | Firmware/vendor-blob manifest metadata (no blobs) + extractor | this repo (`kernel-port`) |
| `fork-base-src/` | pinned sparse/blobless clone of `ums9230-mainline/linux` (not a worktree) | Codeberg upstream |
| `vendor-kernel-5.15/` | Realme/Unisoc 5.15.178 kernel source (GKI tree, `android13-5.15.123_r00` base) | `origin` = **your fork**, `realme` = upstream Realme |
| `vendor-dt-modules-5.15/` | Realme modules + devicetree/BSP repo (`bsp/`, `vendor/oplus/`) | `origin` = **your fork**, `realme` = upstream Realme |
| `mainline-7.1/` | Linux **7.1.13** (`linux-7.1.y`) — backup of the earlier port line | `origin` = **your fork `CodeVortax/linux`**, `upstream` = `gregkh/linux` |

GitHub repos under the account you selected, **CodeVortax**:

- https://github.com/CodeVortax/kernel-port (this repo; active branch `rmx3830/overlay`)
- https://github.com/CodeVortax/nura-realme-c51 (Nura userspace/packaging skeleton on the stock 5.15 kernel; see its `docs/TODO.md` + `docs/TIMELINE.md`)
- https://github.com/CodeVortax/uboot-rmx3830 (C51 U-Boot chainload overlay + CI, pinned on `ums9230-mainline/u-boot` @ `c92e1b85`)
- https://github.com/CodeVortax/android_kernel_realme_ums9230 (fork, default branch `realme/ums9230_v_15.0`)
- https://github.com/CodeVortax/android_kernel_modules_and_devicetree_realme_ums9230 (fork, same branch)
- https://github.com/CodeVortax/linux (fork of `gregkh/linux`, carries `linux-7.1.y`)

Both vendor forks already existed on the account, so they were reused rather than re-created.

## Branch layout

| Repo | Branch | Meaning |
|---|---|---|
| `kernel-port` | `rmx3830/overlay` | **active meta branch**: overlay DTS, fragment, CI, docs, scripts |
| `kernel-port` | `master` | initial state only; work never happens directly on it |
| `mainline-7.1` | `linux-7.1.y` | pristine tracking branch of upstream stable |
| `mainline-7.1` | `rmx3830/linux-7.1` | backup of the earlier mainline port at `8cda2bac` |
| `vendor-kernel-5.15` | `realme/ums9230_v_15.0` | vendor drop at `b5a613a` |
| `vendor-dt-modules-5.15` | `realme/ums9230_v_15.0` | vendor drop at `090fbf4` |

`realme` and `upstream` remotes have push URLs set to `DISABLE` on purpose — pushes can only
reach your own forks.

## Working-tree sizes (sparse state)

All kernel repos were cloned `--depth 1 --single-branch --filter=blob:none`. Current state
(checked 2026-12-11):

| Repo | Sparse? | Size on disk | Notes |
|---|---|---|---|
| `kernel-port` | no | small | this meta repo (docs, overlay, scripts) |
| `fork-base-src` | **yes** | 68 MB | pinned `ums9230-mainline/linux` clone; never a worktree |
| `vendor-kernel-5.15` | **no** | 1.5 GB | full working tree; sparse filter was disabled during session 2 so all of `drivers/**` is local |
| `vendor-dt-modules-5.15` | **no** | 150 MB | full working tree |
| `mainline-7.1` | **yes** | 211 MB | see paths below; backup line |

So for the vendor trees, `git show HEAD:path` is **not** needed — any file can be opened
directly. If a path ever looks missing, check `git -C <repo> sparse-checkout list` (a
"this worktree is not sparse" answer means everything is checked out).

`mainline-7.1` is the only sparse tree:

```
arch/arm64  drivers/clk  drivers/mfd  drivers/pinctrl  drivers/regulator
drivers/rtc  drivers/soc  include  scripts
```

To widen it (git fetches only the new blobs):

```sh
cd mainline-7.1
git sparse-checkout add drivers/mmc drivers/usb Documentation
# or go back to a full working tree (large download, slower on this link):
git sparse-checkout disable
```

## Read next

- `PROGRESS.md` — **living log**: milestone board, what was done, what is WIP, open questions
- `AGENTS.md` — rules for the AI (or human) working here: git model, ground rules, done-criteria
- `docs/DEVICE-FACTS.md` — verified facts about the SoC, board, stock images and the fork base
- `docs/PORTING-PLAN.md` — the actual plan, milestones and packaging recipe
- `docs/RESEARCH-GPU.md` / `docs/RESEARCH-VENDOR-BLOBS.md` — cross-device GPU,
  WCN/GNSS/BT and modem port research (not C51 hardware verification)
- `docs/TESTING.md` — C51 U-Boot chainload/flash test, slot handling, evidence
  to collect, recovery path and EL2 caveat
- `docs/DTB-COMPARISON.md` / `docs/BOOT-LOG-ANALYSIS.md` — stock-vs-mainline
  merged DTB differences and the per-DTB/per-minidump boot-log findings
- `docs/FIRMWARE-MANIFEST.md` — firmware/vendor-module inventory, verified vs
  assumed paths, and extractor/initramfs usage
- `docs/OPEN-SOURCE-VENDOR-BLOBS.md` — open-source WCN/GPU/camera/modem plan,
  what remains, and the proprietary-firmware boundary
- `LICENSE` — GPL-2.0-only for original repo code/scripts/docs; third-party
  blobs are not covered and are not redistributed
- `docs/PSTORE-DIAG.md` — diagnostic vendor_boot that copies pstore to
  `/metadata` before Android init
- `scripts/` — upstream sync/build helpers plus the image packer
  (`pack-fork-images.sh`; host or Termux with `scripts/tools/mkbootimg.py`),
  the read-only device firmware puller (`pull-firmware.py`), the pstore
  diagnostic repacker (`make-pstore-diag-vendor-boot.sh`), the stock-compatible
  DTBO wrapper (`mkdtbo.py`) and the local/public-API research helper
  (`research.py`; see `scripts/tools/README.md` and `docs/RESEARCH-GPU.md`)

## License and vendor firmware

Original source code, scripts and documentation in this repository are
licensed under **GPL-2.0-only** (see [`LICENSE`](LICENSE)); individual files
with another SPDX identifier keep that license (for example
`scripts/tools/mkbootimg.py` is Apache-2.0).  Proprietary vendor firmware
(`wcnmodem.bin`, `gnssmodem.bin`, touch firmware/INIs and vendor `.ko`
modules) is **not** redistributed here; `firmware/manifest.json` stores only
metadata and the extractor builds the firmware overlay from files supplied by
the phone owner.  See
[`docs/OPEN-SOURCE-VENDOR-BLOBS.md`](docs/OPEN-SOURCE-VENDOR-BLOBS.md).

## Board (decided from the stock dump)

`androidboot.hardware=ums9230_hulk` → the target is the **hulk** board variant:

```
model = "Spreadtrum UMS9230 HULK Board";
compatible = "sprd,ums9230-hulk";
```

Unpacked stock images live in `stock/` (`boot/`, `vendor_boot/board.dts`, `bootconfig`);
see `docs/DEVICE-FACTS.md` for the full derivation.
