# GPU / Mali-G57 research notes

Date: **2026-12-17**
Scope: research only. No GPU DT/config changes were applied and no hardware
test was run. The C51 first-boot fallback remains unchanged.

## Short answer

The active pinned fork (`ums9230-mainline/linux` @ `4a5b97b8`) already contains:

- a disabled `gpu@23100000` node in
  `fork-base-src/arch/arm64/boot/dts/sprd/ums9230.dtsi:756-771`, using
  `compatible = "sprd,ums9230-mali", "arm,mali-valhall-jm"`;
- the `sprd,ums9230-mali` binding entry in
  `fork-base-src/Documentation/devicetree/bindings/gpu/arm,mali-bifrost.yaml:48`;
- Panfrost OF matches for `arm,mali-valhall-jm` and `sprd,ums9230-mali` in
  `fork-base-src/drivers/gpu/drm/panfrost/panfrost_drv.c:1170,1178`;
- UMS9230 GPU_TOP power-domain data and the `sprd,ums9230-gpu-clk`
  reset/clock driver already wired in the fork.

What is still missing on our side is the C51 overlay enablement:

1. the Hulk board DTS does not enable `&gpu`;
2. `overlay/arch/arm64/configs/ums9230-hulk.fragment` does not set
   `CONFIG_DRM_PANFROST=y` or `CONFIG_SPRD_PM_DOMAINS=y`;
3. the stock C51/T612 OPP table is not represented as a mainline
   `operating-points-v2` table yet;
4. the runtime `GPU_ID` has not been read on the phone (Q33).

This is a much smaller gap than the earlier "no mainline GPU driver" note
suggested, but it is still hardware-unverified.

## Verified local evidence

### Active pinned fork

`fork-base-src/arch/arm64/boot/dts/sprd/ums9230.dtsi`:

```dts
gpu: gpu@23100000 {
	compatible = "sprd,ums9230-mali", "arm,mali-valhall-jm";
	reg = <0x23100000 0x100000>;
	interrupts = <GIC_SPI 60 IRQ_TYPE_LEVEL_HIGH>,
		     <GIC_SPI 60 IRQ_TYPE_LEVEL_HIGH>,
		     <GIC_SPI 60 IRQ_TYPE_LEVEL_HIGH>;
	interrupt-names = "job", "mmu", "gpu";
	clocks = <&gpu_clk CLK_GPU_CORE_EB>,
		 <&gpu_clk CLK_GPU_MEM_EB>,
		 <&gpu_clk CLK_GPU_SYS_EB>;
	clock-names = "gpu", "mem", "bus";
	power-domains = <&pmu UMS9230_POWER_DOMAIN_GPU_TOP>;
	resets = <&gpu_clk RESET_GPU_APB_SYS_SOFT_RST_REQ_CORE>;

	status = "disabled";
};
```

Supporting pieces in the same tree:

- `gpu_clk` is defined at `ums9230.dtsi:746-754` with
  `power-domains = <&pmu UMS9230_POWER_DOMAIN_GPU_TOP>` and
  `#reset-cells = <1>`.
- `pmu: power-controller` is at `ums9230.dtsi:1160-1187` with
  `compatible = "sprd,ums9230-power-controller"` and a GPU_TOP child.
- `fork-base-src/drivers/pmdomain/sprd/ums9230-pm-domains.h` describes
  GPU_TOP as `"gpu_top"`, caps `SPRD_PD_SHUTDOWN`, offset `0x02c4`.
- `fork-base-src/drivers/pmdomain/sprd/Kconfig` has `config SPRD_PM_DOMAINS`
  (bool, `if ARCH_SPRD || COMPILE_TEST`). It is not in the fork arm64
  `defconfig`, so an overlay that uses `&pmu` must enable it explicitly.
- The fork arm64 `defconfig` has `CONFIG_DRM_PANFROST=m`, not `=y`. Because the
  CI builds `Image` and `dtbs` only (no modules), `=m` does not put Panfrost in
  the boot image; the C51 fragment needs `CONFIG_DRM_PANFROST=y`.

### C51 stock DT (`stock/vendor_boot/board.dts:1047-1074`)

The live Hulk GPU node is the vendor Natt node, not the upstream node:

```dts
gpu: gpu@23100000 {
	compatible = "sprd,mali-natt";
	reg = <0x00 0x23100000 0x00 0x100000>;
	gpu-supply = <0x4a>;
	system-coherency = <0x1f>;
	topdvfs-controller = <0x4b>;
	sprd,gpu-apb-syscon = <0x4c>;
	sprd,gpu-dvfs-apb-syscon = <0x4d>;
	...
	interrupts = <0x00 0x3c 0x04 0x00 0x3c 0x04 0x00 0x3c 0x04>;
	interrupt-names = "JOB", "MMU", "GPU";
	nvmem-cells = <0x4f>;
	nvmem-cell-names = "gpu_bin";
	operating-points = <0x5dc00 0xaae60 0x7d000 0xb71b0 0x96000 0xb71b0 0xbb800 0xc3500 0xcf850 0xc3500>;
	...
};
```

