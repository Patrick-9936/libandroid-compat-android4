#!/bin/sh
# Cross-compile and link the ARMv7 wrapper reference test against the built
# libandroid-compat.so.  This is a static/link-time test only (no bionic
# runtime on the CI host); --no-undefined makes lld fail if any wrapper symbol
# is missing from the shim or API-17 stubs.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
SYSROOT=${SYSROOT:-"$ROOT/api17-sysroot"}
BUILD=${BUILD_DIR:-"$ROOT/build"}
CC=${CC:-clang}
LD=${LD:-ld.lld}

if [ ! -f "$BUILD/libandroid-compat.so" ]; then
  echo "link_test: $BUILD/libandroid-compat.so missing; run ./build.sh first" >&2
  exit 1
fi

mkdir -p "$BUILD/tests"
"$CC" --target=armv7a-linux-androideabi17 \
  -march=armv7-a -mfloat-abi=softfp -mfpu=vfpv3-d16 \
  -fno-vectorize -fno-slp-vectorize \
  -fPIC -O2 -fno-stack-protector \
  -isystem "$SYSROOT/include" -I "$ROOT/src" \
  -c "$ROOT/tests/compat_link_test.c" -o "$BUILD/tests/compat_link_test.o"

"$LD" -m armelf_linux_eabi -shared --no-undefined \
  -soname compat-link-test.so \
  -L"$SYSROOT" \
  -o "$BUILD/tests/compat-link-test.so" \
  "$BUILD/tests/compat_link_test.o" \
  "$BUILD/libandroid-compat.so" \
  -lc -lm -ldl -llog

if ! readelf -d "$BUILD/tests/compat-link-test.so" | grep -q 'libandroid-compat.so'; then
  echo "link_test: FAIL: compat-link-test.so has no DT_NEEDED libandroid-compat.so" >&2
  exit 1
fi
refs=$(grep -c '^COMPAT_REF(' "$ROOT/tests/compat_link_test.c")
echo "link_test: OK: compat-link-test.so links $refs wrapper refs against libandroid-compat.so (--no-undefined)"
