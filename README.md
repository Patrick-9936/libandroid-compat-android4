# libandroid-compat for Android 4.2.2 (API 17), ARMv7

`libandroid-compat.so` is an `LD_PRELOAD` compatibility shim that provides
the bionic libc symbols introduced between Android 4.2.2 (API 17) and
Android 7.0 (API 24) that the current Termux armv7 bootstrap and packages
import.  Target: SM-T110 / Android 4.2.2, API 17, armv7-a softfp, Dalvik,
Linux 3.4-era kernel.

Built and statically verified by GitHub Actions on `ubuntu-latest`
(`clang` + `ld.lld` + Android NDK r10e API-17 linker stubs), including a
mapping-aware Capstone NEON/Advanced SIMD scan.

## Release `compat-v0.4`

Release URL:
<https://github.com/Patrick-9936/libandroid-compat-android4/releases/tag/compat-v0.4>

Assets:

- `libandroid-compat.so` - armeabi-v7a, linked against API-17 stubs only
- `libandroid-compat.so.sha256`
- `neon-report.txt`, `neon-report.json` - mapping-aware NEON scan evidence
- `audit-report.txt`, `audit-report.json` - bootstrap audit output
- `covered-symbols.txt` - 148 bootstrap-referenced symbols covered
- `symbols.txt` - all 297 exported compatibility symbols
- `elf-info.txt`, `dynsym.txt`, `relocs.txt` - static ELF verification dumps

v0.4 NEON-free hardening: SM-T110 / API-17 emulator exposes VFPv3-D16 but
no NEON.  The shim is built with `-mfpu=vfpv3-d16` (clang selects VFP only
and passes `-neon`; `-mno-neon` is not accepted by clang as a driver flag)
plus `-fno-vectorize -fno-slp-vectorize` for C sources.  `scripts/check_neon.py`
splits every executable section at ELF `$a`/`$t`/`$d` mapping symbols and
disassembles ARM/Thumb regions with Capstone, skipping literal pools.  The
v0.3 baseline scan reported 0 NEON instructions (10605 ARM, 0 Thumb, 22 VFP
instructions, 1524 data bytes skipped, sections `.text` 10148 + `.plt` 457);
v0.4 CI scan must report 0 NEON and fails the build on any real NEON or
`Advanced_SIMD_arch` attribute.  `build.sh` does not run `patchelf` and emits
no RPATH/RUNPATH; integration may set RUNPATH later on a copy for bootstrap
audit.

v0.3 hardening: kernel 3.4 / Android 4.2.2 syscall compatibility.  Added
user-space fallbacks for `pipe2`, `eventfd`/`eventfd2`, `getrandom`,
`memfd_create`, `execveat`, `renameat2`, `statx`, `faccessat`/`faccessat2`,
`copy_file_range`, `sendfile64`, `fallocate`/`fallocate64`, `prlimit`
(self), `sched_getaffinity` and hardened `accept4`, `dup3`, `epoll_create1`,
`inotify_init1`, `signalfd`/`signalfd4`.  See the kernel 3.4 audit section
below.  CI also cross-compiles and links an ARMv7 wrapper reference test
with `--no-undefined` against the built shim.

v0.2 fix retained: removed the unresolved strong symbol
`__pthread_cond_timedwait` (not exported by Android API 17 bionic).
`pthread_cond_timedwait` for `CLOCK_REALTIME` resolves libc's real
`pthread_cond_timedwait` via `dlsym(RTLD_NEXT, ...)`, cached with
`pthread_once`, and falls back to converting the realtime deadline to
`CLOCK_MONOTONIC` and calling `pthread_cond_timedwait_monotonic_np` if the
lookup fails.  CI checks every strong undefined symbol in
`libandroid-compat.so` against the authoritative API-17 export lists and
fails on any uncovered symbol.  The `compat-v0.1`, `compat-v0.2` and
`compat-v0.3` releases remain available; use `compat-v0.4` on device.

## Coverage

Audit target: stock Termux `bootstrap-2025.05.18-r1+apt.android-7`
(`bootstrap-arm.zip`, sha256
`cb0a58fcba4cdc8d1d0109f055cd5396befc8231269bea8e07a36aee3cf8d939`).

