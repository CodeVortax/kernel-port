# kernel-port — Realme C51 (RMX3830 / Unisoc UMS9230) to Linux 7.1

Working area for porting a newer mainline kernel to the Realme C51.
Source basis: Realme open source drop `RMX3830export_15.F.98` (Linux 5.15.178).

## Layout

| Path | What it is | Remote |
|---|---|---|
| `vendor-kernel-5.15/` | Realme/Unisoc 5.15.178 kernel source (GKI tree, `android13-5.15.123_r00` base) | `origin` = **your fork**, `realme` = upstream Realme |
| `vendor-dt-modules-5.15/` | Realme modules + devicetree/BSP repo (`bsp/`, `vendor/oplus/`) | `origin` = **your fork**, `realme` = upstream Realme |
| `mainline-7.1/` | Linux **7.1.13** (`linux-7.1.y`) — the port target | `origin` = **your fork `CodeVortax/linux`**, `upstream` = `gregkh/linux` |

GitHub repos under the account you selected, **CodeVortax**:

- https://github.com/CodeVortax/android_kernel_realme_ums9230 (fork, default branch `realme/ums9230_v_15.0`)
- https://github.com/CodeVortax/android_kernel_modules_and_devicetree_realme_ums9230 (fork, same branch)
- https://github.com/CodeVortax/linux (fork of `gregkh/linux`, carries `linux-7.1.y`)

Both vendor forks already existed on the account, so they were reused rather than re-created.

## Branch layout

| Repo | Branch | Meaning |
|---|---|---|
| `mainline-7.1` | `linux-7.1.y` | pristine tracking branch of upstream stable |
| `mainline-7.1` | `rmx3830/linux-7.1` | **work happens here** — currently identical to 7.1.13 |
| `vendor-kernel-5.15` | `realme/ums9230_v_15.0` | vendor drop at `b5a613a` |
| `vendor-dt-modules-5.15` | `realme/ums9230_v_15.0` | vendor drop at `090fbf4` |

`realme` and `upstream` remotes have push URLs set to `DISABLE` on purpose — pushes can only
reach your own forks.

## Clones are sparse (on purpose)

The vendor repo is ~3 GB of history and this link is very slow, so the clones are:

```
--depth 1 --single-branch --filter=blob:none --sparse
```

`vendor-kernel-5.15` currently checks out only:

```
arch/arm64  drivers/unisoc_platform  drivers/soc  drivers/clk/sprd
drivers/pinctrl/sprd  drivers/mfd  include  scripts
```

To widen it later (git fetches only the new blobs):

```sh
cd vendor-kernel-5.15
git sparse-checkout add drivers/gpu drivers/mmc drivers/regulator drivers/usb
# or go back to a full working tree (large download):
git sparse-checkout disable
```

`mainline-7.1` is sparse too: `arch/arm64 drivers/soc drivers/clk drivers/pinctrl include scripts`.

## Read next

- `PROGRESS.md` — **living log**: milestone board, what was done, what is WIP, open questions
- `AGENTS.md` — rules for the AI (or human) working here: git model, ground rules, done-criteria
- `docs/DEVICE-FACTS.md` — verified facts about the SoC, board and kernel drop
- `docs/PORTING-PLAN.md` — the actual plan, milestones and realities
- `scripts/` — upstream sync and build helpers

## Board (decided from the stock dump)

`androidboot.hardware=ums9230_hulk` → the target is the **hulk** board variant:

```
model = "Spreadtrum UMS9230 HULK Board";
compatible = "sprd,ums9230-hulk";
```

Unpacked stock images live in `stock/` (`boot/`, `vendor_boot/board.dts`, `bootconfig`);
see `docs/DEVICE-FACTS.md` for the full derivation.
