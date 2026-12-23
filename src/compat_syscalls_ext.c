/*
 * Additional Linux syscall wrappers with user-space fallbacks for Android
 * 4.2.2 (API 17, Linux 3.4).  Calls are attempted first; if the kernel
 * returns ENOSYS (or the syscall does not exist on 3.4) a fallback backed by
 * API-17 bionic primitives is used where one is possible.  Where no fallback
 * exists (e.g. setns/unshare/process_vm_* permission failures, timerfd on a
 * kernel without it), the kernel errno is preserved.
 */
#include "compat_internal.h"
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <signal.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <sys/syscall.h>
#include <asm/unistd.h>

#ifndef O_CLOEXEC
#define O_CLOEXEC 02000000
#endif
#ifndef O_NONBLOCK
#define O_NONBLOCK 04000
#endif
#ifndef FD_CLOEXEC
#define FD_CLOEXEC 1
#endif
#ifndef AT_FDCWD
#define AT_FDCWD -100
#endif
#ifndef AT_SYMLINK_NOFOLLOW
#define AT_SYMLINK_NOFOLLOW 0x100
#endif
#ifndef AT_EACCESS
#define AT_EACCESS 0x200
#endif
#ifndef AT_EMPTY_PATH
#define AT_EMPTY_PATH 0x1000
#endif
#ifndef AT_NO_AUTOMOUNT
#define AT_NO_AUTOMOUNT 0x800
#endif
#ifndef AT_STATX_FORCE_SYNC
#define AT_STATX_FORCE_SYNC 0x2000
#endif
#ifndef AT_STATX_DONT_SYNC
#define AT_STATX_DONT_SYNC 0x4000
#endif
#ifndef PATH_MAX
#define PATH_MAX 4096
#endif
#ifndef EFD_CLOEXEC
#define EFD_CLOEXEC O_CLOEXEC
#endif
#ifndef EFD_NONBLOCK
#define EFD_NONBLOCK O_NONBLOCK
#endif
#ifndef SFD_CLOEXEC
#define SFD_CLOEXEC O_CLOEXEC
#endif
#ifndef SFD_NONBLOCK
#define SFD_NONBLOCK O_NONBLOCK
#endif
#ifndef GRND_NONBLOCK
#define GRND_NONBLOCK 0x0001U
#endif
#ifndef GRND_RANDOM
#define GRND_RANDOM 0x0002U
#endif
#ifndef MFD_CLOEXEC
#define MFD_CLOEXEC 0x0001U
#endif
#ifndef MFD_ALLOW_SEALING
#define MFD_ALLOW_SEALING 0x0002U
#endif
#ifndef RENAME_NOREPLACE
#define RENAME_NOREPLACE (1U << 0)
#endif
#ifndef RENAME_EXCHANGE
#define RENAME_EXCHANGE (1U << 1)
#endif
#ifndef RENAME_WHITEOUT
#define RENAME_WHITEOUT (1U << 2)
#endif
#ifndef __NR_pipe2
#define __NR_pipe2 359
#endif
#ifndef __NR_eventfd2
#define __NR_eventfd2 356
#endif
#ifndef __NR_signalfd4
#define __NR_signalfd4 355
#endif
#ifndef __NR_getrandom
#define __NR_getrandom 384
#endif
#ifndef __NR_memfd_create
#define __NR_memfd_create 385
#endif
#ifndef __NR_execveat
#define __NR_execveat 387
#endif
#ifndef __NR_renameat2
#define __NR_renameat2 382
#endif
#ifndef __NR_statx
#define __NR_statx 397
#endif
#ifndef __NR_copy_file_range
#define __NR_copy_file_range 391
#endif
#ifndef __NR_renameat
#define __NR_renameat 329
#endif

extern int linkat(int olddirfd, const char *oldpath, int newdirfd,
                  const char *newpath, int flags);
extern int unlinkat(int dirfd, const char *pathname, int flags);

/* ---- pipe2 ---- */

