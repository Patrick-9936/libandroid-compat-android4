/*
 * libandroid-compat: bionic API-17 compatibility shims for API-24 Termux binaries
 * Internal declarations. Target: armv7a-linux-androideabi17 (bionic, Android 4.2.2).
 */
#ifndef ANDROID_COMPAT_INTERNAL_H
#define ANDROID_COMPAT_INTERNAL_H

#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif

#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>
#include <errno.h>
#include <limits.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include <sys/time.h>
#include <time.h>

/* All helper functions are static; exported API is constrained by the version script. */
#define COMPAT_EXPORT __attribute__((visibility("default")))
#define COMPAT_ASM(name) __asm__(name)

void compat_fortify_fail(const char *msg) __attribute__((noreturn, visibility("hidden")));

/* bionic API-24 locale ABI (API-17 <locale.h> has an empty struct lconv). */
struct compat_lconv {
  char *decimal_point;
  char *thousands_sep;
  char *grouping;
  char *int_curr_symbol;
  char *currency_symbol;
  char *mon_decimal_point;
  char *mon_thousands_sep;
  char *mon_grouping;
  char *positive_sign;
  char *negative_sign;
  char int_frac_digits;
  char frac_digits;
  char p_cs_precedes;
  char p_sep_by_space;
  char n_cs_precedes;
  char n_sep_by_space;
  char p_sign_posn;
  char n_sign_posn;
  char int_p_cs_precedes;
  char int_p_sep_by_space;
  char int_n_cs_precedes;
  char int_n_sep_by_space;
  char int_p_sign_posn;
  char int_n_sign_posn;
};

struct compat_locale {
  size_t mb_cur_max;
};

/* bionic API-24 statvfs ABI on 32-bit ARM. */
struct compat_statvfs {
  unsigned long f_bsize;
  unsigned long f_frsize;
  unsigned long f_blocks;
  unsigned long f_bfree;
  unsigned long f_bavail;
  unsigned long f_files;
  unsigned long f_ffree;
  unsigned long f_favail;
  unsigned long f_fsid;
  unsigned long f_flag;
  unsigned long f_namemax;
};

/* API-24 cpu_set_t helpers (layout matches API-17 kernel ABI). */
typedef struct {
  unsigned long __bits[1024 / (8 * sizeof(unsigned long))];
} compat_cpu_set_t;

/* Some libc functions we call that are not declared by API-17 headers. */
extern int __openat(int dirfd, const char *path, int flags, int mode);
extern int __fstatfs64(int fd, size_t size, struct statfs *buf);
extern int __statfs64(const char *path, size_t size, struct statfs *buf);
extern int __set_errno(int err);

static inline int compat_clamp_int(size_t v) {
  return (v > (size_t)INT_MAX) ? INT_MAX : (int)v;
}

#endif
