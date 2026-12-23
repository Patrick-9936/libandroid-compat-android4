/*
 * _FORTIFY_SOURCE runtime checks introduced between API 17 and API 24.
 * API-17 libc does not export the __*_chk entry points, so preloaded binaries
 * compiled against API 24 headers need these definitions.
 */
#include "compat_internal.h"
#include <stdio.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <poll.h>
#include <unistd.h>
#include <fcntl.h>

char *stpncpy(char *dest, const char *src, size_t n);
ssize_t readlinkat(int dirfd, const char *path, char *buf, size_t bufsiz);
int ppoll(struct pollfd *fds, nfds_t nfds, const struct timespec *timeout, const sigset_t *sigmask);

#define FORTIFY_FAIL(m) compat_fortify_fail(m)

/* ---- fd_set ---- */

int __FD_ISSET_chk(int fd, fd_set *set, size_t set_size) {
  if (fd < 0 || fd >= FD_SETSIZE) FORTIFY_FAIL("FD_ISSET: bad file descriptor");
  if (set_size < sizeof(fd_set)) FORTIFY_FAIL("FD_ISSET: set is too small");
  return FD_ISSET(fd, set);
}

void __FD_CLR_chk(int fd, fd_set *set, size_t set_size) {
  if (fd < 0 || fd >= FD_SETSIZE) FORTIFY_FAIL("FD_CLR: bad file descriptor");
  if (set_size < sizeof(fd_set)) FORTIFY_FAIL("FD_CLR: set is too small");
  FD_CLR(fd, set);
}

void __FD_SET_chk(int fd, fd_set *set, size_t set_size) {
  if (fd < 0 || fd >= FD_SETSIZE) FORTIFY_FAIL("FD_SET: bad file descriptor");
  if (set_size < sizeof(fd_set)) FORTIFY_FAIL("FD_SET: set is too small");
  FD_SET(fd, set);
}

/* ---- memory ---- */

void *__memcpy_chk(void *dest, const void *src, size_t n, size_t dest_len) {
  if (n > dest_len) FORTIFY_FAIL("memcpy: write past end of buffer");
  return memcpy(dest, src, n);
}

void *__memmove_chk(void *dest, const void *src, size_t n, size_t dest_len) {
  if (n > dest_len) FORTIFY_FAIL("memmove: write past end of buffer");
  return memmove(dest, src, n);
}

void *__memset_chk(void *dest, int c, size_t n, size_t dest_len) {
  if (n > dest_len) FORTIFY_FAIL("memset: write past end of buffer");
  return memset(dest, c, n);
}

void *__memchr_chk(const void *s, int c, size_t n, size_t buf_size) {
  if (n > buf_size) FORTIFY_FAIL("memchr: read past end of buffer");
  return memchr(s, c, n);
}

void *__memrchr_chk(const void *s, int c, size_t n, size_t buf_size) {
  if (n > buf_size) FORTIFY_FAIL("memrchr: read past end of buffer");
  const unsigned char *p = (const unsigned char *)s + n;
  while (n--) {
    if (*--p == (unsigned char)c) return (void *)p;
  }
  return NULL;
}

/* ---- strings ---- */

size_t __strlen_chk(const char *s, size_t s_len) {
  size_t n = strlen(s);
  if (n >= s_len) FORTIFY_FAIL("strlen: read past end of buffer");
  return n;
}

char *__strchr_chk(const char *p, int ch, size_t s_len) {
  for (;; p++, s_len--) {
    if (s_len == 0) FORTIFY_FAIL("strchr: read past end of buffer");
    if (*p == (char)ch) return (char *)p;
    if (*p == '\0') return NULL;
  }
}

char *__strrchr_chk(const char *p, int ch, size_t s_len) {
  const char *last = NULL;
  for (;; p++, s_len--) {
    if (s_len == 0) FORTIFY_FAIL("strrchr: read past end of buffer");
    if (*p == (char)ch) last = p;
    if (*p == '\0') return (char *)last;
  }
}

char *__strcpy_chk(char *dest, const char *src, size_t dest_len) {
  size_t n = strlen(src) + 1;
  if (n > dest_len) FORTIFY_FAIL("strcpy: write past end of buffer");
  return memcpy(dest, src, n);
}

char *__stpcpy_chk(char *dest, const char *src, size_t dest_len) {
  size_t n = strlen(src) + 1;
  if (n > dest_len) FORTIFY_FAIL("stpcpy: write past end of buffer");
  memcpy(dest, src, n);
  return dest + n - 1;
}