int pipe2(int fds[2], int flags) {
  if (fds == NULL) {
    errno = EFAULT;
    return -1;
  }
  if (flags & ~(O_CLOEXEC | O_NONBLOCK)) {
    errno = EINVAL;
    return -1;
  }
  long r = syscall(__NR_pipe2, fds, flags);
  if (r == 0) return 0;
  if (errno != ENOSYS) return -1;
  if (pipe(fds) != 0) return -1;
  for (int i = 0; i < 2; i++) {
    if (flags & O_CLOEXEC) {
      if (fcntl(fds[i], F_SETFD, FD_CLOEXEC) < 0) goto fail;
    }
    if (flags & O_NONBLOCK) {
      int fl = fcntl(fds[i], F_GETFL);
      if (fl < 0 || fcntl(fds[i], F_SETFL, fl | O_NONBLOCK) < 0) goto fail;
    }
  }
  return 0;
fail: {
  int saved = errno;
  close(fds[0]);
  close(fds[1]);
  errno = saved;
  return -1;
}
}

/* ---- eventfd / eventfd2 ---- */

int eventfd(unsigned int initval, int flags) {
  if (flags & ~(EFD_CLOEXEC | EFD_NONBLOCK)) {
    errno = EINVAL;
    return -1;
  }
  long r = syscall(__NR_eventfd2, initval, flags);
  if (r >= 0) return (int)r;
  if (errno != ENOSYS) return -1;
  long fd = syscall(__NR_eventfd, initval);
  if (fd < 0) return -1;
  if (flags & EFD_CLOEXEC) {
    if (fcntl((int)fd, F_SETFD, FD_CLOEXEC) < 0) goto fail;
  }
  if (flags & EFD_NONBLOCK) {
    int fl = fcntl((int)fd, F_GETFL);
    if (fl < 0 || fcntl((int)fd, F_SETFL, fl | O_NONBLOCK) < 0) goto fail;
  }
  return (int)fd;
fail: {
  int saved = errno;
  close((int)fd);
  errno = saved;
  return -1;
}
}

int eventfd2(unsigned int initval, int flags) {
  return eventfd(initval, flags);
}

/* ---- getrandom ---- */

ssize_t getrandom(void *buf, size_t buflen, unsigned int flags) {
  if (flags & ~(GRND_NONBLOCK | GRND_RANDOM)) {
    errno = EINVAL;
    return -1;
  }
  if (buf == NULL && buflen != 0) {
    errno = EFAULT;
    return -1;
  }
  if (buflen == 0) return 0;
  long r = syscall(__NR_getrandom, buf, buflen, flags);
  if (r >= 0) return (ssize_t)r;
  if (errno != ENOSYS && errno != EPERM) return -1;
  /* Kernel 3.4 has no getrandom(2); use /dev/urandom.  GRND_NONBLOCK and
   * GRND_RANDOM are accepted best-effort (urandom never blocks). */
  int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
  if (fd < 0) {
    int saved = errno;
    fd = open("/dev/urandom", O_RDONLY);
    if (fd < 0) {
      if (errno == ENOENT) errno = saved;
      return -1;
    }
  }
  unsigned char *p = (unsigned char *)buf;
  size_t done = 0;
  while (done < buflen) {
    ssize_t n = read(fd, p + done, buflen - done);
    if (n < 0) {
      if (errno == EINTR) continue;
      int saved = errno;
      close(fd);
      if (done > 0) return (ssize_t)done;
      errno = saved;
      return -1;
    }
    if (n == 0) {
      close(fd);
      if (done > 0) return (ssize_t)done;
      errno = EIO;
      return -1;
    }
    done += (size_t)n;
  }
  close(fd);
  return (ssize_t)done;
}

/* ---- memfd_create ---- */

static unsigned int g_memfd_seq;