| Metric | Count |
|---|---:|
| ARM ELF objects audited (installed-tests excluded) | 300 |
| API-17 reference symbols (authoritative exports) | 1317 |
| Symbols missing from API-17 + bundled libs | 148 |
| Missing symbols covered by `libandroid-compat.so` | 148 / 148 |
| Uncovered missing symbols | 0 |
| Strong undefined symbols in shim | 139 |
| Strong undefined symbols uncovered by API-17/shim | 0 |
| Exported compatibility symbols in shim | 297 |

The 297 exports include the 148 symbols referenced by this bootstrap plus
149 additional API 17-24 entry points and syscall fallbacks used by other
Termux packages (see `data/shim-symbols.txt`).  API-17 export lists are
vendored in `data/api-exports/17/` (libc, libm, libdl, liblog, libandroid,
libz).  Every export is versioned `@@LIBC`; the `.so` includes both SysV
`DT_HASH` (required by the Android 4.2.2 linker) and `DT_GNU_HASH` (newer
linkers).

Covered bootstrap-missing symbols referenced by the 2025.05.18 bootstrap (148):

```text
__FD_CLR_chk __FD_ISSET_chk __FD_SET_chk __cmsg_nxthdr __ctype_get_mb_cur_max
__fpending __fpurge __fread_chk __fsetlocking __fwrite_chk __gnu_basename
__gnu_strerror_r __libc_current_sigrtmax __libc_current_sigrtmin
__memrchr_chk __poll_chk __read_chk __readlink_chk __readlinkat_chk
__register_atfork __stpcpy_chk __strchr_chk __strrchr_chk __umask_chk
__write_chk accept4 android_set_abort_message atof c32rtomb clearerr_unlocked
clock_getcpuclockid dprintf endmntent epoll_create1 error error_at_line
fallocate64 feof_unlocked ferror_unlocked fgetpos64 fmemopen forkpty
freeifaddrs freelocale fseeko64 fsetpos64 fstatvfs ftello64 futimens
getauxval getdelim getgrnam_r getifaddrs getline getpagesize getprogname
grantpt imaxdiv in6addr_any iswalpha_l iswblank_l iswcntrl_l iswdigit_l
iswlower_l iswprint_l iswpunct_l iswspace_l iswupper_l iswxdigit_l linkat
localeconv mbrtoc32 mbsnrtowcs mbtowc mkfifo mkfifoat mknodat mkostemp
mmap64 newlocale open64 open_memstream openpty posix_fadvise
posix_fadvise64 posix_fallocate64 posix_madvise posix_openpt prlimit
process_vm_readv pthread_condattr_setclock pthread_mutex_timedlock
pthread_spin_destroy pthread_spin_init pthread_spin_lock pthread_spin_unlock
rand_r random readdir64 readlinkat recvmmsg sendfile64 sendmmsg sethostname
setmntent setns sigaddset sigdelset sigemptyset sigfillset sigismember
signal signalfd sigqueue splice srandom statvfs stderr stdin stdout stpcpy
stpncpy strchrnul strcoll_l strftime_l strtof strtold strtold_l strtoll_l
strtoull_l strxfrm_l symlinkat timerfd_create timerfd_settime towlower_l
towupper_l twalk uselocale wait4 wcscoll_l wcsnrtombs wcstof wcstold
wcstoll wcstoull wcsxfrm_l wctomb wmempcpy
```

Additional implemented symbols (not in the 148 bootstrap-missing set)
include `arc4random`, `arc4random_buf`, `arc4random_uniform`, `getentropy`,
`explicit_bzero`, `__strchrnul`, `__gnu_strtod`, the remaining fortify
`__*_chk`/`__FD_*_chk` wrappers, `__snprintf_chk`/`__sprintf_chk`,
`__strncpy_chk2`/`__stpncpy_chk2`, locale/wide-char functions, `ppoll`,
syscall wrappers, and socket/termios/stdio extension wrappers.  The full
list is `data/shim-symbols.txt`.  The v0.3 syscall-fallback exports are
`pipe2`, `eventfd`, `eventfd2`, `signalfd4`, `getrandom`, `memfd_create`,
`execveat`, `renameat2`, `statx`, `faccessat2`, `copy_file_range`.

