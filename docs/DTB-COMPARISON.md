# Stock vs mainline C51 DTB comparison (after LK's Hulk overlay)

This is the comparison that matters for boot: LK applies the stock `/dtbo`
Hulk overlay to the base DTB before passing the tree to Linux.  Comparing a
base DTB with the stock *merged* tree under-reports everything the overlay
adds.

## Method (verified)

```sh
# Stock base + stock Hulk overlay
fdtoverlay -i stock/vendor_boot/board.dtb -o /tmp/stock-merged.dtb work/hulk.dtbo
sha256sum /tmp/stock-merged.dtb work/board-hulk.dtb
# 3d214e19eac9fcf6e15f585e4203f43f1fdb4512bd7610fad9e486cf0f34a6f2  both -> identical

# Our fixed base + the same stock overlay
fdtoverlay -i ums9230-hulk.dtb -o /tmp/ours-merged.dtb work/hulk.dtbo
```

Our base DTB is built with `dtc -@` and carries all 63 labels in the overlay's
`__fixups__` table, with a phandle on each target.  Both merges return 0;
without those symbols the first command's overlay step fails with
`FDT_ERR_NOTFOUND`, exactly as LK logs it.

All values below come from `fdtget` on the two merged trees.  "Same" means the
property value is byte-identical.

## `/chosen`

| property | stock merged | ours merged |
|---|---|---|
| `stdout-path` | `serial1:921600n8` | same |
| `bootargs_ext` | `kvm-arm.mode=none` | same (added by the overlay to our real `/chosen`) |
| `bootargs` | `earlycon console=ttyS1,921600n8\n       loop.max_part=7 loglevel=1 kpti=0\n       firmware_class.path=/odm/firmware,/vendor/firmware\n       init=/init root=/dev/ram0 rw printk.devkmsg=on ftrace_dump_on_oops\n       swiotlb=1 dummy_hcd.num=0 rcupdate.rcu_expedited=1 rcu_nocbs=0-7` | `earlycon console=tty0 console=ttyS1,921600n8 ignore_loglevel log_buf_len=4M loop.max_part=7 firmware_class.path=/odm/firmware,/vendor/firmware init=/init root=/dev/ram0 rw printk.devkmsg=on ftrace_dump_on_oops swiotlb=1 dummy_hcd.num=0 rcupdate.rcu_expedited=1 rcu_nocbs=0-7 kpti=0 clk_ignore_unused pd_ignore_unused unisoc_wcn_boot.auto_power=1 unisoc_wcn_boot.sdio_transport=1 unisoc_wcn_boot.sdio_readback=1` |
| child nodes | none | `framebuffer` (`simple-framebuffer`, `status = "disabled"`, 720x1600, stride 2160, `r8g8b8`) |

Both bootargs start with `earlycon`; ours additionally uses the framebuffer
console (`console=tty0`), keeps the full log (`ignore_loglevel`,
`log_buf_len=4M`) instead of `loglevel=1`, and adds the WCN test flags.  The
stock string contains literal newlines and indentation; ours is one line.

## UART1

| item | stock merged | ours merged |
|---|---|---|
| alias `serial1` | `/soc/ap-apb/serial@0x200b0000` | `/soc/serial@200b0000` |
| `compatible` | `sprd,ums9230-uart`, `sprd,sc9836-uart` | same |
| `reg` | `<0 0x200b0000 0 0x100>` (base `0x200b0000`, size `0x100`) | `<0x200b0000 0x1000>` (same base, size `0x1000`) |
| `interrupts` | `<0 3 4>` | same |
| `clock-names` | `enable uart source` | same |
| `clocks` | `<0x23 0xf 0x24 0x2 0x25>` | `<0x58 0xf 0x59 0x2 0x1b>` (different tree layout/phandle numbers) |
| `source-base` | `0x20010028` | absent |
| `status` | `okay` | same |
| `phandle` | `0xe7` | `0xb3` |

