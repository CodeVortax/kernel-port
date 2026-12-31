# agy.md — Research & Reverse-Engineering Notes for OpenCode (RMX3830 / UMS9230 Hulk)

Date: **2027-01-01**
Purpose: Consolidated verified facts, register maps, cross-device references, and implementation notes for **Marlin3 Lite (UMW2652 / SC2355) WCN, Wi-Fi, and Bluetooth** on Linux **7.1.y** (C51 / UMS9230 Hulk).

---

## 1. Where OpenCode Left Off

- **Active branch (GitHub default since 2027-01-01):** `rmx3830/open-wcn` on
  `CodeVortax/kernel-port`.
- **Task in progress:** open SC2355 SDIO WLAN combo over `unisoc_wcn_core`,
  stage 3 of `docs/OPEN-SOURCE-VENDOR-BLOBS.md`.
- **Committed/pushed state:** WCN boot + core + mailbox R2/SIPC/modem
  compile-wiring was CI-green in run `51955856907` (at `ca42fa3`); the WLAN
  combo import is committed on top but **not yet CI-compiled or
  hardware-probed**.
- **WLAN tree:** `overlay/drivers/net/wireless/unisoc/wlan_combo/` — 76 files
  (30 C sources, 44 headers), composite `sprd_wlan_combo.o` (29 objects plus
  `wcn_wlan_compat.c`); `Kconfig`/`Makefile` wired by patch `0010`,
  fragment enables `CONFIG_UNISOC_WLAN_COMBO=y`, CI checks objects/QEMU
  registration, Hulk DTS adds `sprd,sc2355-sdio-wifi`.
- **WCN bridge changes:** `unisoc_wcn_core_{is_attached,is_enabled,
  attach_generation}()` exported; attach generation increments per session;
  `unisoc_wcn_boot` populates/depopulates WLAN child and reprobes it after
  core attach.
- **Static verification:** arity audit 2918 calls / zero known mismatches;
  callback type audit 205 assignments / zero mismatches / 20 parser-unknowns
  manually reviewed; patch `0010` dry-run `PATCH0010_OK`; `git diff --check`
  clean; no firmware blobs or INIs added.  No Termux kernel compile.
- **Open blockers:** first CI compile of WLAN WIP; tester 7.1 dmesg/pstore/UART
  (Q56); WCN SDIO IDs/card scan/function-0/upload/core attach on hardware
  (Q35/Q41/Q42/Q45); user-supplied firmware/INI; BT/FM/GNSS/modem/camera/GPU
  runtime stacks remain unimplemented or unverified.

---

## 2. Verified Marlin3 Lite (UMW2652) Register & Memory Map

Source (read-only via `git -C vendor-kernel-5.15 show HEAD:...`):
- `arch/arm64/boot/dts/sprd/wcn/interface/wcn-sdio-register.dtsi`
- `arch/arm64/boot/dts/sprd/wcn/chip/wcn-marlin3lite-umw2652-register.dtsi`

| Domain | Block | Base | Size | Notes |
|---|---|---:|---:|---|
| SDIO | `sdio-reg` | `0x40140000` | `0x10000` | SDIO interface register block |
| BSP | `aon-ahb` | `0x40880000` | `0x54` | |
| BSP | `aon-apb` | `0x4083C000` | `0x354` | |
| BSP | `aon-clk` | `0x40844200` | `0x144` | |
| BSP | `pre-div-clk` | `0x40844000` | `0x48` | |
| BSP | `btwf-ahb` | `0x40130000` | `0x400` | |
| BSP | `btwf-apb` | `0x40088000` | `0x28C` | |
| BSP | `btwf-ram` | `0x00100000` | `0xE7400` | sysaddr/offset `0x40400000` |
| WIFI | `wifi-aon-reg` | `0x400F0000` | `0x120` | |
| WIFI | `wifi-rtn_pd_mac` | `0x400F1000` | `0xD100` | |
| WIFI | `wifi-ram` | `0x40300000` | `0x4A800` | |
| WIFI | `wifi-glb-reg` | `0x400A0000` | `0x58` | |
| WIFI | `wifi-phy-top-reg` | `0x400B0000` | `0x388` | |
| WIFI | `wifi-phy-tx11a-reg` | `0x400B1000` | `0x154` | |
| WIFI | `wifi-phy-rx11a-reg` | `0x400B2000` | `0xA8C` | |
| WIFI | `wifi-phy-11b-reg` | `0x400B3000` | `0xB0` | |
| WIFI | `wifi-rfif-reg` | `0x400B4000` | `0xA70` | |
| WIFI | `wifi-dfe-reg` | `0x400B7000` | `0x618` | |
| FM | `fm-reg` | `0x40098000` | `0xABC` | |
| BT | `bt-acc` | `0x40240000` | `0x8F4` | |
| BT | `bt-jal` | `0x40246000` | `0x738` | |
| BT | `bt-hab` | `0x40248000` | `0xA0` | |
| BT | `bt-lejal` | `0x4024A000` | `0x21C` | |
| BT | `bt-modem` | `0x4024F000` | `0x310` | |
| BT | `bt-cmd-buf` | `0x40200000` | `0x200` | |
| BT | `bt-event-buf` | `0x40204000` | `0x200` | |
| BT | `bt-lmp-tx-buf` | `0x40208000` | `0x12A4` | |
| BT | `bt-lmp-rx-buf` | `0x40200C00` | `0xB744` | |
| BT | `bt-acl-tx-buf` | `0x40210000` | `0x3000` | |
| BT | `bt-acl-rx-buf` | `0x40214000` | `0x3000` | |
| BT | `bt-sco-tx-buf` | `0x40218000` | `0x2D0` | |
| BT | `bt-sco-rx-buf` | `0x4021C000` | `0x5C0` | |
| BT | `bt-bb-tx-buf` | `0x40241000` | `0x400` | |
| BT | `bt-bb-rx-buf` | `0x40242000` | `0x400` | |
| GNSS | `gnss-iram` | `0x40A50000` | `0x2B000` | |
| GNSS | `gnss-dram` | `0x40A80000` | `0x30000` | |
| GNSS | `gnss-te-mem` | `0x40E40000` | `0x30000` | |

