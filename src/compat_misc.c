/*
 * Signals, termios, pthreads, NSS, directory-tree, tree-search, and misc
 * compatibility entry points.
 */
#include "compat_internal.h"
#include <signal.h>
#include <pthread.h>
#include <termios.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <asm/unistd.h>
#include <dirent.h>
#include <pwd.h>
#include <grp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <dlfcn.h>
#include <android/log.h>

/* ---- signal set helpers (API-17 only has static inline versions) ---- */

int compat_sigemptyset(unsigned long *set) COMPAT_ASM("sigemptyset");
int compat_sigemptyset(unsigned long *set) {
  if (set == NULL) { errno = EINVAL; return -1; }
  set[0] = 0;
  set[1] = 0;
  return 0;
}

int compat_sigfillset(unsigned long *set) COMPAT_ASM("sigfillset");
int compat_sigfillset(unsigned long *set) {
  if (set == NULL) { errno = EINVAL; return -1; }
  set[0] = ~0UL;
  set[1] = ~0UL;
  return 0;
}

int compat_sigaddset(unsigned long *set, int signum) COMPAT_ASM("sigaddset");
int compat_sigaddset(unsigned long *set, int signum) {
  if (set == NULL || signum < 1 || signum > 64) { errno = EINVAL; return -1; }
  signum--;
  set[signum / (8 * sizeof(unsigned long))] |= 1UL << (signum % (8 * sizeof(unsigned long)));
  return 0;
}

int compat_sigdelset(unsigned long *set, int signum) COMPAT_ASM("sigdelset");
int compat_sigdelset(unsigned long *set, int signum) {
  if (set == NULL || signum < 1 || signum > 64) { errno = EINVAL; return -1; }
  signum--;
  set[signum / (8 * sizeof(unsigned long))] &= ~(1UL << (signum % (8 * sizeof(unsigned long))));
  return 0;
}

int compat_sigismember(unsigned long *set, int signum) COMPAT_ASM("sigismember");
int compat_sigismember(unsigned long *set, int signum) {
  if (set == NULL || signum < 1 || signum > 64) { errno = EINVAL; return -1; }
  signum--;
  return (int)((set[signum / (8 * sizeof(unsigned long))] >>
                (signum % (8 * sizeof(unsigned long)))) & 1UL);
}

__sighandler_t compat_signal(int s, __sighandler_t f) COMPAT_ASM("signal");
__sighandler_t compat_signal(int s, __sighandler_t f) {
  return bsd_signal(s, f);
}

int __libc_current_sigrtmin(void) { return 35; }
int __libc_current_sigrtmax(void) { return 64; }

int sigqueue(pid_t pid, int sig, const union sigval value) {
  siginfo_t si;
  memset(&si, 0, sizeof(si));
  si.si_signo = sig;
  si.si_code = SI_QUEUE;
  si.si_pid = getpid();
  si.si_uid = getuid();
  si.si_value = value;
  return (int)syscall(__NR_rt_sigqueueinfo, pid, sig, &si);
}

/* ---- termios functions (static inlines in API-17 headers) ---- */

speed_t compat_cfgetospeed(const struct termios *t) COMPAT_ASM("cfgetospeed");
speed_t compat_cfgetospeed(const struct termios *t) {
  return (speed_t)(t->c_cflag & CBAUD);
}

speed_t compat_cfgetispeed(const struct termios *t) COMPAT_ASM("cfgetispeed");
speed_t compat_cfgetispeed(const struct termios *t) {
  return (speed_t)(t->c_cflag & CBAUD);
}

int compat_cfsetospeed(struct termios *t, speed_t speed) COMPAT_ASM("cfsetospeed");
int compat_cfsetospeed(struct termios *t, speed_t speed) {
  t->c_cflag = (t->c_cflag & ~CBAUD) | (speed & CBAUD);
  return 0;
}

int compat_cfsetispeed(struct termios *t, speed_t speed) COMPAT_ASM("cfsetispeed");
int compat_cfsetispeed(struct termios *t, speed_t speed) {
  if (speed == 0) {
    return 0;
  }
  t->c_cflag = (t->c_cflag & ~CBAUD) | (speed & CBAUD);
  return 0;
}

int compat_cfsetspeed(struct termios *t, speed_t speed) COMPAT_ASM("cfsetspeed");
int compat_cfsetspeed(struct termios *t, speed_t speed) {
  return compat_cfsetospeed(t, speed);
}

