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

cd "$(dirname "$0")/.." || exit 1
mkdir -p work
OUT=work/device-facts.txt
: > "$OUT"

section() { printf '\n=== %s ===\n' "$*" >> "$OUT"; }
try()     { "$@" >> "$OUT" 2>&1 || printf '(failed: %s)\n' "$*" >> "$OUT"; }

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
# Everything below is best-effort. Boot-time dmesg is already long gone (the
# ring buffer holds the last few minutes of a 19-hour uptime), so only
# "still-true-at-runtime" facts are worth grepping for.

section "ROOT: dmesg (no mmc/charger spam), last 80 hits"
root_sh 'dmesg | grep -iE "clk|pll|dsi|panel|pmic|sdhci|regulator" \
    | grep -vE "__c2e|__d2e|__blocks|__speed|oplus|OPLUS_CHG|sc27xx-typec|sprd-fgu" \
    | tail -80'

section "ROOT: dmesg oldest available lines (ring has wrapped)"
root_sh 'dmesg | head -30'

section "ROOT: debugfs clock tree (mounts debugfs if init did not)"
root_sh 'd=$(awk "\$3==\"debugfs\"{print \$2; exit}" /proc/mounts); \
    if [ -z "$d" ]; then mkdir -p /sys/kernel/debug && mount -t debugfs debugfs /sys/kernel/debug && d=/sys/kernel/debug; fi; \
    if [ -n "$d" ] && [ -e "$d/clk/clk_summary" ]; then head -120 "$d/clk/clk_summary"; \
    else echo "(no clk_summary; debugfs=$d)"; fi'

section "ROOT: regulator summary (first 60 lines)"
root_sh 'd=$(awk "\$3==\"debugfs\"{print \$2; exit}" /proc/mounts); \
    if [ -n "$d" ] && [ -e "$d/regulator/regulator_summary" ]; then head -60 "$d/regulator/regulator_summary"; \
    else echo "(no regulator_summary; debugfs=$d)"; fi'

section "ROOT: lsmod (first 40)"
root_sh 'lsmod | head -40'

section "done"
printf 'collected %s bytes into %s\n' "$(wc -c < "$OUT")" "$OUT" >> "$OUT"

echo "wrote $(pwd)/$OUT ($(wc -l < "$OUT") lines)"