---

## 3. Public Cross-Device References (Wi-Fi / BT / WCN on 6.x–7.x)

- **`sprd-linux-devs/linux` (`e5-7.2` / `e5-6.18`)** — closest reference to Linux 7.1.13.
  - Matches `unisoc,marlin3lite_sdio`.
  - Runs `wcn_bsp` + `sprd_wlan_combo` (`cfg80211`, `wlan0`/`p2p-dev-wlan0`) + `sprdbt_tty`.
  - `sc2355/sdio.c` differs from C51 vendor copy by only **+9/-2 lines** (same OPPO UMS9230 source family).
  - WCN core (`wcn_boot.c`, `sdiohal_main.c`) is a **different vendor snapshot** — do not drop-in replace.
- **`dikeckaan/mu300-linux`** — PCIe (ZTE F50 / UMS9620), not SDIO, but credits realme C51/C53 Android T sources and documents 6.x/7.x fixes (ring-buffer floods, alignment panics).
- **`sudtanj/uwe5622-mainline`** & **`Reinerost/UWE5622-OpenWrt-Driver`** — community trees keeping `unisocwcn` / `unisocwifi` / `tty-sdio` building on modern kernels (e.g. 6.18 `cfg80211` locking).

---

## 4. Critical Traps & Firmware Facts

- **`FLAG_WCN_USER` / `CONFIG_UNISOC_WCN_BSP_USER_VARIANT=y` is mandatory.** Without it, a failed loopcheck ping dumps chip memory and marks the SDIO card dead until reboot.
- **C51 firmware blobs (user-supplied, never committed):**
  - `/odm/firmware/wcnmodem.bin`
  - `/odm/firmware/wifi_board_config_hulk.ini`
  - `/odm/firmware/bt_configure_rf_hulk.ini`
  - `/odm/firmware/gnssmodem.bin` (one-shot `request_firmware` trap: must be available early or retry skips firmware loader).
- **Never reuse another device's firmware or INIs.**
- **Bluetooth (`sprdbt_tty` / `CONFIG_BT_HCIUART_SPRD`):** exposes `/dev/ttyBT0` over WCN SDIO channels; userspace (`btattach` or custom helper) pushes proprietary PSKey/RF calibration (e.g. `0xFCA0`, `0xFCA2`) before BlueZ attaches `hci0` via `N_HCI`.

---

## 5. Verified SDIOHAL & WCN Bus Constants (`vendor-kernel-5.15`)

Source:
- `drivers/unisoc_platform/sprdwcn/sdio/sdiohal.h`
- `include/misc/wcn_bus.h`
- `drivers/unisoc_platform/sprdwcn/sleep/sdio_int.c`

| Constant | Value | Notes |
|---|---:|---|
| `SDIO_CHN_TX_NUM` | `12` | Matches `UNISOC_WCN_SDIO_TX_CHANNELS` in `unisoc_wcn_core.h` |
| `SDIO_CHN_RX_NUM` | `14` | Matches `UNISOC_WCN_SDIO_RX_CHANNELS` in `unisoc_wcn_core.h` |
| `SDIO_CHANNEL_NUM` | `26` | Total SDIO channels (`12 + 14`) |
| `MAX_CHAIN_NODE_NUM` | `100` | Max mbufs per chain |
| `SDIOHAL_BLK_SIZE` | `840` | Matches `UNISOC_WCN_SDIO_BLOCK_SIZE` |
| `MAX_MBUF_SIZE` | `2048` (`2 << 10`) | Max mbuf buffer size |
| `MAX_PAC_SIZE` | `1680` (`840 * 2`) | Max packet size (CP align size) |
| `SDIO_PUB_HEADER_SIZE` | `4` | 32-bit `struct bus_puh_t` |
| `SDIO_TX_TASK_PRIO` / `SDIO_RX_TASK_PRIO` | `94` / `95` | RT thread priorities in vendor driver |

### `enum wcn_sub_sys` (`include/misc/wcn_bus.h`)
`MARLIN_BLUETOOTH = 0`, `MARLIN_FM`, `MARLIN_WIFI`, `MARLIN_WIFI_FLUSH`, `MARLIN_SDIO_TX`, `MARLIN_SDIO_RX`, `MARLIN_MDBG`, `MARLIN_GNSS`, `WCN_AUTO`, `MARLIN_ALL`.

### `sdio_int.c` public-interrupt interface
Uses `REG_PUB_INT_EN0` (`0x1c0`), `REG_PUB_INT_CLR0` (`0x1d0`), `REG_PUB_INT_STS0` (`0x1f0`), and `sdio_pub_int_regcb(enum PUB_INT_BIT bit, PUB_INT_ISR isr_handler)`. All three offsets match `unisoc_wcn_core.h`.

---

## 6. Deep Dive: `sdio_int.h` Bitfields & `wcn_bus.c` / `sdiohal_main.c`

Source (`vendor-kernel-5.15`):
- `drivers/unisoc_platform/sprdwcn/sleep/sdio_int.h`
- `drivers/unisoc_platform/sprdwcn/wcn_bus.c`
- `drivers/unisoc_platform/sprdwcn/sdio/sdiohal_main.c`