Decoded OPP pairs (kHz/uV): `384000 700000`, `512000 750000`,
`614400 750000`, `768000 800000`, `850000 800000`.  The vendor Kbase driver
maps `GPU_ID_PRODUCT_TNAX` to the string `Mali-G57`, but that is a driver
table, not a read of the C51's `GPU_ID` register (Q33).

The Hulk DTS header also notes that the fork describes T606 and that T612
(`UMS9230H`) GPU/CPU OPP and rail data is not represented yet.  Do not silently
copy the Reeder T606 OPP/version data to the C51.

## Public upstream / same-SoC references

- `ums9230-mainline/linux`, branch `ums9230`:
  https://codeberg.org/ums9230-mainline/linux
- Binding addition commit `3c5123b3d38745495414621f9a60ad5d24933a42`:
  https://codeberg.org/ums9230-mainline/linux/commit/3c5123b3d38745495414621f9a60ad5d24933a42
- The Codeberg fork's `ums9230.dtsi` has the same GPU node and its Reeder
  S19 Max Pro S board enables it with:

  ```dts
  &gpu {
  	mali-supply = <&vddgpu>;
  	status = "okay";
  };
  ```

- FOSDEM 2026 talk, *Running Mainline Linux on the Jolla C2* (Jolla C2 is
  UMS9230/T606): 
  https://fosdem.org/2026/events/attachments/9KYVGM-jolla-c2/slides/267073/c2_egt5x46.pdf
- Mesa Panfrost hardware table lists G57/G68 under Valhall (v9), with OpenGL ES
  3.1 support: https://docs.mesa3d.org/drivers/panfrost.html

## Differences to resolve before enabling C51 GPU

| Item | Stock C51 / vendor | Mainline fork / Panfrost |
|---|---|---|
| compatible | `sprd,mali-natt` | `sprd,ums9230-mali`, `arm,mali-valhall-jm` |
| supply | `gpu-supply` | `mali-supply` (driver supply name `mali`) |
| IRQ names | `JOB`, `MMU`, `GPU` | lowercase `job`, `mmu`, `gpu` |
| clocks/reset | vendor DVFS syscons | `gpu_clk` core/mem/sys EB gates + core reset |
| power | vendor top/core state | `pmu` GPU_TOP power domain |
| DVFS | vendor `operating-points` + `sprd,dvfs-*` | generic `operating-points-v2` if wanted |
| coherency | `system-coherency = <31>` | not a documented mainline GPU property |
| speed bin | `gpu_bin` eFuse bits `0x1b`/bits 3..5 | Panfrost binding and `panfrost_devfreq.c` support `nvmem-cells`/`speed-bin`; whether the fork efuse provider exposes the right cell still needs checking |

`mali-supply` is the Panfrost supply name (`default_supplies[] = { "mali", NULL }`
in `panfrost_drv.c:1071`), so the board node should use `mali-supply = <&vddgpu>`,
not copy the vendor `gpu-supply` property.

## Suggested bring-up sequence (not applied)

1. On a dedicated test branch, add to the C51 fragment:

   ```config
   CONFIG_SPRD_PM_DOMAINS=y
   CONFIG_DRM_PANFROST=y
   ```

2. Add to the Hulk board DTS:

   ```dts
   &gpu {
   	mali-supply = <&vddgpu>;
   	status = "okay";
   };
   ```

3. Keep GPU disabled in the first-boot fallback image. Build a separate test
   image, boot it, and inspect dmesg for `panfrost`, `gpu`, and `GPU_ID`
   (closes or updates Q33).
4. Only then evaluate a mainline `gpu-opp-table` using the stock 384–850 MHz
   points and check whether the `vddgpu` regulator supports the requested
   voltages. Do not add `system-coherency`, `sprd,dvfs-*`, or `gpu-bin` to the
   mainline node until a driver actually consumes them.

## Reproduce this research

```sh
./scripts/research.py gpu
./scripts/research.py local 'gpu@23100000' --tree fork-base-src --tree stock
./scripts/research.py local 'sprd,ums9230-mali' --tree fork-base-src
./scripts/research.py fetch \
  'https://codeberg.org/api/v1/repos/ums9230-mainline/linux/raw/arch/arm64/boot/dts/sprd/ums9230-reeder-s19mps.dts?ref=ums9230' \
  --grep '&gpu'
```

`scripts/research.py` is the general local/web/code research helper added in
this session; see `scripts/tools/README.md`.
