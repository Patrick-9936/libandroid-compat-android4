/*
 * Locale (C / C.UTF-8), multibyte/wide-character, and wide numeric support.
 * API-17 bionic's wide-char functions are byte-wise stubs and it has no
 * newlocale/uselocale/localeconv at all.  API-24 libc++ and Termux binaries
 * expect the API-24 UTF-8-capable behavior; this file provides it.
 */
#include "compat_internal.h"
#include <locale.h>
#include <wchar.h>
#include <wctype.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct compat_locale *compat_locale_t;
int wcscasecmp(const wchar_t *, const wchar_t *);
int wcsncasecmp(const wchar_t *, const wchar_t *, size_t);
#define COMPAT_LC_GLOBAL_LOCALE ((compat_locale_t)(intptr_t)-1L)
#define COMPAT_LC_ALL_MASK 0x1fff

static struct compat_locale g_c_locale = { 1 };
static struct compat_locale g_utf8_locale = { 4 };
static int g_global_utf8 = 1;

static int is_utf8_name(const char *name) {
  if (name == NULL) return 0;
  if (strstr(name, "UTF-8") || strstr(name, "UTF8") || strstr(name, "utf8") ||
      strstr(name, "utf-8")) return 1;
  return 0;
}

char *setlocale(int category, const char *locale_name) {
  if (category < 0 || category > 12) {
    errno = EINVAL;
    return NULL;
  }
  if (locale_name == NULL) {
    return (char *)(g_global_utf8 ? "C.UTF-8" : "C");
  }
  if (locale_name[0] == '\0') {
    const char *env = getenv("LC_ALL");
    if (!env || !*env) env = getenv("LC_CTYPE");
    if (!env || !*env) env = getenv("LANG");
    if (env && (strstr(env, "UTF-8") || strstr(env, "utf8") || strstr(env, "UTF8")))
      g_global_utf8 = 1;
    else if (env && (strcmp(env, "C") == 0 || strcmp(env, "POSIX") == 0))
      g_global_utf8 = 0;
    return (char *)(g_global_utf8 ? "C.UTF-8" : "C");
  }
  if (strcmp(locale_name, "C") == 0 || strcmp(locale_name, "POSIX") == 0) {
    g_global_utf8 = 0;
    return (char *)"C";
  }
  if (is_utf8_name(locale_name) || strcmp(locale_name, "en_US") == 0) {
    g_global_utf8 = is_utf8_name(locale_name) ? 1 : 0;
    return (char *)(g_global_utf8 ? "C.UTF-8" : "C");
  }
  errno = ENOENT;
  return NULL;
}

static pthread_key_t g_locale_key;
static pthread_once_t g_locale_once = PTHREAD_ONCE_INIT;
static void locale_key_init(void) { pthread_key_create(&g_locale_key, NULL); }

compat_locale_t uselocale(compat_locale_t new_locale) {
  pthread_once(&g_locale_once, locale_key_init);
  compat_locale_t old = (compat_locale_t)pthread_getspecific(g_locale_key);
  if (old == NULL) old = COMPAT_LC_GLOBAL_LOCALE;
  if (new_locale != NULL) {
    compat_locale_t store = (new_locale == COMPAT_LC_GLOBAL_LOCALE) ? NULL : new_locale;
    pthread_setspecific(g_locale_key, store);
  }
  return old;
}

compat_locale_t newlocale(int category_mask, const char *locale_name, compat_locale_t base) {
  (void)base;
  if ((category_mask & ~COMPAT_LC_ALL_MASK) != 0 || locale_name == NULL) {
    errno = EINVAL;
    return NULL;
  }
  int utf8;
  if (locale_name[0] == '\0' || strcmp(locale_name, "C") == 0 ||
      strcmp(locale_name, "POSIX") == 0) {
    utf8 = 0;
  } else if (is_utf8_name(locale_name) || strcmp(locale_name, "en_US") == 0) {
    utf8 = is_utf8_name(locale_name);
  } else {
    errno = ENOENT;
    return NULL;
  }
  struct compat_locale *l = (struct compat_locale *)malloc(sizeof(*l));
  if (l == NULL) return NULL;
  l->mb_cur_max = utf8 ? 4 : 1;
  return l;
}

