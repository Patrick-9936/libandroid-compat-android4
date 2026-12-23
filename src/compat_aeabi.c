/*
 * ARM EABI integer division helpers.
 *
 * A DSO linked against API-17 bionic cannot rely on libgcc/libclang_rt being
 * linked in: the prebuilt Termux binaries carry their own helpers, but our
 * shim is a standalone DSO.  These implementations are hidden so they are
 * used only inside libandroid-compat.so and never interpose on the process.
 *
 * They deliberately avoid C's '/' and '%' operators (which clang would lower
 * back into calls to these very symbols on ARMv7 without hardware divide).
 * The 64-bit pair helpers use the AAPCS register-pair ABI (r0:r1 quotient,
 * r2:r3 remainder) via small assembly wrappers in compat_aeabi.S.
 */
#include <stdint.h>

#define COMPAT_HIDDEN __attribute__((visibility("hidden"), used))

static uint64_t compat_udivmod64(uint64_t num, uint64_t den, uint64_t *rem) {
  if (den == 0) {
    if (rem) *rem = 0;
    return 0;
  }
  uint64_t q = 0;
  uint64_t r = 0;
  for (int i = 63; i >= 0; --i) {
    uint64_t carry = r >> 63;
    r = (r << 1) | ((num >> i) & 1ULL);
    if (carry || r >= den) {
      r -= den;
      q |= (uint64_t)1 << i;
    }
  }
  if (rem) *rem = r;
  return q;
}

static uint64_t compat_uabs64(int64_t v) {
  if (v < 0) return (uint64_t)(-(v + 1)) + 1ULL;
  return (uint64_t)v;
}

COMPAT_HIDDEN unsigned __aeabi_uidiv(unsigned num, unsigned den) {
  return (unsigned)compat_udivmod64((uint64_t)num, (uint64_t)den, 0);
}

/* AAPCS: 64-bit result in r0:r1 == quotient in r0, remainder in r1. */
COMPAT_HIDDEN uint64_t __aeabi_uidivmod(unsigned num, unsigned den) {
  uint64_t rem = 0;
  uint64_t q = compat_udivmod64((uint64_t)num, (uint64_t)den, &rem);
  return ((uint64_t)(uint32_t)rem << 32) | (uint32_t)q;
}

COMPAT_HIDDEN int __aeabi_idiv(int num, int den) {
  uint64_t an = num < 0 ? compat_uabs64((int64_t)num) : (uint64_t)(unsigned)num;
  uint64_t ad = den < 0 ? compat_uabs64((int64_t)den) : (uint64_t)(unsigned)den;
  uint64_t q = compat_udivmod64(an, ad, 0);
  if ((num < 0) != (den < 0)) q = 0 - q;
  return (int)(uint32_t)q;
}

COMPAT_HIDDEN uint64_t __aeabi_idivmod(int num, int den) {
  uint64_t an = num < 0 ? compat_uabs64((int64_t)num) : (uint64_t)(unsigned)num;
  uint64_t ad = den < 0 ? compat_uabs64((int64_t)den) : (uint64_t)(unsigned)den;
  uint64_t rem = 0;
  uint64_t q = compat_udivmod64(an, ad, &rem);
  if ((num < 0) != (den < 0)) q = 0 - q;
  if (num < 0) rem = 0 - rem;
  return ((uint64_t)(uint32_t)rem << 32) | (uint32_t)q;
}

/* Called by the assembly wrappers: uint64_t n in r0:r1, uint64_t d in r2:r3. */
COMPAT_HIDDEN uint64_t compat_udiv64(uint64_t num, uint64_t den) {
  return compat_udivmod64(num, den, 0);
}

COMPAT_HIDDEN uint64_t compat_urem64(uint64_t num, uint64_t den) {
  uint64_t rem = 0;
  compat_udivmod64(num, den, &rem);
  return rem;
}

COMPAT_HIDDEN int64_t compat_sdiv64(int64_t num, int64_t den) {
  uint64_t q = compat_udivmod64(compat_uabs64(num), compat_uabs64(den), 0);
  if ((num < 0) != (den < 0)) q = 0 - q;
  return (int64_t)q;
}

COMPAT_HIDDEN int64_t compat_srem64(int64_t num, int64_t den) {
  uint64_t rem = 0;
  compat_udivmod64(compat_uabs64(num), compat_uabs64(den), &rem);
  if (num < 0) rem = 0 - rem;
  return (int64_t)rem;
}