## Build reproducibly

Local prerequisites: `clang` with ARM backend, `ld.lld`, `python3`.
The API-17 sysroot (headers + linker stubs from NDK r10e, ~10 MB) is
downloaded automatically with HTTP Range requests and CRC-checked:

```sh
./build.sh
# -> build/libandroid-compat.so, verified by scripts/verify_shim.py
```

Set `SYSROOT=/path` to reuse an existing API-17 sysroot.  The build uses:

- `--target=armv7a-linux-androideabi17 -march=armv7-a -mfloat-abi=softfp -mfpu=vfpv3-d16`
  (VFPv3-D16 only, no NEON) plus `-fno-vectorize -fno-slp-vectorize` on C sources
- `-fPIC -O2 -fno-stack-protector`, `src/compat_aeabi.S` + `compat_aeabi.c`
  for self-contained ARM EABI division/64-bit helpers
- `ld.lld -m armelf_linux_eabi -shared -soname libandroid-compat.so`
- `--version-script=src/libandroid-compat.map` (`LIBC { global: *; ... }`)
- `--hash-style=both -z relro -z max-page-size=4096 --no-rosegment`
- only API-17 stubs: `-lc -lm -ldl -llog`

NEON scan (requires `pyelftools` + `capstone`, run in CI before release):

```sh
python3 scripts/check_neon.py build/libandroid-compat.so \
  --json neon-report.json
# -> check_neon: OK: 0 NEON/Advanced SIMD instructions ...
```

The scanner parses `.symtab` mapping symbols for every executable section,
disassembles ARM ($a) and Thumb ($t) regions in their real mode, skips data
($d) literal pools, counts NEON/Advanced SIMD/crypto instructions and fails
on any hit or `Advanced_SIMD_arch` ARM attribute.

Static verification (`scripts/verify_shim.py`) checks ELF32 ARM ET_DYN,
SONAME, NEEDED list, DT_HASH + DT_GNU_HASH, absence of DT_TEXTREL/RPATH,
all 297 exports present and `@@LIBC`-versioned, and extracts every strong
undefined symbol with `readelf --dyn-syms -W` and requires it to be
exported by the authoritative API-17 lists in `data/api-exports/17/`
(libc, libm, libdl, liblog, libandroid, libz) or defined by the shim.
CI fails on any uncovered strong undefined symbol.  Current result:
139 strong undefined symbols, 139 covered, 0 uncovered.

`scripts/link_test.sh` cross-compiles `tests/compat_link_test.c` for
ARMv7/API 17 and links it as a DSO with `--no-undefined` against
`build/libandroid-compat.so` and the API-17 stubs (49 wrapper references),
verifying compile-time prototypes and link-time symbol availability without
running bionic on the CI host.

## Reproduce the audit

```sh
curl -fsSL -o bootstrap-arm.zip \
  'https://github.com/termux/termux-packages/releases/download/bootstrap-2025.05.18-r1%2Bapt.android-7/bootstrap-arm.zip'
echo 'cb0a58fcba4cdc8d1d0109f055cd5396befc8231269bea8e07a36aee3cf8d939  bootstrap-arm.zip' | sha256sum -c -
rm -rf bootstrap && mkdir bootstrap
unzip -q bootstrap-arm.zip -d bootstrap
python3 scripts/audit_elf.py bootstrap \
  --shim build/libandroid-compat.so \
  --json audit-report.json \
  --fail-on-uncovered
```

`audit_elf.py` requires `pyelftools`.  It audits every ARM ELF object in the
extracted bootstrap (excluding `libexec/installed-tests`), resolves
undefined globals against the transitive `DT_NEEDED` closure plus the
API-17 symbol list (`data/api17-symbols.txt`, generated from the vendored
authoritative exports in `data/api-exports/17/`), resolves `lib/bash/*.so`
against `bin/bash`, and reports the subset not provided by either.  The
CI workflow runs this on every push and publishes the report with the
release.