compat_locale_t duplocale(compat_locale_t l) {
  if (l == COMPAT_LC_GLOBAL_LOCALE) {
    struct compat_locale *n = (struct compat_locale *)malloc(sizeof(*n));
    if (!n) return NULL;
    n->mb_cur_max = g_global_utf8 ? 4 : 1;
    return n;
  }
  if (l == NULL) {
    errno = EINVAL;
    return NULL;
  }
  struct compat_locale *n = (struct compat_locale *)malloc(sizeof(*n));
  if (!n) return NULL;
  n->mb_cur_max = l->mb_cur_max;
  return n;
}

void freelocale(compat_locale_t l) {
  if (l == NULL || l == COMPAT_LC_GLOBAL_LOCALE) return;
  if (l == &g_c_locale || l == &g_utf8_locale) return;
  free(l);
}

size_t __ctype_get_mb_cur_max(void) {
  compat_locale_t l = uselocale(NULL);
  if (l == COMPAT_LC_GLOBAL_LOCALE) return g_global_utf8 ? 4 : 1;
  return l->mb_cur_max;
}

/* ---- localeconv (API-24 struct lconv layout; API-17 header has an empty struct) ---- */

static struct compat_lconv g_lconv;
static pthread_once_t g_lconv_once = PTHREAD_ONCE_INIT;
static char g_empty[] = "";
static char g_dot[] = ".";

static void lconv_init(void) {
  g_lconv.decimal_point = g_dot;
  g_lconv.thousands_sep = g_empty;
  g_lconv.grouping = g_empty;
  g_lconv.int_curr_symbol = g_empty;
  g_lconv.currency_symbol = g_empty;
  g_lconv.mon_decimal_point = g_empty;
  g_lconv.mon_thousands_sep = g_empty;
  g_lconv.mon_grouping = g_empty;
  g_lconv.positive_sign = g_empty;
  g_lconv.negative_sign = g_empty;
  g_lconv.int_frac_digits = CHAR_MAX;
  g_lconv.frac_digits = CHAR_MAX;
  g_lconv.p_cs_precedes = CHAR_MAX;
  g_lconv.p_sep_by_space = CHAR_MAX;
  g_lconv.n_cs_precedes = CHAR_MAX;
  g_lconv.n_sep_by_space = CHAR_MAX;
  g_lconv.p_sign_posn = CHAR_MAX;
  g_lconv.n_sign_posn = CHAR_MAX;
  g_lconv.int_p_cs_precedes = CHAR_MAX;
  g_lconv.int_p_sep_by_space = CHAR_MAX;
  g_lconv.int_n_cs_precedes = CHAR_MAX;
  g_lconv.int_n_sep_by_space = CHAR_MAX;
  g_lconv.int_p_sign_posn = CHAR_MAX;
  g_lconv.int_n_sign_posn = CHAR_MAX;
}

struct lconv *localeconv(void) {
  pthread_once(&g_lconv_once, lconv_init);
  return (struct lconv *)&g_lconv;
}

/* ---- UTF-8 multibyte conversions ---- */

static int utf8_decode_one(const unsigned char *s, size_t n, uint32_t *out) {
  if (n == 0) return -2;
  unsigned char c = s[0];
  if (c < 0x80) {
    *out = c;
    return 1;
  }
  int need;
  uint32_t cp;
  if ((c & 0xE0) == 0xC0) {
    need = 2;
    cp = c & 0x1F;
    if (cp < 2) return -1; /* overlong */
  } else if ((c & 0xF0) == 0xE0) {
    need = 3;
    cp = c & 0x0F;
  } else if ((c & 0xF8) == 0xF0) {
    need = 4;
    cp = c & 0x07;
    if (cp > 4) return -1;
  } else {
    return -1;
  }
  if (n < (size_t)need) return -2;
  for (int i = 1; i < need; i++) {
    if ((s[i] & 0xC0) != 0x80) return -1;
    cp = (cp << 6) | (s[i] & 0x3F);
  }
  if ((need == 3 && cp < 0x800) || (need == 4 && cp < 0x10000)) return -1;
  if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return -1;
  *out = cp;
  return need;
}

