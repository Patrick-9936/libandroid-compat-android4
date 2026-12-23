/*
 * stdio, dirent, and large-file wrappers.
 */
#include "compat_internal.h"
#include <stdio.h>
#include <string.h>
#include <dirent.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <asm/unistd.h>

/* ---- API-24 stdio globals (API 17 only exports __sF[]) ---- */
#undef stdin
#undef stdout
#undef stderr
FILE *stdin = &__sF[0];
FILE *stdout = &__sF[1];
FILE *stderr = &__sF[2];

/* ---- glibc stdio_ext compatibility ---- */

size_t __fpending(FILE *fp) {
  if (fp == NULL) return 0;
  if ((fp->_flags & __SWR) == 0) return 0;
  if (fp->_p == NULL || fp->_bf._base == NULL) return 0;
  return (size_t)(fp->_p - fp->_bf._base);
}

int __fpurge(FILE *fp) {
  if (fp == NULL || fp->_flags == 0) {
    errno = EBADF;
    return EOF;
  }
  fp->_p = fp->_bf._base;
  fp->_r = 0;
  fp->_w = (fp->_flags & (__SLBF | __SNBF)) ? 0 : fp->_bf._size;
  fp->_ur = 0;
  return 0;
}

int __fsetlocking(FILE *fp, int type) {
  (void)fp;
  (void)type;
  return 0; /* FSETLOCKING_INTERNAL was the previous (and only) mode */
}

void clearerr_unlocked(FILE *fp) { clearerr(fp); }
int feof_unlocked(FILE *fp) { return feof(fp); }
int ferror_unlocked(FILE *fp) { return ferror(fp); }
int fileno_unlocked(FILE *fp) { return fileno(fp); }
int fflush_unlocked(FILE *fp) { return fflush(fp); }
int fgetc_unlocked(FILE *fp) { return fgetc(fp); }
int fputc_unlocked(int c, FILE *fp) { return fputc(c, fp); }
char *fgets_unlocked(char *s, int n, FILE *fp) { return fgets(s, n, fp); }
int fputs_unlocked(const char *s, FILE *fp) { return fputs(s, fp); }
size_t fread_unlocked(void *p, size_t s, size_t n, FILE *fp) { return fread(p, s, n, fp); }
size_t fwrite_unlocked(const void *p, size_t s, size_t n, FILE *fp) { return fwrite(p, s, n, fp); }

/* ---- getdelim/getline (API 18+) ---- */

ssize_t getdelim(char **lineptr, size_t *n, int delim, FILE *stream) {
  if (lineptr == NULL || n == NULL || stream == NULL) {
    errno = EINVAL;
    return -1;
  }
  if (*lineptr == NULL || *n == 0) {
    size_t cap = 128;
    char *p = (char *)malloc(cap);
    if (p == NULL) {
      errno = ENOMEM;
      return -1;
    }
    *lineptr = p;
    *n = cap;
  }
  size_t len = 0;
  int c;
  while ((c = fgetc(stream)) != EOF) {
    if (len + 2 > *n) {
      size_t newn = *n * 2;
      if (newn < len + 2) newn = len + 2;
      char *p = (char *)realloc(*lineptr, newn);
      if (p == NULL) {
        errno = ENOMEM;
        return -1;
      }
      *lineptr = p;
      *n = newn;
    }
    (*lineptr)[len++] = (char)c;
    if (c == delim) break;
  }
  if (len == 0 && c == EOF) return -1;
  (*lineptr)[len] = '\0';
  return (ssize_t)len;
}

ssize_t getline(char **lineptr, size_t *n, FILE *stream) {
  return getdelim(lineptr, n, '\n', stream);
}

/* ---- dprintf/vdprintf (API 21+) ---- */