void compat_cfmakeraw(struct termios *t) COMPAT_ASM("cfmakeraw");
void compat_cfmakeraw(struct termios *t) {
  t->c_iflag &= ~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL | IXON);
  t->c_oflag &= ~OPOST;
  t->c_lflag &= ~(ECHO | ECHONL | ICANON | ISIG | IEXTEN);
  t->c_cflag &= ~(CSIZE | PARENB);
  t->c_cflag |= CS8;
  t->c_cc[VMIN] = 1;
  t->c_cc[VTIME] = 0;
}

int compat_tcgetattr(int fd, struct termios *t) COMPAT_ASM("tcgetattr");
int compat_tcgetattr(int fd, struct termios *t) {
  return ioctl(fd, TCGETS, t);
}

int compat_tcsetattr(int fd, int actions, const struct termios *t) COMPAT_ASM("tcsetattr");
int compat_tcsetattr(int fd, int actions, const struct termios *t) {
  int req;
  switch (actions) {
    case TCSANOW: req = TCSETS; break;
    case TCSADRAIN: req = TCSETSW; break;
    case TCSAFLUSH: req = TCSETSF; break;
    default: errno = EINVAL; return -1;
  }
  return ioctl(fd, req, t);
}

int compat_tcflow(int fd, int action) COMPAT_ASM("tcflow");
int compat_tcflow(int fd, int action) { return ioctl(fd, TCXONC, action); }

int compat_tcflush(int fd, int queue) COMPAT_ASM("tcflush");
int compat_tcflush(int fd, int queue) { return ioctl(fd, TCFLSH, queue); }

int compat_tcdrain(int fd) COMPAT_ASM("tcdrain");
int compat_tcdrain(int fd) { return ioctl(fd, TCSBRK, 1); }

int compat_tcsendbreak(int fd, int duration) COMPAT_ASM("tcsendbreak");
int compat_tcsendbreak(int fd, int duration) {
#ifdef TCSBRKP
  return ioctl(fd, TCSBRKP, duration);
#else
  (void)duration;
  return ioctl(fd, TCSBRK, 0);
#endif
}

pid_t compat_tcgetsid(int fd) COMPAT_ASM("tcgetsid");
pid_t compat_tcgetsid(int fd) {
  pid_t pid;
  return ioctl(fd, TIOCGSID, &pid) ? (pid_t)-1 : pid;
}

/* ---- pthread helpers ---- */

typedef int (*compat_cond_timedwait_fn)(pthread_cond_t *, pthread_mutex_t *,
                                        const struct timespec *);
extern int pthread_cond_timedwait_monotonic_np(pthread_cond_t *, pthread_mutex_t *, const struct timespec *);

static compat_cond_timedwait_fn g_real_cond_timedwait;
static pthread_once_t g_real_cond_timedwait_once = PTHREAD_ONCE_INIT;

static void resolve_real_cond_timedwait(void) {
  g_real_cond_timedwait = (compat_cond_timedwait_fn)dlsym(RTLD_NEXT, "pthread_cond_timedwait");
}

/* Encode clock id in bits 8+ of pthread_condattr_t (long); bit 0 is pshared. */
#define ATTR_CLOCK(attr) ((clockid_t)(((unsigned long)(attr) >> 8) & 0xff))
#define ATTR_PSHARED(attr) ((int)((unsigned long)(attr) & 1UL))

static struct {
  pthread_cond_t *cond;
  clockid_t clock;
} g_cond_clocks[128];
static volatile int g_cond_lock = 0;

static void cond_table_lock(void) {
  while (__sync_lock_test_and_set(&g_cond_lock, 1)) {
    while (g_cond_lock) { }
  }
}
static void cond_table_unlock(void) { __sync_lock_release(&g_cond_lock); }

static void cond_register(pthread_cond_t *cond, clockid_t clock) {
  cond_table_lock();
  for (int i = 0; i < 128; i++) {
    if (g_cond_clocks[i].cond == NULL || g_cond_clocks[i].cond == cond) {
      g_cond_clocks[i].cond = cond;
      g_cond_clocks[i].clock = clock;
      break;
    }
  }
  cond_table_unlock();
}

static clockid_t cond_lookup(pthread_cond_t *cond) {
  clockid_t clock = CLOCK_REALTIME;
  cond_table_lock();
  for (int i = 0; i < 128; i++) {
    if (g_cond_clocks[i].cond == cond) {
      clock = g_cond_clocks[i].clock;
      break;
    }
  }
  cond_table_unlock();
  return clock;
}

static void cond_remove(pthread_cond_t *cond) {
  cond_table_lock();
  for (int i = 0; i < 128; i++) {
    if (g_cond_clocks[i].cond == cond) {
      g_cond_clocks[i].cond = NULL;
      break;
    }
  }
  cond_table_unlock();
}

int pthread_condattr_init(pthread_condattr_t *attr) {
  if (attr == NULL) return EINVAL;
  *attr = 0;
  return 0;
}

