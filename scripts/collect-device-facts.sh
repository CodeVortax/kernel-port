#!/data/data/com.termux/files/usr/bin/bash
# collect-device-facts.sh — read-only fact collection for the RMX3830 port.
#
# Reads /proc, /sys and getprop. Writes exactly one file inside the project
# (work/device-facts.txt). No partition is touched, nothing is flashed, nothing
# is rebooted.
#
# Usage (from ~/kernel-port):
#     bash scripts/collect-device-facts.sh
#
# v2 changes after the first run on this device:
#   - unprivileged `su` works here, so root reads are used for /proc/cmdline
#   - debugfs is NOT mounted by init; this script mounts it to get clk_summary
#     (a mount is reversible and touches no storage)
#   - dmesg greps drop the 5-second mmc/charger spam that drowned everything
#
# Every root step is optional: if su is unavailable the script still produces a
# complete unprivileged report.

set -u

# The clock/regulator debugfs dumps make the clock framework read EVERY clock and
# regulator register through regmap, including blocks that are powered down.  On
# this ROM that is fatal: confirmed 2026-12-08 with
#     Comm: head  pc: _regmap_bus_reg_read  lr: _regmap_read
#     Kernel panic - not syncing: Asynchronous SError Interrupt
# so both dumps are opt-in and never part of a default run.
DUMP_CLOCKS=0
case "${1:-}" in
    --dump-clocks) DUMP_CLOCKS=1 ;;
    -h|--help)
        echo "usage: $0 [--dump-clocks]"
        echo "  --dump-clocks  also read clk_summary/regulator_summary."
        echo "                 WARNING: this panics the vendor kernel on this device"
        exit 0 ;;
esac

cd "$(dirname "$0")/.." || exit 1
mkdir -p work
OUT=work/device-facts.txt
: > "$OUT"

section() { printf '\n=== %s ===\n' "$*" >> "$OUT"; }
try()     { "$@" >> "$OUT" 2>&1 || printf '(failed: %s)\n' "$*" >> "$OUT"; }

# Same as root_sh, but the command's output goes to a file instead of $OUT.
root_sh_file() {
    local cmd="$1" f="$2"
    : > "$f"
    if [ "$(id -u)" = "0" ]; then
        bash -c "$cmd" > "$f" 2>&1 || echo "(command failed)" >> "$f"
    elif command -v su >/dev/null 2>&1; then
        if su -c true >/dev/null 2>&1; then
            su -c "$cmd" > "$f" 2>&1 || echo "(command failed)" >> "$f"
        else
            echo "(su refused — root section skipped)" > "$f"
        fi
    else
        echo "(no su on this device — root section skipped)" > "$f"
    fi
}
# Run a command line as root. A refusal must never abort the script, and a
# failing command inside su is reported as a command failure, not as "denied".
root_sh() {
    if [ "$(id -u)" = "0" ]; then
        bash -c "$1" >> "$OUT" 2>&1 || echo "(command failed)" >> "$OUT"
    elif command -v su >/dev/null 2>&1; then
        if su -c true >/dev/null 2>&1; then
            su -c "$1" >> "$OUT" 2>&1 || echo "(command failed)" >> "$OUT"
        else
            echo "(su refused — root section skipped)" >> "$OUT"
        fi
    else
        echo "(no su on this device — root section skipped)" >> "$OUT"
    fi
}

section "when / kernel"
try date -u
try uname -a

section "uptime"
try uptime
try cat /proc/uptime

section "why did it boot? (bootloader-provided reason)"
for p in ro.boot.bootreason ro.boot.bootmode ro.boot.baseband ro.boot.dtbo_idx; do
    v=$(getprop "$p" 2>/dev/null)
    [ -n "$v" ] && printf '%s = %s\n' "$p" "$v" >> "$OUT"
done

section "root access"
if [ "$(id -u)" = "0" ] || { command -v su >/dev/null 2>&1 && su -c true >/dev/null 2>&1; }; then
    echo "su works — root sections included" >> "$OUT"
else
    echo "su unusable — unprivileged facts only" >> "$OUT"
fi

section "identity"
for p in model compatible sprd,sc-id cpuinfo_hardware soc-module; do
    f="/proc/device-tree/$p"
    [ -e "$f" ] || continue
    printf '%s = ' "$p" >> "$OUT"
    tr -d '\0' < "$f" >> "$OUT" 2>/dev/null
    printf '\n' >> "$OUT"
done
for p in ro.product.model ro.board.platform ro.boot.hardware \
         ro.boot.verifiedbootstate ro.boot.flash.locked; do
    v=$(getprop "$p" 2>/dev/null)
    [ -n "$v" ] && printf '%s = %s\n' "$p" "$v" >> "$OUT"
done

section "Q6: live memory node (od is little-endian, DT cells are big-endian)"
if [ -e /proc/device-tree/memory@80000000/reg ]; then
    od -An -tx4 /proc/device-tree/memory@80000000/reg >> "$OUT" 2>&1
else
    echo "(no memory@80000000 node found)" >> "$OUT"
fi
try head -3 /proc/meminfo

section "bootargs (/proc/cmdline is root-only on this ROM)"
if [ -r /proc/cmdline ]; then
    cat /proc/cmdline >> "$OUT" 2>&1
