#!/bin/sh
# Cross-compile ultra-slim lowntfs-3g (Tuxera ntfs-3g 2022.10.3 low-level FUSE driver
# with internal libfuse-lite) for the XDJ-RX (ARMv7 Cortex-A9, glibc 2.13, softfp, Thumb-2 -Oz).
# Standalone binary (libntfs-3g + low-level libfuse-lite linked in, --disable-mtab, --disable-plugins,
# --disable-ntfsprogs), linked dynamically only against libc.so.6 and librt.so.1 (no libpthread).
# Installed as ntfs-3g; supports identical -o ro/rw,noatime,umask=0 mount options with lower RAM
# and faster kernel-dcache lookups than high-level ntfs-3g.
#
#   device/ntfs/build.sh [<out dir>]     (default: device/ntfs/build)
#
# Needs zig 0.16.0 on PATH or ZIG=/path/to/zig.
set -e

HERE=$(cd "$(dirname "$0")" && pwd)
OUT=${1:-$HERE/build}
ZIG=${ZIG:-zig}
WORK=${WORK:-/tmp/xdjbuild/ntfs}

VER=2022.10.3
SHA=f20e36ee68074b845e3629e6bced4706ad053804cbaf062fbae60738f854170c
TGZ="$WORK/ntfs-3g_ntfsprogs-$VER.tgz"

mkdir -p "$OUT" "$WORK"
OUT=$(cd "$OUT" && pwd)

v=$("$ZIG" version)
[ "$v" = "0.16.0" ] || echo "note: zig $v, the release was built with 0.16.0"

[ -f "$TGZ" ] || curl -fsSL -o "$TGZ" "https://tuxera.com/opensource/ntfs-3g_ntfsprogs-$VER.tgz"
echo "$SHA  $TGZ" | sha256sum -c - >/dev/null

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

COMMON_CFLAGS="-mthumb -Oz -ffunction-sections -fdata-sections -fno-sanitize=all -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-ident -fmerge-all-constants -fomit-frame-pointer"

rm -rf "$WORK/ntfs-3g_ntfsprogs-$VER"
tar xzf "$TGZ" -C "$WORK"

(
	cd "$WORK/ntfs-3g_ntfsprogs-$VER"
	CC="$WRAP/arm-cc" AR="$WRAP/arm-ar" RANLIB="$WRAP/arm-ranlib" \
	CFLAGS="$COMMON_CFLAGS" \
	LDFLAGS="-Wl,--gc-sections -Wl,--as-needed -Wl,-z,lazy -Wl,--build-id=none -s" \
	./configure \
		--host=arm-linux-gnueabi \
		--with-fuse=internal \
		--disable-library \
		--disable-shared --enable-static \
		--disable-mtab \
		--disable-ntfsprogs \
		--disable-plugins \
		--disable-ldconfig \
		--disable-nfconv \
		--without-uuid \
		--without-hd \
		ac_cv_func_malloc_0_nonnull=yes \
		ac_cv_func_realloc_0_nonnull=yes \
		>/dev/null
	sed -i 's/ntfs_inode \*dir_ni = NULL, \*ni;/ntfs_inode *dir_ni = NULL, *ni = NULL;/' src/lowntfs-3g.c
	make -C libfuse-lite -j4 >/dev/null
	make -C libntfs-3g -j4 >/dev/null
	make -C src -j4 lowntfs-3g >/dev/null
	cp src/lowntfs-3g "$OUT/ntfs-3g"
	chmod 0755 "$OUT/ntfs-3g"
)

md5sum_() { if command -v md5 >/dev/null; then md5 -q "$1"; else md5sum "$1" | cut -d' ' -f1; fi; }
got=$(md5sum_ "$OUT/ntfs-3g")
echo "built $OUT/ntfs-3g ($(wc -c < "$OUT/ntfs-3g" | tr -d ' ') B, gzip -9 $(gzip -9 -c "$OUT/ntfs-3g" | wc -c | tr -d ' ') B), md5 $got"
if [ -f "$HERE/../../builder/release/ntfs-3g" ]; then
	want=$(md5sum_ "$HERE/../../builder/release/ntfs-3g")
	if [ "$got" = "$want" ]; then
		echo "same as builder/release/ntfs-3g"
	else
		echo "DIFFERS from builder/release/ntfs-3g ($want)"
		exit 1
	fi
fi