### `enum AP_INT_CP_BIT` (AP → CP interrupt register `AP_INT_CP0`)
| Bit | Name | Purpose |
|---:|---|---|
| 0 | `ALLOW_CP_SLP` | Allow CP2 to enter sleep |
| 1 | `WIFI_BIN_DOWNLOAD` | Notify CP2 Wi-Fi firmware download |
| 2 | `BT_BIN_DOWNLOAD` | Notify CP2 BT firmware download |
| 3 | `SAVE_CP_MEM` | Request CP2 memory save |
| 4 | `TEST_DEL_THREAD` | Test/debug thread teardown |
| 5–7 | `rsvd` | Reserved |

### `enum PUB_INT_BIT` (CP → AP interrupt registers `PUB_INT_{EN0,CLR0,STS0}`)
| Bit | Name |
|---:|---|
| 0 | `MEM_SAVE_BIN` |
| 1 | `WAKEUP_ACK` |
| 2 | `REQ_SLP` |
| 3 | `WIFI_OPEN` |
| 4 | `BT_OPEN` |
| 5 | `WIFI_CLOSE` |
| 6 | `BT_CLOSE` |
| 7 | `GNSS_CALI_DONE` |

### `sdiohal_main.c` & `wcn_bus.c` notes
- `CP_GPIO1_REG` is `0x40840014`.
- Function 0 is used for AON/FBR/CCCR control; Function 1 is used for data/packet transport (`sdio_set_block_size(func[FUNC_1], SDIOHAL_BLK_SIZE)` where `SDIOHAL_BLK_SIZE = 840`).
- `sdiohal_register_scan_notify()` notifies the bus layer when SDIO card scan finishes.
- In `wcn_bus.c`, `g_chn_info[CHN_MAX_NUM]` (32) holds per-channel `mchn_ops_t *`, `callback_lock`, and `buffer_pool_t` (`size`, `free`, `payload`, `head`, `mem`, `spinlock_t lock`).
- During WCN assert / card dump, `wcn_push_list_condition_check()` only allows single-mbuf (`num == 1`) packets matching the whitelist (`"at+sleep_switch"`), skipping `SDIOHAL_PUB_HEAD_RSV` bytes on SDIO.
- `sprd_wlan_power_status_sync(int option, int value)` is exported (`EXPORT_SYMBOL_GPL`) to track WLAN power status across WCN/WLAN (`wlan_status` defaults to `1`).

---

## 7. Deep Dive: `sc2355_glb.h` & SDIO Packet Framing (`sdiohal_tx.c` / `sdiohal_rx.c`)

Source (`vendor-kernel-5.15`):
- `drivers/unisoc_platform/sprdwcn/include/sc2355_glb.h`
- `drivers/unisoc_platform/sprdwcn/sdio/sdiohal_common.c`
- `drivers/unisoc_platform/sprdwcn/sdio/sdiohal_tx.c`
- `drivers/unisoc_platform/sprdwcn/sdio/sdiohal_rx.c`

### Key `sc2355_glb.h` registers & constants
| Symbol | Value | Notes |
|---|---:|---|
| `M3_CP_RESET_REG` | `0x40088288` | BTWF CP reset |
| `M3_FIRMWARE_MAX_SIZE` | `0xF0C00` | Max BTWF firmware size |
| `M3_CHIPID_REG` | `0x4083C208` | Chip ID (`0x23550000`..`0x23550003` for AA..AD) |
| `M3_GNSS_CP_START_ADDR` | `0x40A20000` | GNSS CP start |
| `M3_GNSS_CP_RESET_REG` | `0x40BC8280` | GNSS CP reset |
| `M3_GNSS_FIRMWARE_MAX_SIZE` | `0x58000` | Max GNSS firmware size |
| `M3_ARM_DAP_BASE_ADDR` | `0x4085C000` | ARM DAP (`+0x00`, `+0x04`, `+0x0C`) |
| `M3_BTWF_STATUS_REG` | `0x4085C0FC` | BTWF status |
| `M3_SYNC_ADDR` | `0x405F0BB0` | Sync address |
| `M3_REG_CP_SLP_CTL` | `0x1A2` | F0 sleep control |
| `M3_REG_BTWF_SLP_STS` | `0x148` | Bits 4–7 == 0 → deep sleep (`0x30` = FM deep + XTL on) |
| `M3_WCN_BOUND_XO_MODE` | `BIT(15)` | 0 = buffer mode, 1 = XO/TSX mode |

### On-wire packet framing (`struct bus_puh_t`, 4 bytes)
- **Channel mapping (`sdiohal_hwtype_to_channel`):**
  - TX (`inout == 1`): `channel = subtype` (0..11)
  - RX (`inout == 0`): `channel = subtype + SDIO_CHN_TX_NUM` (`subtype + 12`, 12..25)
- **End-of-frame:** `puh->eof != 0` terminates parsing a batch.
- **Invalid/pad packet:** `puh->type == 0xF` is skipped.
- **Checksum length:** when `puh->check_sum` is set, the wire payload includes **+2 bytes** (`puh->len += 2`).
- **TX packing:** packets are packed back-to-back as `sizeof(struct bus_puh_t) + SDIOHAL_ALIGN_4BYTE(mbuf->len)`, followed by an EOF marker (`sdiohal_tx_set_eof()`) when flushing or when the next packet would exceed the send buffer.

---

## 8. Critical Differences: Marlin3 Lite (`UMW2652`) vs Regular Marlin3 (`SC2355`)