int pthread_condattr_destroy(pthread_condattr_t *attr) {
  if (attr == NULL) return EINVAL;
  *attr = 0;
  return 0;
}

int pthread_condattr_getpshared(pthread_condattr_t *attr, int *pshared) {
  if (attr == NULL || pshared == NULL) return EINVAL;
  *pshared = ATTR_PSHARED(*attr);
  return 0;
}

int pthread_condattr_setpshared(pthread_condattr_t *attr, int pshared) {
  if (attr == NULL) return EINVAL;
  if (pshared != PTHREAD_PROCESS_PRIVATE && pshared != PTHREAD_PROCESS_SHARED) return EINVAL;
  *attr = (pthread_condattr_t)(((unsigned long)*attr & ~1UL) | (unsigned long)pshared);
  return 0;
}

int pthread_condattr_setclock(pthread_condattr_t *attr, clockid_t clock_id) {
  if (attr == NULL) return EINVAL;
  if (clock_id != CLOCK_REALTIME && clock_id != CLOCK_MONOTONIC) return EINVAL;
  *attr = (pthread_condattr_t)(((unsigned long)*attr & 0xffUL) | ((unsigned long)clock_id << 8));
  return 0;
}

int pthread_condattr_getclock(const pthread_condattr_t *attr, clockid_t *clock_id) {
  if (attr == NULL || clock_id == NULL) return EINVAL;
  *clock_id = ATTR_CLOCK(*attr);
  return 0;
}

int pthread_cond_init(pthread_cond_t *cond, const pthread_condattr_t *attr) {
  if (cond == NULL) return EINVAL;
  cond->value = 0;
  clockid_t clock = CLOCK_REALTIME;
  if (attr != NULL) {
    if (ATTR_PSHARED(*attr)) cond->value |= 0x1;
    clock = ATTR_CLOCK(*attr);
    if (clock != CLOCK_REALTIME && clock != CLOCK_MONOTONIC) clock = CLOCK_REALTIME;
  }
  cond_register(cond, clock);
  return 0;
}

int pthread_cond_destroy(pthread_cond_t *cond) {
  if (cond == NULL) return EINVAL;
  cond_remove(cond);
  cond->value = 0xdeadc04d;
  return 0;
}

int pthread_cond_timedwait(pthread_cond_t *cond, pthread_mutex_t *mutex,
                           const struct timespec *abstime) {
  if (cond_lookup(cond) == CLOCK_MONOTONIC) {
    return pthread_cond_timedwait_monotonic_np(cond, mutex, abstime);
  }
  pthread_once(&g_real_cond_timedwait_once, resolve_real_cond_timedwait);
  compat_cond_timedwait_fn real_fn = g_real_cond_timedwait;
  if (real_fn != NULL) {
    return real_fn(cond, mutex, abstime);
  }
  /* Fallback if RTLD_NEXT lookup is unavailable: convert the realtime
   * deadline to a CLOCK_MONOTONIC deadline and use API-17 bionic's
   * monotonic timedwait. */
  if (cond == NULL || mutex == NULL || abstime == NULL ||
      abstime->tv_nsec < 0 || abstime->tv_nsec >= 1000000000L) {
    return EINVAL;
  }
  struct timespec now_rt, now_mono, mono;
  if (clock_gettime(CLOCK_REALTIME, &now_rt) != 0 ||
      clock_gettime(CLOCK_MONOTONIC, &now_mono) != 0) {
    return errno != 0 ? errno : EINVAL;
  }
  int64_t rel_ns = ((int64_t)abstime->tv_sec - (int64_t)now_rt.tv_sec) * 1000000000LL +
                   ((int64_t)abstime->tv_nsec - (int64_t)now_rt.tv_nsec);
  int64_t mono_ns = (int64_t)now_mono.tv_sec * 1000000000LL + (int64_t)now_mono.tv_nsec;
  if (rel_ns > 0) {
    mono_ns += rel_ns;
  } else if (mono_ns > 0) {
    mono_ns -= 1;  /* already expired: ensure deadline is in the past */
  }
  mono.tv_sec = (time_t)(mono_ns / 1000000000LL);
  mono.tv_nsec = (long)(mono_ns % 1000000000LL);
  return pthread_cond_timedwait_monotonic_np(cond, mutex, &mono);
}