int vdprintf(int fd, const char *fmt, va_list ap) {
  char stackbuf[512];
  va_list copy;
  va_copy(copy, ap);
  int need = vsnprintf(stackbuf, sizeof(stackbuf), fmt, copy);
  va_end(copy);
  if (need < 0) return need;
  char *buf = stackbuf;
  size_t buflen = (size_t)need;
  if ((size_t)need >= sizeof(stackbuf)) {
    buf = (char *)malloc((size_t)need + 1);
    if (buf == NULL) {
      errno = ENOMEM;
      return -1;
    }
    va_copy(copy, ap);
    vsnprintf(buf, (size_t)need + 1, fmt, copy);
    va_end(copy);
  }
  size_t off = 0;
  while (off < buflen) {
    ssize_t w = write(fd, buf + off, buflen - off);
    if (w < 0) {
      if (errno == EINTR) continue;
      if (buf != stackbuf) free(buf);
      return -1;
    }
    off += (size_t)w;
  }
  if (buf != stackbuf) free(buf);
  return need;
}

int dprintf(int fd, const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int r = vdprintf(fd, fmt, ap);
  va_end(ap);
  return r;
}

/* ---- fmemopen / open_memstream using API-17 funopen() ---- */

struct memstream_cookie {
  char *buf;
  size_t cap;   /* allocated capacity (fmemopen: fixed user size) */
  size_t size;  /* logical size of written/readable content */
  size_t pos;
  int can_read;
  int can_write;
  int append;
  int owned;
  char **user_buf;
  size_t *user_size;
};

static int ms_write(void *cookie, const char *data, int len) {
  struct memstream_cookie *c = (struct memstream_cookie *)cookie;
  if (!c->can_write || len < 0) {
    errno = EBADF;
    return -1;
  }
  if (len == 0) return 0;
  size_t n = (size_t)len;
  if (c->user_buf != NULL) {
    /* open_memstream: grow dynamically, maintain NUL terminator */
    size_t end = c->pos + n;
    if (end + 1 > c->cap) {
      size_t newcap = c->cap ? c->cap : 64;
      while (newcap < end + 1) newcap *= 2;
      char *p = (char *)realloc(c->buf, newcap);
      if (p == NULL) {
        errno = ENOMEM;
        return -1;
      }
      memset(p + c->cap, 0, newcap - c->cap);
      c->buf = p;
      c->cap = newcap;
    }
    if (c->pos > c->size) {
      memset(c->buf + c->size, 0, c->pos - c->size);
    }
    memcpy(c->buf + c->pos, data, n);
    c->pos = end;
    if (end > c->size) c->size = end;
    c->buf[c->size] = '\0';
    *c->user_buf = c->buf;
    *c->user_size = c->size;
    return len;
  }
  if (c->append) {
    c->pos = c->size;
  }
  if (c->pos >= c->cap) return 0;
  size_t avail = c->cap - c->pos;
  if (n > avail) n = avail;
  memcpy(c->buf + c->pos, data, n);
  c->pos += n;
  if (c->pos > c->size) c->size = c->pos;
  if (c->size < c->cap) c->buf[c->size] = '\0';
  return (int)n;
}

static int ms_read(void *cookie, char *data, int len) {
  struct memstream_cookie *c = (struct memstream_cookie *)cookie;
  if (!c->can_read || len < 0) {
    errno = EBADF;
    return -1;
  }
  if (c->pos >= c->size) return 0;
  size_t avail = c->size - c->pos;
  size_t n = (len < 0) ? 0 : (size_t)len;
  if (n > avail) n = avail;
  memcpy(data, c->buf + c->pos, n);
  c->pos += n;
  return (int)n;
}

static fpos_t ms_seek(void *cookie, fpos_t off, int whence) {
  struct memstream_cookie *c = (struct memstream_cookie *)cookie;
  int64_t base;
  if (whence == SEEK_SET) base = 0;
  else if (whence == SEEK_CUR) base = (int64_t)c->pos;
  else if (whence == SEEK_END) base = (int64_t)c->size;
  else {
    errno = EINVAL;
    return (fpos_t)-1;
  }
  int64_t np = base + (int64_t)off;
  if (np < 0 || (uint64_t)np > (uint64_t)c->cap) {
    errno = EINVAL;
    return (fpos_t)-1;
  }
  c->pos = (size_t)np;
  return (fpos_t)c->pos;
}