static int compat_memfd_temp(unsigned int flags) {
  const char *env = getenv("TMPDIR");
  const char *dirs[3];
  int ndirs = 0;
  if (env != NULL && env[0] == '/') dirs[ndirs++] = env;
  dirs[ndirs++] = "/data/data/com.termux/files/usr/tmp";
  dirs[ndirs++] = "/tmp";
  for (int d = 0; d < ndirs; d++) {
    if (access(dirs[d], W_OK | X_OK) != 0) continue;
    for (int attempt = 0; attempt < 32; attempt++) {
      unsigned int seq = __sync_add_and_fetch(&g_memfd_seq, 1);
      char path[PATH_MAX];
      int n = snprintf(path, sizeof(path), "%s/.libandroid-compat-memfd-%d-%u",
                       dirs[d], (int)getpid(), seq);
      if (n < 0 || (size_t)n >= sizeof(path)) continue;
      int oflags = O_RDWR | O_CREAT | O_EXCL;
      if (flags & MFD_CLOEXEC) oflags |= O_CLOEXEC;
      int fd = open(path, oflags, 0600);
      if (fd < 0) {
        if (errno == EEXIST) continue;
        if (flags & MFD_CLOEXEC) {
          /* Older libc open() may reject O_CLOEXEC; retry and set via fcntl. */
          fd = open(path, O_RDWR | O_CREAT | O_EXCL, 0600);
          if (fd >= 0) {
            if (fcntl(fd, F_SETFD, FD_CLOEXEC) < 0) {
              int saved = errno;
              unlink(path);
              close(fd);
              errno = saved;
              return -1;
            }
          }
        }
      }
      if (fd < 0) {
        if (errno == EEXIST) continue;
        break;
      }
      if (unlink(path) != 0) {
        int saved = errno;
        close(fd);
        errno = saved;
        return -1;
      }
      return fd;
    }
  }
  errno = EACCES;
  return -1;
}

int memfd_create(const char *name, unsigned int flags) {
  if (name == NULL) {
    errno = EFAULT;
    return -1;
  }
  if (flags & ~(MFD_CLOEXEC | MFD_ALLOW_SEALING)) {
    errno = EINVAL;
    return -1;
  }
  if (strlen(name) > 249) {
    errno = EINVAL;
    return -1;
  }
  long r = syscall(__NR_memfd_create, name, flags);
  if (r >= 0) return (int)r;
  if (errno != ENOSYS && errno != EPERM) return -1;
  return compat_memfd_temp(flags);
}

/* ---- execveat ---- */

int execveat(int dirfd, const char *pathname, char *const argv[],
             char *const envp[], int flags) {
  if (flags & ~(AT_EMPTY_PATH | AT_SYMLINK_NOFOLLOW)) {
    errno = EINVAL;
    return -1;
  }
  if (pathname == NULL) {
    errno = EFAULT;
    return -1;
  }
  long r = syscall(__NR_execveat, dirfd, pathname, argv, envp, flags);
  if (r != -1) return (int)r;
  if (errno != ENOSYS) return -1;

  struct stat st;
  if (pathname[0] == '\0') {
    if ((flags & AT_EMPTY_PATH) == 0) {
      errno = ENOENT;
      return -1;
    }
    if (dirfd == AT_FDCWD || dirfd < 0) {
      errno = EBADF;
      return -1;
    }
    char procpath[64];
    int n = snprintf(procpath, sizeof(procpath), "/proc/self/fd/%d", dirfd);
    if (n < 0 || (size_t)n >= sizeof(procpath)) {
      errno = ENAMETOOLONG;
      return -1;
    }
    execve(procpath, argv, envp);
    return -1;
  }
  if (dirfd == AT_FDCWD || pathname[0] == '/') {
    if ((flags & AT_SYMLINK_NOFOLLOW) && lstat(pathname, &st) == 0 &&
        S_ISLNK(st.st_mode)) {
      errno = ELOOP;
      return -1;
    }
    execve(pathname, argv, envp);
    return -1;
  }
  if (dirfd < 0) {
    errno = EBADF;
    return -1;
  }
  char path[PATH_MAX];
  int n = snprintf(path, sizeof(path), "/proc/self/fd/%d/%s", dirfd, pathname);
  if (n < 0 || (size_t)n >= sizeof(path)) {
    errno = ENAMETOOLONG;
    return -1;
  }
  if ((flags & AT_SYMLINK_NOFOLLOW) && lstat(path, &st) == 0 &&
      S_ISLNK(st.st_mode)) {
    errno = ELOOP;
    return -1;
  }
  execve(path, argv, envp);
  return -1;
}