int pthread_mutex_timedlock(pthread_mutex_t *mutex, const struct timespec *abstime) {
  if (mutex == NULL || abstime == NULL) return EINVAL;
  for (;;) {
    int r = pthread_mutex_trylock(mutex);
    if (r == 0) return 0;
    if (r != EBUSY) return r;
    struct timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    int64_t remain_ns = ((int64_t)abstime->tv_sec - now.tv_sec) * 1000000000LL +
                        (abstime->tv_nsec - now.tv_nsec);
    if (remain_ns <= 0) return ETIMEDOUT;
    int64_t sleep_ns = remain_ns < 2000000LL ? remain_ns : 2000000LL;
    struct timespec ts;
    ts.tv_sec = sleep_ns / 1000000000LL;
    ts.tv_nsec = sleep_ns % 1000000000LL;
    nanosleep(&ts, NULL);
  }
}

typedef struct { volatile int32_t v[2]; } compat_spin_t;

int pthread_spin_init(compat_spin_t *lock, int pshared) {
  (void)pshared;
  if (lock == NULL) return EINVAL;
  lock->v[0] = 0;
  lock->v[1] = 0;
  return 0;
}

int pthread_spin_destroy(compat_spin_t *lock) {
  if (lock == NULL) return EINVAL;
  if (__sync_lock_test_and_set(&lock->v[0], 0) != 0) {
    __sync_lock_release(&lock->v[0]);
    return EBUSY;
  }
  return 0;
}

int pthread_spin_trylock(compat_spin_t *lock) {
  if (lock == NULL) return EINVAL;
  return __sync_lock_test_and_set(&lock->v[0], 1) ? EBUSY : 0;
}

int pthread_spin_lock(compat_spin_t *lock) {
  if (lock == NULL) return EINVAL;
  while (__sync_lock_test_and_set(&lock->v[0], 1)) {
    while (lock->v[0]) { __asm__ __volatile__("yield"); }
  }
  return 0;
}

int pthread_spin_unlock(compat_spin_t *lock) {
  if (lock == NULL) return EINVAL;
  __sync_lock_release(&lock->v[0]);
  return 0;
}

/* __register_atfork: API-17 libc implements pthread_atfork() internally. */
extern int pthread_atfork(void (*)(void), void (*)(void), void (*)(void)) __attribute__((weak));

struct compat_atfork_fallback {
  void (*prepare)(void);
  void (*parent)(void);
  void (*child)(void);
  struct compat_atfork_fallback *next;
};
static struct compat_atfork_fallback *g_atfork_fallback;

int __register_atfork(void (*prepare)(void), void (*parent)(void), void (*child)(void), void *dso_handle) {
  (void)dso_handle;
  if (pthread_atfork != NULL) {
    return pthread_atfork(prepare, parent, child);
  }
  /* Fallback: register the handlers but they cannot run without a fork hook. */
  struct compat_atfork_fallback *n = (struct compat_atfork_fallback *)malloc(sizeof(*n));
  if (n == NULL) return ENOMEM;
  n->prepare = prepare;
  n->parent = parent;
  n->child = child;
  n->next = g_atfork_fallback;
  g_atfork_fallback = n;
  return 0;
}

int __unregister_atfork(void *dso_handle) {
  (void)dso_handle;
  return 0;
}

/* ---- GNU error() ---- */

unsigned int error_message_count = 0;
void (*error_print_progname)(void) = NULL;
int error_one_per_line = 0;

const char *getprogname(void) {
  extern char *__progname;
  return __progname ? __progname : "";
}

static void error_head(void) {
  ++error_message_count;
  if (error_print_progname != NULL) {
    error_print_progname();
  } else {
    fflush(stdout);
    fprintf(stderr, "%s:", getprogname());
  }
}

static void error_tail(int status, int errnum) {
  if (errnum != 0) fprintf(stderr, ": %s", strerror(errnum));
  fputc('\n', stderr);
  fflush(stderr);
  if (status != 0) exit(status);
}

void error(int status, int errnum, const char *fmt, ...) {
  error_head();
  fputc(' ', stderr);
  va_list ap;
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  error_tail(status, errnum);
}

void error_at_line(int status, int errnum, const char *file, unsigned int line,
                   const char *fmt, ...) {
  if (error_one_per_line) {
    static const char *last_file;
    static unsigned int last_line;
    if (last_file != NULL && last_line == line && strcmp(last_file, file) == 0) return;
    last_file = file;
    last_line = line;
  }
  error_head();
  fprintf(stderr, "%s:%u: ", file, line);
  va_list ap;
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  error_tail(status, errnum);
}

/* ---- passwd/group _r wrappers ---- */

static int copy_pw_strings(char **dst, const char *src, char **buf, size_t *space) {
  size_t len = strlen(src) + 1;
  if (len > *space) return ERANGE;
  *dst = *buf;
  memcpy(*buf, src, len);
  *buf += len;
  *space -= len;
  return 0;
}

