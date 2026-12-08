# AGENTS.md — instructions for any AI agent working in `kernel-port`

Read this fully before touching anything. Then read `PROGRESS.md` (state) and
`docs/PORTING-PLAN.md` (plan). Update `PROGRESS.md` before you finish.

## 1. What this project is

Porting Linux **7.1.y** (currently 7.1.13) to the **Realme C51 (RMX3830)**, SoC **Unisoc
UMS9230**, board **`ums9230-hulk`**. Vendor base kernel is Realme's 5.15.178 drop
(`RMX3830export_15.F.98`).

Target userspace is a **Linux/postmarketOS-style** boot, not Android: the vendor modules are
5.15-GKI-ABI and cannot load on 7.1. Say this plainly whenever the user expects camera/modem/WiFi
to "just work" — those need vendor blobs built against the old kernel and will not.

## 2. Layout and what is sacred

```
kernel-port/
├── AGENTS.md            <- you are here
├── PROGRESS.md          <- KEEP UPDATED (log + milestone board + open questions)
├── README.md            <- layout, remotes, branch model
├── docs/DEVICE-FACTS.md <- verified facts ONLY. Do not put guesses here.
├── docs/PORTING-PLAN.md <- milestones M0..M5
├── scripts/             <- sync-upstream.sh, build.sh, diff-vendor-vs-mainline.sh
├── stock/               <- unpacked stock images (boot/, vendor_boot/, board.dts)
├── mainline-7.1/         <- Linux 7.1.13; WORK HAPPENS ON BRANCH rmx3830/linux-7.1
├── vendor-kernel-5.15/  <- Realme 5.15.178, READ-ONLY reference
└── vendor-dt-modules-5.15/ <- Realme modules/DT, READ-ONLY reference
```

**Never** move, rebase, squash or force-push the vendor repos' `realme/ums9230_v_15.0` branch,
and never push to `realme` / `upstream` remotes (their push URLs are set to `DISABLE` on
purpose). Do not rewrite `linux-7.1.y`, it must stay a pristine mirror of upstream stable.

## 3. Git model

| Repo | Branch | Rule |
|---|---|---|
| `mainline-7.1` | `linux-7.1.y` | pristine, never commit |
| `mainline-7.1` | `rmx3830/linux-7.1` | **all port commits go here** |
| `vendor-kernel-5.15` | `realme/ums9230_v_15.0` | untouched snapshot |
| `vendor-dt-modules-5.15` | `realme/ums9230_v_15.0` | untouched snapshot |

- One commit per milestone or per ported driver, kernel-style subject
  (`clk: sprd: add ums9230 clock driver`), body explaining the 5.15→7.1 API changes.
- Sync upstream with `scripts/sync-upstream.sh` (fetch + rebase). Keep history linear.
- Repos are **sparse + blob-filtered** because the vendor repo is ~3 GB of history and the link
  is slow. Widen with `git sparse-checkout add <path>`; a single file can always be read with
  `git show HEAD:path/to/file` without checking anything out.
- Pushing is a publishing action: do it only when the user asked, and only to
  `origin` (CodeVortax fork).

## 4. Ground rules

1. **Verify, don't assume.** Every claim in `docs/DEVICE-FACTS.md` must be checkable. If you
   cannot verify something, put it under "Open questions" in `PROGRESS.md`, not in the facts.
2. **Vendor tree is reference, not target.** Copy code out of `vendor-kernel-5.15` into 7.1 and
   adapt it to current kernel style; never try to make 7.1 compile around vendor files.
3. **No GKI/Android driver assumptions.** `drivers/unisoc_platform/**`, Android `vendor_dlkm`,
   binder-style hooks, `sprd_*` sysfs debug drivers: mostly 5.15-only. Everything needed for
   boot must be built in-tree.
4. **Keep the device recoverable.** Never flash anything, never run `fastboot`/`adb` commands
   that write to the device, never touch partitions, never automate wiping. The user flashes.
   If a step needs a device command, write it in the docs and let the user run it (`!cmd`).
5. **Never handle credentials.** `gh` is already authenticated; do not read tokens, do not run
   `gh auth token`, do not create/delete repos or keys unless explicitly asked.
6. **No builds in Termux.** There is no aarch64 cross toolchain here and a kernel build on the
   phone is not viable. `scripts/build.sh` is for an x86_64 host with AOSP prebuilt clang.
   Compile-only checks that *are* meaningful here: `dtc`/`fdtoverlay` on DTS, `grep`, `file`.
7. **Log, don't dump.** No multi-hundred-line command output in `PROGRESS.md`; a conclusion and
   the command that produced it is enough.

## 5. Useful commands

```sh
# state of everything
git -C mainline-7.1 log --oneline -1; git -C mainline-7.1 branch --show-current
git -C vendor-kernel-5.15 log --oneline -1
ls kernel-port/mainline-7.1/drivers/clk/sprd/

# what vendor has that mainline does not
scripts/diff-vendor-vs-mainline.sh

# read one vendor file without checking the tree out
git -C vendor-kernel-5.15 show HEAD:drivers/clk/sprd/ums9230-clk.c | head -50

# decompile/merge DT
dtc -I dtb -O dts stock/vendor_boot/board.dtb -o /tmp/board.dts
fdtoverlay -i base.dtb -o merged.dtb overlay.dtbo

# stock images (already unpacked in stock/)
unpack_bootimg --boot_img /storage/emulated/0/Compressed/stock/boot.img --out stock/boot
```

## 6. Device-side info the user can gather (ask, don't invent)

From the phone (user runs these, or `adb shell` when already connected):

```sh
getprop ro.product.model ro.board.platform ro.boot.hardware
getprop ro.boot.bootdevice           # storage: mmc vs ufs
ls /proc/device-tree/model; cat /proc/device-tree/sprd,sc-id
dmesg | grep -iE "sprd|lcd|panel|sdhci|ufs" | head -40
cat /sys/class/thermal/thermal_zone*/type
```

Purpose: close **Q1** (panel), **Q3** (storage), **Q4** (RAM size) in `PROGRESS.md`.

## 7. Definition of done for a session

- `PROGRESS.md` has a new dated entry at the top: what changed, what is WIP, what is next.
- Milestone board rows updated (`DONE`/`WIP`/`BLOCKED`/`TODO`).
- Any new verified fact moved into `docs/DEVICE-FACTS.md`.
- Any surprise/blocker recorded under "Open questions", with the exact error text.
- Project repo committed (`git -C kernel-port add -A && git -C kernel-port commit`) if docs or
  scripts changed. Kernel work is committed inside `mainline-7.1` on `rmx3830/linux-7.1`.