## Integration on SM-T110 (Android 4.2.2, Termux 0.118.3)

Termux bootstrap binaries are built against API 24 bionic (`@@LIBC`
versioned references) and are linked against `$PREFIX/lib` via RUNPATH.
Several critical bootstrap files already need the shim:

- `bin/bash` imports `stdin`/`stdout`/`stderr`, `__register_atfork`,
  `__FD_SET_chk`, `sigemptyset`, `faccessat`, `localeconv`, `strtold`, ...
- `lib/libtermux-exec-ld-preload.so` imports `__open_2`, `__read_chk`,
  `__strlen_chk`, `__register_atfork`, `stderr`, `stdout`, ...
- `lib/libc++_shared.so` imports locale/wide-char entry points and `statvfs`

### 1. Install the library

```sh
PREFIX=/data/data/com.termux/files/usr
install -m 755 libandroid-compat.so "$PREFIX/lib/libandroid-compat.so"
```

### 2. Preload it before termux-exec and the shell (recommended)

On Android 4.2.2 the linker resolves symbols against the executable, then
the `LD_PRELOAD` list in order, then each DSO's own `DT_NEEDED` list.
`LD_PRELOAD` entries must be separated by `:`; the API-17 linker limit is
8 entries / 512 bytes total (`LDPRELOAD_MAX`/`LDPRELOAD_BUFSIZE` in AOSP
4.2.2 `linker.cpp`).  The shim **must come before** the termux-exec
library, because `libtermux-exec-ld-preload.so` itself imports symbols
that only the shim supplies.

Termux 0.118.3 launches the login shell via `$PREFIX/bin/login`, which
exports `LD_PRELOAD` before exec'ing `$SHELL`.  Back up and patch it:

```sh
PREFIX=/data/data/com.termux/files/usr
cp "$PREFIX/bin/login" "$PREFIX/bin/login.orig"
sed -i \
  -e 's|export LD_PRELOAD="/data/data/com.termux/files/usr/lib/libtermux-exec-ld-preload.so"|export LD_PRELOAD="/data/data/com.termux/files/usr/lib/libandroid-compat.so:/data/data/com.termux/files/usr/lib/libtermux-exec-ld-preload.so"|' \
  -e 's|export LD_PRELOAD="/data/data/com.termux/files/usr/lib/libtermux-exec.so"|export LD_PRELOAD="/data/data/com.termux/files/usr/lib/libandroid-compat.so:/data/data/com.termux/files/usr/lib/libtermux-exec.so"|' \
  "$PREFIX/bin/login"
```

The `bin/login` self-test (`$SHELL -c "coreutils --coreutils-prog=true"`)
then exercises the preload.  Restart the Termux session (or run the same
`export LD_PRELOAD=...` in the current shell; an already-running shell was
started before the shim was installed).  Add the same export to
`$PREFIX/etc/profile` / `~/.bashrc` if you start shells through another
path, keeping `libandroid-compat.so` first:

```sh
export LD_PRELOAD="/data/data/com.termux/files/usr/lib/libandroid-compat.so${LD_PRELOAD:+:$LD_PRELOAD}"
```

Avoid duplicating it if `bin/login` already set it.  A profile drop-in
(`$PREFIX/etc/profile.d/00-android-compat.sh`) can guard with:

```sh
case "${LD_PRELOAD:-}" in
  /data/data/com.termux/files/usr/lib/libandroid-compat.so|/data/data/com.termux/files/usr/lib/libandroid-compat.so:*) ;;
  ?*) export LD_PRELOAD="/data/data/com.termux/files/usr/lib/libandroid-compat.so:$LD_PRELOAD" ;;
  *) export LD_PRELOAD="/data/data/com.termux/files/usr/lib/libandroid-compat.so" ;;
esac
```

