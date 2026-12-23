/*
 * String, numeric, random, and thread-exit helpers.
 */
#include "compat_internal.h"
#include <sys/vfs.h>
#include <pthread.h>
#include <wchar.h>
#include <inttypes.h>

void compat_fortify_fail(const char *msg) {
  static const char prefix[] = "libandroid-compat: fortify check failed: ";
  ssize_t r;
  r = write(2, prefix, sizeof(prefix) - 1);
  (void)r;
  if (msg) {
    r = write(2, msg, strlen(msg));
    (void)r;
  }
  r = write(2, "\n", 1);
  (void)r;
  abort();
}

/* ---- plain string functions missing from API 17 ---- */

char *stpcpy(char *dest, const char *src) {
  while ((*dest = *src) != '\0') {
    dest++;
    src++;
  }
  return dest;
}

char *stpncpy(char *dest, const char *src, size_t n) {
  size_t i = 0;
  for (; i < n && src[i] != '\0'; i++) dest[i] = src[i];
  char *end = dest + i;
  for (; i < n; i++) dest[i] = '\0';
  return end;
}

char *strchrnul(const char *s, int c) {
  char ch = (char)c;
  while (*s != '\0' && *s != ch) s++;
  return (char *)s;
}

char *__strchrnul(const char *s, int c) COMPAT_ASM("__strchrnul");
char *__strchrnul(const char *s, int c) {
  return strchrnul(s, c);
}

wchar_t *wmempcpy(wchar_t *dest, const wchar_t *src, size_t n) {
  while (n--) *dest++ = *src++;
  return dest;
}

const char *__gnu_basename(const char *path) {
  const char *last_slash = strrchr(path, '/');
  return last_slash ? last_slash + 1 : path;
}

char *__gnu_strerror_r(int errnum, char *buf, size_t buflen) {
  if (buflen == 0) return (char *)"";
  int rc = strerror_r(errnum, buf, buflen);
  if (rc != 0) {
    /* API-17 bionic's strerror_r always fills buf; guard against odd returns. */
    if (buf[0] == '\0') {
      static const char unknown[] = "Unknown error";
      size_t n = sizeof(unknown);
      if (n > buflen) n = buflen;
      memcpy(buf, unknown, n);
      buf[buflen - 1] = '\0';
    }
  }
  return buf;
}

/* ---- numeric conversions ---- */

double strtod(const char *, char **);
long double __gnu_strtod(const char *nptr, char **endptr) COMPAT_ASM("__gnu_strtod");
long double __gnu_strtod(const char *nptr, char **endptr) {
  return (long double)strtod(nptr, endptr);
}

double compat_atof(const char *nptr) COMPAT_ASM("atof");
double compat_atof(const char *nptr) {
  return strtod(nptr, NULL);
}

/* API-17 <stdlib.h> makes strtof a static inline; bind our definition to the symbol. */
float compat_strtof(const char *nptr, char **endptr) COMPAT_ASM("strtof");
float compat_strtof(const char *nptr, char **endptr) {
  return (float)strtod(nptr, endptr);
}

long double strtold(const char *nptr, char **endptr) {
  return (long double)strtod(nptr, endptr);
}

/* ---- random()/rand_r() ---- */

int rand_r(unsigned int *seed) {
  unsigned int next = *seed;
  int result;
  next *= 1103515245u;
  next += 12345u;
  result = (int)((next >> 16) & 0x7ff);
  next *= 1103515245u;
  next += 12345u;
  result <<= 10;
  result ^= (int)((next >> 16) & 0x3ff);
  next *= 1103515245u;
  next += 12345u;
  result <<= 10;
  result ^= (int)((next >> 16) & 0x3ff);
  *seed = next;
  return result;
}

/* BSD random() additive feedback generator, 31 words. */
static int32_t random_state[31];
static int random_fptr = 3;
static int random_rptr = 0;
static int random_init = 0;

static void compat_srandom_impl(unsigned int seed) {
  if (seed == 0) seed = 1;
  random_state[0] = (int32_t)seed;
  for (int i = 1; i < 31; i++) {
    long long hi = random_state[i - 1] / 127773;
    long long lo = random_state[i - 1] % 127773;
    long long word = 16807 * lo - 2836 * hi;
    if (word < 0) word += 2147483647;
    random_state[i] = (int32_t)word;
  }
  random_fptr = 3;
  random_rptr = 0;
  random_init = 1;
}