static int fill_passwd(const struct passwd *src, struct passwd *dst, char *buf,
                       size_t buflen, struct passwd **result) {
  if (src == NULL) { *result = NULL; return 0; }
  if (buflen < sizeof(struct passwd)) return ERANGE;
  char *p = buf;
  size_t space = buflen;
  struct passwd tmp = *src;
  int r;
  r = copy_pw_strings(&tmp.pw_name, src->pw_name ? src->pw_name : "", &p, &space);
  if (r) return r;
  r = copy_pw_strings(&tmp.pw_passwd, src->pw_passwd ? src->pw_passwd : "", &p, &space);
  if (r) return r;
  r = copy_pw_strings(&tmp.pw_dir, src->pw_dir ? src->pw_dir : "", &p, &space);
  if (r) return r;
  r = copy_pw_strings(&tmp.pw_shell, src->pw_shell ? src->pw_shell : "", &p, &space);
  if (r) return r;
  *dst = tmp;
  *result = dst;
  return 0;
}

static int fill_group(const struct group *src, struct group *dst, char *buf,
                      size_t buflen, struct group **result) {
  if (src == NULL) { *result = NULL; return 0; }
  if (buflen < sizeof(struct group)) return ERANGE;
  char *p = buf;
  size_t space = buflen;
  struct group tmp = *src;
  int r = copy_pw_strings(&tmp.gr_name, src->gr_name ? src->gr_name : "", &p, &space);
  if (r) return r;
  r = copy_pw_strings(&tmp.gr_passwd, src->gr_passwd ? src->gr_passwd : "", &p, &space);
  if (r) return r;
  if (src->gr_mem != NULL) {
    size_t nmem = 0;
    while (src->gr_mem[nmem]) nmem++;
    size_t need = (nmem + 1) * sizeof(char *);
    p = (char *)(((uintptr_t)p + sizeof(char *) - 1) & ~(uintptr_t)(sizeof(char *) - 1));
    if ((size_t)(p - buf) + need > buflen) return ERANGE;
    char **mem = (char **)p;
    p += need;
    size_t used = (size_t)(p - buf);
    space = buflen - used;
    for (size_t i = 0; i < nmem; i++) {
      r = copy_pw_strings(&mem[i], src->gr_mem[i], &p, &space);
      if (r) return r;
    }
    mem[nmem] = NULL;
    tmp.gr_mem = mem;
  } else {
    tmp.gr_mem = NULL;
  }
  *dst = tmp;
  *result = dst;
  return 0;
}

int getpwnam_r(const char *name, struct passwd *pwd, char *buf, size_t buflen,
               struct passwd **result) {
  if (name == NULL || pwd == NULL || buf == NULL || result == NULL) return EINVAL;
  return fill_passwd(getpwnam(name), pwd, buf, buflen, result);
}

int getpwuid_r(uid_t uid, struct passwd *pwd, char *buf, size_t buflen,
               struct passwd **result) {
  if (pwd == NULL || buf == NULL || result == NULL) return EINVAL;
  return fill_passwd(getpwuid(uid), pwd, buf, buflen, result);
}

int getgrnam_r(const char *name, struct group *grp, char *buf, size_t buflen,
               struct group **result) {
  if (name == NULL || grp == NULL || buf == NULL || result == NULL) return EINVAL;
  return fill_group(getgrnam(name), grp, buf, buflen, result);
}

int getgrgid_r(gid_t gid, struct group *grp, char *buf, size_t buflen,
               struct group **result) {
  if (grp == NULL || buf == NULL || result == NULL) return EINVAL;
  return fill_group(getgrgid(gid), grp, buf, buflen, result);
}

/* ---- exec helpers ---- */

int execvpe(const char *file, char *const argv[], char *const envp[]) {
  if (file == NULL || file[0] == '\0') {
    errno = ENOENT;
    return -1;
  }
  if (strchr(file, '/') != NULL) {
    return execve(file, argv, envp);
  }
  const char *path = NULL;
  if (envp != NULL) {
    for (char *const *e = envp; *e != NULL; e++) {
      if (strncmp(*e, "PATH=", 5) == 0) {
        path = *e + 5;
        break;
      }
    }
  }
  if (path == NULL) path = "/system/bin:/system/xbin:/vendor/bin:/data/data/com.termux/files/usr/bin";
  int saw_eacces = 0;
  const char *p = path;
  while (1) {
    const char *end = strchr(p, ':');
    size_t dlen = end ? (size_t)(end - p) : strlen(p);
    size_t flen = strlen(file);
    char *candidate = (char *)malloc(dlen + 1 + flen + 1);
    if (candidate == NULL) {
      errno = ENOMEM;
      return -1;
    }
    if (dlen == 0) {
      memcpy(candidate, file, flen + 1);
    } else {
      memcpy(candidate, p, dlen);
      candidate[dlen] = '/';
      memcpy(candidate + dlen + 1, file, flen + 1);
    }
    execve(candidate, argv, envp);
    int saved = errno;
    free(candidate);
    if (saved == EACCES) saw_eacces = 1;
    if (saved != ENOENT && saved != ENOTDIR && saved != EACCES && saved != ENOEXEC) {
      errno = saved;
      return -1;
    }
    if (end == NULL) break;
    p = end + 1;
  }
  errno = saw_eacces ? EACCES : ENOENT;
  return -1;
}

