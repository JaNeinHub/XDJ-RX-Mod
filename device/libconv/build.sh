#!/bin/sh
# Build xdjlibconv (ARMv7 Cortex-A9 softfp, Thumb-2 -Oz, GLIBC <= 2.13, -z lazy)
set -eu
DIR=$(cd "$(dirname "$0")" && pwd)
ZIG=${ZIG:-zig}
OUT=${1:-"$DIR/xdjlibconv"}

"$ZIG" cc -target arm-linux-gnueabi.2.13 \
    -mcpu=cortex_a9 -mfpu=neon -mfloat-abi=softfp \
    -mthumb -Oz -ffunction-sections -fdata-sections -fno-sanitize=all \
    -Wall -Wextra -Wno-unused-function \
    -Wl,--gc-sections -Wl,-z,lazy -Wl,--build-id=none -s \
    -o "$OUT" "$DIR/xdjlibconv.c" -lm

ls -l "$OUT"
echo "gzip -9: $(gzip -c -9 "$OUT" | wc -c) bytes"
md5sum "$OUT"