static int32_t compat_random_next(void) {
  if (!random_init) compat_srandom_impl(1);
  random_state[random_fptr] += random_state[random_rptr];
  int32_t result = (int32_t)((uint32_t)random_state[random_fptr] >> 1);
  if (++random_fptr >= 31) random_fptr = 0;
  if (++random_rptr >= 31) random_rptr = 0;
  return result;
}

long int compat_random(void) COMPAT_ASM("random");
long int compat_random(void) {
  return (long int)compat_random_next();
}

void compat_srandom(unsigned int seed) COMPAT_ASM("srandom");
void compat_srandom(unsigned int seed) {
  compat_srandom_impl(seed);
}

/* ---- intmax ---- */

imaxdiv_t imaxdiv(intmax_t numer, intmax_t denom) {
  imaxdiv_t r;
  r.quot = numer / denom;
  r.rem = numer % denom;
  return r;
}

/* ---- entropy ---- */

static int compat_urandom_fd = -1;

static int compat_urandom(void *buf, size_t len) {
  unsigned char *p = (unsigned char *)buf;
  if (compat_urandom_fd < 0) {
    int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (fd < 0) fd = open("/dev/urandom", O_RDONLY);
    if (fd < 0) return -1;
    compat_urandom_fd = fd;
  }
  while (len > 0) {
    ssize_t n = read(compat_urandom_fd, p, len);
    if (n < 0) {
      if (errno == EINTR) continue;
      return -1;
    }
    if (n == 0) return -1;
    p += n;
    len -= (size_t)n;
  }
  return 0;
}

void arc4random_buf(void *buf, size_t n) {
  if (compat_urandom(buf, n) == 0) return;
  /* Extremely unlikely fallback: mix time/pid with an LCG. */
  static uint32_t state;
  if (state == 0) state = (uint32_t)time(NULL) ^ ((uint32_t)getpid() << 16) ^ 0x9e3779b9u;
  unsigned char *p = (unsigned char *)buf;
  for (size_t i = 0; i < n; i++) {
    state = state * 1664525u + 1013904223u;
    p[i] = (unsigned char)(state >> 24);
  }
}

uint32_t arc4random(void) {
  uint32_t v = 0;
  arc4random_buf(&v, sizeof(v));
  return v;
}

uint32_t arc4random_uniform(uint32_t upper_bound) {
  if (upper_bound < 2) return 0;
  uint32_t min = (uint32_t)(-upper_bound) % upper_bound;
  for (;;) {
    uint32_t r = arc4random();
    if (r >= min) return r % upper_bound;
  }
}

int getentropy(void *buffer, size_t length) {
  if (length > 256) {
    errno = EIO;
    return -1;
  }
  if (compat_urandom(buffer, length) != 0) {
    arc4random_buf(buffer, length);
  }
  return 0;
}

void explicit_bzero(void *s, size_t n) {
  volatile unsigned char *p = (volatile unsigned char *)s;
  while (n--) *p++ = 0;
  __asm__ __volatile__("" : : "r"(s) : "memory");
}

/* ---- thread_local destructors (__cxa_thread_atexit_impl) ---- */

struct compat_tls_dtor {
  struct compat_tls_dtor *next;
  void (*func)(void *);
  void *obj;
  void *dso;
};

static pthread_key_t compat_tls_key;
static pthread_once_t compat_tls_once = PTHREAD_ONCE_INIT;

static void compat_run_tls_dtors(void *ptr) {
  struct compat_tls_dtor *list = (struct compat_tls_dtor *)ptr;
  while (list != NULL) {
    struct compat_tls_dtor *node = list;
    list = node->next;
    node->func(node->obj);
    free(node);
  }
}

static void compat_tls_key_init(void) {
  pthread_key_create(&compat_tls_key, compat_run_tls_dtors);
}

int __cxa_thread_atexit_impl(void (*func)(void *), void *obj, void *dso_handle) {
  pthread_once(&compat_tls_once, compat_tls_key_init);
  struct compat_tls_dtor *node = (struct compat_tls_dtor *)malloc(sizeof(*node));
  if (node == NULL) return -1;
  node->func = func;
  node->obj = obj;
  node->dso = dso_handle;
  node->next = (struct compat_tls_dtor *)pthread_getspecific(compat_tls_key);
  pthread_setspecific(compat_tls_key, node);
  return 0;
}