int fexecve(int fd, char *const argv[], char *const envp[]) {
  char path[64];
  snprintf(path, sizeof(path), "/proc/self/fd/%d", fd);
  execve(path, argv, envp);
  return -1;
}

/* ---- nftw ---- */

#define FTW_F 0
#define FTW_D 1
#define FTW_DNR 2
#define FTW_NS 3
#define FTW_SL 4
#define FTW_SLN 5
#define FTW_PHYS 1
#define FTW_MOUNT 2
#define FTW_CHDIR 4
#define FTW_DEPTH 8
struct FTW {
  int base;
  int level;
};

typedef int (*compat_nftw_fn)(const char *, const struct stat *, int, struct FTW *);

static int nftw_walk(const char *path, compat_nftw_fn fn, int nopenfd, int flags,
                     int level, dev_t root_dev, int is_root) {
  (void)nopenfd;
  struct stat st;
  int is_link = 0;
  if (lstat(path, &st) != 0) {
    return fn(path, &st, FTW_NS, &(struct FTW){ (int)strlen(path), level });
  }
  is_link = S_ISLNK(st.st_mode);
  if (is_link && !(flags & FTW_PHYS)) {
    struct stat target;
    if (stat(path, &target) != 0) {
      struct FTW f = { 0, level };
      const char *slash = strrchr(path, '/');
      f.base = slash ? (int)(slash - path) + 1 : 0;
      return fn(path, &st, FTW_SLN, &f);
    }
    st = target;
  }
  const char *base = strrchr(path, '/');
  int base_off = base ? (int)(base - path) + 1 : 0;
  struct FTW f = { base_off, level };
  if (is_link && (flags & FTW_PHYS)) {
    return fn(path, &st, FTW_SL, &f);
  }
  if (!S_ISDIR(st.st_mode)) {
    return fn(path, &st, FTW_F, &f);
  }
  if (is_root) root_dev = st.st_dev;
  if ((flags & FTW_MOUNT) && st.st_dev != root_dev) {
    return fn(path, &st, FTW_F, &f);
  }
  if (!(flags & FTW_DEPTH)) {
    int r = fn(path, &st, FTW_D, &f);
    if (r != 0) return r;
  }
  DIR *dir = opendir(path);
  if (dir == NULL) {
    return fn(path, &st, FTW_DNR, &f);
  }
  size_t plen = strlen(path);
  int result = 0;
  struct dirent *de;
  while ((de = readdir(dir)) != NULL) {
    if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
    size_t nlen = strlen(de->d_name);
    char *child = (char *)malloc(plen + 1 + nlen + 1);
    if (child == NULL) {
      result = -1;
      break;
    }
    memcpy(child, path, plen);
    size_t pos = plen;
    if (pos == 0 || child[pos - 1] != '/') child[pos++] = '/';
    memcpy(child + pos, de->d_name, nlen + 1);
    result = nftw_walk(child, fn, nopenfd, flags, level + 1, root_dev, 0);
    free(child);
    if (result != 0) break;
  }
  closedir(dir);
  if (result != 0) return result;
  if (flags & FTW_DEPTH) {
    return fn(path, &st, FTW_D, &f);
  }
  return 0;
}

int nftw(const char *dirpath, compat_nftw_fn fn, int nopenfd, int flags) {
  if (dirpath == NULL || fn == NULL) {
    errno = EINVAL;
    return -1;
  }
  return nftw_walk(dirpath, fn, nopenfd, flags, 0, 0, 1);
}

/* ---- tsearch/tfind/tdelete/twalk/tdestroy ---- */

typedef int (*compat_cmp_fn)(const void *, const void *);
typedef void (*compat_action_fn)(const void *, int, int);
enum { compat_preorder = 0, compat_postorder = 1, compat_endorder = 2, compat_leaf = 3 };

struct tnode {
  const void *key;
  struct tnode *left;
  struct tnode *right;
};