/* ---- renameat2 ---- */

static int compat_renameat_plain(int olddirfd, const char *oldpath,
                                 int newdirfd, const char *newpath) {
  return (int)syscall(__NR_renameat, olddirfd, oldpath, newdirfd, newpath);
}

static int compat_renameat_noreplace(int olddirfd, const char *oldpath,
                                     int newdirfd, const char *newpath) {
  struct stat st;
  if (fstatat(newdirfd, newpath, &st, AT_SYMLINK_NOFOLLOW) == 0) {
    errno = EEXIST;
    return -1;
  }
  if (errno != ENOENT) return -1;
  if (linkat(olddirfd, oldpath, newdirfd, newpath, 0) == 0) {
    if (unlinkat(olddirfd, oldpath, 0) == 0) return 0;
    int saved = errno;
    unlinkat(newdirfd, newpath, 0);
    errno = saved;
    return -1;
  }
  int link_err = errno;
  if (link_err == EEXIST) {
    errno = EEXIST;
    return -1;
  }
  /* Directories (and filesystems without hard links) cannot use linkat;
   * re-check existence and fall back to renameat best-effort. */
  if (fstatat(newdirfd, newpath, &st, AT_SYMLINK_NOFOLLOW) == 0) {
    errno = EEXIST;
    return -1;
  }
  if (errno != ENOENT) {
    errno = link_err;
    return -1;
  }
  return compat_renameat_plain(olddirfd, oldpath, newdirfd, newpath);
}

static unsigned int g_exchange_seq;

static int compat_renameat_exchange(int olddirfd, const char *oldpath,
                                    int newdirfd, const char *newpath) {
  if (olddirfd == newdirfd && strcmp(oldpath, newpath) == 0) return 0;
  struct stat st;
  if (fstatat(olddirfd, oldpath, &st, AT_SYMLINK_NOFOLLOW) != 0) return -1;
  if (fstatat(newdirfd, newpath, &st, AT_SYMLINK_NOFOLLOW) != 0) return -1;
  if (strlen(newpath) > PATH_MAX - 48) {
    errno = ENAMETOOLONG;
    return -1;
  }
  char tmp[PATH_MAX];
  int got_tmp = 0;
  for (int attempt = 0; attempt < 64; attempt++) {
    unsigned int seq = __sync_add_and_fetch(&g_exchange_seq, 1);
    int n = snprintf(tmp, sizeof(tmp), "%s.~compat-x-%d-%u",
                     newpath, (int)getpid(), seq);
    if (n < 0 || (size_t)n >= sizeof(tmp)) {
      errno = ENAMETOOLONG;
      return -1;
    }
    if (fstatat(newdirfd, tmp, &st, AT_SYMLINK_NOFOLLOW) != 0) {
      if (errno == ENOENT) {
        got_tmp = 1;
        break;
      }
      return -1;
    }
  }
  if (!got_tmp) {
    errno = EEXIST;
    return -1;
  }
  if (compat_renameat_plain(newdirfd, newpath, newdirfd, tmp) != 0) return -1;
  if (compat_renameat_plain(olddirfd, oldpath, newdirfd, newpath) != 0) {
    int saved = errno;
    (void)compat_renameat_plain(newdirfd, tmp, newdirfd, newpath);
    errno = saved;
    return -1;
  }
  if (compat_renameat_plain(newdirfd, tmp, olddirfd, oldpath) != 0) {
    int saved = errno;
    if (compat_renameat_plain(newdirfd, newpath, olddirfd, oldpath) == 0) {
      (void)compat_renameat_plain(newdirfd, tmp, newdirfd, newpath);
    }
    errno = saved;
    return -1;
  }
  return 0;
}