Source: `vendor-kernel-5.15`:
- `drivers/unisoc_platform/sprdwcn/include/umw2652_glb.h` (**C51 uses this**)
- `drivers/unisoc_platform/sprdwcn/include/sc2355_glb.h` (reference only — **do not mix addresses**)

| Register / Constant | **UMW2652 (Marlin3 Lite / C51)** | SC2355 (Marlin3) |
|---|---:|---:|
| Chip IDs (`AA..AD`) | `0x2355B000`–`0x2355B003` | `0x23550000`–`0x23550003` |
| `FIRMWARE_MAX_SIZE` | `0xE7400` | `0xF0C00` |
| `SYNC_ADDR` | `0x405E73B0` | `0x405F0BB0` |
| `GNSS_CP_START_ADDR` | `0x40A50000` | `0x40A20000` |
| `GNSS_FIRMWARE_MAX_SIZE` | `0x2B000` | `0x58000` |
| `ARM_DAP_BASE_ADDR` | `0x40060000` | `0x4085C000` |
| `BTWF_STATUS_REG` | `0x400600FC` | `0x4085C0FC` |
| `WIFI_AON_MAC_SIZE` | `0x120` | `0x108` |
| `WIFI_RAM_SIZE` | `0x4A800` | `0x58000` |
| `WIFI_GLB_REG_SIZE` | `0x58` | `0x4C` |
| `BT_ACC_SIZE` | `0x8F4` | `0x8D8` |
| `BT_MODEM_SIZE` | `0x310` | `0x300` |

### UMW2652-specific DAP / clock / wait bits (`umw2652_glb.h`)
- `M3L_APB_ENB1 = 0x4008801C`, `M3L_DBG_CM4_EB = BIT(10)`
- `M3L_DAP_CTRL = 0x4008828C`, `M3L_CM4_DAP_SEL_BTWF_LITE = BIT(1)`
- `M3L_BTWF_XLT_WAIT = 0x10`, `M3L_BTWF_XLTBUF_WAIT = 0x20`, `M3L_BTWF_PLL_PWR_WAIT = 0x40`
- `M3L_CP_RESET_REG = 0x40088288`, `M3L_GNSS_CP_RESET_REG = 0x40BC8280`, `M3L_CHIPID_REG = 0x4083C208`
- `M3L_REG_CP_SLP_CTL = 0x1A2`, `M3L_REG_BTWF_SLP_STS = 0x148` (`0x30` = FM deep + XTL on), `M3L_WCN_BOUND_XO_MODE = BIT(15)`

---

## 9. Base Platform Registers, Sync Handshake & Clock/Power Gates (`marlin3_base_glb.h`)

Source: `drivers/unisoc_platform/sprdwcn/include/marlin3_base_glb.h`

### Boot & Sync Handshake
- `CP_START_ADDR = 0x40500000`
- `CP_SDIO_PRIORITY_ADDR = 0x40130150` (`M6_TO_S0_HIGH_PRIORITY = 0x80000000`)
- `POWERUP_WAIT_MS = 60000`, `POWERUP_DELAY = 200`, `RESET_DELAY = 1`
- `BTWF_OK_VALUE = 0x24770011`, `GNSS_OK = 0x408600FC`
- Sync states at `M3L_SYNC_ADDR` (`0x405E73B0`):
  - `SYNC_IN_PROGRESS = 0xF0F0F0F0`
  - `SYNC_CALI_WAITING = 0xF0F0F0F1`
  - `SYNC_CALI_WRITE_DONE = 0xF0F0F0F2`
  - `SYNC_ALL_FINISHED = 0xF0F0F0FF`

### Wi-Fi / BT Power, Clock & Memory Gates
- `AHB_EB0 = 0x40130004`: `BT_EN = BIT(4)`, `WIFI_EN = BIT(5)`, `WIFI_MAC_EN = BIT(9)`, `WIFI_ALL_EN = BIT(5) | BIT(9)`
- `CHIP_SLP = 0x4083C00C`: `WIFI_WRAP_PWRON = BIT(14)`, `WIFI_PHY_PWRON = BIT(15)`, `WIFI_MAC_PWRON = BIT(16)`
- `PD_WIFI_AON_CFG4 = 0x4083C088`, `PD_WIFI_MAC_AON_CFG4 = 0x4083C0A8`, `PD_WIFI_PHY_AON_CFG4 = 0x4083C0B8`
- `WIFI_MAC_RTN_SLEEPPS_CTL = 0x400F4704`: `WIFI_RETENTION = BIT(0)`, `WIFI_WRAP_PWR_DOWN = BIT(1)`, `WIFI_MAC_PWR_DOWN = BIT(2)`
- `CLK_CTRL0 = 0x4083C040`: `APLL_PDN = BIT(0)`, `BPLL_PDN = BIT(1)`
- `CLK_CTRL3 = 0x4083C04C`: `CGM_BT_32M_EN = BIT(18)`, `CGM_BT_64M_EN = BIT(19)`
- `REG_WIFI_MEM_CFG1 = 0x4083C130`: `FORCE_SHUTDOWN_BTRAM = BIT(22)`
- `HCI_ARM_WR_RD_MODE = 0x40240600` (`0xFFFF`)
- `SPI_BASE_ADDR = 0x408A0000`, `AD_DCXO_BONDING_OPT = 0x5030`, `SPI_BIT31 = BIT(31)`

### F0 Interrupt Register Offsets
- `REG_AP_INT_CP0 = 0x1B0`
- `REG_PUB_INT_EN0 = 0x1C0`
- `REG_PUB_INT_CLR0 = 0x1D0`
- `REG_PUB_INT_STS0 = 0x1F0`