The **base address is the same** (`0x200b0000`).  The register window size,
node path, clock phandles, `source-base` and phandle differ; none of these has
been shown to break the mainline SPRD UART driver on hardware.

## `/memory`

| property | stock merged | ours merged |
|---|---|---|
| node | `/memory@80000000` | same path |
| `device_type` | `memory` | same |
| `reg` | `<0 0x80000000 2 0>` = 8 GiB nominal | `<0 0x80000000 0 0xfffff000>` = 4 GiB minus 4 KiB |

The stock DTB is nominal; the live device and the LK control DT use 4 GiB
(`ddr_size = 0xfffff000`).  Our value follows the live `/proc/device-tree`
value.  Whether LK rewrites `/memory` on every stock boot is a bootloader
behavior question (Q7), not a value to guess.

## `/reserved-memory`

Common nodes (same `reg` and same properties except phandle):

| node | `reg` | property difference |
|---|---|---|
| `faceid-mem@ffa70000` | `<0 0xffa70000 0 0x500000>` | phandle only |
| `logobuffer@9e000000` | `<0 0x9caa8000 0 0x13d8000>` | phandle only |
| `protected-mem@80003000` | `<0 0x80003000 0 0x2000>` | phandle only |
| `ramoops@fff80000` | `<0 0xfff80000 0 0x40000>` | stock has a phandle, ours has none |
| `secured@ff870000` | `<0 0xff870000 0 0x200000>` | phandle only |
| `wcn-mem@87000000` | `<0 0x87000000 0 0x800000>` | phandle only |

Ramoops detail: both have `compatible = "ramoops"`, `record-size = <0x8000>`,
`console-size = <0x8000>`, `pmsg-size = <0x8000>` and the same `reg`.  The
missing phandle in ours is because nothing references it; it is not a
functional difference.

Default CMA:

| | stock | ours |
|---|---|---|
| node name | `dmabuf,cma` | `linux,cma` |
| `compatible` | `shared-dma-pool` | same |
| `size` | `<0 0x3000000>` | same |
| `reusable`, `linux,cma-default` | present | same |
| `alloc-ranges` | `<0 0 0 0xffffffff>` | absent |

Stock-only children (22 total; these six are common):

| node | `reg` | `compatible` | note |
|---|---|---|---|
| `audio-mem@94100000` | `<0 0x94100000 0 0x300000>` | none | ours has `audio@94100000` 0x200000 + `audio@94380000` 0x80000; the 0x94300000-0x94380000 gap is not reserved by ours |
| `audiodsp-mem@88f00000` | `<0 0x88f00000 0 0x700000>` | none | ours has `audiodsp@89000000` 0x600000; ours does not reserve 0x88f00000-0x89000000 |
| `cp-mem@89600000` | `<0 0x89600000 0 0x4900000>` | none | exact same range as ours `modem@89600000` |
| `ddrbist-mem@0x80000000` | `<0 0x80000000 0 0x1000>` | none | inside ours `reserved@80000000` 0x2000 |
| `dmabuf,cma` | no `reg` | `shared-dma-pool` | see CMA table |
| `iq-mem@90000000` | `<0 0x90000000 0 0x4000000>` | `sprd,iq-mem` | no equivalent in ours |
| `pdbg-mem@0x80002000` | `<0 0x80002000 0 0x1000>` | none | no equivalent in ours |
| `rebootescrow@0xfff70000` | `<0 0xfff70000 0 0x10000>` (`no-map`) | none | no equivalent in ours |
| `sh-mem@b6000000` | `<0 0xb6000000 0 0x100000>` | none | inside ours `reserved@b0000000` 0x6100000 |
| `sipc-mem@8e000000` | `<0 0x8e000000 0 0x900000>` | none | exact same range as ours `smem@8e000000` |
| `sml-mem@b0000000` | `<0 0xb0000000 0 0x40000>` | none | inside ours `reserved@b0000000` |
| `sp_ddr-mem@88000000` | `<0 0x88000000 0 0x300000>` | none | equals ours `smem@88000000` 0x40000 + `pmsys@88040000` 0x2c0000 |
| `sysdump-uboot@9f000000` | `<0 0x9f000000 0 0x1000000>` | none | no equivalent in ours |
| `sysdumpinfo-mem@80001000` | `<0 0x80001000 0 0x1000>` | none | inside ours `reserved@80000000` 0x2000 |
| `tos-mem@b0040000` | `<0 0xb0040000 0 0x5fc0000>` | none | inside ours `reserved@b0000000` |
| `uboot_log-mem` | `<0 0x9de80000 0 0x80000>` | none | no equivalent in ours |

