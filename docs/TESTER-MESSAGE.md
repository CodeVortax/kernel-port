New single C51 test bundle (pre-release): https://github.com/CodeVortax/kernel-port/releases/tag/c51-test-bundle-20261219
Download START-HERE.md from that release first; follow the exact order: backup -> B -> report -> restore -> C -> report -> restore.
NEVER touch, flash or disable vbmeta: editing vbmeta_a caused the stock LK crash on 2026-12-18; the device is unlocked and does not need it.
Step B flashes only the active boot slot with the U-Boot chainload image (stock vendor_boot untouched); insert the prepared SD payload, then restore stock boot after reporting.
Step C flashes our test boot.img and vendor_boot.img (fixed DTB with all stock LK /dtbo overlay symbols) to the active boot slot; restore both stock images after reporting.
Re-check `fastboot getvar current-slot` every time, and send me the full bootloader log plus a screen photo after each step; U-Boot/kernel boot is not yet verified.