### `sdiohal_if.c` / `sdiohal_common.c` key behavior
- **Wi-Fi TX port is channel `8`** (`sdio_chn_deinit()` explicitly purges stale mbufs when `ops->channel == 8` and `sprd_wlan_power_status_sync(0, 0)` is false).
- `sdiohal_tx_fill_puh()` writes `type`, `subtype`, `len`, `eof = 0`, `pad = 0` into `mbuf_node->buf` before queueing.
- `sdiohal_tx_packer()` copies `mbuf_node->len + sizeof(struct bus_puh_t)` and advances `used_len` by `sizeof(struct bus_puh_t) + SDIOHAL_ALIGN_4BYTE(mbuf_node->len)`.
- `sdiohal_tx_set_eof()` appends a 4-byte `eof_buf` at `send_buf->buf + send_buf->used_len`.
- `loopcheck.c` uses `LOOPCHECK_TIMER_INTERVAL = 5` (s) and `LOOPCHECK_START_WAIT = 2` (s); remember to define `FLAG_WCN_USER` so a loopcheck failure resets the chip instead of killing SDIO until reboot.

---

## 10. Sleep Manager, Reset Notifier & AT-CMD Ownership (`slp_mgr.h`, `reset.c`, `wcn_misc.h`)

Source (`vendor-kernel-5.15`):
- `drivers/unisoc_platform/sprdwcn/sleep/slp_mgr.h`
- `drivers/unisoc_platform/sprdwcn/platform/reset.{h,c}`
- `drivers/unisoc_platform/sprdwcn/platform/wcn_misc.h`

### `slp_mgr.h` (CP2 sleep state machine)
- States: `STAY_SLPING = 0`, `STAY_AWAKING = 1`, `STAY_DEATH = 2`.
- `struct slp_mgr_t`: `drv_slp_lock`, `wakeup_lock`, `wakeup_ack_completion`, `active_module` (bitmask per `enum slp_subsys`), `atomic_t cp2_state`.
- Core API: `slp_mgr_drv_sleep(subsys, enable)`, `slp_mgr_wakeup(subsys)`, `slp_mgr_reset()`, `slp_mgr_death()`.

### `reset.c` (CP2 assert / reset fan-out)
- Exports `wcn_reset_notifier_list` (`ATOMIC_NOTIFIER_HEAD`).
- `wcn_reset_cp2()` calls `wcn_chip_power_off()` then `atomic_notifier_call_chain(&wcn_reset_notifier_list, 0, NULL)` so Wi-Fi/BT/FM/GNSS can tear down cleanly.

### `wcn_misc.h` (AT-command owner FIFO)
- CP2 replies to every AT command **without an owner ID**, so the host tracks a 16-entry FIFO (`ATCMD_FIFO_MAX = 16`) of `enum atcmd_owner` (`WCN_ATCMD_WCND = 0`, `WCN_ATCMD_KERNEL`, `WCN_ATCMD_LOG`).
- Loopcheck / AP time sync sends 32-bit ms timestamps (`MARLIN_64B_NS_TO_32B_MS`) via `at+aptime=...`.

---

## 11. Boot Sync Struct, PMIC Bound Config, RF Cali & GNSS DDR Info

Source (`vendor-kernel-5.15`):
- `drivers/unisoc_platform/sprdwcn/platform/wcn_boot.h`
- `drivers/unisoc_platform/sprdwcn/platform/rf/rf.h`
- `drivers/unisoc_platform/sprdwcn/platform/gnss/gnss.h`

### `struct wcn_sync_info_t` (`__packed`, at `M3L_SYNC_ADDR = 0x405E73B0`)
```c
struct wcn_sync_info_t {
	unsigned int init_status;             /* 0xF0F0F0F0 -> F1 -> F2 -> FF */
	unsigned int mem_pd_bt_start_addr;
	unsigned int mem_pd_bt_end_addr;
	unsigned int mem_pd_wifi_start_addr;
	unsigned int mem_pd_wifi_end_addr;
	unsigned int prj_type;
	unsigned short tsx_dac_data;          /* AFC calibration DAC */
	unsigned short rsved;
} __packed;
```

### `struct wcn_pmic_config`
- `config[4]`: `[0] = addr`, `[1] = mask`, `[2] = unboundval`, `[3] = boundval`.
- Covers `avdd12_parent_bound_chip`, `avdd12_bound_wbreq`, `avdd33_bound_wbreq`, `bound_avdd12`, `bound_dcxo18`.

### `rf.h` key structs (used to parse `wifi_board_config_hulk.ini`)
- `struct nvm_cali_cmd`: `itm[64]`, `par[200]`, `num`.
- `struct tx_power_control_t`: per-rate TX power tables for `b`/`g`/`n` rates and 6-entry `channel_range`.
- `struct init_register_t`: `init_phy0_regs[16]`, `init_phy1_regs[6]`, `init_rf_regs[16]`, plus `reserved_w16_regs[10]` / `reserved_w32_regs[10]`.
- `struct enhance_config_t`: `tpc_enable`, `power_save_key`.
- `struct coex_config_t`: BT/Wi-Fi coexistence scan & DHCP protection knobs (`CoexExcutionMode`, `CoexWifiScanCntPerChannel`, `CoexWifiScanDurationOneTime`, `CoexScoPeriodsToBlockDuringDhcp`, `CoexA2dpDhcpProtectLevel`).