static int ms_close(void *cookie) {
  struct memstream_cookie *c = (struct memstream_cookie *)cookie;
  if (c == NULL) return 0;
  if (c->user_buf != NULL) {
    if (c->buf == NULL) {
      c->buf = (char *)calloc(1, 1);
      c->cap = 1;
    }
    c->buf[c->size] = '\0';
    *c->user_buf = c->buf;
    *c->user_size = c->size;
  } else {
    if (c->can_write && c->size < c->cap) c->buf[c->size] = '\0';
    if (c->owned) free(c->buf);
  }
  free(c);
  return 0;
}

FILE *open_memstream(char **ptr, size_t *sizeloc) {
  if (ptr == NULL || sizeloc == NULL) {
    errno = EINVAL;
    return NULL;
  }
  struct memstream_cookie *c = (struct memstream_cookie *)calloc(1, sizeof(*c));
  if (c == NULL) return NULL;
  c->buf = (char *)calloc(1, 1);
  if (c->buf == NULL) {
    free(c);
    return NULL;
  }
  c->cap = 1;
  c->pos = 0;
  c->size = 0;
  c->can_write = 1;
  c->can_read = 0;
  c->user_buf = ptr;
  c->user_size = sizeloc;
  *ptr = c->buf;
  *sizeloc = 0;
  FILE *fp = funopen(c, NULL, ms_write, ms_seek, ms_close);
  if (fp == NULL) {
    free(c->buf);
    free(c);
    return NULL;
  }
  return fp;
}

FILE *fmemopen(void *buf, size_t size, const char *mode) {
  if (mode == NULL || size == 0) {
    if (size == 0) errno = EINVAL;
    return NULL;
  }
  int plus = strchr(mode, '+') != NULL;
  int can_read = (mode[0] == 'r') || plus;
  int can_write = (mode[0] == 'w' || mode[0] == 'a') || plus;
  int append = (mode[0] == 'a');
  if (!can_read && !can_write) {
    errno = EINVAL;
    return NULL;
  }
  struct memstream_cookie *c = (struct memstream_cookie *)calloc(1, sizeof(*c));
  if (c == NULL) return NULL;
  if (buf == NULL) {
    c->buf = (char *)calloc(1, size);
    if (c->buf == NULL) {
      free(c);
      return NULL;
    }
    c->owned = 1;
  } else {
    c->buf = (char *)buf;
  }
  c->cap = size;
  c->can_read = can_read;
  c->can_write = can_write;
  c->append = append;
  if (mode[0] == 'w') {
    c->size = 0;
    c->pos = 0;
    c->buf[0] = '\0';
  } else {
    c->size = strnlen(c->buf, size);
    c->pos = append ? c->size : 0;
  }
  FILE *fp = funopen(c, can_read ? ms_read : NULL, can_write ? ms_write : NULL,
                     ms_seek, ms_close);
  if (fp == NULL) {
    if (c->owned) free(c->buf);
    free(c);
    return NULL;
  }
  return fp;
}

/* ---- 64-bit off_t stdio shims (API 24 LFS symbols) ---- */

int fseeko64(FILE *fp, int64_t offset, int whence) {
  if (offset > 0x7fffffffLL || offset < (-0x7fffffffLL - 1)) {
    errno = EOVERFLOW;
    return -1;
  }
  return fseeko(fp, (off_t)offset, whence);
}

int64_t ftello64(FILE *fp) {
  off_t r = ftello(fp);
  if (r == (off_t)-1) return -1;
  return (int64_t)r;
}

int fgetpos64(FILE *fp, int64_t *pos) {
  fpos_t p;
  int r = fgetpos(fp, &p);
  if (r == 0 && pos != NULL) *pos = (int64_t)p;
  return r;
}