void *tsearch(const void *key, void **rootp, compat_cmp_fn compar) {
  if (rootp == NULL || compar == NULL) return NULL;
  struct tnode **link = (struct tnode **)rootp;
  while (*link != NULL) {
    int cmp = compar(key, (*link)->key);
    if (cmp == 0) return (void *)&(*link)->key;
    link = (cmp < 0) ? &(*link)->left : &(*link)->right;
  }
  struct tnode *n = (struct tnode *)calloc(1, sizeof(*n));
  if (n == NULL) return NULL;
  n->key = key;
  *link = n;
  return (void *)&n->key;
}

void *tfind(const void *key, void *const *rootp, compat_cmp_fn compar) {
  if (rootp == NULL || compar == NULL) return NULL;
  struct tnode *n = (struct tnode *)*rootp;
  while (n != NULL) {
    int cmp = compar(key, n->key);
    if (cmp == 0) return (void *)&n->key;
    n = (cmp < 0) ? n->left : n->right;
  }
  return NULL;
}

static struct tnode *tdelete_rec(const void *key, struct tnode *root, compat_cmp_fn compar,
                                 struct tnode **removed) {
  if (root == NULL) return NULL;
  int cmp = compar(key, root->key);
  if (cmp < 0) {
    root->left = tdelete_rec(key, root->left, compar, removed);
  } else if (cmp > 0) {
    root->right = tdelete_rec(key, root->right, compar, removed);
  } else {
    *removed = root;
    if (root->left == NULL) {
      struct tnode *r = root->right;
      root->left = root->right = NULL;
      return r;
    }
    if (root->right == NULL) {
      struct tnode *l = root->left;
      root->left = root->right = NULL;
      return l;
    }
    /* Find successor (minimum of right subtree) */
    struct tnode **succ = &root->right;
    while ((*succ)->left != NULL) succ = &(*succ)->left;
    struct tnode *s = *succ;
    *succ = s->right;
    s->left = root->left;
    s->right = root->right;
    root->left = root->right = NULL;
    return s;
  }
  return root;
}

void *tdelete(const void *key, void **rootp, compat_cmp_fn compar) {
  if (rootp == NULL || *rootp == NULL || compar == NULL) return NULL;
  if (compar(key, ((struct tnode *)*rootp)->key) == 0) {
    struct tnode *removed = NULL;
    struct tnode *newroot = tdelete_rec(key, (struct tnode *)*rootp, compar, &removed);
    *rootp = newroot;
    if (removed != NULL) {
      void *k = (void *)removed->key;
      free(removed);
      /* POSIX returns parent of deleted node; we don't track it, return key pointer. */
      return k;
    }
    return NULL;
  }
  struct tnode *parent = (struct tnode *)*rootp;
  struct tnode *n = parent;
  while (n != NULL) {
    int cmp = compar(key, n->key);
    if (cmp == 0) break;
    parent = n;
    n = (cmp < 0) ? n->left : n->right;
  }
  if (n == NULL) return NULL;
  struct tnode *removed = NULL;
  struct tnode *replacement = tdelete_rec(key, n, compar, &removed);
  if (parent->left == n) parent->left = replacement;
  else parent->right = replacement;
  if (removed != NULL) {
    free(removed);
    return parent;
  }
  return NULL;
}

static void twalk_rec(const struct tnode *n, compat_action_fn action, int depth, int is_root) {
  if (n == NULL) return;
  if (is_root) action((const void *)n, compat_preorder, depth);
  if (n->left == NULL && n->right == NULL) {
    action((const void *)n, compat_leaf, depth);
  } else {
    if (n->left) twalk_rec(n->left, action, depth + 1, 0);
    action((const void *)n, compat_postorder, depth);
    if (n->right) twalk_rec(n->right, action, depth + 1, 0);
    action((const void *)n, compat_endorder, depth);
  }
}

void twalk(const void *root, compat_action_fn action) {
  if (root == NULL || action == NULL) return;
  twalk_rec((const struct tnode *)root, action, 0, 1);
}

void tdestroy(void *root, void (*free_node)(void *)) {
  struct tnode *n = (struct tnode *)root;
  if (n == NULL) return;
  tdestroy(n->left, free_node);
  tdestroy(n->right, free_node);
  if (free_node) free_node((void *)n->key);
  free(n);
}

/* ---- exclusive getcwd/chk etc. not here ---- */

/* ---- getauxval / getpagesize / clock_getcpuclockid ---- */

static unsigned long g_auxv[64][2];
static int g_auxv_count = -1;

