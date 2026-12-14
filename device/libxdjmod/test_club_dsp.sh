#!/bin/sh
# Host-side test for the CLUB LIMITER DSP (xdjmod_core.h). No cross toolchain, no device; any C compiler.
#     device/libxdjmod/test_club_dsp.sh
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=${1:-"$HERE/build"}
CC=${CC:-cc}
mkdir -p "$OUT"
"$CC" -O2 -Wall -Wextra -Werror -o "$OUT/test_club_dsp" "$HERE/test_club_dsp.c" -lm
"$OUT/test_club_dsp"