else
    root_sh 'cat /proc/cmdline'
fi

section "cpuinfo"
grep -E 'Hardware|Processor' /proc/cpuinfo >> "$OUT" 2>&1 || echo "(none)" >> "$OUT"

section "thermal zones"
for z in /sys/class/thermal/thermal_zone*; do
    [ -e "$z/type" ] || continue
    printf '%s: %s = %s\n' "$(basename "$z")" "$(cat "$z/type")" \
        "$(cat "$z/temp" 2>/dev/null)" >> "$OUT"
done

section "display / panel"
readlink -f /sys/class/display/panel0/of_node >> "$OUT" 2>&1 || echo "(no panel0)" >> "$OUT"
for f in /sys/class/display/panel0/*; do
    [ -f "$f" ] || continue
    printf '%s = %s\n' "$(basename "$f")" "$(head -c 120 "$f" 2>/dev/null)" >> "$OUT"
done

section "storage by-name (first 60)"
ls /dev/block/by-name/ 2>/dev/null | head -60 >> "$OUT" || echo "(not readable)" >> "$OUT"

# --- root-only sections -----------------------------------------------------
# The dmesg ring buffer wraps quickly on this ROM (a previous run found it
# already at 68,000 s of uptime), so a boot log is only recoverable right after
# a reboot. The full log is saved to its own file to keep this report readable.

section "BOOT: full dmesg -> work/dmesg-boot.txt"
root_sh_file 'dmesg' work/dmesg-boot.txt
printf '%s lines captured\n' "$(wc -l < work/dmesg-boot.txt)" >> "$OUT"
printf -- '--- first 40 lines (boot ordering) ---\n' >> "$OUT"
head -40 work/dmesg-boot.txt >> "$OUT"
printf -- '--- clock/pll lines ---\n' >> "$OUT"
grep -iE "clk|pll" work/dmesg-boot.txt | head -60 >> "$OUT" || echo "(none)" >> "$OUT"

section "pstore: console from the PREVIOUS boot (world-readable, no root needed)"
if [ -d /sys/fs/pstore ]; then
    ls -l /sys/fs/pstore/ >> "$OUT" 2>&1
    for f in /sys/fs/pstore/console-ramoops* /sys/fs/pstore/dmesg-ramoops*; do
        [ -f "$f" ] || continue
        b="work/pstore-$(basename "$f").txt"
        if ! cp "$f" "$b" 2>/dev/null; then cat "$f" > "$b" 2>/dev/null; fi
        printf 'copied %s -> %s (%s lines)\n' "$f" "$b" \
            "$(wc -l < "$b" 2>/dev/null || echo 0)" >> "$OUT"
        grep -aE "Unable to handle|Internal error|SError|Kernel panic|pc :|lr :|Comm:|Call trace" \
            "$f" 2>/dev/null | head -20 >> "$OUT"
    done
else
    echo "(no /sys/fs/pstore)" >> "$OUT"
fi
root_sh '[ -e /proc/last_kmsg ] && tail -60 /proc/last_kmsg || echo "(no /proc/last_kmsg)"'

section "ROOT: dmesg (no mmc/charger spam), last 80 hits"
root_sh 'dmesg | grep -iE "clk|pll|dsi|panel|pmic|sdhci|regulator" \
    | grep -vE "__c2e|__d2e|__blocks|__speed|oplus|OPLUS_CHG|sc27xx-typec|sprd-fgu" \
    | tail -80'

if [ "$DUMP_CLOCKS" = 1 ]; then
section "UNSAFE: debugfs clock tree (--dump-clocks; this panics the ROM)"
root_sh 'd=$(awk "\$3==\"debugfs\"{print \$2; exit}" /proc/mounts); \
    if [ -z "$d" ]; then mkdir -p /sys/kernel/debug && mount -t debugfs debugfs /sys/kernel/debug && d=/sys/kernel/debug; fi; \
    if [ -n "$d" ] && [ -e "$d/clk/clk_summary" ]; then head -120 "$d/clk/clk_summary"; \
    else echo "(no clk_summary; debugfs=$d)"; fi'

section "UNSAFE: regulator summary (--dump-clocks; this panics the ROM)"
root_sh 'd=$(awk "\$3==\"debugfs\"{print \$2; exit}" /proc/mounts); \
    if [ -n "$d" ] && [ -e "$d/regulator/regulator_summary" ]; then head -60 "$d/regulator/regulator_summary"; \
    else echo "(no regulator_summary; debugfs=$d)"; fi'
else
section "debugfs clock/regulator tree: SKIPPED"
echo "not read: both dumps walk every clock/regulator register through regmap and" >> "$OUT"
echo "panic this ROM with an asynchronous SError (pc: _regmap_bus_reg_read)." >> "$OUT"
echo "pass --dump-clocks only if you accept a reboot." >> "$OUT"
fi

section "ROOT: lsmod (first 40)"
root_sh 'lsmod | head -40'

section "done"
printf 'collected %s bytes into %s\n' "$(wc -c < "$OUT")" "$OUT" >> "$OUT"

echo "wrote $(pwd)/$OUT ($(wc -l < "$OUT") lines)"