### `gnss.h` shared DDR markers
- `GNSS_CACHE_FLAG_ADDR = 0x0014F000` (start magic `0xCDCDDCDC`, end magic `0xEFEFFEFE`).
- `GNSS_STATUS_OFFSET = 0x0014F004` (4 bytes): `1`=rf cali, `2`=init, `3`=init_done, `4`=idleoff, `5`=idle on, `6`=sleep.
- `GNSS_REC_AON_CHIPID_OFFSET = 0x00150000` (8 bytes), `GNSS_EFUSE_DATA_OFFSET = 0x00150008` (12 bytes).

---

## 12. Bus Common API, Memory Power-Down Manager & MDBG Error Codes

Source (`vendor-kernel-5.15`):
- `drivers/unisoc_platform/sprdwcn/include/bus_common.h`
- `drivers/unisoc_platform/sprdwcn/platform/mem_pd_mgr.h`
- `drivers/unisoc_platform/sprdwcn/platform/mdbg_type.h`

### `bus_common.h` (minimal bus interface between HAL and WCN core)
- Channel lifecycle: `bus_chn_init(ops, hif_type)`, `bus_chn_deinit(ops)`, `chn_ops(channel)`
- Buffer pool: `buf_list_alloc(chn, &head, &tail, &num)`, `buf_list_free(chn, head, tail, num)`, `buf_list_is_empty(chn)`, `buf_list_is_full(chn)`
- Bus ops registration: `module_ops_register(ops)`, `module_ops_unregister()`, `get_wcn_bus_ops()`

### `mem_pd_mgr.h` (Wi-Fi / BT memory save & power-down handshake)
- Coordinates `wifi_open_completion`, `wifi_cls_cpl`, `bt_open_completion`, `bt_close_completion`, and `save_bin_completion` against the `PUB_INT` bits (`MEM_SAVE_BIN`, `WIFI_OPEN`, `BT_OPEN`, `WIFI_CLOSE`, `BT_CLOSE`).
- `struct mem_pd_meminfo_t` tracks `wifi_{begin,end}_addr`/`wifi_size`, `bt_{begin,end}_addr`/`bt_size`, IRAM/DRAM masks, and `chip_id` (populated from `struct wcn_sync_info_t`).
- Thread status constants: `THREAD_CREATE = 1`, `THREAD_DELETE = 0`.
- Key entry points: `mem_pd_save_bin()`, `mem_pd_mgr(subsys, val)`, `inform_cp_wifi_download()`, `marlin_get_wcn_chipid()`.

### `mdbg_type.h` (MDBG return codes)
`MDBG_SUCCESS = 0`, `MDBG_ERR_RING_FULL = 1`, `MDBG_ERR_MALLOC_FAIL = 2`, `MDBG_ERR_BAD_PARAM = 3`, `MDBG_ERR_SDIO_ERR = 4`, `MDBG_ERR_TIMEOUT = 5`, `MDBG_ERR_NO_FILE = 6`.

---

## 13. Match Data, MDBG Ring Buffer & Dump Helpers (`sprd_wcn.h`, `bufring.h`, `wcn_dump.h`)

Source (`vendor-kernel-5.15`):
- `drivers/unisoc_platform/sprdwcn/include/sprd_wcn.h`
- `drivers/unisoc_platform/sprdwcn/platform/bufring.h`
- `drivers/unisoc_platform/sprdwcn/platform/wcn_dump.h`

### `struct wcn_match_data` (C51 = `unisoc,marlin3lite_sdio`)
- C51 sets: `unisoc_wcn_sdio = true`, `unisoc_wcn_slp = true`, `unisoc_wcn_m3lite = true` (UMW2652).
- Other chip flags in the same struct: `l3` (SC2342_I), `l6` (UMW2631_I), `m3` (SC2355), `m3e` (UMW2653).
- Probe/init split: `marlin_probe()` / `module_bus_sdio_init()` (discrete SDIO chips) vs `wcn_probe()` / `module_bus_sipc_init()` (integrated SIPC chips).

### `bufring.h` (CP2 log / memory ring buffer)
- Minimum ring size: `MDBG_RING_MIN_SIZE = 4096`.
- `struct mdbg_ring_t`: `size`, `pbuff`, `rp`, `wp`, `end`, `p_order_flag` (`0`: WP > RP, `1`: RP > WP), `is_mem` (`1`: mem, `0`: log), `struct mutex *plock`.
- Note from `mu300-linux` 6.x/7.x ports: `mdbg_ring_write()` can flood dmesg/logs if left noisy under error loops — rate-limit when porting.

### `wcn_dump.h`
- Entry points: `mdbg_dump_mem()`, `dump_arm_reg()`, `sprdwcn_bus_armreg_write(reg_index, value)`, `gnss_dump_data(start_addr, len)`, `gnss_dump_str(str, str_len)`.

---

## 14. Code-Level Audit: `unisoc_wcn_boot.c` vs `unisoc_wcn_core.{h,c}`

- **Exact integration gap found:** `unisoc_wcn_boot.c` includes `"unisoc_wcn_core.h"` (line 71) and exports all 10 `unisoc_wcn_transport_*` symbols, **but never calls `unisoc_wcn_core_attach()` or `unisoc_wcn_core_detach()`**.
- **UMW2652 address verification (all clean):**
  - `WCN_M3L_CP_START_ADDR = 0x40500000` ✓
  - `WCN_M3L_SYNC_ADDR = 0x405e73b0` ✓
  - `WCN_M3L_CP_RESET_REG = 0x40088288` ✓
  - `WCN_M3L_CHIPID_REG = 0x4083c208` ✓
  - `WCN_M3L_GNSS_CP_START_ADDR = 0x40a50000` ✓
  - `WCN_M3L_GNSS_CP_RESET_REG = 0x40bc8280` ✓
  - `UNISOC_M3L_WCN_MAX_SIZE = 0x000e7400` ✓
  - `UNISOC_M3L_GNSS_IRAM_SIZE = 0x0002b000` ✓