static void load_auxv(void) {
  if (g_auxv_count >= 0) return;
  g_auxv_count = 0;
  int fd = open("/proc/self/auxv", O_RDONLY | O_CLOEXEC);
  if (fd < 0) return;
  unsigned long buf[64 * 2];
  ssize_t n = read(fd, buf, sizeof(buf));
  close(fd);
  if (n <= 0) return;
  int count = (int)(n / (ssize_t)(2 * sizeof(unsigned long)));
  if (count > 64) count = 64;
  for (int i = 0; i < count; i++) {
    g_auxv[i][0] = buf[i * 2];
    g_auxv[i][1] = buf[i * 2 + 1];
    if (buf[i * 2] == 0) break;
    g_auxv_count = i + 1;
  }
}

unsigned long getauxval(unsigned long type) {
  load_auxv();
  for (int i = 0; i < g_auxv_count; i++) {
    if (g_auxv[i][0] == type) return g_auxv[i][1];
    if (g_auxv[i][0] == 0) break;
  }
  errno = ENOENT;
  return 0;
}

int compat_getpagesize(void) COMPAT_ASM("getpagesize");
int compat_getpagesize(void) {
  long r = sysconf(_SC_PAGESIZE);
  return (r > 0) ? (int)r : 4096;
}

int clock_getcpuclockid(pid_t pid, clockid_t *clockid) {
  if (clockid == NULL) return EINVAL;
  clockid_t result = ~(clockid_t)pid << 3;
  result |= 2;
  struct timespec ts;
  if (clock_getres(result, &ts) == -1) return ESRCH;
  *clockid = result;
  return 0;
}

/* ---- __cmsg_nxthdr ---- */

struct cmsghdr *compat_cmsg_nxthdr(struct msghdr *msg, struct cmsghdr *cmsg) COMPAT_ASM("__cmsg_nxthdr");
struct cmsghdr *compat_cmsg_nxthdr(struct msghdr *msg, struct cmsghdr *cmsg) {
  if (msg == NULL || cmsg == NULL) return NULL;
  size_t align = sizeof(size_t);
  size_t len = ((size_t)cmsg->cmsg_len + align - 1) & ~(align - 1);
  struct cmsghdr *ptr = (struct cmsghdr *)((char *)cmsg + len);
  size_t off = (size_t)((char *)(ptr + 1) - (char *)msg->msg_control);
  if (off > msg->msg_controllen) return NULL;
  return ptr;
}

/* ---- android logging / abort message ---- */

int __android_log_buf_write(int bufID, int prio, const char *tag, const char *text) {
  (void)bufID;
  return __android_log_write(prio, tag, text);
}

void android_set_abort_message(const char *msg) {
  static char abort_msg[128];
  if (msg == NULL) {
    abort_msg[0] = '\0';
    return;
  }
  strncpy(abort_msg, msg, sizeof(abort_msg) - 1);
  abort_msg[sizeof(abort_msg) - 1] = '\0';
}

/* ---- in6addr_any (API-24 exported data symbol) ---- */

struct compat_in6_addr_raw { uint8_t s6_addr[16]; };
const struct compat_in6_addr_raw compat_in6addr_any COMPAT_ASM("in6addr_any") = {{0}};

/* ---- mntent / mkfifo / timegm ---- */

FILE *setmntent(const char *filename, const char *type) {
  return fopen(filename, type);
}

int endmntent(FILE *fp) {
  if (fp != NULL) fclose(fp);
  return 1;
}

int compat_mkfifo(const char *pathname, mode_t mode) COMPAT_ASM("mkfifo");
int compat_mkfifo(const char *pathname, mode_t mode) {
  return (int)syscall(__NR_mknodat, AT_FDCWD, pathname, (mode & 07777) | S_IFIFO, 0);
}

static int64_t days_from_civil(int64_t y, unsigned m, unsigned d) {
  y -= (m <= 2);
  int64_t era = (y >= 0 ? y : y - 399) / 400;
  unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int64_t)doe - 719468;
}

time_t timegm(struct tm *tm) {
  if (tm == NULL) return (time_t)-1;
  int64_t year = (int64_t)tm->tm_year + 1900;
  int64_t mon = (int64_t)tm->tm_mon;
  year += mon / 12;
  mon %= 12;
  if (mon < 0) { mon += 12; year--; }
  int64_t days = days_from_civil(year, (unsigned)mon + 1, 1) + ((int64_t)tm->tm_mday - 1);
  int64_t secs = days * 86400 + (int64_t)tm->tm_hour * 3600 +
                 (int64_t)tm->tm_min * 60 + (int64_t)tm->tm_sec;
  if (secs > 2147483647LL || secs < (-2147483647LL - 1)) {
    errno = EOVERFLOW;
    return (time_t)-1;
  }
  time_t t = (time_t)secs;
  struct tm norm;
  if (gmtime_r(&t, &norm) == NULL) return (time_t)-1;
  *tm = norm;
  return t;
}