int fsetpos64(FILE *fp, const int64_t *pos) {
  if (pos == NULL) {
    errno = EINVAL;
    return -1;
  }
  if (*pos > 0x7fffffffLL || *pos < 0) {
    errno = EOVERFLOW;
    return -1;
  }
  fpos_t p = (fpos_t)(*pos);
  return fsetpos(fp, &p);
}

/* ---- readdir64 (API-17 struct dirent already has 64-bit fields) ---- */

struct compat_dirent64 {
  uint64_t d_ino;
  int64_t d_off;
  unsigned short d_reclen;
  unsigned char d_type;
  char d_name[256];
};

struct compat_dirent64 *readdir64(DIR *dirp) {
  return (struct compat_dirent64 *)readdir(dirp);
}

int readdir64_r(DIR *dirp, struct compat_dirent64 *entry, struct compat_dirent64 **result) {
  struct dirent *de = NULL;
  int r = readdir_r(dirp, (struct dirent *)entry, &de);
  if (result != NULL) *result = (struct compat_dirent64 *)de;
  return r;
}

/* ---- mkostemp/mkostemps ---- */

int mkostemp(char *tmpl, int flags) {
  int fd = mkstemp(tmpl);
  if (fd < 0) return fd;
  int fl = 0;
#ifdef O_APPEND
  if (flags & O_APPEND) fl |= O_APPEND;
#endif
#ifdef O_NONBLOCK
  if (flags & O_NONBLOCK) fl |= O_NONBLOCK;
#endif
#ifdef O_SYNC
  if (flags & O_SYNC) fl |= O_SYNC;
#endif
  if (fl != 0) fcntl(fd, F_SETFL, fl);
  if (flags & O_CLOEXEC) fcntl(fd, F_SETFD, FD_CLOEXEC);
  return fd;
}

int mkostemps(char *tmpl, int suffixlen, int flags) {
  size_t len = strlen(tmpl);
  if (suffixlen < 0 || (size_t)suffixlen + 6 > len) {
    errno = EINVAL;
    return -1;
  }
  if (suffixlen == 0) return mkostemp(tmpl, flags);
  char *copy = (char *)malloc(len - (size_t)suffixlen + 1);
  if (copy == NULL) return -1;
  memcpy(copy, tmpl, len - (size_t)suffixlen);
  copy[len - (size_t)suffixlen] = '\0';
  int fd = mkostemp(copy, flags);
  if (fd >= 0) {
    size_t base = len - (size_t)suffixlen;
    memcpy(tmpl, copy, base);
    tmpl[len] = '\0';
  }
  free(copy);
  return fd;
}

/* ---- open64/openat64 (LFS aliases) ---- */

int open64(const char *pathname, int flags, ...) {
  mode_t mode = 0;
  if (flags & O_CREAT) {
    va_list ap;
    va_start(ap, flags);
    mode = (mode_t)va_arg(ap, int);
    va_end(ap);
  }
  return open(pathname, flags, mode);
}

int openat64(int dirfd, const char *pathname, int flags, ...) {
  mode_t mode = 0;
  if (flags & O_CREAT) {
    va_list ap;
    va_start(ap, flags);
    mode = (mode_t)va_arg(ap, int);
    va_end(ap);
  }
  return openat(dirfd, pathname, flags, mode);
}

/* ---- mmap64 via ARM mmap2 (page-offset) syscall ---- */

void *mmap64(void *addr, size_t length, int prot, int flags, int fd, int64_t offset) {
  const uint64_t page_size = 4096;
  if (offset < 0 || ((uint64_t)offset & (page_size - 1)) != 0) {
    errno = EINVAL;
    return MAP_FAILED;
  }
  uint64_t pgoff = (uint64_t)offset / page_size;
  if (pgoff > 0xffffffffULL) {
    errno = EOVERFLOW;
    return MAP_FAILED;
  }
  long r = syscall(__NR_mmap2, addr, length, prot, flags, fd, (unsigned long)pgoff);
  if (r == -1) return MAP_FAILED;
  return (void *)r;
}
