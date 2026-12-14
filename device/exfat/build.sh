#!/bin/sh
# Cross-compile ultra-slim mount.exfat-fuse (relan/exfat 1.4.0 + static libfuse 2.9.9)
# for the XDJ-RX (ARMv7 Cortex-A9, glibc 2.13, softfp, Thumb-2 -Oz).
# Links libfuse 2.9.9 statically (with --disable-mtab so it never touches /etc/mtab) and
# dynamically against the XDJ-RX's own glibc 2.13 (libc/libpthread/libdl).
#
#   device/exfat/build.sh [<out dir>]     (default: device/exfat/build)
#
# Needs zig 0.16.0 on PATH or ZIG=/path/to/zig.
set -e

HERE=$(cd "$(dirname "$0")" && pwd)
OUT=${1:-$HERE/build}
ZIG=${ZIG:-zig}
WORK=${WORK:-/tmp/xdjbuild/exfat}

FUSE_VER=2.9.9
FUSE_SHA=d0e69d5d608cc22ff4843791ad097f554dd32540ddc9bed7638cc6fea7c1b4b5
EXFAT_VER=1.4.0
EXFAT_SHA=a1cfedc55e0e7a12c184605aa0f0bf44b24a3fb272449b20b2c8bbe6edb3001e

mkdir -p "$OUT" "$WORK"
OUT=$(cd "$OUT" && pwd)

v=$("$ZIG" version)
[ "$v" = "0.16.0" ] || echo "note: zig $v, the release was built with 0.16.0"

FUSE_TGZ="$WORK/fuse-$FUSE_VER.tar.gz"
EXFAT_TGZ="$WORK/fuse-exfat-$EXFAT_VER.tar.gz"

[ -f "$FUSE_TGZ" ] || curl -fsSL -o "$FUSE_TGZ" \
	"https://github.com/libfuse/libfuse/releases/download/fuse-$FUSE_VER/fuse-$FUSE_VER.tar.gz"
[ -f "$EXFAT_TGZ" ] || curl -fsSL -o "$EXFAT_TGZ" \
	"https://github.com/relan/exfat/releases/download/v$EXFAT_VER/fuse-exfat-$EXFAT_VER.tar.gz"

echo "$FUSE_SHA  $FUSE_TGZ" | sha256sum -c - >/dev/null
echo "$EXFAT_SHA  $EXFAT_TGZ" | sha256sum -c - >/dev/null

# Wrapper scripts for autoconf cross-compilation with Zig 0.16.0
WRAP="$WORK/wrap"
mkdir -p "$WRAP"
cat > "$WRAP/arm-cc" <<EOF
#!/bin/sh
exec "$ZIG" cc -target arm-linux-gnueabi.2.13 -mcpu=cortex_a9 -mfpu=neon -mfloat-abi=softfp "\$@"
EOF
cat > "$WRAP/arm-ar" <<EOF
#!/bin/sh
exec "$ZIG" ar "\$@"
EOF
cat > "$WRAP/arm-ranlib" <<EOF
#!/bin/sh
exec "$ZIG" ranlib "\$@"
EOF
chmod +x "$WRAP/arm-cc" "$WRAP/arm-ar" "$WRAP/arm-ranlib"

COMMON_CFLAGS="-mthumb -Oz -ffunction-sections -fdata-sections -fno-sanitize=all -fno-asynchronous-unwind-tables -fno-unwind-tables"
SYSROOT="$WORK/sysroot"
rm -rf "$WORK/fuse-$FUSE_VER" "$WORK/fuse-exfat-$EXFAT_VER" "$SYSROOT"
mkdir -p "$SYSROOT"

# 1. Build minimal static libfuse 2.9.9 (lib only, --disable-mtab, no utils/examples)
tar xzf "$FUSE_TGZ" -C "$WORK"
(
	cd "$WORK/fuse-$FUSE_VER"
	CC="$WRAP/arm-cc" AR="$WRAP/arm-ar" RANLIB="$WRAP/arm-ranlib" \
	CFLAGS="$COMMON_CFLAGS" \
	./configure \
		--host=arm-linux-gnueabi \
		--prefix="$SYSROOT" \
		--enable-static --disable-shared \
		--disable-util --disable-example --disable-mtab \
		--without-libiconv-prefix \
		ac_cv_func_malloc_0_nonnull=yes \
		ac_cv_func_realloc_0_nonnull=yes \
		>/dev/null
	make -C lib -j4 >/dev/null
	make -C include install >/dev/null
	make -C lib install >/dev/null
	mkdir -p "$SYSROOT/lib/pkgconfig"
	cp fuse.pc "$SYSROOT/lib/pkgconfig/"
)

# 2. Build relan fuse-exfat 1.4.0 linked statically against libfuse.a
tar xzf "$EXFAT_TGZ" -C "$WORK"
(
	cd "$WORK/fuse-exfat-$EXFAT_VER"
	CC="$WRAP/arm-cc" AR="$WRAP/arm-ar" RANLIB="$WRAP/arm-ranlib" \
	CFLAGS="$COMMON_CFLAGS -I$SYSROOT/include -I$SYSROOT/include/fuse -D_FILE_OFFSET_BITS=64" \
	LDFLAGS="-L$SYSROOT/lib -Wl,--gc-sections -Wl,--as-needed -Wl,-z,lazy -Wl,--build-id=none -s" \
	FUSE2_CFLAGS="-I$SYSROOT/include/fuse -D_FILE_OFFSET_BITS=64" \
	FUSE2_LIBS="$SYSROOT/lib/libfuse.a -lpthread -ldl" \
	./configure --host=arm-linux-gnueabi >/dev/null
	make -j4 >/dev/null
	cp fuse/mount.exfat-fuse "$OUT/mount.exfat-fuse"
	chmod 0755 "$OUT/mount.exfat-fuse"
)

md5sum_() { if command -v md5 >/dev/null; then md5 -q "$1"; else md5sum "$1" | cut -d' ' -f1; fi; }
got=$(md5sum_ "$OUT/mount.exfat-fuse")
echo "built $OUT/mount.exfat-fuse ($(wc -c < "$OUT/mount.exfat-fuse" | tr -d ' ') B, gzip -9 $(gzip -9 -c "$OUT/mount.exfat-fuse" | wc -c | tr -d ' ') B), md5 $got"
if [ -f "$HERE/../../builder/release/mount.exfat-fuse" ]; then
	want=$(md5sum_ "$HERE/../../builder/release/mount.exfat-fuse")
	if [ "$got" = "$want" ]; then
		echo "same as builder/release/mount.exfat-fuse"
	else
		echo "DIFFERS from builder/release/mount.exfat-fuse ($want)"
		exit 1
	fi
fi
