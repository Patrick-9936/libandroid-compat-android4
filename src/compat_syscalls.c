/*
 * Linux syscall-backed wrappers that entered bionic between API 17 and API 24.
 * Kernel is assumed to be Linux 3.4 (Android 4.2.2); missing syscalls simply
 * return ENOSYS/EPERM via the kernel.
 */
#include "compat_internal.h"
#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <sys/vfs.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <sys/epoll.h>
#include <sys/time.h>
#include <sys/uio.h>
#include <sys/stat.h>
#include <sys/inotify.h>
#include <poll.h>
#include <sched.h>
#include <sys/syscall.h>
#include <asm/unistd.h>
#include <netinet/in.h>
#include <net/if.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>

#ifndef SOCK_CLOEXEC
#define SOCK_CLOEXEC O_CLOEXEC
#endif
#ifndef SOCK_NONBLOCK
#define SOCK_NONBLOCK O_NONBLOCK
#endif
#ifndef EPOLL_CLOEXEC
#define EPOLL_CLOEXEC O_CLOEXEC
#endif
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
#ifndef IN_CLOEXEC
#define IN_CLOEXEC O_CLOEXEC
#endif
#ifndef IN_NONBLOCK
#define IN_NONBLOCK O_NONBLOCK
#endif
#ifndef SFD_CLOEXEC
#define SFD_CLOEXEC O_CLOEXEC
#endif
#ifndef SFD_NONBLOCK
#define SFD_NONBLOCK O_NONBLOCK
#endif
#ifndef TFD_CLOEXEC
#define TFD_CLOEXEC O_CLOEXEC
#endif
#ifndef TFD_NONBLOCK
#define TFD_NONBLOCK O_NONBLOCK
#endif
#ifndef __NR_dup3
#define __NR_dup3 358
#endif
#ifndef __NR_pipe2
#define __NR_pipe2 359
#endif
#ifndef __NR_inotify_init1
#define __NR_inotify_init1 360
#endif
#ifndef __NR_process_vm_writev
#define __NR_process_vm_writev 377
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
#ifndef __NR_faccessat2
#define __NR_faccessat2 439
#endif
#ifndef __NR_copy_file_range
#define __NR_copy_file_range 391
#endif

static int compat_set_cloexec(int fd) {
  return fcntl(fd, F_SETFD, FD_CLOEXEC);
}

static int compat_set_nonblock(int fd) {
  int fl = fcntl(fd, F_GETFL);
  if (fl < 0) return -1;
  return fcntl(fd, F_SETFL, fl | O_NONBLOCK);
}

static int compat_apply_fd_flags(int fd, int cloexec, int nonblock) {
  if (cloexec && compat_set_cloexec(fd) < 0) return -1;
  if (nonblock && compat_set_nonblock(fd) < 0) return -1;
  return 0;
}

/* ---- socket / event fd wrappers ---- */

int accept4(int sockfd, struct sockaddr *addr, socklen_t *addrlen, int flags) {
  if (flags & ~(SOCK_CLOEXEC | SOCK_NONBLOCK)) {
    errno = EINVAL;
    return -1;
  }
  long r = syscall(__NR_accept4, sockfd, addr, addrlen, flags);
  if (r >= 0) return (int)r;
  if (errno != ENOSYS) return -1;
  int fd = accept(sockfd, addr, addrlen);
  if (fd < 0) return -1;
  if (compat_apply_fd_flags(fd, flags & SOCK_CLOEXEC, flags & SOCK_NONBLOCK) < 0) {
    int saved = errno;
    close(fd);
    errno = saved;
    return -1;
  }
  return fd;
}

int epoll_create1(int flags) {
  if (flags & ~EPOLL_CLOEXEC) {
    errno = EINVAL;
    return -1;
  }
  long r = syscall(__NR_epoll_create1, flags);
  if (r >= 0) return (int)r;
  if (errno != ENOSYS) return -1;
  int fd = epoll_create(1);
  if (fd < 0) return -1;
  if ((flags & EPOLL_CLOEXEC) && compat_set_cloexec(fd) < 0) {
    int saved = errno;
    close(fd);
    errno = saved;
    return -1;
  }
  return fd;
}

int dup3(int oldfd, int newfd, int flags) {
  if (oldfd == newfd) {
    errno = EINVAL;
    return -1;
  }
  if (flags & ~O_CLOEXEC) {
    errno = EINVAL;
    return -1;
  }
  long r = syscall(__NR_dup3, oldfd, newfd, flags);
  if (r >= 0) return (int)r;
  if (errno != ENOSYS) return -1;
  if (dup2(oldfd, newfd) < 0) return -1;
  if ((flags & O_CLOEXEC) && compat_set_cloexec(newfd) < 0) {
    int saved = errno;
    close(newfd);
    errno = saved;
    return -1;
  }
  return newfd;
}