static int utf8_encode_one(uint32_t cp, char *out) {
  if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
    errno = EILSEQ;
    return -1;
  }
  if (cp < 0x80) {
    out[0] = (char)cp;
    return 1;
  } else if (cp < 0x800) {
    out[0] = (char)(0xC0 | (cp >> 6));
    out[1] = (char)(0x80 | (cp & 0x3F));
    return 2;
  } else if (cp < 0x10000) {
    out[0] = (char)(0xE0 | (cp >> 12));
    out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
    out[2] = (char)(0x80 | (cp & 0x3F));
    return 3;
  } else {
    out[0] = (char)(0xF0 | (cp >> 18));
    out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
    out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
    out[3] = (char)(0x80 | (cp & 0x3F));
    return 4;
  }
}

size_t mbrtowc(wchar_t *pwc, const char *s, size_t n, mbstate_t *ps) {
  (void)ps;
  if (s == NULL) return 0;
  if (n == 0) return (size_t)-2;
  uint32_t cp;
  int r = utf8_decode_one((const unsigned char *)s, n, &cp);
  if (r == -1) {
    errno = EILSEQ;
    return (size_t)-1;
  }
  if (r == -2) return (size_t)-2;
  if (cp == 0) {
    if (pwc) *pwc = 0;
    return 0;
  }
  if (pwc) *pwc = (wchar_t)cp;
  return (size_t)r;
}

size_t mbrlen(const char *s, size_t n, mbstate_t *ps) {
  if (s == NULL) return 0;
  return mbrtowc(NULL, s, n, ps);
}

size_t mbsrtowcs(wchar_t *dst, const char **src, size_t len, mbstate_t *ps) {
  (void)ps;
  if (src == NULL) return 0;
  const char *s = *src;
  size_t count = 0;
  while (1) {
    if (dst && count >= len) {
      *src = s;
      return count;
    }
    uint32_t cp;
    int r = utf8_decode_one((const unsigned char *)s, strlen(s), &cp);
    if (r == -1) {
      if (dst) *src = s;
      errno = EILSEQ;
      return (size_t)-1;
    }
    if (r == -2) {
      /* truncated sequence at end of string */
      if (dst) *src = s;
      errno = EILSEQ;
      return (size_t)-1;
    }
    if (cp == 0) {
      if (dst) {
        dst[count] = 0;
        *src = NULL;
      }
      return count;
    }
    if (dst) dst[count] = (wchar_t)cp;
    count++;
    s += r;
  }
}

size_t mbsnrtowcs(wchar_t *dst, const char **src, size_t nms, size_t len, mbstate_t *ps) {
  (void)ps;
  if (src == NULL) return 0;
  const char *s = *src;
  const char *end = s + nms;
  size_t count = 0;
  while (s < end) {
    if (dst && count >= len) {
      *src = s;
      return count;
    }
    uint32_t cp;
    int r = utf8_decode_one((const unsigned char *)s, (size_t)(end - s), &cp);
    if (r == -1) {
      if (dst) *src = s;
      errno = EILSEQ;
      return (size_t)-1;
    }
    if (r == -2) {
      /* incomplete sequence within nms: consume what is there as error */
      if (dst) *src = s;
      errno = EILSEQ;
      return (size_t)-1;
    }
    if (cp == 0) {
      if (dst) {
        dst[count] = 0;
        *src = NULL;
      }
      return count;
    }
    if (dst) dst[count] = (wchar_t)cp;
    count++;
    s += r;
  }
  if (dst) *src = s;
  return count;
}

size_t mbstowcs(wchar_t *dst, const char *src, size_t len) {
  const char *s = src;
  return mbsrtowcs(dst, &s, len, NULL);
}

size_t wcrtomb(char *s, wchar_t wc, mbstate_t *ps) {
  (void)ps;
  if (s == NULL) return 1;
  return (size_t)utf8_encode_one((uint32_t)wc, s);
}