int renameat2(int olddirfd, const char *oldpath, int newdirfd,
              const char *newpath, unsigned int flags) {
  if (flags & ~(RENAME_NOREPLACE | RENAME_EXCHANGE | RENAME_WHITEOUT)) {
    errno = EINVAL;
    return -1;
  }
  if ((flags & RENAME_NOREPLACE) && (flags & RENAME_EXCHANGE)) {
    errno = EINVAL;
    return -1;
  }
  if (flags & RENAME_WHITEOUT) {
    errno = EOPNOTSUPP;
    return -1;
  }
  long r = syscall(__NR_renameat2, olddirfd, oldpath, newdirfd, newpath, flags);
  if (r == 0) return 0;
  if (errno != ENOSYS) return -1;
  if (flags == 0) return compat_renameat_plain(olddirfd, oldpath, newdirfd, newpath);
  if (flags == RENAME_NOREPLACE) return compat_renameat_noreplace(olddirfd, oldpath, newdirfd, newpath);
  if (flags == RENAME_EXCHANGE) return compat_renameat_exchange(olddirfd, oldpath, newdirfd, newpath);
  errno = EINVAL;
  return -1;
}

/* ---- statx ---- */

struct compat_statx_timestamp {
  int64_t tv_sec;
  uint32_t tv_nsec;
  int32_t __reserved;
};

struct compat_statx {
  uint32_t stx_mask;
  uint32_t stx_blksize;
  uint64_t stx_attributes;
  uint32_t stx_nlink;
  uint32_t stx_uid;
  uint32_t stx_gid;
  uint16_t stx_mode;
  uint16_t __spare0[1];
  uint64_t stx_ino;
  uint64_t stx_size;
  uint64_t stx_blocks;
  uint64_t stx_attributes_mask;
  struct compat_statx_timestamp stx_atime;
  struct compat_statx_timestamp stx_btime;
  struct compat_statx_timestamp stx_ctime;
  struct compat_statx_timestamp stx_mtime;
  uint32_t stx_rdev_major;
  uint32_t stx_rdev_minor;
  uint32_t stx_dev_major;
  uint32_t stx_dev_minor;
  uint64_t stx_mnt_id;
  uint32_t stx_dio_mem_align;
  uint32_t stx_dio_offset_align;
  uint64_t __spare3[12];
};

#define COMPAT_STATX_BASIC_STATS 0x000007ffU

_Static_assert(sizeof(struct compat_statx_timestamp) == 16,
               "statx timestamp ABI size");
_Static_assert(sizeof(struct compat_statx) == 256,
               "statx ABI size");