int inotify_init1(int flags) {
  if (flags & ~(IN_CLOEXEC | IN_NONBLOCK)) {
    errno = EINVAL;
    return -1;
  }
  long r = syscall(__NR_inotify_init1, flags);
  if (r >= 0) return (int)r;
  if (errno != ENOSYS) return -1;
  int fd = inotify_init();
  if (fd < 0) return -1;
  if (compat_apply_fd_flags(fd, flags & IN_CLOEXEC, flags & IN_NONBLOCK) < 0) {
    int saved = errno;
    close(fd);
    errno = saved;
    return -1;
  }
  return fd;
}

static int compat_signalfd(int fd, const sigset_t *mask, int flags) {
  if (flags & ~(SFD_CLOEXEC | SFD_NONBLOCK)) {
    errno = EINVAL;
    return -1;
  }
  long r = syscall(__NR_signalfd4, fd, mask, (size_t)8, flags);
  if (r >= 0) return (int)r;
  if (errno != ENOSYS) return -1;
  long oldfd = syscall(__NR_signalfd, fd, mask, (size_t)8);
  if (oldfd < 0) return -1;
  if (compat_apply_fd_flags((int)oldfd, flags & SFD_CLOEXEC, flags & SFD_NONBLOCK) < 0) {
    int saved = errno;
    close((int)oldfd);
    errno = saved;
    return -1;
  }
  return (int)oldfd;
}

int signalfd(int fd, const sigset_t *mask, int flags) {
  return compat_signalfd(fd, mask, flags);
}

int signalfd4(int ufd, const sigset_t *mask, int flags) {
  return compat_signalfd(ufd, mask, flags);
}

struct compat_itimerspec {
  struct timespec it_interval;
  struct timespec it_value;
};

int timerfd_create(int clockid, int flags) {
  if (flags & ~(TFD_CLOEXEC | TFD_NONBLOCK)) {
    errno = EINVAL;
    return -1;
  }
  return (int)syscall(__NR_timerfd_create, clockid, flags);
}

int timerfd_settime(int fd, int flags, const struct compat_itimerspec *new_value,
                    struct compat_itimerspec *old_value) {
  return (int)syscall(__NR_timerfd_settime, fd, flags, new_value, old_value);
}

int timerfd_gettime(int fd, struct compat_itimerspec *curr_value) {
  return (int)syscall(__NR_timerfd_gettime, fd, curr_value);
}

ssize_t splice(int fd_in, void *off_in, int fd_out, void *off_out, size_t len,
               unsigned int flags) {
  return (ssize_t)syscall(__NR_splice, fd_in, off_in, fd_out, off_out, len, flags);
}

ssize_t tee(int fd_in, int fd_out, size_t len, unsigned int flags) {
  return (ssize_t)syscall(__NR_tee, fd_in, fd_out, len, flags);
}

struct compat_mmsghdr {
  struct msghdr msg_hdr;
  unsigned int msg_len;
};

int recvmmsg(int fd, struct compat_mmsghdr *msgvec, unsigned int vlen,
             unsigned int flags, struct timespec *timeout) {
  return (int)syscall(__NR_recvmmsg, fd, msgvec, vlen, flags, timeout);
}

int sendmmsg(int fd, struct compat_mmsghdr *msgvec, unsigned int vlen,
             unsigned int flags) {
  return (int)syscall(__NR_sendmmsg, fd, msgvec, vlen, flags);
}

ssize_t process_vm_readv(pid_t pid, const struct iovec *local_iov,
                         unsigned long liovcnt, const struct iovec *remote_iov,
                         unsigned long riovcnt, unsigned long flags) {
  if (flags != 0) {
    errno = EINVAL;
    return -1;
  }
  return (ssize_t)syscall(__NR_process_vm_readv, pid, local_iov, liovcnt,
                          remote_iov, riovcnt, flags);
}

ssize_t process_vm_writev(pid_t pid, const struct iovec *local_iov,
                          unsigned long liovcnt, const struct iovec *remote_iov,
                          unsigned long riovcnt, unsigned long flags) {
  if (flags != 0) {
    errno = EINVAL;
    return -1;
  }
  return (ssize_t)syscall(__NR_process_vm_writev, pid, local_iov, liovcnt,
                          remote_iov, riovcnt, flags);
}

int compat_ppoll(struct pollfd *fds, nfds_t nfds, const struct timespec *tmo_p,
                 const sigset_t *sigmask) COMPAT_ASM("ppoll");
int compat_ppoll(struct pollfd *fds, nfds_t nfds, const struct timespec *tmo_p,
                 const sigset_t *sigmask) {
  return (int)syscall(__NR_ppoll, fds, nfds, tmo_p, sigmask, (size_t)8);
}

/* ---- namespace / system info ---- */

int setns(int fd, int nstype) {
  return (int)syscall(__NR_setns, fd, nstype);
}

int unshare(int flags) {
  return (int)syscall(__NR_unshare, flags);
}

int sethostname(const char *name, size_t len) {
  return (int)syscall(__NR_sethostname, name, len);
}

pid_t getsid(pid_t pid) {
  return (pid_t)syscall(__NR_getsid, pid);
}