Note: `patchelf --add-needed libandroid-compat.so <binary>` also works for
a self-contained ELF, but on the Android 4.2.2 linker a `DT_NEEDED`
dependency of one DSO is **not** added to the global lookup scope: it only
covers that ELF and its own `DT_NEEDED` list, not sibling libraries loaded
elsewhere.  To use the patchelf route safely you must add the dependency
to every ELF in the dependency closure that imports missing symbols, and
the bootstrap binaries' RUNPATH points at `$PREFIX/lib`.  `LD_PRELOAD` is
the reliable option.

### 3. Sanity check after restart

```sh
echo "$LD_PRELOAD"
readelf --dyn-syms -W "$PREFIX/lib/libandroid-compat.so" | grep '@@LIBC' | head
bash --version
apt-get --version
```

## Kernel 3.4 / Android 4.2 syscall audit

Linux 3.4 ARM includes syscalls 0-377, including signalfd4, timerfd_*,
eventfd2, epoll_create1, dup3, pipe2, inotify_init1, accept4, recvmmsg,
prlimit64, sendmmsg, setns, process_vm_readv/writev, splice/tee and ppoll.
Android 4.2.2 has no seccomp-bpf app filter and SELinux is mostly
permissive, but unprivileged apps still receive EPERM/EACCES from Linux
capability checks and SELinux policy.  Syscalls added after 3.4
(`renameat2` 382, `getrandom` 384, `memfd_create` 385, `execveat` 387,
`copy_file_range` 391, `statx` 397, `faccessat2` 439) return ENOSYS; the
shim now falls back in user space where possible:

- `accept4`, `dup3`, `epoll_create1`, `pipe2`, `inotify_init1`: validate
  flags; fallback to accept/dup2/epoll_create/pipe/inotify_init plus fcntl
  `FD_CLOEXEC`/`O_NONBLOCK`.
- `eventfd`/`eventfd2`, `signalfd`/`signalfd4`: validate flags; fallback to
  legacy eventfd/signalfd syscalls plus fcntl.
- `timerfd_create`/`settime`/`gettime`: raw syscalls present since 2.6;
  flags validated for create; no user-space emulation if unavailable.
- `getrandom`: `/dev/urandom` read loop (EINTR-safe); `GRND_NONBLOCK` and
  `GRND_RANDOM` accepted best-effort.
- `memfd_create`: unlinked `O_EXCL` temp file in `$TMPDIR` (default
  `/data/data/com.termux/files/usr/tmp`), `O_CLOEXEC` handled; sealing is
  not available on the temp-file fallback.
- `execveat`: fallback via `/proc/self/fd/N` + `execve`;
  `AT_EMPTY_PATH`/`AT_SYMLINK_NOFOLLOW` best-effort (script interpreter
  paths with CLOEXEC fds remain an edge case).
- `renameat2`: `renameat` for flags 0; `RENAME_NOREPLACE` via
  linkat+unlinkat or existence check+renameat; `RENAME_EXCHANGE` via a
  rollback-safe temp-name exchange in the target directory (non-atomic);
  `RENAME_WHITEOUT` returns EOPNOTSUPP.
- `statx`: raw syscall then `fstatat`/`fstat` translation to the 256-byte
  Linux statx ABI, filling `STATX_BASIC_STATS` (no btime/attributes/mount
  id).
- `faccessat`/`faccessat2`: stat-based uid/gid/groups permission check for
  `AT_EACCESS`/`AT_SYMLINK_NOFOLLOW`/`AT_EMPTY_PATH`; ACL/SELinux not
  modeled.
- `copy_file_range`, `sendfile64`: pread64/pwrite64 or read/write copy
  loop on ENOSYS/EOPNOTSUPP/EXDEV.
- `fallocate`/`fallocate64`: mode 0 falls back to pwrite64 zero-fill on
  ENOSYS/EOPNOTSUPP; other modes return EOPNOTSUPP.
  `posix_fallocate`/`posix_fallocate64` route through it.
- `prlimit`: ENOSYS fallback via getrlimit/setrlimit for the current
  process only; other pids return ENOSYS.
- `sched_getaffinity`: `/proc/self/status` `Cpus_allowed`/`Cpus_allowed_list`
  parser fallback.  `sched_setaffinity` still requires the kernel syscall
  (no user-space fallback).