size_t wcsrtombs(char *dst, const wchar_t **src, size_t len, mbstate_t *ps) {
  (void)ps;
  if (src == NULL) return 0;
  const wchar_t *s = *src;
  size_t count = 0;
  while (1) {
    if (dst && count >= len) {
      *src = s;
      return count;
    }
    uint32_t cp = (uint32_t)*s;
    if (cp == 0) {
      if (dst) {
        dst[count] = '\0';
        *src = NULL;
      }
      return count;
    }
    char tmp[4];
    int r = utf8_encode_one(cp, tmp);
    if (r < 0) {
      if (dst) *src = s;
      return (size_t)-1;
    }
    if (dst) {
      if (count + (size_t)r > len) {
        *src = s;
        return count;
      }
      memcpy(dst + count, tmp, (size_t)r);
    }
    count += (size_t)r;
    s++;
  }
}

size_t wcsnrtombs(char *dst, const wchar_t **src, size_t nwc, size_t len, mbstate_t *ps) {
  (void)ps;
  if (src == NULL) return 0;
  const wchar_t *s = *src;
  size_t count = 0;
  size_t n = 0;
  while (n < nwc) {
    if (dst && count >= len) {
      *src = s;
      return count;
    }
    uint32_t cp = (uint32_t)*s;
    if (cp == 0) {
      if (dst) {
        dst[count] = '\0';
        *src = NULL;
      }
      return count;
    }
    char tmp[4];
    int r = utf8_encode_one(cp, tmp);
    if (r < 0) {
      if (dst) *src = s;
      return (size_t)-1;
    }
    if (dst && count + (size_t)r > len) {
      *src = s;
      return count;
    }
    if (dst) memcpy(dst + count, tmp, (size_t)r);
    count += (size_t)r;
    s++;
    n++;
  }
  if (dst) *src = s;
  return count;
}

size_t wcstombs(char *dst, const wchar_t *src, size_t len) {
  const wchar_t *s = src;
  return wcsrtombs(dst, &s, len, NULL);
}

int mbtowc(wchar_t *pwc, const char *s, size_t n) {
  if (s == NULL) return 0;
  if (n == 0) return -1;
  if (*s == '\0') {
    if (pwc) *pwc = 0;
    return 0;
  }
  uint32_t cp;
  int r = utf8_decode_one((const unsigned char *)s, n, &cp);
  if (r < 0) {
    errno = EILSEQ;
    return -1;
  }
  if (pwc) *pwc = (wchar_t)cp;
  return r;
}

int wctomb(char *s, wchar_t wc) {
  if (s == NULL) return 0;
  int r = utf8_encode_one((uint32_t)wc, s);
  return r;
}

/* C11 char32_t functions (char32_t == uint32_t on Android). */
uint32_t mbrtoc32(uint32_t *pc32, const char *s, size_t n, mbstate_t *ps) {
  if (s == NULL) return 0;
  if (n == 0) return (uint32_t)-2;
  uint32_t cp;
  int r = utf8_decode_one((const unsigned char *)s, n, &cp);
  if (r == -1) {
    errno = EILSEQ;
    return (uint32_t)-1;
  }
  if (r == -2) return (uint32_t)-2;
  if (cp == 0) {
    if (pc32) *pc32 = 0;
    return 0;
  }
  if (pc32) *pc32 = cp;
  return (uint32_t)r;
  (void)ps;
}

size_t c32rtomb(char *s, uint32_t c32, mbstate_t *ps) {
  (void)ps;
  if (s == NULL) return 1;
  int r = utf8_encode_one(c32, s);
  return (r < 0) ? (size_t)-1 : (size_t)r;
}

/* ---- *_l locale variants ---- */

int strcoll_l(const char *a, const char *b, compat_locale_t l) {
  (void)l;
  return strcmp(a, b);
}

size_t strxfrm_l(char *dst, const char *src, size_t n, compat_locale_t l) {
  (void)l;
  size_t len = strlen(src);
  if (n > 0) {
    size_t cpy = len < n - 1 ? len : n - 1;
    memcpy(dst, src, cpy);
    dst[cpy] = '\0';
  }
  return len;
}

int strcasecmp_l(const char *a, const char *b, compat_locale_t l) {
  (void)l;
  return strcasecmp(a, b);
}

int strncasecmp_l(const char *a, const char *b, size_t n, compat_locale_t l) {
  (void)l;
  return strncasecmp(a, b, n);
}

int strcoll(const char *a, const char *b) {
  return strcmp(a, b);
}

