# Realme C51 (RMX3830) — Linux 7.1 panel preview

**Pre-release test package.** Not a daily driver. Unsigned images: unlocked
bootloader required. The tester flashes; the agent does not write to the
device.

This package enables the Unisoc DPU/DSI path and adds a FocalTech FT8057P-S
panel driver, generated from the vendor panel DTSI. The bootloader
framebuffer (simpledrm) is disabled so the DRM framebuffer console should
appear on the phone panel.

## Package contents

| file | purpose |
|---|---|
| `boot.img` | Linux 7.1 kernel with the C51 panel/DPU/DSI changes |
| `vendor_boot.img` | stock vendor ramdisk + board DTBO + stock bootconfig |
| `test.txt` | test instructions and known limits |
| `README.md` | this file |
| `SHA256SUMS.txt` | image checksums |

There is **no separate DTBO** to flash: it is inside `vendor_boot.img`.

## Source

- Meta repo: <https://github.com/CodeVortax/kernel-port>
- Branch: `rmx3830/panel-ft8057p`
- Meta commit: `__OVERLAY_SHA__`
- Kernel fork: `https://codeberg.org/ums9230-mainline/linux` @ `__FORK_SHA__`
- CI run: <https://github.com/CodeVortax/kernel-port/actions/runs/__RUN_ID__>
- Source `Image` sha256: `__IMAGE_SHA__`
- Source DTB sha256: `__DTB_SHA__`

## Verify

```sh
sha256sum boot.img vendor_boot.img
```

Expected:

```text
__BOOT_SHA__  boot.img
__VENDOR_SHA__  vendor_boot.img
```

## Flash

Phone in fastboot, bootloader unlocked:

```sh
fastboot flash boot boot.img
fastboot flash vendor_boot vendor_boot.img
fastboot reboot
```

No other partition is written. Do not flash a `.dtbo` separately.

## Expected result

- The kernel log / framebuffer console should be readable on the phone panel.
- eMMC/Android storage is **not** in this build. Android init may stop or
  reboot after the kernel log; that is expected for this test.
- Touch, camera, modem, WiFi, GPU and adjustable backlight are not expected
  to work.
- The stock Android vendor ramdisk is used.

If the screen stays black or is garbled, report whether the phone is alive,
when it went black, a photo/video, the last visible lines, and any fastboot
error. The known-good first-boot package remains on the test phone at
`/sdcard/kernel-test-rmx3830.zip`.

## Restore stock

Keep the stock `boot.img` and `vendor_boot.img` before flashing, then:

```sh
fastboot flash boot /path/to/stock/boot.img
fastboot flash vendor_boot /path/to/stock/vendor_boot.img
fastboot reboot
```

Do not lock the bootloader and do not wipe data.