Ours-only children (18 beyond the six common ones):

| node | `reg` | `compatible` | `no-map` |
|---|---|---|---|
| `nvmem@65014c00` | `<0 0x65014c04 0 0x60>` | `sprd,ums9230-cache-efuse`, `nvmem-rmem` | yes |
| `reserved@80000000` | `<0 0x80000000 0 0x2000>` | none | yes |
| `btwf@87000000` | `<0 0x87000000 0 0x240000>` | none | yes |
| `smem@87240000` | `<0 0x87240000 0 0x240000>` | `shared-dma-pool` | yes |
| `wifi-dma@87500000` | `<0 0x87500000 0 0x100000>` | `restricted-dma-pool` | no |
| `gnss@87600000` | `<0 0x87600000 0 0x1fdc00>` | none | yes |
| `btwf-sync@877fdc00` | `<0 0x877fdc00 0 0x2000>` | none | yes |
| `gnss-sync@877ffc00` | `<0 0x877ffc00 0 0x400>` | none | yes |
| `smem@88000000` | `<0 0x88000000 0 0x40000>` | `shared-dma-pool` | yes |
| `pmsys@88040000` | `<0 0x88040000 0 0x2c0000>` | none | yes |
| `audiodsp@89000000` | `<0 0x89000000 0 0x600000>` | none | yes |
| `modem@89600000` | `<0 0x89600000 0 0x4900000>` | none | yes |
| `smem@8e000000` | `<0 0x8e000000 0 0x900000>` | `shared-dma-pool` | yes |
| `audio@94100000` | `<0 0x94100000 0 0x200000>` | `shared-dma-pool` | yes |
| `audio@94380000` | `<0 0x94380000 0 0x80000>` | none | yes |
| `reserved@b0000000` | `<0 0xb0000000 0 0x6100000>` | none | yes |
| `framebuffer-region@9caa8000` | `<0 0x9caa8000 0 0x13d8000>` | `framebuffer` | yes |
| `linux,cma` | no `reg` | `shared-dma-pool` | no |

The six common nodes are not repeated in this table.  Note the intentional
address overlap: `wcn-mem@87000000` (stock overlay, 8 MiB) contains
`btwf@87000000` (fork, 2.25 MiB); `logobuffer@9e000000` and
`framebuffer-region@9caa8000` have the same range; `reserved@b0000000` covers
the stock SML/TOS/SH ranges.  Linux reserves all of them, so overlap is not a
memory-safety problem, but it means the two trees describe the same carveouts
with different names and splits.

## Conclusions

- The fixed DTB now accepts the complete stock Hulk overlay; all 63 fixup
  labels resolve and all target nodes have phandles (`fdtoverlay` returns 0).
- The stock overlay is isolated from the mainline devices where it would
  change behavior: its WCN node at `/sprd-marlin3` stays `disabled` (the
  overlay sets `enable-gpios` active-low), its touchscreen/charger/NFC nodes go
  to stubs instead of SPI3/I2C2, and its PMIC FGU/PD/Type-C/FCHG, panel, USB,
  PHY, pinctrl and PWM edits go to stubs rather than the live nodes.
- Our real WCN node is separate (`/sprd-marlin3-mainline`) and keeps
  `enable-gpios` active-high; our battery node is `/battery-mainline` so the
  stock overlay cannot replace its charge voltage.
- This is a static, local verification.  It does **not** prove the phone
  boots; Q47 (hardware) remains open.