- **Next concrete steps for OpenCode:**
  1. Call `unisoc_wcn_core_attach(wcn->dev)` in `unisoc_wcn_boot.c` after firmware ready / transport init succeeds.
  2. Call `unisoc_wcn_core_detach()` in `sdio_remove` / module exit before clearing the transport pointer.
  3. Trigger CI build on `rmx3830/open-wcn` to verify compilation of `unisoc_wcn_core.o` + `unisoc_wcn_boot.o` together.

---

## 15. Modem / Mailbox / SIPC Architecture (`vendor-kernel-5.15`)

Source (`vendor-kernel-5.15`):
- `drivers/unisoc_platform/modem/mailbox/unisoc-mailbox.h`
- `drivers/unisoc_platform/modem/sipc/sipc_priv.h`

### `unisoc-mailbox.h` (AP ↔ CP doorbell controller)
- Standard Linux `struct mbox_controller` wrapper (`struct sprd_mbox_priv`) with `inbox_base`, `outbox_base`, `common_base`, `inbox_irq`, `outbox_irq`, `outbox_fifo_depth`, and optional OOB (`oob_outbox_base`, `oob_irq`).
- Two PHY variants selected by Kconfig: `CONFIG_UNISOC_MAILBOX_R1` (`sprd_mbox_phy_r1_init`) and `CONFIG_UNISOC_MAILBOX_R2` (`sprd_mbox_phy_r2_init`).
- `struct sprd_mbox_phy_ops`: `startup`, `shutdown`, `flush`, `send`, `inbox_isr`, `outbox_isr`, `outbox_has_irq`.

### `sipc_priv.h` (shared-memory IPC on top of mailbox)
- Backends: `SIPC_BASE_MBOX = 0`, `SIPC_BASE_PCIE = 1`, `SIPC_BASE_IPI = 2`.
- Memory types: `SMEM_LOCAL = 0`, `SMEM_PCIE = 1` (`struct smem_item`: `smem_base`, `smem_size`, `dst_smem_base`).
- `struct smsg_channel`: 256-entry RX message cache (`SMSG_CACHE_NR = 256`), `rxwait` waitqueue, `rxlock`, and power-management locks (`tx_pms`, `rx_pms`).
- `struct smsg_ipc`: binds a `struct mbox_client` / `struct mbox_chan` to power-of-2 TX/RX ring buffers (`txbuf_addr`/`txbuf_size`, `rxbuf_addr`/`rxbuf_size`, plus `rdptr`/`wrptr` and `ring_base`/`ring_size`).

---

## 16. Minimal Unisoc Mailbox R2 Driver (`overlay/drivers/mailbox/unisoc/`)

- **Confirmed PHY version:** `vendor-kernel-5.15/arch/arm64/configs/sprd_gki_sharkl6.fragment:267` sets `CONFIG_UNISOC_MAILBOX_R2=y` (R1 is NOT set).
- **Verified UMS9230 DT node (`vendor-kernel-5.15/arch/arm64/boot/dts/sprd/ums9230/ums9230.dtsi:966`):**
  - `mailbox@641c0000`, `compatible = "unisoc,mailbox"`, `#mbox-cells = <2>`
  - `reg`: `inbox` `0x641c0000`, `outbox` `0x641d0000`, `common` `0x641e0000` (each `0x10000`)
  - `sprd,mailbox_clk = <&aon_apb_regs 0x4 0x4>`
  - `interrupts`: `inbox` (GIC_SPI 82), `outbox` (GIC_SPI 83), `oob-outbox` (GIC_SPI 84)
- **Files:** `overlay/drivers/mailbox/unisoc/unisoc-mailbox-r2.c`, `Kconfig`
  (`CONFIG_UNISOC_MAILBOX_R2`), `Makefile`.
- **Integration (2026-12-26):** patch
  `0009-mailbox-sipc-modem-add-unisoc.patch` sources
  `drivers/mailbox/unisoc/Kconfig` and adds
  `obj-$(CONFIG_UNISOC_MAILBOX_R2) += unisoc/`; the board fragment enables
  `CONFIG_MFD_SYSCON=y` and `CONFIG_UNISOC_MAILBOX_R2=y` (compile-only: the
  current board DTS has no mailbox node enabled).
- **Review fixes:** `txdone_irq = true` matches the vendor/SIPC completion
  model; OOB outbox window is `outbox_base + SPRD_MBOX_SPAN * id` (matches
  vendor xlate); chans are allocated before IRQs are requested; `flush()`
  completes TX via `mbox_chan_txdone()`.
- **CI status:** compile-checked green in run `51955856907` along with the WCN
  boot/core, SIPC and modem syscon objects; QEMU smoke still cannot exercise
  the R2 controller hardware.
- **Still needed:** enable and verify the DT node on hardware;
  vendor RX FIFO for messages arriving before a client binds, CPU PM wakeup
  notifier, and runtime mailbox/SIPC tests.

---

## 17. Minimal Unisoc SIPC (`smsg`) Driver (`overlay/drivers/misc/unisoc_sipc/`)