int personality(unsigned long persona) {
  return (int)syscall(__NR_personality, persona);
}

pid_t wait4(pid_t pid, int *wstatus, int options, struct rusage *rusage) {
  return (pid_t)syscall(__NR_wait4, pid, wstatus, options, rusage);
}

/* ---- file syscalls ---- */

static int compat_access_check(const struct stat *st, int mode, int use_effective) {
  if (mode == F_OK) return 0;
  uid_t uid = use_effective ? geteuid() : getuid();
  gid_t gid = use_effective ? getegid() : getgid();
  if (uid == 0) {
    /* Linux: root can read/write; X_OK needs at least one execute bit for
     * regular files, directories are always searchable. */
    if ((mode & X_OK) && !S_ISDIR(st->st_mode) && (st->st_mode & 0111) == 0) {
      errno = EACCES;
      return -1;
    }
    return 0;
  }
  unsigned int bits;
  if ((uid_t)st->st_uid == uid) {
    bits = (st->st_mode >> 6) & 7;
  } else if ((gid_t)st->st_gid == gid) {
    bits = (st->st_mode >> 3) & 7;
  } else {
    int in_group = 0;
    gid_t groups[64];
    int ngroups = getgroups(64, groups);
    for (int i = 0; i < ngroups; i++) {
      if (groups[i] == (gid_t)st->st_gid) {
        in_group = 1;
        break;
      }
    }
    bits = in_group ? ((st->st_mode >> 3) & 7) : (st->st_mode & 7);
  }
  unsigned int need = 0;
  if (mode & R_OK) need |= 4;
  if (mode & W_OK) need |= 2;
  if (mode & X_OK) need |= 1;
  if ((bits & need) != need) {
    errno = EACCES;
    return -1;
  }
  return 0;
}

static int compat_faccessat_impl(int dirfd, const char *pathname, int mode, int flags) {
  if (mode != F_OK && (mode & ~(R_OK | W_OK | X_OK)) != 0) {
    errno = EINVAL;
    return -1;
  }
  if (flags & ~(AT_EACCESS | AT_SYMLINK_NOFOLLOW | AT_EMPTY_PATH)) {
    errno = EINVAL;
    return -1;
  }
  if (pathname == NULL) {
    errno = EFAULT;
    return -1;
  }
  if (flags == 0) {
    long r = syscall(__NR_faccessat, dirfd, pathname, mode);
    if (r == 0) return 0;
    if (errno != ENOSYS) return -1;
    if (dirfd == AT_FDCWD) return access(pathname, mode);
  }
  struct stat st;
  int r;
  if ((flags & AT_EMPTY_PATH) && pathname[0] == '\0') {
    if (dirfd == AT_FDCWD || dirfd < 0) {
      errno = EBADF;
      return -1;
    }
    r = fstat(dirfd, &st);
  } else {
    r = fstatat(dirfd, pathname, &st,
                (flags & AT_SYMLINK_NOFOLLOW) ? AT_SYMLINK_NOFOLLOW : 0);
  }
  if (r != 0) return -1;
  return compat_access_check(&st, mode, (flags & AT_EACCESS) != 0);
}

int faccessat(int dirfd, const char *pathname, int mode, int flags) {
  return compat_faccessat_impl(dirfd, pathname, mode, flags);
}

int faccessat2(int dirfd, const char *pathname, int mode, int flags) {
  long r = syscall(__NR_faccessat2, dirfd, pathname, mode, flags);
  if (r == 0) return 0;
  if (errno != ENOSYS && errno != EINVAL) return -1;
  /* Retry user-space for ENOSYS (kernel < 5.8).  EINVAL is re-validated by
   * the helper so invalid mode/flags still fail with EINVAL. */
  return compat_faccessat_impl(dirfd, pathname, mode, flags);
}

ssize_t readlinkat(int dirfd, const char *pathname, char *buf, size_t bufsiz) {
  return (ssize_t)syscall(__NR_readlinkat, dirfd, pathname, buf, bufsiz);
}

int symlinkat(const char *target, int newdirfd, const char *linkpath) {
  return (int)syscall(__NR_symlinkat, target, newdirfd, linkpath);
}

int linkat(int olddirfd, const char *oldpath, int newdirfd, const char *newpath, int flags) {
  return (int)syscall(__NR_linkat, olddirfd, oldpath, newdirfd, newpath, flags);
}

int mknodat(int dirfd, const char *pathname, mode_t mode, dev_t dev) {
  return (int)syscall(__NR_mknodat, dirfd, pathname, mode, (unsigned int)dev);
}

int mkfifoat(int dirfd, const char *pathname, mode_t mode) {
  return mknodat(dirfd, pathname, (mode & 07777) | S_IFIFO, 0);
}

int futimens(int fd, const struct timespec times[2]) {
  return (int)syscall(__NR_utimensat, fd, NULL, times, 0);
}

/* ---- xattrs ---- */