char *strerror_l(int err, compat_locale_t l) {
  (void)l;
  return strerror(err);
}

size_t strftime_l(char *s, size_t max, const char *fmt, const struct tm *tm, compat_locale_t l) {
  (void)l;
  return strftime(s, max, fmt, tm);
}

int wcscoll_l(const wchar_t *a, const wchar_t *b, compat_locale_t l) {
  (void)l;
  return wcscoll(a, b);
}

size_t wcsxfrm_l(wchar_t *dst, const wchar_t *src, size_t n, compat_locale_t l) {
  (void)l;
  return wcsxfrm(dst, src, n);
}

int wcscasecmp_l(const wchar_t *a, const wchar_t *b, compat_locale_t l) {
  (void)l;
  return wcscasecmp(a, b);
}

int wcsncasecmp_l(const wchar_t *a, const wchar_t *b, size_t n, compat_locale_t l) {
  (void)l;
  return wcsncasecmp(a, b, n);
}

/* wide character classification _l variants (ASCII + basic Latin-1) */
static int wc_is_ascii_space(uint32_t c) {
  return c == ' ' || (c >= '\t' && c <= '\r');
}
static int wc_is_ascii_digit(uint32_t c) { return c >= '0' && c <= '9'; }
static int wc_is_ascii_upper(uint32_t c) { return c >= 'A' && c <= 'Z'; }
static int wc_is_ascii_lower(uint32_t c) { return c >= 'a' && c <= 'z'; }
static int wc_is_ascii_alpha(uint32_t c) { return wc_is_ascii_upper(c) || wc_is_ascii_lower(c); }
static int wc_is_ascii_xdigit(uint32_t c) {
  return wc_is_ascii_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}
static int wc_is_ctrl(uint32_t c) {
  return c < 0x20 || (c >= 0x7f && c < 0xa0);
}
static int wc_is_space(uint32_t c) {
  return wc_is_ascii_space(c) || c == 0x85 || c == 0xa0 || c == 0x1680 ||
         (c >= 0x2000 && c <= 0x200a) || c == 0x2028 || c == 0x2029 || c == 0x202f ||
         c == 0x205f || c == 0x3000;
}
static int wc_is_lower(uint32_t c) {
  return wc_is_ascii_lower(c) || (c >= 0xdf && c <= 0xf6) || (c >= 0xf8 && c <= 0xff);
}
static int wc_is_upper(uint32_t c) {
  return wc_is_ascii_upper(c) || (c >= 0xc0 && c <= 0xd6) || (c >= 0xd8 && c <= 0xde);
}
static int wc_is_alpha(uint32_t c) {
  return wc_is_ascii_alpha(c) || (c >= 0xc0 && c <= 0xff && c != 0xd7 && c != 0xf7) || c >= 0x100;
}
static int wc_is_print(uint32_t c) {
  if (c < 0x20 || (c >= 0x7f && c < 0xa0)) return 0;
  return c <= 0x10ffff;
}

#define DEF_ISW_L(name, body) \
  int name(wint_t wc, compat_locale_t l) { (void)l; uint32_t c = (uint32_t)wc; body; }
DEF_ISW_L(iswalpha_l, return wc_is_alpha(c))
DEF_ISW_L(iswblank_l, return c == ' ' || c == '\t' || c == 0xa0)
DEF_ISW_L(iswcntrl_l, return wc_is_ctrl(c))
DEF_ISW_L(iswdigit_l, return wc_is_ascii_digit(c))
DEF_ISW_L(iswlower_l, return wc_is_lower(c))
DEF_ISW_L(iswprint_l, return wc_is_print(c))
DEF_ISW_L(iswpunct_l, return wc_is_print(c) && !wc_is_alpha(c) && !wc_is_ascii_digit(c) && !wc_is_space(c))
DEF_ISW_L(iswspace_l, return wc_is_space(c))
DEF_ISW_L(iswupper_l, return wc_is_upper(c))
DEF_ISW_L(iswxdigit_l, return wc_is_ascii_xdigit(c))
DEF_ISW_L(iswalnum_l, return wc_is_alpha(c) || wc_is_ascii_digit(c))
DEF_ISW_L(iswgraph_l, return wc_is_print(c) && !wc_is_space(c))