char *__strncpy_chk(char *dest, const char *src, size_t len, size_t dest_len) {
  if (len > dest_len) FORTIFY_FAIL("strncpy: write past end of buffer");
  return strncpy(dest, src, len);
}

char *__strncpy_chk2(char *dest, const char *src, size_t n, size_t dest_len, size_t src_len) {
  if (n > dest_len) FORTIFY_FAIL("strncpy: write past end of buffer");
  if (n != 0) {
    char *d = dest;
    const char *s = src;
    do {
      if ((*d++ = *s++) == '\0') {
        while (--n != 0) *d++ = '\0';
        break;
      }
    } while (--n != 0);
    if ((size_t)(s - src) > src_len) FORTIFY_FAIL("strncpy: read past end of buffer");
  }
  return dest;
}

char *__stpncpy_chk(char *dest, const char *src, size_t len, size_t dest_len) {
  if (len > dest_len) FORTIFY_FAIL("stpncpy: write past end of buffer");
  return stpncpy(dest, src, len);
}

char *__stpncpy_chk2(char *dest, const char *src, size_t n, size_t dest_len, size_t src_len) {
  if (n > dest_len) FORTIFY_FAIL("stpncpy: write past end of buffer");
  char *end = stpncpy(dest, src, n);
  if (n != 0 && strnlen(src, n) < n) {
    if (strlen(src) >= src_len) FORTIFY_FAIL("stpncpy: read past end of buffer");
  }
  return end;
}

char *__strcat_chk(char *dest, const char *src, size_t dest_buf_size) {
  size_t dlen = strnlen(dest, dest_buf_size);
  if (dlen >= dest_buf_size) FORTIFY_FAIL("strcat: write past end of buffer");
  size_t slen = strlen(src);
  if (slen + 1 > dest_buf_size - dlen) FORTIFY_FAIL("strcat: write past end of buffer");
  memcpy(dest + dlen, src, slen + 1);
  return dest;
}

char *__strncat_chk(char *dest, const char *src, size_t len, size_t dest_buf_size) {
  if (len == 0) return dest;
  size_t dlen = strnlen(dest, dest_buf_size);
  if (dlen >= dest_buf_size) FORTIFY_FAIL("strncat: write past end of buffer");
  char *d = dest + dlen;
  size_t space = dest_buf_size - dlen;
  while (len-- && *src) {
    if (space <= 1) FORTIFY_FAIL("strncat: write past end of buffer");
    *d++ = *src++;
    space--;
  }
  *d = '\0';
  return dest;
}

size_t __strlcpy_chk(char *dest, const char *src, size_t supplied_size, size_t dest_len) {
  if (supplied_size > dest_len) FORTIFY_FAIL("strlcpy: write past end of buffer");
  return strlcpy(dest, src, supplied_size);
}

size_t __strlcat_chk(char *dest, const char *src, size_t supplied_size, size_t dest_len) {
  if (supplied_size > dest_len) FORTIFY_FAIL("strlcat: write past end of buffer");
  return strlcat(dest, src, supplied_size);
}

/* ---- stdio / fd ---- */

size_t __fread_chk(void *buf, size_t size, size_t count, FILE *stream, size_t buf_size) {
  if (size != 0 && count > buf_size / size) FORTIFY_FAIL("fread: write past end of buffer");
  return fread(buf, size, count, stream);
}

size_t __fwrite_chk(const void *buf, size_t size, size_t count, FILE *stream, size_t buf_size) {
  if (size != 0 && count > buf_size / size) FORTIFY_FAIL("fwrite: read past end of buffer");
  return fwrite(buf, size, count, stream);
}

char *__fgets_chk(char *dest, int supplied_size, FILE *stream, size_t dest_len) {
  if (supplied_size < 0 || (size_t)supplied_size > dest_len)
    FORTIFY_FAIL("fgets: write past end of buffer");
  return fgets(dest, supplied_size, stream);
}

char *__fgets_unlocked_chk(char *dest, int supplied_size, FILE *stream, size_t dest_len) {
  if (supplied_size < 0 || (size_t)supplied_size > dest_len)
    FORTIFY_FAIL("fgets_unlocked: write past end of buffer");
  return fgets(dest, supplied_size, stream);
}

int __vsnprintf_chk(char *dest, size_t supplied_size, int flags, size_t dest_len,
                    const char *format, va_list va) {
  (void)flags;
  if (supplied_size > dest_len) FORTIFY_FAIL("vsnprintf: write past end of buffer");
  return vsnprintf(dest, supplied_size, format, va);
}