ssize_t getxattr(const char *path, const char *name, void *value, size_t size) {
  return (ssize_t)syscall(__NR_getxattr, path, name, value, size);
}
ssize_t lgetxattr(const char *path, const char *name, void *value, size_t size) {
  return (ssize_t)syscall(__NR_lgetxattr, path, name, value, size);
}
ssize_t fgetxattr(int fd, const char *name, void *value, size_t size) {
  return (ssize_t)syscall(__NR_fgetxattr, fd, name, value, size);
}
int setxattr(const char *path, const char *name, const void *value, size_t size, int flags) {
  return (int)syscall(__NR_setxattr, path, name, value, size, flags);
}
int lsetxattr(const char *path, const char *name, const void *value, size_t size, int flags) {
  return (int)syscall(__NR_lsetxattr, path, name, value, size, flags);
}
int fsetxattr(int fd, const char *name, const void *value, size_t size, int flags) {
  return (int)syscall(__NR_fsetxattr, fd, name, value, size, flags);
}
ssize_t listxattr(const char *path, char *list, size_t size) {
  return (ssize_t)syscall(__NR_listxattr, path, list, size);
}
ssize_t llistxattr(const char *path, char *list, size_t size) {
  return (ssize_t)syscall(__NR_llistxattr, path, list, size);
}
ssize_t flistxattr(int fd, char *list, size_t size) {
  return (ssize_t)syscall(__NR_flistxattr, fd, list, size);
}
int removexattr(const char *path, const char *name) {
  return (int)syscall(__NR_removexattr, path, name);
}
int lremovexattr(const char *path, const char *name) {
  return (int)syscall(__NR_lremovexattr, path, name);
}
int fremovexattr(int fd, const char *name) {
  return (int)syscall(__NR_fremovexattr, fd, name);
}

/* ---- LFS syscalls ---- */