wint_t towlower_l(wint_t wc, compat_locale_t l) {
  (void)l;
  uint32_t c = (uint32_t)wc;
  if (wc_is_ascii_upper(c)) return (wint_t)(c + 32);
  if (c >= 0xc0 && c <= 0xde && c != 0xd7) return (wint_t)(c + 32);
  return wc;
}

wint_t towupper_l(wint_t wc, compat_locale_t l) {
  (void)l;
  uint32_t c = (uint32_t)wc;
  if (wc_is_ascii_lower(c)) return (wint_t)(c - 32);
  if (c >= 0xe0 && c <= 0xfe && c != 0xf7) return (wint_t)(c - 32);
  return wc;
}

/* ---- numeric conversions with locale argument ---- */

long long strtoll_l(const char *s, char **end, int base, compat_locale_t l) {
  (void)l;
  return strtoll(s, end, base);
}

unsigned long long strtoull_l(const char *s, char **end, int base, compat_locale_t l) {
  (void)l;
  return strtoull(s, end, base);
}

long double strtold_l(const char *s, char **end, compat_locale_t l) {
  (void)l;
  return (long double)strtod(s, end);
}

float strtof_l(const char *s, char **end, compat_locale_t l) {
  (void)l;
  return (float)strtod(s, end);
}

/* ---- wide numeric conversions (API-24 symbols absent in API-17) ---- */

static char *wcs_to_ascii(const wchar_t *s) {
  size_t len = wcslen(s);
  char *buf = (char *)malloc(len + 1);
  if (buf == NULL) return NULL;
  for (size_t i = 0; i <= len; i++) {
    uint32_t c = (uint32_t)s[i];
    buf[i] = (c < 0x80) ? (char)c : '\x01';
  }
  return buf;
}

static long double wc_strtold(const wchar_t *nptr, wchar_t **endptr) {
  char *buf = wcs_to_ascii(nptr);
  if (buf == NULL) {
    if (endptr) *endptr = (wchar_t *)nptr;
    return 0.0;
  }
  char *end = NULL;
  double v = strtod(buf, &end);
  if (endptr) *endptr = (wchar_t *)(nptr + (end - buf));
  free(buf);
  return (long double)v;
}

double wcstod(const wchar_t *nptr, wchar_t **endptr) {
  return (double)wc_strtold(nptr, endptr);
}

float wcstof(const wchar_t *nptr, wchar_t **endptr) {
  return (float)wc_strtold(nptr, endptr);
}

long double wcstold(const wchar_t *nptr, wchar_t **endptr) {
  return wc_strtold(nptr, endptr);
}

static long long wc_strtoll_impl(const wchar_t *nptr, wchar_t **endptr, int base) {
  char *buf = wcs_to_ascii(nptr);
  if (buf == NULL) {
    if (endptr) *endptr = (wchar_t *)nptr;
    return 0;
  }
  char *end = NULL;
  long long v = strtoll(buf, &end, base);
  if (endptr) *endptr = (wchar_t *)(nptr + (end - buf));
  free(buf);
  return v;
}

long long wcstoll(const wchar_t *nptr, wchar_t **endptr, int base) {
  return wc_strtoll_impl(nptr, endptr, base);
}

unsigned long long wcstoull(const wchar_t *nptr, wchar_t **endptr, int base) {
  char *buf = wcs_to_ascii(nptr);
  if (buf == NULL) {
    if (endptr) *endptr = (wchar_t *)nptr;
    return 0;
  }
  char *end = NULL;
  unsigned long long v = strtoull(buf, &end, base);
  if (endptr) *endptr = (wchar_t *)(nptr + (end - buf));
  free(buf);
  return v;
}

long wcstol(const wchar_t *nptr, wchar_t **endptr, int base) {
  return (long)wc_strtoll_impl(nptr, endptr, base);
}

unsigned long wcstoul(const wchar_t *nptr, wchar_t **endptr, int base) {
  char *buf = wcs_to_ascii(nptr);
  if (buf == NULL) return 0;
  char *end = NULL;
  unsigned long v = strtoul(buf, &end, base);
  if (endptr) *endptr = (wchar_t *)(nptr + (end - buf));
  free(buf);
  return v;
}
