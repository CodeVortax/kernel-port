# Porting plan — Realme C51 (RMX3830 / UMS9230) → Linux 7.1

Target: `mainline-7.1` @ `rmx3830/linux-7.1` (7.1.13 today). Base: vendor 5.15.178.
Facts behind every claim here are in `DEVICE-FACTS.md`.

## 0. The honest summary first

This is not a "update the upstream remote" job. Mainline has **no UMS9230/qogirl6 support at
all** — no clock driver, no pinctrl driver, no DTS, no display, no modem/WCN. A 7.1 kernel for
this phone means bringing up a new SoC platform in mainline. Realistically that is a
many-month project, and it is split into two very different halves:

- **Bring-up half** (kernel boots, console, pinmux, clocks, PMIC, storage, display). This is
  the part worth doing, and it is achievable incrementally.
- **Product half** (camera, modem/telephony, WCN, sensors, audio DSP, GPU). These blocks are
  driven by Unisoc blob services on the vendor kernel; upstream has nothing equivalent. Expect
  these to be *missing* for a long time.

What already works in our favour: the whole **SC2730 PMIC family** (mfd, rtc, regulator, adc,
nvmem) is upstream, and mainline already supports the previous-generation Unisoc SoCs
(`ums512`, `ums9620`, `sc9863a`), which are the reference implementations to copy from.

## 1. What is already done (this session)

- `~/kernel-port` created, three sparse clones in place (vendor kernel, vendor DT/modules,
  mainline 7.1.13).
- Forks on CodeVortax confirmed/created; remotes wired so upstream sources are fetch-only.
- `rmx3830/linux-7.1` branch created on top of `linux-7.1.y` (7.1.13).
- Upstream sync helper (`scripts/sync-upstream.sh`) and build helper (`scripts/build.sh`).

## 2. Milestones

### M0 — Identify the exact board variant (device-side, ~10 min)

The vendor tree has no "RMX3830" string; the phone ships as a generic Unisoc board. Pull
`boot.img` and `vendor_boot.img` off the device (or use the stock OTA), then:

```sh
# which dtb/dtbo the stock boot actually uses
unpack_bootimg --boot_img boot.img --out boot_out
unpack_bootimg --boot_img vendor_boot.img --out vb_out
ls vb_out/dtb_out 2>/dev/null || dtc -I dtb -O dts vb_out/dtb -o board.dts
grep -E "model|compatible|ums9230" board.dts | head
```

Record the answer in `DEVICE-FACTS.md`. It decides which overlay (`hulk`, `hulkBC`, `latte`,
`dhaka`, ...) our DTS is derived from, i.e. panel, touch controller, charger and GPIO layout.

**Exit:** the board overlay name and panel/touch part numbers are written down.

### M1 — A 7.1 kernel that *builds* for arm64 (laptop, 1 evening)

Nothing device-specific yet. Prove the toolchain and config path before touching SoC code.

```sh
scripts/sync-upstream.sh          # pull latest 7.1.y into the branch
scripts/build.sh defconfig        # arch/arm64/configs/defconfig builds clean
```

**Exit:** `out/arch/arm64/boot/Image` builds from a clean tree with the vendor toolchain.

### M2 — Platform skeleton in 7.1 (the real first step)

Add, copying structure from `ums512`/`ums9620` (closest upstream relatives):

1. `arch/arm64/boot/dts/sprd/ums9230.dtsi` — port from
   `vendor-kernel-5.15/arch/arm64/boot/dts/sprd/ums9230/ums9230.dtsi` (1444 lines), reducing it
   to mainline-bindable nodes only: GIC, arch timers, PSCI, UART, memory.
2. `sprd,ums9230` machine compatible in `Documentation/devicetree/bindings/arm/sprd/sprd.yaml`
   (+ any new SoC-specific binding YAMLs).