- **Verified wire ABI (`vendor-kernel-5.15/include/linux/sipc.h` & `drivers/unisoc_platform/modem/sipc/smsg.c`):**
  - `struct unisoc_smsg` (`__packed`, 8 bytes): `u8 channel`, `u8 type`, `u16 flag`, `u32 value`.
  - Processors: `SIPC_ID_PSCP = 5` (`sipc-lte`, `core@5`, `mboxes = <&mailbox 2 0>`), `SIPC_ID_PM_SYS = 6` (`core@6`).
  - Shared-memory ring buffer: `TXBUF` `0x000` (1 KiB), `RXBUF` `0x400` (1 KiB), header at `0x800` (`tx_rdptr +0`, `tx_wrptr +4`, `rx_rdptr +8`, `rx_wrptr +12`).
- **Files:** `overlay/drivers/misc/unisoc_sipc/{unisoc_sipc.h,unisoc_sipc.c,Kconfig,Makefile}`
  (`CONFIG_UNISOC_SIPC`), plus the modem syscon file below. Integration
  (2026-12-26): patch 0009 sources `drivers/misc/unisoc_sipc/Kconfig` and adds
  `obj-y += unisoc_sipc/`; fragment enables `CONFIG_UNISOC_SIPC=y`. Current
  board DTS has no `sprd,sipc` node, so this is compile-only.
- **Scope/limitations:** only the 8-byte mailbox short-message path is
  implemented. `unisoc_sipc_send()` completes the mailbox transaction with
  `mbox_chan_txdone()` / `mbox_flush()`; unmapped ring writes were removed.
  `unisoc_sipc_ch_open()`/`ch_close()` only manage local RX-cache state (no
  remote OPEN/CLOSE handshake). The ring layout constants in the header are
  reference only and are not mapped.
- **CI status:** run `51955856907` compiled the SIPC short-message file after
  `ca42fa3` added `<linux/mailbox_controller.h>` for `mbox_chan_txdone()` (the
  first run, `51953700150`, failed on that implicit declaration).
- **Still needed for modem bring-up:** map the reserved smem/ring window,
  implement the remote smsg open/close handshake and spipe/sbuf/sblock layers,
  add `sprd_modem_loader` control logic (currently read-only), enable DT nodes,
  and verify on hardware.

---

## 18. Minimal Unisoc Modem Syscon Controller (`unisoc_modem_loader.c`)

- **Source (`vendor-kernel-5.15`):**
  - `drivers/unisoc_platform/modem/modem_loader/sprd_modem_loader.{h,c}`
  - `arch/arm64/boot/dts/sprd/ums9230/modem.dtsi` (`pmsys: modem@0`, `modem: modem@1`)
- **Verified DT properties:** `compatible = "unisoc,modem"`, `syscon0..N` + `syscon-names` (`shutdown`, `deepsleep`, `corereset`, `sysreset`, `dspreset`, `getstatus`, `fshutdown`, `autoshutdown`), `0xff` = invalid/unused offset, `sprd,version = <0x02>`, optional `sprd,decoup`.
- **File:** `overlay/drivers/misc/unisoc_sipc/unisoc_modem_loader.c` (`CONFIG_UNISOC_MODEM_LOADER`, enabled in the fragment for compile-only).
- **Safety:** read-only probe (exposes `version` and `status` sysfs attributes only); does **not** reset or power-gate the modem on probe. Still needs DT enablement, register/syscon verification on hardware, and later staged reset/firmware-load logic.

---

## 19. Open SC2355 SDIO WLAN Combo (`wlan_combo/`)

- **Source tree:** `overlay/drivers/net/wireless/unisoc/wlan_combo/` (76 files: 30 C sources + 44 headers; GPL-2.0-only/GPL-2.0 notices preserved).  Composite `sprd_wlan_combo.o` builds `common/` + `sc2355/` objects with `wcn_wlan_compat.c`; `CONFIG_UNISOC_WLAN_COMBO` is bool, depends on `CFG80211 && UNISOC_WCN_CORE`; patch `0010` sources it inside the fork's `WLAN_VENDOR_UNISOC`.
- **Attachment model:** `sprd_wlan_probe()` returns `-ENODEV` when core is disabled, `-EPROBE_DEFER` when enabled but not yet attached, and calls `sc2355_sdio_probe()` once `unisoc_wcn_core` attaches.  `unisoc_wcn_boot` calls `of_platform_populate()` and reprobes the `sprd,sc2355-sdio-wifi` child after successful core attach; `of_platform_depopulate()` runs on remove.  `start_marlin(MARLIN_WIFI)` maps to attached core state; `stop_marlin()` must not detach the core.  RF INI state is pending per attach session and clears only after `sc2355_download_hw_param()` calls `cali_ini_download_done(MARLIN_WIFI)`.
- **Chip/transport split:** reads chip ID via `unisoc_wcn_core_readl(0x4083c208)` and maps `0x2355B000..0x2355B003` to AA..AD; PCIe/SIPC/SC2332 branches are compile-only stubs.  Mailbox/SIPC/modem DT nodes remain disabled.
- **7.1 adaptations:** `wiphy_work` deferred channel-switch notification (never block the RX workqueue on `wiphy_lock`); RTNL then wiphy lock around external add/delete; `dev_close()` before wiphy mutex in teardown; `needs_free_netdev` + static `ndo_set_rx_mode`; scan/sched-scan stop vs result APIs with reqid; vif ref drain before work cancellation; NPI attribute validation; debugfs recursive teardown; `chr.c` explicit 7.1 headers; RTT bounds/locking cleanup (feature still disabled); `CONFIG_UCLAMP_TASK=n` in the fragment.
- **Verification status:** static audits only so far (arity 2918 calls / zero known mismatches; callbacks 205 assignments / zero mismatches / 20 parser-unknowns manually reviewed); patch 0010 dry-run `PATCH0010_OK`; no first CI compile result or hardware WLAN probe yet.  Needs user-supplied `wcnmodem.bin` + INIs via the extractor.