static ssize_t compat_sendfile_fallback(int out_fd, int in_fd, int64_t *offset, size_t count) {
  if (count == 0) return 0;
  size_t bufsize = count < 65536 ? count : 65536;
  unsigned char *buf = (unsigned char *)malloc(bufsize);
  if (buf == NULL) {
    errno = ENOMEM;
    return -1;
  }
  size_t total = 0;
  int64_t in_pos = offset ? *offset : 0;
  int failed = 0;
  while (total < count) {
    size_t want = count - total;
    if (want > bufsize) want = bufsize;
    ssize_t n;
    if (offset) {
      n = pread64(in_fd, buf, want, (off64_t)in_pos);
    } else {
      n = read(in_fd, buf, want);
    }
    if (n < 0) {
      if (errno == EINTR) continue;
      failed = 1;
      break;
    }
    if (n == 0) break;
    size_t done = 0;
    while (done < (size_t)n) {
      ssize_t w = write(out_fd, buf + done, (size_t)n - done);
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
    total += (size_t)n;
    if (offset) {
      in_pos += n;
      *offset = in_pos;
    }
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

ssize_t sendfile64(int out_fd, int in_fd, int64_t *offset, size_t count) {
  long r = syscall(__NR_sendfile64, out_fd, in_fd, offset, count);
  if (r >= 0) return (ssize_t)r;
  if (errno != ENOSYS) return -1;
  return compat_sendfile_fallback(out_fd, in_fd, offset, count);
}

long arm_fallocate64(int fd, int mode, int64_t offset, int64_t len) {
  if (offset < 0 || len < 0) {
    errno = EINVAL;
    return -1;
  }
  register long r0 __asm__("r0") = (long)fd;
  register long r1 __asm__("r1") = (long)mode;
  register unsigned long r2 __asm__("r2") = (unsigned long)(uint64_t)offset;
  register unsigned long r3 __asm__("r3") = (unsigned long)((uint64_t)offset >> 32);
  register unsigned long r4 __asm__("r4") = (unsigned long)(uint64_t)len;
  register unsigned long r5 __asm__("r5") = (unsigned long)((uint64_t)len >> 32);
  register long r7 __asm__("r7") = __NR_fallocate;
  __asm__ __volatile__("svc #0"
                       : "+r"(r0)
                       : "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5), "r"(r7)
                       : "memory");
  long ret = r0;
  if (ret < 0 && ret >= -4095) {
    errno = (int)-ret;
    return -1;
  }
  return ret;
}

static int compat_zero_fill(int fd, int64_t offset, int64_t len) {
  if (offset + len < offset) {
    errno = EFBIG;
    return -1;
  }
  unsigned char *zeros = (unsigned char *)calloc(1, 65536);
  if (zeros == NULL) {
    errno = ENOMEM;
    return -1;
  }
  int64_t done = 0;
  int failed = 0;
  while (done < len) {
    int64_t remain = len - done;
    size_t chunk = remain > 65536 ? 65536 : (size_t)remain;
    ssize_t w = pwrite64(fd, zeros, chunk, (off64_t)(offset + done));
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
    done += w;
  }
  int saved = errno;
  free(zeros);
  if (failed) {
    errno = saved;
    return -1;
  }
  return 0;
}

int fallocate64(int fd, int mode, int64_t offset, int64_t len) {
  if (offset < 0 || len <= 0) {
    errno = EINVAL;
    return -1;
  }
  long r = arm_fallocate64(fd, mode, offset, len);
  if (r == 0) return 0;
  if (mode == 0 && (errno == ENOSYS || errno == EOPNOTSUPP)) {
    return compat_zero_fill(fd, offset, len);
  }
  if (mode != 0 && (errno == ENOSYS || errno == EOPNOTSUPP)) {
    errno = EOPNOTSUPP;
    return -1;
  }
  return -1;
}

int fallocate(int fd, int mode, off_t offset, off_t len) {
  return fallocate64(fd, mode, (int64_t)offset, (int64_t)len);
}

int posix_fadvise(int fd, off_t offset, off_t len, int advice) {
  (void)offset; (void)len;
  if (fd < 0) return EBADF;
  if (advice < 0 || advice > 5) return EINVAL;
  return 0; /* hint only; kernel 3.4 has fadvise, no-op is safe */
}

int posix_fadvise64(int fd, int64_t offset, int64_t len, int advice) {
  (void)offset; (void)len;
  if (fd < 0) return EBADF;
  if (advice < 0 || advice > 5) return EINVAL;
  return 0;
}

int posix_fallocate64(int fd, int64_t offset, int64_t len) {
  if (offset < 0 || len <= 0) return EINVAL;
  if (offset + len < offset) return EFBIG;
  if (fallocate64(fd, 0, offset, len) != 0) return errno;
  return 0;
}

int posix_fallocate(int fd, off_t offset, off_t len) {
  return posix_fallocate64(fd, (int64_t)offset, (int64_t)len);
}

int posix_madvise(void *addr, size_t len, int advice) {
  int r = madvise(addr, len, advice);
  return (r == 0) ? 0 : errno;
}

/* ---- resource limits ---- */

int prlimit(pid_t pid, int resource, const struct rlimit *new_limit, struct rlimit *old_limit) {
  struct {
    uint64_t cur;
    uint64_t max;
  } new64, old64;
  void *newp = NULL, *oldp = NULL;
  if (new_limit != NULL) {
    new64.cur = (new_limit->rlim_cur == RLIM_INFINITY) ? ~0ULL : (uint64_t)new_limit->rlim_cur;
    new64.max = (new_limit->rlim_max == RLIM_INFINITY) ? ~0ULL : (uint64_t)new_limit->rlim_max;
    newp = &new64;
  }
  if (old_limit != NULL) oldp = &old64;
  long r = syscall(__NR_prlimit64, pid, resource, newp, oldp);
  if (r != 0) {
    if (errno == ENOSYS && (pid == 0 || pid == getpid())) {
      if (old_limit != NULL && getrlimit(resource, old_limit) != 0) return -1;
      if (new_limit != NULL && setrlimit(resource, new_limit) != 0) return -1;
      return 0;
    }
    return -1;
  }
  if (old_limit != NULL) {
    old_limit->rlim_cur = (old64.cur > 0xffffffffULL) ? RLIM_INFINITY : (rlim_t)old64.cur;
    old_limit->rlim_max = (old64.max > 0xffffffffULL) ? RLIM_INFINITY : (rlim_t)old64.max;
  }
  return 0;
}

/* ---- sched affinity / cpu_set_t helpers ---- */

static int compat_cpu_set_add(compat_cpu_set_t *mask, size_t cpusetsize, int cpu) {
  if (cpu < 0) return 0;
  size_t byte = (size_t)cpu >> 3;
  if (byte >= cpusetsize || byte >= sizeof(*mask)) return 0;
  ((unsigned char *)mask)[byte] |= (unsigned char)(1u << (cpu & 7));
  return 1;
}

static int compat_parse_cpu_lines(const char *hex, const char *list,
                                  compat_cpu_set_t *mask, size_t cpusetsize) {
  int any = 0;
  memset(mask, 0, cpusetsize < sizeof(*mask) ? cpusetsize : sizeof(*mask));
  if (hex != NULL) {
    while (*hex == ' ' || *hex == '\t') hex++;
    uint64_t bits = 0;
    int digits = 0;
    while (*hex) {
      int v;
      if (*hex >= '0' && *hex <= '9') v = *hex - '0';
      else if (*hex >= 'a' && *hex <= 'f') v = *hex - 'a' + 10;
      else if (*hex >= 'A' && *hex <= 'F') v = *hex - 'A' + 10;
      else break;
      bits = (bits << 4) | (uint64_t)v;
      digits++;
      hex++;
    }
    if (digits > 0) {
      any = 1;
      for (int i = 0; i < 64; i++) {
        if (bits & (1ULL << i)) compat_cpu_set_add(mask, cpusetsize, i);
      }
    }
  }
  if (!any && list != NULL) {
    const char *p = list;
    while (*p == ' ' || *p == '\t') p++;
    while (*p && *p != '\n') {
      char *end = NULL;
      long first = strtol(p, &end, 10);
      if (end == p) break;
      long last = first;
      p = end;
      if (*p == '-') {
        p++;
        last = strtol(p, &end, 10);
        if (end == p) break;
        p = end;
      }
      if (first >= 0 && last >= first && last < 1024) {
        any = 1;
        for (long cpu = first; cpu <= last; cpu++)
          compat_cpu_set_add(mask, cpusetsize, (int)cpu);
      }
      if (*p == ',') p++;
      else break;
    }
  }
  return any ? 0 : -1;
}

static int compat_getaffinity_proc(pid_t pid, size_t cpusetsize, compat_cpu_set_t *mask) {
  char path[64];
  if (pid == 0 || pid == getpid()) {
    strcpy(path, "/proc/self/status");
  } else {
    snprintf(path, sizeof(path), "/proc/%d/status", (int)pid);
  }
  FILE *fp = fopen(path, "r");
  if (fp == NULL) return -1;
  char line[512];
  char hex[128];
  char list[512];
  hex[0] = '\0';
  list[0] = '\0';
  while (fgets(line, sizeof(line), fp) != NULL) {
    if (strncmp(line, "Cpus_allowed:", 13) == 0) {
      const char *p = line + 13;
      while (*p == ' ' || *p == '\t') p++;
      size_t n = 0;
      while (*p && *p != '\n' && *p != '\r' && n + 1 < sizeof(hex)) {
        hex[n++] = *p++;
      }
      hex[n] = '\0';
    } else if (strncmp(line, "Cpus_allowed_list:", 18) == 0) {
      const char *p = line + 18;
      while (*p == ' ' || *p == '\t') p++;
      size_t n = 0;
      while (*p && *p != '\n' && *p != '\r' && n + 1 < sizeof(list)) {
        list[n++] = *p++;
      }
      list[n] = '\0';
    }
  }
  fclose(fp);
  return compat_parse_cpu_lines(hex[0] ? hex : NULL, list[0] ? list : NULL,
                                mask, cpusetsize);
}

int sched_getaffinity(pid_t pid, size_t cpusetsize, compat_cpu_set_t *mask) {
  if (mask == NULL || cpusetsize == 0) {
    errno = EINVAL;
    return -1;
  }
  long r = syscall(__NR_sched_getaffinity, pid, cpusetsize, mask);
  if (r >= 0) return 0;
  if (errno != ENOSYS && errno != EPERM) return -1;
  int saved = errno;
  if (compat_getaffinity_proc(pid, cpusetsize, mask) == 0) return 0;
  errno = saved;
  return -1;
}

int sched_setaffinity(pid_t pid, size_t cpusetsize, const compat_cpu_set_t *mask) {
  if (mask == NULL || cpusetsize == 0) {
    errno = EINVAL;
    return -1;
  }
  return (int)syscall(__NR_sched_setaffinity, pid, cpusetsize, mask);
}

compat_cpu_set_t *__sched_cpualloc(size_t count) {
  size_t bytes = ((count + 31) / 32) * sizeof(unsigned long);
  return (compat_cpu_set_t *)malloc(bytes);
}

void __sched_cpufree(compat_cpu_set_t *set) {
  free(set);
}

int __sched_cpucount(size_t setsize, const compat_cpu_set_t *set) {
  if (set == NULL) return 0;
  size_t words = setsize / sizeof(unsigned long);
  if (words > sizeof(set->__bits) / sizeof(set->__bits[0]))
    words = sizeof(set->__bits) / sizeof(set->__bits[0]);
  int count = 0;
  for (size_t i = 0; i < words; i++) {
    count += __builtin_popcountl(set->__bits[i]);
  }
  return count;
}

/* ---- statvfs ---- */

static void statfs_to_statvfs(const struct statfs *in, struct compat_statvfs *out) {
  memset(out, 0, sizeof(*out));
  out->f_bsize = in->f_bsize;
  out->f_frsize = in->f_frsize ? in->f_frsize : in->f_bsize;
  out->f_blocks = (unsigned long)in->f_blocks;
  out->f_bfree = (unsigned long)in->f_bfree;
  out->f_bavail = (unsigned long)in->f_bavail;
  out->f_files = (unsigned long)in->f_files;
  out->f_ffree = (unsigned long)in->f_ffree;
  out->f_favail = (unsigned long)in->f_ffree;
  out->f_fsid = (unsigned long)in->f_fsid.__val[0];
  out->f_flag = in->f_flags & ~0x20u; /* private ST_VALID */
  out->f_namemax = in->f_namelen;
}

int statvfs(const char *path, struct compat_statvfs *buf) {
  struct statfs tmp;
  if (statfs(path, &tmp) != 0) return -1;
  statfs_to_statvfs(&tmp, buf);
  return 0;
}

int fstatvfs(int fd, struct compat_statvfs *buf) {
  struct statfs tmp;
  if (fstatfs(fd, &tmp) != 0) return -1;
  statfs_to_statvfs(&tmp, buf);
  return 0;
}

/* ---- getifaddrs via netlink (RTM_GETLINK + RTM_GETADDR) ---- */

struct ifaddrs {
  struct ifaddrs *ifa_next;
  char *ifa_name;
  unsigned int ifa_flags;
  struct sockaddr *ifa_addr;
  struct sockaddr *ifa_netmask;
  union {
    struct sockaddr *ifu_broadaddr;
    struct sockaddr *ifu_dstaddr;
  } ifa_ifu;
  void *ifa_data;
};
#define ifa_broadaddr ifa_ifu.ifu_broadaddr
#define ifa_dstaddr ifa_ifu.ifu_dstaddr
void freeifaddrs(struct ifaddrs *ifa);

static struct ifaddrs *ifa_alloc(struct ifaddrs **head, const char *name, unsigned int flags) {
  struct ifaddrs *n = (struct ifaddrs *)calloc(1, sizeof(*n));
  if (!n) return NULL;
  n->ifa_name = strdup(name ? name : "");
  n->ifa_flags = flags;
  if (!n->ifa_name) {
    free(n);
    return NULL;
  }
  n->ifa_next = *head;
  *head = n;
  return n;
}

static int nl_open(void) {
  int fd = socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, NETLINK_ROUTE);
  if (fd < 0) return -1;
  struct sockaddr_nl sa;
  memset(&sa, 0, sizeof(sa));
  sa.nl_family = AF_NETLINK;
  if (bind(fd, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
    close(fd);
    return -1;
  }
  return fd;
}

static int nl_request(int fd, int type) {
  struct {
    struct nlmsghdr n;
    struct ifinfomsg ifi;
  } req;
  memset(&req, 0, sizeof(req));
  req.n.nlmsg_len = NLMSG_LENGTH(sizeof(struct ifinfomsg));
  req.n.nlmsg_type = type;
  req.n.nlmsg_flags = NLM_F_REQUEST | NLM_F_DUMP;
  req.n.nlmsg_seq = 1;
  req.ifi.ifi_family = AF_UNSPEC;
  struct sockaddr_nl sa;
  memset(&sa, 0, sizeof(sa));
  sa.nl_family = AF_NETLINK;
  return sendto(fd, &req, req.n.nlmsg_len, 0, (struct sockaddr *)&sa, sizeof(sa)) < 0 ? -1 : 0;
}

static int nl_dump(int fd, int type, struct ifaddrs **head) {
  if (nl_request(fd, type) != 0) return -1;
  char buf[8192];
  for (;;) {
    ssize_t len = recv(fd, buf, sizeof(buf), 0);
    if (len < 0) {
      if (errno == EINTR) continue;
      return -1;
    }
    struct nlmsghdr *nh;
    for (nh = (struct nlmsghdr *)buf; NLMSG_OK(nh, (unsigned int)len); nh = NLMSG_NEXT(nh, len)) {
      if (nh->nlmsg_type == NLMSG_DONE) return 0;
      if (nh->nlmsg_type == NLMSG_ERROR) return -1;
      if (nh->nlmsg_type == RTM_NEWLINK && type == RTM_GETLINK) {
        struct ifinfomsg *ifi = (struct ifinfomsg *)NLMSG_DATA(nh);
        int alen = nh->nlmsg_len - NLMSG_LENGTH(sizeof(*ifi));
        struct rtattr *rta = IFLA_RTA(ifi);
        const char *name = "";
        for (; RTA_OK(rta, alen); rta = RTA_NEXT(rta, alen)) {
          if (rta->rta_type == IFLA_IFNAME) {
            name = (const char *)RTA_DATA(rta);
            break;
          }
        }
        ifa_alloc(head, name, ifi->ifi_flags);
      } else if (nh->nlmsg_type == RTM_NEWADDR && type == RTM_GETADDR) {
        struct ifaddrmsg *ifa = (struct ifaddrmsg *)NLMSG_DATA(nh);
        int alen = nh->nlmsg_len - NLMSG_LENGTH(sizeof(*ifa));
        struct rtattr *rta = IFA_RTA(ifa);
        const void *addr_data = NULL, *local_data = NULL;
        size_t addr_len = 0;
        for (; RTA_OK(rta, alen); rta = RTA_NEXT(rta, alen)) {
          if (rta->rta_type == IFA_ADDRESS) {
            addr_data = RTA_DATA(rta);
            addr_len = RTA_PAYLOAD(rta);
          } else if (rta->rta_type == IFA_LOCAL) {
            local_data = RTA_DATA(rta);
            if (addr_len == 0) addr_len = RTA_PAYLOAD(rta);
          }
        }
        if (addr_data == NULL && local_data == NULL) continue;
        if (ifa->ifa_family != AF_INET && ifa->ifa_family != AF_INET6) continue;
        char name[IFNAMSIZ];
        if (if_indextoname(ifa->ifa_index, name) == NULL) continue;
        struct ifaddrs *node = ifa_alloc(head, name, 0);
        if (!node) return -1;
        struct sockaddr_storage *ss = (struct sockaddr_storage *)calloc(1, sizeof(*ss));
        if (!ss) return -1;
        if (ifa->ifa_family == AF_INET) {
          struct sockaddr_in *sin = (struct sockaddr_in *)ss;
          sin->sin_family = AF_INET;
          const void *src = local_data ? local_data : addr_data;
          if (addr_len >= sizeof(sin->sin_addr)) memcpy(&sin->sin_addr, src, sizeof(sin->sin_addr));
          node->ifa_addr = (struct sockaddr *)sin;
          struct sockaddr_in *mask = (struct sockaddr_in *)calloc(1, sizeof(*mask));
          if (mask) {
            mask->sin_family = AF_INET;
            uint32_t m = ifa->ifa_prefixlen ? (0xffffffffu << (32 - ifa->ifa_prefixlen)) : 0;
            if (ifa->ifa_prefixlen >= 32) m = 0xffffffffu;
            uint32_t m_be = __builtin_bswap32(m); memcpy(&mask->sin_addr.s_addr, &m_be, 4);
            node->ifa_netmask = (struct sockaddr *)mask;
          }
        } else {
          struct sockaddr_in6 *sin6 = (struct sockaddr_in6 *)ss;
          sin6->sin6_family = AF_INET6;
          const void *src = local_data ? local_data : addr_data;
          if (addr_len >= sizeof(sin6->sin6_addr)) memcpy(&sin6->sin6_addr, src, sizeof(sin6->sin6_addr));
          node->ifa_addr = (struct sockaddr *)sin6;
          struct sockaddr_in6 *mask = (struct sockaddr_in6 *)calloc(1, sizeof(*mask));
          if (mask) {
            mask->sin6_family = AF_INET6;
            int bits = ifa->ifa_prefixlen;
            for (int i = 0; i < 16 && bits > 0; i++, bits -= 8) {
              mask->sin6_addr.s6_addr[i] = bits >= 8 ? 0xff : (unsigned char)(0xff << (8 - bits));
            }
            node->ifa_netmask = (struct sockaddr *)mask;
          }
        }
      }
    }
  }
}

int getifaddrs(struct ifaddrs **ifap) {
  if (ifap == NULL) {
    errno = EINVAL;
    return -1;
  }
  *ifap = NULL;
  int fd = nl_open();
  if (fd < 0) return -1;
  struct ifaddrs *head = NULL;
  if (nl_dump(fd, RTM_GETLINK, &head) != 0 || nl_dump(fd, RTM_GETADDR, &head) != 0) {
    int saved = errno;
    close(fd);
    freeifaddrs(head);
    errno = saved;
    return -1;
  }
  close(fd);
  *ifap = head;
  return 0;
}

void freeifaddrs(struct ifaddrs *ifa) {
  while (ifa != NULL) {
    struct ifaddrs *next = ifa->ifa_next;
    free(ifa->ifa_name);
    free(ifa->ifa_addr);
    free(ifa->ifa_netmask);
    free(ifa);
    ifa = next;
  }
}

/* ---- pty helpers ---- */

int compat_grantpt(int fd) COMPAT_ASM("grantpt");
int compat_grantpt(int fd) {
  (void)fd;
  return 0;
}

int posix_openpt(int flags) {
  return open("/dev/ptmx", flags);
}

int openpty(int *amaster, int *aslave, char *name, const void *termp, const void *winp) {
  int master = posix_openpt(O_RDWR | O_NOCTTY);
  if (master < 0) return -1;
  if (grantpt(master) != 0 || unlockpt(master) != 0) {
    close(master);
    return -1;
  }
  char *slave_name = ptsname(master);
  if (slave_name == NULL) {
    close(master);
    return -1;
  }
  int slave = open(slave_name, O_RDWR | O_NOCTTY);
  if (slave < 0) {
    close(master);
    return -1;
  }
  if (termp != NULL) {
    if (ioctl(slave, TCSETS, (const struct termios *)termp) != 0) {
      close(master);
      close(slave);
      return -1;
    }
  }
  if (winp != NULL) {
    ioctl(slave, TIOCSWINSZ, winp);
  }
  if (name != NULL) strcpy(name, slave_name);
  if (amaster) *amaster = master;
  if (aslave) *aslave = slave;
  return 0;
}

int forkpty(int *amaster, char *name, const void *termp, const void *winp) {
  int master = -1, slave = -1;
  if (openpty(&master, &slave, name, termp, winp) != 0) return -1;
  pid_t pid = fork();
  if (pid < 0) {
    close(master);
    close(slave);
    return -1;
  }
  if (pid == 0) {
    close(master);
    setsid();
    ioctl(slave, TIOCSCTTY, 0);
    dup2(slave, 0);
    dup2(slave, 1);
    dup2(slave, 2);
    if (slave > 2) close(slave);
    return 0;
  }
  close(slave);
  if (amaster) *amaster = master;
  else close(master);
  return pid;
}
