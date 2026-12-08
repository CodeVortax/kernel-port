#!/bin/sh
# Build the 7.1 tree. Run on a Linux x86_64 machine, NOT in Termux.
#
#   CROSS=/path/to/aosp-clang/bin ./build.sh defconfig   # arm64 defconfig
#   CROSS=... OUT=out-ums9230 DEFCONFIG=... ./build.sh   # custom config
#
# Env:
#   CROSS      directory containing the clang toolchain (bin/), optional
#   OUT        output dir (default: out)
#   DEFCONFIG  config target (default: defconfig)
#   JOBS       parallel jobs (default: nproc)
set -e

cd "$(dirname "$0")/../mainline-7.1"

TARGET=${1:-${DEFCONFIG:-defconfig}}
OUT=${OUT:-out}
JOBS=${JOBS:-$(nproc 2>/dev/null || echo 4)}

MAKE_ARGS="O=$OUT ARCH=arm64 LLVM=1 -j$JOBS"

if [ -n "$CROSS" ]; then
    export PATH="$CROSS:$PATH"
    MAKE_ARGS="$MAKE_ARGS LLVM_IAS=1"
fi

echo "== config: $TARGET =="
make $MAKE_ARGS "$TARGET"

echo "== build =="
make $MAKE_ARGS Image.gz dtbs

echo
echo "== artefacts =="
ls -l "$OUT"/arch/arm64/boot/Image* 2>/dev/null || true
