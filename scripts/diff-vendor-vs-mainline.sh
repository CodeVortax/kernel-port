#!/bin/sh
# Show what the vendor 5.15 tree has for UMS9230 that mainline 7.1 does not.
# Read-only. Run on the phone or a laptop, it is just grep/find.
set -e

cd "$(dirname "$0")/.."

echo "=== vendor version ==="
grep -E '^(VERSION|PATCHLEVEL|SUBLEVEL) ' vendor-kernel-5.15/Makefile | tr '\n' ' '; echo

echo
echo "=== vendor 5.15: UMS9230 files ==="
ls vendor-kernel-5.15/drivers/clk/sprd/ums9230-clk.c \
   vendor-kernel-5.15/drivers/pinctrl/sprd/pinctrl-sprd-qogirl6.c \
   vendor-kernel-5.15/include/dt-bindings/clock/sprd,ums9230-clk.h \
   vendor-kernel-5.15/arch/arm64/boot/dts/sprd/ums9230/ums9230.dtsi \
   vendor-kernel-5.15/arch/arm64/boot/dts/sprd/ums9230-base.dts 2>/dev/null

echo
echo "=== mainline 7.1: same files? ==="
for f in drivers/clk/sprd/ums9230-clk.c \
         drivers/pinctrl/sprd/pinctrl-sprd-qogirl6.c \
         arch/arm64/boot/dts/sprd/ums9230.dtsi \
         arch/arm64/boot/dts/sprd/ums9230-base.dts; do
    if [ -e "mainline-7.1/$f" ]; then echo "PRESENT  $f"; else echo "MISSING  $f"; fi
done

echo
echo "=== mainline 7.1: sprd support that exists ==="
ls mainline-7.1/drivers/clk/sprd/ 2>/dev/null | tr '\n' ' '; echo
ls mainline-7.1/arch/arm64/boot/dts/sprd/ 2>/dev/null | tr '\n' ' '; echo

echo
echo "=== vendor board overlays for ums9230 ==="
ls vendor-kernel-5.15/arch/arm64/boot/dts/sprd/ums9230-*.dts 2>/dev/null | sed 's#.*/##' | tr '\n' ' '; echo