3. `drivers/soc/sprd/ums9230.c` or a compatible entry for chip ID / power domains.
4. Minimal board DTS (`ums9230-<board>.dts`) with `/memory`, `/chosen`, `stdout-path`.

Port the **clock** driver next, because nothing else probes without it:
`vendor drivers/clk/sprd/ums9230-clk.c` (2435 lines) + `sprd,ums9230-clk.h` →
`drivers/clk/sprd/ums9230-clk.c`. Expect API drift from 5.15 to 7.1 (`clk_hw_*`,
`devm_clk_hw_register_*`, `of_clk_hw_onecell_get` naming, `clk_parent_data`).

Then **pinctrl**: `pinctrl-sprd-qogirl6.c` (976 lines) → `drivers/pinctrl/sprd/`, plus its
bindings; the vendor one is close to `pinctrl-sprd-sc9860.c` in shape.

**Exit:** kernel reaches `init/main.c` far enough to print a console banner from a real
board DTS under QEMU (`-M virt` won't do it; a UMS9230 model does not exist, so this is
compile+DTS-validation only, see M3 for hardware proof).

### M3 — First hardware boot (blind, iterating)

1. Build with the vendor fragment as a *starting point*: start from
   `vendor-kernel-5.15/arch/arm64/configs/defconfig` + `sprd_gki_qogirn6l.fragment`, strip the
   GKI/Android-only options, and build everything needed for early boot **in-tree** (no `.ko`,
   because the vendor modules are 5.15-ABI only).
2. Pack the image like the stock one (see `boot_info.txt`: `boot` = v4 header, `Image` +
   `Image.gz`; `vendor_boot` = v4, dtb at `0x1f00000`, vendor ramdisk ≈ 36 MB). Keep the stock
   vendor ramdisk for the first attempts so first-stage init and fstab still work.
3. Debug channel before display exists: no UART pads on this board, so use
   `earlycon` on the SP9832-style UART if a pad can be found, otherwise `pstore`/`ramoops` +
   reboot-to-read, plus `console=tty0` once simplefb/DRM is alive. Expect several dozen
   boot-loop cycles; always keep a known-good stock `boot.img` to restore.

**Exit:** kernel latest-stage prints through a framebuffer console, or pstore dumps.

### M4 — Peripheral bring-up, in dependency order

`clk` → `pinctrl` → `pmic (sc2730 spmi)` → `regulators` → `mmc/sdhci-sprd` → `ufs`(if used) →
`usb dwc3` → `thermal` → `display (sprd DRM)` → `touch` → `wifi (wcn)`.

Each item is a separate small port from `vendor-kernel-5.15` with upstream style. Track them as
separate commits on `rmx3830/linux-7.1` so the branch stays bisectable.

### M5 — What will NOT happen soon

- Vendor `.ko` set (camera, WCN blobs, NPU, audio DSP) — 5.15 ABI, unusable.
- Modem/telephony — Unisoc modem firmware interface is not upstream.
- GPU — vendor Midgard blob is built for the vendor kernel only.
- Android boot integration (GKI KMI, `vendor_dlkm`) — incompatible by design; a 7.1 build is a
  **postmarketOS/Linux-style** target first, Android second.

Be explicit about this before spending months: a 7.1 kernel on this phone will be a "boots,
charges, shows a console, maybe display+touch" device for a long time.

## 3. Branch and commit discipline

```
linux-7.1.y            pristine upstream stable (never commit)
rmx3830/linux-7.1      our work, one commit per milestone/feature
```

Rebase onto upstream with `scripts/sync-upstream.sh` (squash-free, keeps history linear).
Keep vendor sources untouched on their `realme/ums9230_v_15.0` branch — they are the reference.

## 4. Immediate next actions

1. Do M0 on the phone and record the board variant.
2. Run M1 on a Linux laptop with Android's prebuilt clang (`AOSP clang-r5xx`), confirm Image builds.
3. Then start M2 with the clock driver — it is the single highest-value file to port, and
   `ums512-clk.c` in mainline is a close template.
