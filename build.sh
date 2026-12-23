#!/bin/sh
# Build libandroid-compat.so for ARMv7 / Android 4.2.2 (API 17).
#
# Requires:
#   clang with the ARM backend (tested with clang 18 and 21)
#   ld.lld (LLVM linker)
#   python3 (only to fetch the API-17 sysroot if missing)
#
# The API-17 sysroot is downloaded on demand into ./api17-sysroot from
# the official NDK r10e archive; set SYSROOT=/path to reuse an existing one.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
SYSROOT=${SYSROOT:-"$ROOT/api17-sysroot"}
BUILD=${BUILD_DIR:-"$ROOT/build"}
CC=${CC:-clang}
LD=${LD:-ld.lld}

if [ ! -f "$SYSROOT/libc.so" ] || [ ! -f "$SYSROOT/include/stdio.h" ]; then
  echo "build: API-17 sysroot not found at $SYSROOT, fetching..."
  python3 "$ROOT/scripts/fetch_api17_sysroot.py" --out "$SYSROOT"
fi

rm -rf "$BUILD"
mkdir -p "$BUILD/obj"

# The shim is a standalone DSO linked only against API-17 bionic stubs.
# -fno-stack-protector avoids pulling in __stack_chk_* (API-17 has them, but
# keeping the DSO self-contained reduces surface); -fPIC is required for a DSO.
#
# NEON-free: the SM-T110 / API-17 ARM CPU exposes VFPv3-D16 but no NEON.
# -mfpu=vfpv3-d16 selects VFP only (clang's driver passes -neon by default
# only for NEON FPUs; -mno-neon is rejected by clang as an unused flag), and
# -fno-vectorize/-fno-slp-vectorize disable auto-vectorization.  The
# mapping-aware check_neon.py scan runs in CI and must report 0 NEON.
for src in "$ROOT"/src/*.c "$ROOT"/src/*.S; do
  name=$(basename "$src")
  obj="$BUILD/obj/$name.o"
  vecflags=""
  case "$src" in
    *.c) vecflags="-fno-vectorize -fno-slp-vectorize" ;;
  esac
  # shellcheck disable=SC2086
  "$CC" --target=armv7a-linux-androideabi17 \
    -march=armv7-a -mfloat-abi=softfp -mfpu=vfpv3-d16 \
    $vecflags \
    -fPIC -O2 -fno-stack-protector \
    -isystem "$SYSROOT/include" -I "$ROOT/src" \
    -c "$src" -o "$obj"
done

# Link directly with ld.lld (avoiding driver-injected host rpaths/defaults).
# --hash-style=both is mandatory: Android 4.2.2's linker only understands
# DT_HASH (SysV), while newer bionic also understands DT_GNU_HASH.
# The LIBC version script gives versioned imports (e.g. __register_atfork@LIBC)
# a matching @@LIBC definition on linkers that support symbol versioning.
"$LD" -m armelf_linux_eabi -shared \
  -soname libandroid-compat.so \
  --version-script="$ROOT/src/libandroid-compat.map" \
  --hash-style=both \
  -z relro -z max-page-size=4096 --no-rosegment \
  -L"$SYSROOT" "$BUILD"/obj/*.o \
  -lc -lm -ldl -llog \
  -o "$BUILD/libandroid-compat.so"

python3 "$ROOT/scripts/verify_shim.py" \
  --shim "$BUILD/libandroid-compat.so" \
  --sysroot "$SYSROOT" \
  --api-exports "$ROOT/data/api-exports/17" \
  --expected "$ROOT/data/shim-symbols.txt"

echo "build: OK: $BUILD/libandroid-compat.so ($(wc -c < "$BUILD/libandroid-compat.so") bytes)"