- `posix_fadvise`/`posix_fadvise64`: validated no-op hint (safe hint on
  3.4; no cache tuning).
- `getauxval` reads `/proc/self/auxv`; `arc4random*`/`getentropy` read
  `/dev/urandom`; pthread cond/mutex/spin wrappers build on API-17 libc
  primitives and the v0.2 `pthread_cond_timedwait` fix.
- `sethostname`, `setns`, `unshare`, `personality`, `process_vm_readv`,
  `process_vm_writev`: raw syscalls with argument validation; capability,
  SELinux or kernel-version failures (EPERM/EINVAL) cannot be emulated in
  user space.

## Caveats and untested risks

Verified statically only (ELF headers, dynamic tags, relocations, symbol
versions, symbol coverage).  No SM-T110 hardware, emulator, Dalvik, or
runtime test was run.  Known caveats:

- **Kernel 3.4 / Android 4.2 policy limits**: handled fallbacks are listed
  above.  Still impossible/limited in user space: `sethostname`, `setns`,
  `unshare` (newer namespace flags such as `CLONE_NEWUSER` are not in 3.4),
  cross-process `process_vm_readv/writev` denied by policy,
  `sched_setaffinity`, `timerfd_*` if disabled in the kernel, `splice`/`tee`
  /`ppoll`/`recvmmsg`/`sendmmsg` if missing (native in 3.4),
  `memfd_create` sealing and non-`TMPDIR` filesystem placement, non-atomic
  `renameat2` NOREPLACE/EXCHANGE best-effort semantics, `execveat` script
  handling with CLOEXEC fds, `statx` lacking btime/attributes, and
  `faccessat` checks ignoring ACLs/SELinux labels.
- **TLS / thread destructors**: `__cxa_thread_atexit_impl` is emulated
  with a pthread TLS key destructor list.  Destruction runs when a thread
  exits, not on `dlclose` or process exit, and ordering differs from
  API 24 bionic.  API-17 bionic's TLS model is older; C++ binaries using
  general-dynamic/initial-exec TLS heavily may still fail independently of
  this shim.
- **`__register_atfork`**: calls `pthread_atfork` via a weak reference
  when the device libc exports it (AOSP 4.2.2 has
  `libc/bionic/pthread-atfork.c`).  If it is absent, handlers are stored in
  a fallback list but `fork()` will not execute them.
- **Locale / wide chars**: shim implements C/UTF-8 locale behavior and
  API-24 struct layouts (`struct lconv`, `locale_t`, `statvfs`, `cpu_set_t`)
  rather than a full locale database; locale-specific collation/formatting
  is approximate.
- **pthreads**: supported condvar clock attributes and spinlocks are
  emulated around API-17 bionic primitives; mixed API-24/API-17 pthread
  object layout assumptions should be checked on device.  The
  `CLOCK_REALTIME` `pthread_cond_timedwait` path forwards to libc's
  `pthread_cond_timedwait` via `dlsym(RTLD_NEXT, ...)`; if that lookup
  fails it falls back to a realtime-to-monotonic deadline conversion around
  `pthread_cond_timedwait_monotonic_np`.  The monotonic path uses
  `pthread_cond_timedwait_monotonic_np` directly.
- **Linker details**: AOSP 4.2.2 `linker.cpp` ignores ELF symbol versions
  and uses `DT_HASH` only; this shim ships both SysV and GNU hashes and
  `@@LIBC` version definitions so it also works on newer bionic linkers.
  `LD_PRELOAD` does not affect setuid/secure executables or static ELFs.
- **Binary ABI drift**: the shim was built against NDK r10e API-17 headers
  and only links API-17 system stubs.  Termux binaries built against API 24
  may pass structs whose layout changed between API 17 and 24; `statvfs`,
  `lconv`, `locale_t` and fortify paths are handled explicitly, but other
  unchecked struct/ABI mismatches remain a runtime risk.
- **Bootstrap updates**: updating the Termux bootstrap re-extracts
  `bin/login` and can overwrite the preload patch; keep the shim and
  re-apply the integration steps (or set `LD_PRELOAD` from the Termux app
  launch environment / profile).
