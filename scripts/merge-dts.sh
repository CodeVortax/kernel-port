#!/bin/sh
# Rebuild the hulk board device tree from the vendor sources:
#   stock base dtb  +  ums9230-hulk-overlay.dts  ->  work/board-hulk.dts
#
# Requires: gcc (cpp), dtc, fdtoverlay.
# Note: fdtoverlay only applies *fragments*. The overlay's root-level
# properties (model, compatible, sprd,sc-id) are NOT applied by fdtoverlay;
# read them from work/hulk.dts instead (see DEVICE-FACTS.md).
set -e

ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"

SRC=vendor-kernel-5.15/arch/arm64/boot/dts/sprd
mkdir -p work

echo "== preprocess hulk overlay =="
( cd "$SRC" && gcc -E -nostdinc -undef -D__DTS__ -x assembler-with-cpp \
    -I . -I ../../../../../include -I .. \
    ums9230-hulk-overlay.dts ) > work/hulk.pre.dts

echo "== compile overlay =="
dtc -@ -I dts -O dtb work/hulk.pre.dts -o work/hulk.dtbo 2> work/hulk.dtc.log
dtc -I dtb -O dts work/hulk.dtbo > work/hulk.dts 2>/dev/null

echo "== merge onto stock base dtb =="
fdtoverlay -i stock/vendor_boot/board.dtb -o work/board-hulk.dtb work/hulk.dtbo
dtc -I dtb -O dts work/board-hulk.dtb > work/board-hulk.dts 2> work/merge.dtc.log

echo "== result =="
grep -m3 -E '^	(model|compatible|sprd,sc-id)' work/hulk.dts || true
echo "fragments: $(grep -c 'fragment@' work/hulk.dts)"
echo "wrote work/board-hulk.dts ($(wc -l < work/board-hulk.dts) lines)"