int __snprintf_chk(char *dest, size_t supplied_size, int flags, size_t dest_len,
                   const char *format, ...) {
  va_list va;
  va_start(va, format);
  int r = __vsnprintf_chk(dest, supplied_size, flags, dest_len, format, va);
  va_end(va);
  return r;
}

int __vsprintf_chk(char *dest, int flags, size_t dest_len, const char *format, va_list va) {
  (void)flags;
  int r = vsnprintf(dest, dest_len, format, va);
  if (r < 0 || (size_t)r >= dest_len) FORTIFY_FAIL("vsprintf: write past end of buffer");
  return r;
}

int __sprintf_chk(char *dest, int flags, size_t dest_len, const char *format, ...) {
  va_list va;
  va_start(va, format);
  int r = __vsprintf_chk(dest, flags, dest_len, format, va);
  va_end(va);
  return r;
}

ssize_t __read_chk(int fd, void *buf, size_t count, size_t buf_size) {
  if (count > buf_size) FORTIFY_FAIL("read: write past end of buffer");
  return read(fd, buf, count);
}

ssize_t __write_chk(int fd, const void *buf, size_t count, size_t buf_size) {
  if (count > buf_size) FORTIFY_FAIL("write: read past end of buffer");
  return write(fd, buf, count);
}

ssize_t __pread_chk(int fd, void *buf, size_t count, off_t offset, size_t buf_size) {
  if (count > buf_size) FORTIFY_FAIL("pread: write past end of buffer");
  return pread(fd, buf, count, offset);
}

ssize_t __pread64_chk(int fd, void *buf, size_t count, int64_t offset, size_t buf_size) {
  if (count > buf_size) FORTIFY_FAIL("pread64: write past end of buffer");
  return pread64(fd, buf, count, (off64_t)offset);
}

ssize_t __pwrite_chk(int fd, const void *buf, size_t count, off_t offset, size_t buf_size) {
  if (count > buf_size) FORTIFY_FAIL("pwrite: read past end of buffer");
  return pwrite(fd, buf, count, offset);
}

ssize_t __pwrite64_chk(int fd, const void *buf, size_t count, int64_t offset, size_t buf_size) {
  if (count > buf_size) FORTIFY_FAIL("pwrite64: read past end of buffer");
  return pwrite64(fd, buf, count, (off64_t)offset);
}

ssize_t __readlink_chk(const char *path, char *buf, size_t size, size_t buf_size) {
  if (size > buf_size) FORTIFY_FAIL("readlink: write past end of buffer");
  return readlink(path, buf, size);
}

ssize_t __readlinkat_chk(int dirfd, const char *path, char *buf, size_t size, size_t buf_size) {
  if (size > buf_size) FORTIFY_FAIL("readlinkat: write past end of buffer");
  return readlinkat(dirfd, path, buf, size);
}

ssize_t __recvfrom_chk(int fd, void *buf, size_t len, size_t buflen, int flags,
                       struct sockaddr *addr, socklen_t *addrlen) {
  if (len > buflen) FORTIFY_FAIL("recvfrom: write past end of buffer");
  return recvfrom(fd, buf, len, flags, addr, addrlen);
}

int __poll_chk(struct pollfd *fds, nfds_t fd_count, int timeout, size_t fds_size) {
  if (fd_count > fds_size / sizeof(*fds)) FORTIFY_FAIL("poll: pollfd array too small");
  return poll(fds, fd_count, timeout);
}

int __ppoll_chk(struct pollfd *fds, nfds_t fd_count, const struct timespec *timeout,
                const sigset_t *mask, size_t fds_size) {
  if (fd_count > fds_size / sizeof(*fds)) FORTIFY_FAIL("ppoll: pollfd array too small");
  return ppoll(fds, fd_count, timeout, mask);
}

char *__getcwd_chk(char *buf, size_t len, size_t buflen) {
  if (len > buflen) FORTIFY_FAIL("getcwd: write past end of buffer");
  return getcwd(buf, len);
}

mode_t __umask_chk(mode_t mode) {
  if ((mode & 0777) != mode) FORTIFY_FAIL("umask: invalid mask");
  return umask(mode);
}

/* ---- open/openat fortify wrappers ---- */

int __open_2(const char *pathname, int flags) {
  if (flags & O_CREAT) FORTIFY_FAIL("open(O_CREAT): called without a mode");
  return open(pathname, flags);
}

int __openat_2(int dirfd, const char *pathname, int flags) {
  if (flags & O_CREAT) FORTIFY_FAIL("openat(O_CREAT): called without a mode");
  return openat(dirfd, pathname, flags);
}
