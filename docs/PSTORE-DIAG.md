# Pstore diagnostic vendor_boot

Purpose: capture the 7.1 kernel console when the UART is dead and Android would
otherwise clear `/sys/fs/pstore`.

The stock vendor ramdisk `/init` is a symlink to `/system/bin/init`. The
diagnostic wrapper replaces it with a small `/system/bin/sh` script that runs
before Android init:

1. mounts `proc`, `sysfs` and `devtmpfs` if needed;
2. mounts the `metadata` partition read-write (`f2fs`, then `ext4` fallback);
3. copies `/sys/fs/pstore/*`, the current `dmesg`, `/proc/cmdline` and a file
   listing to `/metadata/pstore-diag/`;
4. syncs, unmounts metadata, and execs the real `/system/bin/init`.

If the kernel does not reach init, the wrapper cannot run. In that case pstore
may still hold the crash from that boot; a later boot with this vendor_boot can
copy it before Android starts.

## Build

The output contains the proprietary stock vendor ramdisk. Keep it under
`out/` and never commit it.

```sh
scripts/make-pstore-diag-vendor-boot.sh \
  --vendor-boot /path/to/step-C/vendor_boot.img \
  --out out/pstore-diag
```

It needs `python3`, `cpio`, `gzip`, `lz4`, `truncate` and
`scripts/tools/mkbootimg.py`. It does not build a kernel and never touches the
device.

The generated image is padded to the 100 MiB vendor_boot partition size. Use
it with the matching Step-C `boot.img` from the same bundle; do not mix kernel
and vendor_boot from different builds.

## Known result of the first build

The first CI bundle (`c51-pstore-diag-bundle-20261219`) was started three
times, but `/metadata/pstore-diag` did not appear and `/sys/fs/pstore` was
empty after returning to Android. COM5 also received 0 bytes at 921600 8N1.
The wrapper runs before Android init creates `/dev/block/by-name`, so the
metadata mount was the first suspect. On unit 2 the tester confirmed:

    /dev/block/by-name/metadata -> /dev/block/mmcblk0p55

The repacker no longer depends on `by-name`: the wrapper scans
`/sys/block/mmcblk0/mmcblk0p*/uevent` for `PARTNAME=metadata`, creates the
`/dev/block/mmcblk0pN` node with `mknod` from the sysfs `dev` file if needed,
and falls back to `/dev/block/mmcblk0p55` (the verified unit-2 metadata
partition). It tries `ext4` first, then `f2fs`, dumps pstore, dmesg and
`/proc/cmdline`, syncs and unmounts before `exec /system/bin/init`.
A pulled `sysdumpdb.bin` was also inspected: it has a dump report from the
test time, but its decompressed kernel log is a 5.15.211 GrayRavens Oops, not
a 7.1 log. The v2 image has not been released or tested.

## Parsing a sysdumpdb dump

`sysdumpdb` is not a filesystem. `scripts/parse-sysdumpdb.py` scans the raw
image for zlib/gzip streams, decompresses them, and writes a report with the
kernel version lines, panic/Oops/watchdog strings and all printable text:

```sh
adb shell su -c 'dd if=/dev/block/by-name/sysdumpdb of=/sdcard/sysdumpdb.bin'
adb pull /sdcard/sysdumpdb.bin
scripts/parse-sysdumpdb.py sysdumpdb.bin --out out/sysdumpdb-parse
```

The output contains `report.txt`, `strings.txt`, `interesting.txt` and one
text file per unique decompressed stream under `streams/`.

## Flash (tester does this)

Check the active slot first and keep one slot stock:

```sh
fastboot getvar current-slot
fastboot flash boot boot.img
fastboot flash vendor_boot vendor_boot.img
fastboot reboot
```

Never flash or modify `vbmeta`/`avbmeta_rs`.

## Retrieve

After Android comes back up (the wrapper execs the normal init), with root:

```sh
adb shell su -c 'ls -la /metadata/pstore-diag'
adb shell "su -c 'cat /metadata/pstore-diag/status.txt'" > status.txt
adb shell "su -c 'cat /metadata/pstore-diag/dmesg.txt'" > dmesg.txt
adb shell "su -c 'cat /metadata/pstore-diag/console-ramoops-0'" > console-ramoops-0.txt
```

Copy every file in `/metadata/pstore-diag`, then delete the directory:

```sh
adb shell su -c 'rm -rf /metadata/pstore-diag'
```

If `/metadata` is not mounted in Android, mount it read-only from a root shell
or pull the files from recovery.

This diagnostic has not been flashed or tested on hardware yet.