int statx(int dirfd, const char *pathname, int flags, unsigned int mask,
          struct compat_statx *buf) {
  (void)mask;
  if (flags & ~(AT_SYMLINK_NOFOLLOW | AT_EMPTY_PATH | AT_NO_AUTOMOUNT |
                AT_STATX_FORCE_SYNC | AT_STATX_DONT_SYNC)) {
    errno = EINVAL;
    return -1;
  }
  if (buf == NULL) {
    errno = EFAULT;
    return -1;
  }
  long r = syscall(__NR_statx, dirfd, pathname, flags, mask, buf);
  if (r == 0) return 0;
  if (errno != ENOSYS) return -1;

  struct stat st;
  if ((flags & AT_EMPTY_PATH) && pathname != NULL && pathname[0] == '\0') {
    if (dirfd == AT_FDCWD) {
      if (stat(".", &st) != 0) return -1;
    } else if (dirfd < 0) {
      errno = EBADF;
      return -1;
    } else if (fstat(dirfd, &st) != 0) {
      return -1;
    }
  } else if (pathname == NULL) {
    errno = EFAULT;
    return -1;
  } else {
    int atflags = (flags & AT_SYMLINK_NOFOLLOW) ? AT_SYMLINK_NOFOLLOW : 0;
    if (fstatat(dirfd, pathname, &st, atflags) != 0) return -1;
  }

  memset(buf, 0, sizeof(*buf));
  buf->stx_mask = COMPAT_STATX_BASIC_STATS;
  buf->stx_blksize = (uint32_t)st.st_blksize;
  buf->stx_nlink = (uint32_t)st.st_nlink;
  buf->stx_uid = (uint32_t)st.st_uid;
  buf->stx_gid = (uint32_t)st.st_gid;
  buf->stx_mode = (uint16_t)st.st_mode;
  buf->stx_ino = (uint64_t)st.st_ino;
  buf->stx_size = (uint64_t)st.st_size;
  buf->stx_blocks = (uint64_t)st.st_blocks;
  buf->stx_atime.tv_sec = (int64_t)st.st_atime;
  buf->stx_atime.tv_nsec = (uint32_t)st.st_atime_nsec;
  buf->stx_mtime.tv_sec = (int64_t)st.st_mtime;
  buf->stx_mtime.tv_nsec = (uint32_t)st.st_mtime_nsec;
  buf->stx_ctime.tv_sec = (int64_t)st.st_ctime;
  buf->stx_ctime.tv_nsec = (uint32_t)st.st_ctime_nsec;
  uint32_t dev = (uint32_t)st.st_dev;
  uint32_t rdev = (uint32_t)st.st_rdev;
  buf->stx_dev_major = (uint32_t)((dev >> 8) & 0xfff);
  buf->stx_dev_minor = (uint32_t)((dev & 0xff) | ((dev >> 12) & 0xfff00));
  buf->stx_rdev_major = (uint32_t)((rdev >> 8) & 0xfff);
  buf->stx_rdev_minor = (uint32_t)((rdev & 0xff) | ((rdev >> 12) & 0xfff00));
  return 0;
}

/* ---- copy_file_range ---- */

ssize_t copy_file_range(int fd_in, int64_t *off_in, int fd_out,
                        int64_t *off_out, size_t len, unsigned int flags) {
  if (flags != 0) {
    errno = EINVAL;
    return -1;
  }
  long r = syscall(__NR_copy_file_range, fd_in, off_in, fd_out, off_out, len, flags);
  if (r >= 0) return (ssize_t)r;
  if (errno != ENOSYS && errno != EOPNOTSUPP && errno != EXDEV) return -1;
  if (len == 0) return 0;
  char *buf = (char *)malloc(65536);
  if (buf == NULL) {
    errno = ENOMEM;
    return -1;
  }
  size_t total = 0;
  int failed = 0;
  while (total < len) {
    size_t want = len - total;
    if (want > 65536) want = 65536;
    ssize_t n;
    if (off_in != NULL) {
      n = pread64(fd_in, buf, want, (off64_t)*off_in);
    } else {
      n = read(fd_in, buf, want);
    }
    if (n < 0) {
      if (errno == EINTR) continue;
      failed = 1;
      break;
    }
    if (n == 0) break;
    size_t done = 0;
    while (done < (size_t)n) {
      ssize_t w;
      if (off_out != NULL) {
        w = pwrite64(fd_out, buf + done, (size_t)n - done,
                     (off64_t)(*off_out + (int64_t)done));
      } else {
        w = write(fd_out, buf + done, (size_t)n - done);
      }
      if (w < 0) {
        if (errno == EINTR) continue;
        failed = 1;
        break;
      }
      if (w == 0) {
        errno = EIO;
        failed = 1;
        break;
      }
      done += (size_t)w;
    }
    if (failed) break;
    if (off_in != NULL) *off_in += n;
    if (off_out != NULL) *off_out += n;
    total += (size_t)n;
    if ((size_t)n < want) break;
  }
  int saved = errno;
  free(buf);
  if (failed && total == 0) {
    errno = saved;
    return -1;
  }
  return (ssize_t)total;
}
