#!/bin/sh
# Cross-compile ultra-minimal combined Dropbear SSH + embedded SFTP v3 binary for Pioneer DJ XDJ-RX
# (ARMv7 Cortex-A9 Thumb-2, glibc 2.13 via zig 0.16.0 — links only against /lib/libc.so.6).
#
# Usage:
#   DROPBEAR_SRC=/path/to/dropbear-2026.95 device/ssh/build.sh [<out dir>]
#
# Requires zig 0.16.0 on PATH (or ZIG=/path/to/zig) and an extracted Dropbear source tree.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=${1:-$HERE/build}
ZIG=${ZIG:-zig}
mkdir -p "$OUT"

if [ -z "$DROPBEAR_SRC" ]; then
	echo "Set DROPBEAR_SRC=/path/to/dropbear-2026.95 to build combined dropbear+sftp" >&2
	exit 1
fi

echo "Patching and building ultra-minimal dropbear + embedded SFTP v3 from $DROPBEAR_SRC..."
WORK="$OUT/dropbear-work"
rm -rf "$WORK"
mkdir -p "$WORK/build"
cp -R "$DROPBEAR_SRC" "$WORK/src"
python3 "$HERE/patch_dropbear.py" "$WORK/src"
cp "$HERE/localoptions.h" "$WORK/src/localoptions.h"
cp "$HERE/localoptions.h" "$WORK/build/localoptions.h"
(
	cd "$WORK/build"
	CC="$ZIG cc -target arm-linux-gnueabi.2.13 -mcpu=cortex_a9 -mfpu=neon -mfloat-abi=softfp -mthumb" \
	AR="$ZIG ar" \
	RANLIB="$ZIG ranlib" \
	CFLAGS="-Oz -ffunction-sections -fdata-sections -fno-sanitize=all -fno-asynchronous-unwind-tables -fno-unwind-tables -Wno-undef -DHAVE_CRYPT=1 -DXDJ_EMBEDDED_SFTP=1" \
	LDFLAGS="-Wl,--gc-sections -Wl,--as-needed -Wl,--build-id=none -s" \
	ac_cv_lib_crypt_crypt=no \
	ac_cv_func_crypt=yes \
	ac_cv_lib_util_openpty=no \
	ac_cv_func_openpty=no \
	ac_cv_search_clock_gettime=no \
	ac_cv_func_clock_gettime=no \
	"$WORK/src/configure" \
		--host=arm-linux-gnueabi \
		--disable-zlib --disable-syslog --disable-lastlog \
		--disable-utmp --disable-utmpx --disable-wtmp --disable-wtmpx \
		--disable-loginfunc --disable-pututline --disable-pututxline \
		--disable-shadow --disable-harden --disable-openpty
	make -j"$(nproc 2>/dev/null || echo 4)" PROGRAMS="dropbear"
)
cp "$WORK/build/dropbear" "$OUT/dropbear"
rm -rf "$WORK"

md5sum_() { if command -v md5 >/dev/null; then md5 -q "$1"; else md5sum "$1" | cut -d' ' -f1; fi; }
echo "dropbear (SSH+SFTP v3): $(wc -c < "$OUT/dropbear" | tr -d ' ') bytes, md5 $(md5sum_ "$OUT/dropbear")"
