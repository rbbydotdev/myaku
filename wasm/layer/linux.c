// The libc layer a Blood program for WASI links: each C call of Blood's Linux code path arrives
// here as __blood_linux_NAME with Linux x86-64 numbers, struct layouts and 64-bit sizes, and is
// answered by the WASI libc. The compiler side is target_c_symbol_alias in
// compiler/llvm/runtime/libc.blood. Sockets and waiting are in net.c, signals in signals.c, the terminal in term.c.
//
// A call this file does not define gets a stub from gen-stubs.ts: it sets ENOSYS and names itself
// once on stderr.
#include <dirent.h>
#include <errno.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <time.h>
#include <unistd.h>
#include <wasi/api.h>

#define BL(name) __blood_linux_##name
typedef long long i64;
typedef unsigned long long u64;

// ---- errno: a Blood program reads the cell of its own runtime (__errno_location, which the
// program defines) and expects Linux numbers there.
int *__errno_location(void);
#define bl_errno (*__errno_location())
int *BL(__errno_location)(void) { return __errno_location(); }

static int linux_errno(int e) {
  switch (e) {
    case 0: return 0;
    case EPERM: return 1; case ENOENT: return 2; case ESRCH: return 3; case EINTR: return 4;
    case EIO: return 5; case ENXIO: return 6; case E2BIG: return 7; case ENOEXEC: return 8;
    case EBADF: return 9; case ECHILD: return 10; case EAGAIN: return 11; case ENOMEM: return 12;
    case EACCES: return 13; case EFAULT: return 14; case EBUSY: return 16; case EEXIST: return 17;
    case EXDEV: return 18; case ENODEV: return 19; case ENOTDIR: return 20; case EISDIR: return 21;
    case EINVAL: return 22; case ENFILE: return 23; case EMFILE: return 24; case ENOTTY: return 25;
    case ETXTBSY: return 26; case EFBIG: return 27; case ENOSPC: return 28; case ESPIPE: return 29;
    case EROFS: return 30; case EMLINK: return 31; case EPIPE: return 32; case EDOM: return 33;
    case ERANGE: return 34; case EDEADLK: return 35; case ENAMETOOLONG: return 36; case ENOLCK: return 37;
    case ENOSYS: return 38; case ENOTEMPTY: return 39; case ELOOP: return 40; case ENOTSUP: return 95;
    case EOVERFLOW: return 75; case EILSEQ: return 84; case ETIMEDOUT: return 110; case ENOTCONN: return 107;
    case ECONNREFUSED: return 111; case ECONNRESET: return 104; case EADDRINUSE: return 98;
    case ENOTSOCK: return 88; case EDESTADDRREQ: return 89; case EMSGSIZE: return 90; case EPROTOTYPE: return 91;
    case ENOPROTOOPT: return 92; case EPROTONOSUPPORT: return 93; case EAFNOSUPPORT: return 97; case EADDRNOTAVAIL: return 99;
    case ENETUNREACH: return 101; case ECONNABORTED: return 103; case ENOBUFS: return 105; case EISCONN: return 106;
    case EHOSTUNREACH: return 113; case EALREADY: return 114; case EINPROGRESS: return 115; case ECANCELED: return 125; case ENOTCAPABLE: return 13;
    default: return 5;
  }
}
// The libc's errno as Linux's, for a libc call that answered -1.
static int fail(void) { bl_errno = linux_errno(errno); return -1; }
static int fail_with(int linux_code) { bl_errno = linux_code; return -1; }
static int ret(int r) { return r < 0 ? fail() : r; }
// Blood's runtime defines read, write and snprintf under their C names, with an errno of its own.
// The layer reads and writes with readv and writev, which set the libc's.
static ssize_t fd_in(int fd, void *buf, size_t len) { return readv(fd, &(struct iovec){ buf, len }, 1); }
static ssize_t fd_out(int fd, const void *buf, size_t len) { return writev(fd, &(struct iovec){ (void *)buf, len }, 1); }
#define L_EPERM 1
#define L_EBADF 9
#define L_ENOTTY 25
#define L_ENOSYS 38
#define L_EINVAL 22
#define L_EAGAIN 11
#define L_ECHILD 10
#define L_ESRCH 3
#define L_ENODEV 19
#define L_ENOMEM 12
#define L_ENOTDIR 20
#define L_ERANGE 34

// ---- process and environment
void BL(_exit)(int code) { _Exit(code); }
int BL(atexit)(void (*fn)(void)) { return atexit(fn); }
#define WX(name) __attribute__((import_module("wasix_32v1"), import_name(#name)))
WX(proc_id) int wx_proc_id(int *pid);
WX(proc_parent) int wx_proc_parent(int pid, int *parent);
WX(proc_signal) int wx_proc_signal(int pid, int sig);
int BL(getpid)(void) { int pid = 2; wx_proc_id(&pid); return pid; }
int BL(getppid)(void) { int pid = 1; wx_proc_parent(BL(getpid)(), &pid); return pid; }
int BL(geteuid)(void) { return 0; }
int BL(getpgid)(int pid) { return pid ? pid : BL(getpid)(); }
int BL(getsid)(int pid) { return pid ? pid : BL(getpid)(); }
int BL(setpgid)(int pid, int pgid) { (void)pid; (void)pgid; return 0; }
int BL(getpagesize)(void) { return 4096; }
// The environment. Blood's runtime defines the C name environ itself and reads it as 8-byte
// slots, so the libc's own getenv cannot read it. The layer owns the variables (env_tab) and
// gives Blood a table of its shape after each change.
extern char **environ;
static char **env_tab;
static size_t env_count;
static void env_publish(void) {
  u64 *wide = calloc(env_count + 1, sizeof(u64));
  for (size_t i = 0; i < env_count; i++) wide[i] = (u64)(uintptr_t)env_tab[i];
  free(environ);
  environ = (char **)wide;
}
static long env_find(const char *name) {
  size_t n = strlen(name);
  for (size_t i = 0; i < env_count; i++) if (strncmp(env_tab[i], name, n) == 0 && env_tab[i][n] == '=') return (long)i;
  return -1;
}
static char *env_get(const char *name) {
  long at = env_find(name);
  return at < 0 ? 0 : env_tab[at] + strlen(name) + 1;
}
static void env_start(char **from) {
  while (from[env_count]) env_count++;
  env_tab = calloc(env_count + 1, sizeof(char *));
  for (size_t i = 0; i < env_count; i++) env_tab[i] = from[i];
  env_publish();
}
char *BL(getenv)(const char *name) { return env_get(name); }
int BL(setenv)(const char *name, const char *value, int overwrite) {
  if (!name[0] || strchr(name, '=')) return fail_with(L_EINVAL);
  long at = env_find(name);
  if (at >= 0 && !overwrite) return 0;
  char *row = malloc(strlen(name) + strlen(value) + 2);
  sprintf(row, "%s=%s", name, value);
  if (at < 0) {
    env_tab = realloc(env_tab, (env_count + 2) * sizeof(char *));
    at = (long)env_count++;
  }
  env_tab[at] = row;
  env_publish();
  return 0;
}
int BL(unsetenv)(const char *name) {
  long at = env_find(name);
  if (at < 0) return 0;
  env_tab[at] = env_tab[--env_count];
  env_publish();
  return 0;
}
int BL(clearenv)(void) { env_count = 0; env_publish(); return 0; }
int BL(prctl)(int op, int arg) { (void)op; (void)arg; return 0; }
u64 BL(getauxval)(u64 type) { (void)type; return 0; }
int BL(sched_yield)(void) { return 0; }
int BL(fflush)(void *stream) { (void)stream; return fflush(0); }
int BL(isatty)(int fd) { int r = isatty(fd); if (!r) bl_errno = 25; return r; }
int BL(getloadavg)(double *out, int n) { (void)out; (void)n; return -1; }
int BL(getentropy)(void *buf, int len) { return ret(getentropy(buf, (size_t)len)); }

// sysconf by Linux's names: one CPU, 4 KiB pages.
i64 BL(sysconf)(int name) {
  switch (name) {
    case 2: return 100;        // _SC_CLK_TCK
    case 4: return 1024;       // _SC_OPEN_MAX
    case 30: return 4096;      // _SC_PAGESIZE
    case 83: case 84: return 1; // _SC_NPROCESSORS_CONF, _SC_NPROCESSORS_ONLN
    case 85: return 262144;    // _SC_PHYS_PAGES: 1 GiB
    default: bl_errno = L_EINVAL; return -1;
  }
}
int BL(sched_getaffinity)(int pid, u64 size, u64 mask) {
  (void)pid;
  if (size == 0) return fail_with(L_EINVAL);
  memset((void *)(uintptr_t)mask, 0, (size_t)size);
  *(unsigned char *)(uintptr_t)mask = 1;
  return 0;
}
// struct utsname: six fields of 65 bytes. The machine name selects std's x86-64 layouts.
int BL(uname)(char *u) {
  memset(u, 0, 65 * 6);
  strcpy(u, "Linux"); strcpy(u + 65, "localhost"); strcpy(u + 130, "6.1.0");
  strcpy(u + 195, "#1"); strcpy(u + 260, "x86_64");
  return 0;
}
struct l_rlimit { u64 cur, max; };
int BL(getrlimit)(int what, struct l_rlimit *out) {
  out->cur = out->max = what == 7 ? 1024 : ~0ull; // RLIMIT_NOFILE
  if (what == 3) out->cur = out->max = 8u << 20;  // RLIMIT_STACK
  return 0;
}
int BL(getrusage)(int who, void *out) { (void)who; memset(out, 0, 144); return 0; }

// ---- text output
int BL(putchar)(int c) { return putchar(c); }
int BL(printf)(const char *format, ...) { va_list args; va_start(args, format); int n = vprintf(format, args); va_end(args); return n; }

// ---- time: Linux's timespec is two 64-bit words.
struct l_timespec { i64 sec, nsec; };
int BL(clock_gettime)(int clock, struct l_timespec *out) {
  struct timespec ts;
  // 0 realtime; 1, 4, 6, 7 the monotonic kinds; 2 and 3 the CPU clocks, answered as monotonic.
  if (clock_gettime(clock == 0 ? CLOCK_REALTIME : CLOCK_MONOTONIC, &ts) != 0) return fail();
  out->sec = ts.tv_sec; out->nsec = ts.tv_nsec;
  return 0;
}
int BL(nanosleep)(const struct l_timespec *req, struct l_timespec *rem) {
  struct timespec ts = { .tv_sec = (time_t)req->sec, .tv_nsec = (long)req->nsec };
  if (rem) rem->sec = rem->nsec = 0;
  return ret(nanosleep(&ts, 0));
}
int BL(usleep)(unsigned us) { return ret(usleep(us)); }
int BL(dprintf)(int fd, const char *format, ...) {
  va_list ap;
  va_start(ap, format);
  int r = vdprintf(fd, format, ap);
  va_end(ap);
  return ret(r);
}

// ---- files
// Where a path is, as a folder descriptor and a name in it. The libc drops the slash of an absolute
// path and may pick the host's "." folder, so the host cannot tell "/usr/x" from "usr/x" and tries
// both. The layer names the host's "/" folder itself.
struct place { int dir; const char *name; };
static int root_dir = -1;
static char cwd[PATH_MAX] = "/"; // the program's folder; BL(chdir) sets it
static void find_root(void) {
  __wasi_prestat_t p;
  uint8_t name;
  for (int fd = 3; root_dir < 0 && __wasi_fd_prestat_get(fd, &p) == 0; fd++)
    if (p.u.dir.pr_name_len == 1 && __wasi_fd_prestat_dir_name(fd, &name, 1) == 0 && name == '/') root_dir = fd;
}
// "dir/name" in a buffer of PATH_MAX bytes; 0 when it does not fit. Blood's runtime defines the C
// name snprintf with a few formats of its own, so the layer joins paths itself.
static int join(char *out, const char *dir, size_t n, const char *name) {
  if (n + strlen(name) + 2 > PATH_MAX) return 0;
  memcpy(out, dir, n);
  out[n] = '/';
  strcpy(out + n + 1, name);
  return 1;
}
static struct place place_in(int dir, const char *path, char *room) {
  if (dir != -100 && path[0] != '/') return (struct place){ dir, path };
  if (root_dir < 0 || !path[0]) return (struct place){ AT_FDCWD, path };
  if (path[0] != '/') {
    if (!join(room, cwd, strlen(cwd), path)) return (struct place){ AT_FDCWD, path };
    path = room;
  }
  path += strspn(path, "/");
  return (struct place){ root_dir, path[0] ? path : "." };
}
static struct place place(int dir, const char *path) { static char room[PATH_MAX]; return place_in(dir, path, room); }
// The second path of a call that takes two.
static struct place place_to(int dir, const char *path) { static char room[PATH_MAX]; return place_in(dir, path, room); }
WX(fd_dup) int wx_fd_dup(int fd, int *copy);
static int duplicate(int fd) { int copy = -1; return wx_fd_dup(fd, &copy) == 0 ? copy : fail_with(L_EBADF); }
static int open_flags(int f) {
  int o = (f & 3) == 0 ? O_RDONLY : (f & 3) == 1 ? O_WRONLY : O_RDWR;
  if (f & 0x40) o |= O_CREAT;
  if (f & 0x80) o |= O_EXCL;
  if (f & 0x200) o |= O_TRUNC;
  if (f & 0x400) o |= O_APPEND;
  if (f & 0x800) o |= O_NONBLOCK;
  if (f & 0x10000) o |= O_DIRECTORY;
  if (f & 0x20000) o |= O_NOFOLLOW;
  if (f & 0x101000) o |= O_SYNC;
  return o;
}
static int at_flags(int f) {
  int o = 0;
  if (f & 0x100) o |= AT_SYMLINK_NOFOLLOW;
  if (f & 0x200) o |= AT_REMOVEDIR;
  if (f & 0x400) o |= AT_SYMLINK_FOLLOW;
  return o;
}
// The status flags (access mode, append, non-blocking) of a descriptor this layer opened, in
// Linux's bits, with HELD set. The WASI libc works them out from the host's rights and flags,
// and hosts differ there; the layer answers F_GETFL from what it opened.
#define MODES 16384
#define HELD 0x8000
#define STATUS (3 | 0x400 | 0x800)
static unsigned short fd_status[MODES];
// What always_ready() found out about a descriptor, until it is closed.
#define READY 0x2000
#define WAITS 0x4000
static int held(int fd) { return fd >= 0 && fd < MODES && (fd_status[fd] & HELD); }
static int opened(int fd, int flags) { if (fd >= 0 && fd < MODES) fd_status[fd] = (unsigned short)(HELD | (flags & STATUS)); return fd; }
static int statm_fd(void);
// The mode of open and openat, and the argument of fcntl and ioctl, are variable arguments in Blood's declarations: on
// WebAssembly those lie in memory and the call passes their address.
static int open_at(int dir, const char *path, int flags, int mode) {
  if (strcmp(path, "/proc/self/statm") == 0) return statm_fd();
  // The terminal of a program is its own stdin. A host may open the name as a plain device.
  if (strcmp(path, "/dev/tty") == 0 && isatty(0)) return opened(duplicate(0), flags);
  struct place at = place(dir, path);
  return opened(ret(openat(at.dir, at.name, open_flags(flags), mode)), flags);
}
#define MODE(last) int mode = 0; if (flags & 0x40) { va_list ap; va_start(ap, last); mode = va_arg(ap, int); va_end(ap); }
int BL(openat)(int dir, const char *path, int flags, ...) { MODE(flags) return open_at(dir, path, flags, mode); }
int BL(open)(const char *path, int flags, ...) { MODE(flags) return open_at(-100, path, flags, mode); }
// A plain file: a read or a write of one never waits, so Linux has nothing to watch there.
static int always_ready(int fd) {
  int known = fd >= 0 && fd < MODES ? fd_status[fd] & (READY | WAITS) : 0;
  if (known) return known == READY;
  struct stat s;
  int yes = fstat(fd, &s) == 0 && S_ISREG(s.st_mode);
  if (fd >= 0 && fd < MODES) fd_status[fd] |= yes ? READY : WAITS;
  return yes;
}
i64 BL(lseek)(int fd, i64 off, int whence) { off_t r = lseek(fd, off, whence); return r < 0 ? fail() : r; }
static ssize_t signal_read(int fd, void *buf, size_t len);
int BL(read)(int fd, void *buf, unsigned len) { int r = (int)signal_read(fd, buf, len); return r == -2 ? ret((int)fd_in(fd, buf, len)) : r; }
int BL(write)(int fd, const void *buf, unsigned len) { return ret((int)fd_out(fd, buf, len)); }
i64 BL(pread)(int fd, void *buf, unsigned len, i64 off) { ssize_t r = pread(fd, buf, len, off); return r < 0 ? fail() : r; }
i64 BL(pwrite)(int fd, const void *buf, unsigned len, i64 off) { ssize_t r = pwrite(fd, buf, len, off); return r < 0 ? fail() : r; }
int BL(fsync)(int fd) { return ret(fsync(fd)); }
// fsync writes the data and more; a host may lack the data-only call.
int BL(fdatasync)(int fd) { return ret(fsync(fd)); }
int BL(ftruncate)(int fd, i64 len) { return ret(ftruncate(fd, len)); }
int BL(fchmod)(int fd, int mode) { (void)fd; (void)mode; return 0; }
int BL(fchmodat)(int dirfd, const char *path, int mode, int flags) { (void)dirfd; (void)path; (void)mode; (void)flags; return 0; }
// One process holds the store, so a lock is granted at once.
int BL(flock)(int fd, int op) { (void)fd; (void)op; return 0; }
int BL(fcntl)(int fd, int cmd, ...) {
  va_list ap;
  va_start(ap, cmd);
  int arg = cmd == 4 ? va_arg(ap, int) : 0;
  va_end(ap);
  switch (cmd) {
    case 1: return 0;                        // F_GETFD
    case 2: return 0;                        // F_SETFD
    case 3: {                                // F_GETFL, in Linux's bits
      if (held(fd)) return fd_status[fd] & STATUS;
      int f = fcntl(fd, F_GETFL);
      if (f < 0) return fail();
      int o = (f & O_ACCMODE) == O_WRONLY ? 1 : (f & O_ACCMODE) == O_RDWR ? 2 : 0;
      if (f & O_APPEND) o |= 0x400;
      if (f & O_NONBLOCK) o |= 0x800;
      return o;
    }
    case 4: {                                // F_SETFL
      int o = 0;
      if (arg & 0x400) o |= O_APPEND;
      if (arg & 0x800) o |= O_NONBLOCK;
      if (fcntl(fd, F_SETFL, o) < 0) return fail();
      if (held(fd)) fd_status[fd] = (unsigned short)(HELD | (fd_status[fd] & (3 | READY | WAITS)) | (arg & (0x400 | 0x800)));
      return 0;
    }
    case 0: case 1030: {                     // F_DUPFD, F_DUPFD_CLOEXEC: the host picks the number
      int copy = duplicate(fd);
      if (copy >= 0 && copy < MODES && fd >= 0 && fd < MODES) fd_status[copy] = fd_status[fd];
      return copy;
    }
    case 5: case 6: case 7: case 36: case 37: case 38: return 0; // record locks, granted
    default: return fail_with(L_EINVAL);
  }
}

// Linux x86-64 struct stat, 144 bytes.
struct l_stat {
  u64 dev, ino, nlink; unsigned mode, uid, gid, pad; u64 rdev; i64 size, blksize, blocks;
  struct l_timespec atim, mtim, ctim; i64 reserved[3];
};
static int put_stat(int r, const struct stat *s, struct l_stat *o) {
  if (r != 0) return fail();
  memset(o, 0, sizeof *o);
  o->dev = s->st_dev; o->ino = s->st_ino; o->nlink = s->st_nlink; o->mode = s->st_mode;
  // WASI carries no permission bits: a file or folder is open to its owner, as a host shows it.
  if ((o->mode & 0777) == 0) o->mode |= S_ISDIR(s->st_mode) ? 0755 : S_ISREG(s->st_mode) ? 0755 : 0644;
  o->rdev = s->st_rdev; o->size = s->st_size; o->blksize = 4096; o->blocks = s->st_blocks;
  o->atim.sec = s->st_atim.tv_sec; o->atim.nsec = s->st_atim.tv_nsec;
  o->mtim.sec = s->st_mtim.tv_sec; o->mtim.nsec = s->st_mtim.tv_nsec;
  o->ctim.sec = s->st_ctim.tv_sec; o->ctim.nsec = s->st_ctim.tv_nsec;
  return 0;
}
int BL(fstat)(int fd, struct l_stat *o) { struct stat s; return put_stat(fstat(fd, &s), &s, o); }
int BL(fstatat)(int dir, const char *path, struct l_stat *o, int flags) {
  struct stat s;
  // AT_EMPTY_PATH with an empty path names the descriptor itself.
  if ((flags & 0x1000) && path[0] == 0) return put_stat(fstat(dir, &s), &s, o);
  struct place at = place(dir, path);
  return put_stat(fstatat(at.dir, at.name, &s, at_flags(flags)), &s, o);
}
int BL(stat)(const char *path, struct l_stat *o) { return BL(fstatat)(-100, path, o, 0); }
int BL(lstat)(const char *path, struct l_stat *o) { return BL(fstatat)(-100, path, o, 0x100); }
int BL(mkdirat)(int dir, const char *path, int mode) { struct place at = place(dir, path); return ret(mkdirat(at.dir, at.name, mode)); }
int BL(mkdir)(const char *path, int mode) { return BL(mkdirat)(-100, path, mode); }
int BL(unlinkat)(int dir, const char *path, int flags) { struct place at = place(dir, path); return ret(unlinkat(at.dir, at.name, at_flags(flags))); }
int BL(rmdir)(const char *path) { return BL(unlinkat)(-100, path, 0x200); }
int BL(unlink)(const char *path) { return BL(unlinkat)(-100, path, 0); }
int BL(renameat)(int ad, const char *a, int bd, const char *b) {
  struct place from = place(ad, a), to = place_to(bd, b);
  return ret(renameat(from.dir, from.name, to.dir, to.name));
}
int BL(rename)(const char *a, const char *b) { return BL(renameat)(-100, a, -100, b); }
int BL(linkat)(int ad, const char *a, int bd, const char *b, int flags) {
  struct place from = place(ad, a), to = place_to(bd, b);
  return ret(linkat(from.dir, from.name, to.dir, to.name, at_flags(flags)));
}
int BL(link)(const char *a, const char *b) { return BL(linkat)(-100, a, -100, b, 0); }
int BL(symlinkat)(const char *target, int dir, const char *path) { struct place at = place(dir, path); return ret(symlinkat(target, at.dir, at.name)); }
// The program's own file, as /proc/self/exe names it on Linux. The entry fills it.
static char self_exe[1024];
i64 BL(readlinkat)(int dir, const char *path, char *buf, unsigned len) {
  if (self_exe[0] && strcmp(path, "/proc/self/exe") == 0) {
    size_t n = strlen(self_exe);
    if (n > len) n = len;
    memcpy(buf, self_exe, n);
    return (i64)n;
  }
  struct place at = place(dir, path);
  ssize_t r = readlinkat(at.dir, at.name, buf, len);
  return r < 0 ? fail() : r;
}
i64 BL(readlink)(const char *path, char *buf, unsigned len) { return BL(readlinkat)(-100, path, buf, len); }
// WASI has no permissions: what exists may be read, written and run.
int BL(faccessat)(int dir, const char *path, int mode, int flags) { (void)mode; (void)flags; struct stat s; struct place at = place(dir, path); return ret(fstatat(at.dir, at.name, &s, 0)); }
int BL(chdir)(const char *path) {
  struct place at = place(-100, path);
  if (at.dir != root_dir) return ret(chdir(path));
  struct stat s;
  if (fstatat(at.dir, at.name, &s, 0) != 0) return fail();
  if (!S_ISDIR(s.st_mode)) return fail_with(L_ENOTDIR);
  // The name with its ".", ".." and double slashes taken out, which only makes it shorter.
  char next[PATH_MAX] = "";
  for (const char *part = at.name; *part; part += strspn(part, "/")) {
    size_t n = strcspn(part, "/");
    char *last = strrchr(next, '/');
    if (n == 2 && !strncmp(part, "..", 2)) { if (last) *last = 0; }
    else if (n != 1 || *part != '.') { strcat(next, "/"); strncat(next, part, n); }
    part += n;
  }
  strcpy(cwd, next[0] ? next : "/");
  return 0;
}
i64 BL(getcwd)(char *buf, unsigned len) {
  if (root_dir < 0) { char *r = getcwd(buf, len); if (!r) { fail(); return 0; } return (i64)(uintptr_t)r; }
  if (strlen(cwd) >= len) { bl_errno = L_ERANGE; return 0; }
  return (i64)(uintptr_t)strcpy(buf, cwd);
}

// ---- memory: a map is heap memory, zeroed or filled from its file. Blood reads its packs through
// private maps. A shared file map must show later writes, so it answers ENOSYS.
#define MAPS 4096
static struct { void *at; size_t len; } maps[MAPS];
i64 BL(mmap)(u64 addr, u64 len, int prot, int flags, int fd, i64 off) {
  (void)addr;
  int anonymous = flags & 0x20;
  if (!anonymous && !(flags & 2)) return fail_with(L_ENOSYS);
  // A map without access only keeps addresses free. A module's memory has no such pages: std then takes the heap.
  if (len == 0 || len > 0x7fffffffull || (anonymous && prot == 0)) return fail_with(L_ENOMEM);
  void *p = 0;
  size_t fresh = __builtin_wasm_memory_size(0) * 65536ul; // memory the heap grows by from here on is zero
  if (posix_memalign(&p, 65536, (size_t)len) != 0) return fail_with(L_ENOMEM);
  size_t have = 0;
  while (!anonymous && have < len) {
    ssize_t r = pread(fd, (char *)p + have, (size_t)len - have, off + (i64)have);
    if (r < 0) { i64 failed = fail(); free(p); return failed; }
    if (r == 0) break;
    have += (size_t)r;
  }
  size_t from = (size_t)p + have, end = (size_t)p + (size_t)len;
  if (fresh && end > fresh) end = fresh; // 0: the heap already ends at 4 GiB
  if (end > from) memset((void *)from, 0, end - from);
  for (int i = 0; i < MAPS; i++) if (!maps[i].at) { maps[i].at = p; maps[i].len = (size_t)len; break; }
  return (i64)(uintptr_t)p;
}
// A whole map is freed; a part of one stays (the heap cannot return a part).
int BL(munmap)(u64 addr, u64 len) {
  void *p = (void *)(uintptr_t)addr;
  for (int i = 0; i < MAPS; i++) if (maps[i].at == p && maps[i].len == (size_t)len) { free(p); maps[i].at = 0; break; }
  return 0;
}
int BL(madvise)(u64 addr, u64 len, int advice) { (void)addr; (void)len; (void)advice; return 0; }
int BL(mprotect)(u64 addr, u64 len, int prot) { (void)addr; (void)len; (void)prot; return 0; }

// ---- threads: one thread. Thread-specific values are plain cells.
#define KEYS 64
static void *key_value[KEYS];
static int key_count;
i64 BL(pthread_self)(void) { return 1; }
// The one thread's clock: CLOCK_THREAD_CPUTIME_ID.
int BL(pthread_getcpuclockid)(i64 thread, int *clock) { (void)thread; *clock = 3; return 0; }
int BL(pthread_key_create)(unsigned *key, void *destructor) { (void)destructor; if (key_count >= KEYS) return L_EAGAIN; *key = (unsigned)key_count++; return 0; }
int BL(pthread_setspecific)(unsigned key, void *value) { if (key >= KEYS) return L_EINVAL; key_value[key] = value; return 0; }
void *BL(pthread_getspecific)(unsigned key) { return key < KEYS ? key_value[key] : 0; }
int BL(pthread_attr_init)(void *a) { (void)a; return 0; }
int BL(pthread_attr_destroy)(void *a) { (void)a; return 0; }
int BL(pthread_attr_setstacksize)(void *a, u64 n) { (void)a; (void)n; return 0; }
int BL(pthread_attr_setguardsize)(void *a, u64 n) { (void)a; (void)n; return 0; }
int BL(pthread_create)(void *t, void *a, void *fn, void *arg) { (void)t; (void)a; (void)fn; (void)arg; return L_EAGAIN; }
int BL(pthread_join)(int t, void *out) { (void)t; (void)out; return L_ESRCH; }
int BL(pthread_detach)(int t) { (void)t; return L_ESRCH; }
int BL(pthread_atfork)(void *a, void *b, void *c) { (void)a; (void)b; (void)c; return 0; }

// ---- no shared libraries. The one symbol family a program can look up is the stack switch (stacks.c),
// in a program that links it.
__attribute__((weak)) i64 blood_stack_symbol(const char *name);
i64 BL(dlopen)(const char *path, int mode) { (void)path; (void)mode; return 0; }
i64 BL(dlerror)(void) { return (i64)(uintptr_t)"no shared libraries"; }
// std looks this one up by name, as an older Linux may lack it.
int BL(posix_spawn_file_actions_addchdir_np)(void *actions, const char *path);
i64 BL(dlsym)(i64 handle, const char *name) {
  (void)handle;
  if (strcmp(name, "posix_spawn_file_actions_addchdir_np") == 0) return (i64)(uintptr_t)BL(posix_spawn_file_actions_addchdir_np);
  return blood_stack_symbol ? blood_stack_symbol(name) : 0;
}
int BL(dlclose)(i64 handle) { (void)handle; return 0; }
int BL(dladdr)(i64 addr, void *info) { (void)addr; (void)info; return 0; }
int BL(dlinfo)(i64 handle, int request, void *out) { (void)handle; (void)request; (void)out; return -1; }


#define TR(...) do { if (env_get("BL_TRACE")) { fprintf(stderr, "BL " __VA_ARGS__); fputc(10, stderr); } } while (0)
// ---- children: the host starts a program for a pipe, a spawn and a join call (its WASIX doors).
#include <poll.h>
WX(fd_pipe) int wx_fd_pipe(unsigned *read_fd, unsigned *write_fd);
WX(proc_spawn3) int wx_proc_spawn3(const char *name, unsigned name_len, char *const *args, unsigned args_count,
    char *const *envs, unsigned envs_count, const void *fd_ops, unsigned fd_ops_count, const void *sig, unsigned sig_count,
    int search_path, const char *path, unsigned path_len, unsigned *pid);
WX(proc_join) int wx_proc_join(void *option_pid, int flags, void *status);

int BL(pipe2)(int *fds, int flags) {
  unsigned r = 0, w = 0;
  int e = wx_fd_pipe(&r, &w);
  TR("fd_pipe flags=%d = %d r=%u w=%u", flags, e, r, w);
  if (e != 0) return fail_with(linux_errno(e));
  if (flags & 04000) { fcntl((int)r, F_SETFL, O_NONBLOCK); fcntl((int)w, F_SETFL, O_NONBLOCK); }
  fds[0] = (int)r; fds[1] = (int)w;
  return 0;
}
int BL(pipe)(int *fds) { return BL(pipe2)(fds, 0); }
// Linux's own memory line, in pages. Blood's resident mode keeps its state while it can read it.
static int statm_fd(void) {
  int fds[2];
  if (BL(pipe)(fds) != 0) return -1;
  char line[64];
  unsigned long pages = __builtin_wasm_memory_size(0) * 16ul;
  int n = sprintf(line, "%lu %lu 0 0 0 0 0\n", pages, pages);
  fd_out(fds[1], line, (size_t)n);
  close(fds[1]);
  return fds[0];
}

// The file actions of one spawn. Blood's buffer holds the pointer to this list.
enum { OP_CLOSE = 0, OP_DUP2 = 1, OP_CHDIR = 3, OP_OPEN = 100 };
struct spawn_op { int cmd, fd, src, flags, mode; char *path; };
struct spawn_ops { int count; struct spawn_op op[24]; };
static struct spawn_ops *ops_of(void *actions) { return *(struct spawn_ops **)actions; }
static int ops_add(void *actions, struct spawn_op op) {
  struct spawn_ops *o = ops_of(actions);
  if (o->count == 24) return L_ENOMEM;
  o->op[o->count++] = op;
  return 0;
}
int BL(posix_spawn_file_actions_init)(void *actions) { *(struct spawn_ops **)actions = calloc(1, sizeof(struct spawn_ops)); return 0; }
int BL(posix_spawn_file_actions_destroy)(void *actions) {
  struct spawn_ops *o = ops_of(actions);
  for (int i = 0; o && i < o->count; i++) free(o->op[i].path);
  free(o);
  return 0;
}
int BL(posix_spawn_file_actions_addopen)(void *actions, int fd, const char *path, int flags, int mode) {
  return ops_add(actions, (struct spawn_op){ .cmd = OP_OPEN, .fd = fd, .flags = flags, .mode = mode, .path = strdup(path) });
}
int BL(posix_spawn_file_actions_adddup2)(void *actions, int from, int to) {
  return ops_add(actions, (struct spawn_op){ .cmd = OP_DUP2, .fd = to, .src = from });
}
int BL(posix_spawn_file_actions_addchdir_np)(void *actions, const char *path) {
  return ops_add(actions, (struct spawn_op){ .cmd = OP_CHDIR, .path = strdup(path) });
}
// Signal masks and process groups of a child are the host's business.
int BL(posix_spawnattr_init)(void *attrs) { (void)attrs; return 0; }
int BL(posix_spawnattr_destroy)(void *attrs) { (void)attrs; return 0; }
int BL(posix_spawnattr_setflags)(void *attrs, int flags) { (void)attrs; (void)flags; return 0; }
int BL(posix_spawnattr_setpgroup)(void *attrs, int group) { (void)attrs; (void)group; return 0; }
int BL(posix_spawnattr_setsigmask)(void *attrs, void *mask) { (void)attrs; (void)mask; return 0; }
int BL(posix_spawnattr_setsigdefault)(void *attrs, void *set) { (void)attrs; (void)set; return 0; }

// The children this program started and has not reaped: a join answer is kept, so a look at a
// child (WNOWAIT) and the later wait give the same exit code.
struct kid { int pid, done, code; };
static struct kid kids[64];
static struct kid *kid_of(int pid) {
  for (int i = 0; i < 64; i++) if (kids[i].pid == pid) return &kids[i];
  return 0;
}

// One host record of a file action: cmd u8 at 0, fd at 4, source fd at 8, path at 12, its length at 16.
struct wx_fd_op { unsigned char cmd; unsigned fd, src; const char *path; unsigned path_len; char rest[36]; };
_Static_assert(sizeof(struct wx_fd_op) == 56, "host fd_op size");

// Answers 0 or a Linux error number, as posix_spawn does.
int BL(posix_spawnp)(int *pid_out, const char *path, void *actions, void *attrs, char **argv, char **envp) {
  (void)attrs;
  struct wx_fd_op ops[26];
  int opened[24], opened_count = 0, count = 0, has_dir = 0;
  char here[PATH_MAX];
  memset(ops, 0, sizeof ops);
  struct spawn_ops *list = actions ? ops_of(actions) : 0;
  for (int i = 0; list && i < list->count; i++) {
    struct spawn_op *o = &list->op[i];
    if (o->cmd == OP_OPEN) {
      // The host has no open action: the file is opened here and handed over as the child's fd.
      struct place at = place(-100, o->path);
      int fd = openat(at.dir, at.name, open_flags(o->flags), o->mode);
      if (fd < 0) { int e = linux_errno(errno); while (opened_count) close(opened[--opened_count]); return e; }
      opened[opened_count++] = fd;
      ops[count++] = (struct wx_fd_op){ .cmd = OP_DUP2, .fd = (unsigned)o->fd, .src = (unsigned)fd };
    } else if (o->cmd == OP_CHDIR) {
      has_dir = 1;
      ops[count++] = (struct wx_fd_op){ .cmd = OP_CHDIR, .path = o->path, .path_len = (unsigned)strlen(o->path) };
    } else {
      ops[count++] = (struct wx_fd_op){ .cmd = (unsigned char)o->cmd, .fd = (unsigned)o->fd, .src = (unsigned)o->src };
    }
  }
  // The child starts in this program's folder unless an action names another.
  if (!has_dir && BL(getcwd)(here, sizeof here)) ops[count++] = (struct wx_fd_op){ .cmd = OP_CHDIR, .path = here, .path_len = (unsigned)strlen(here) };
  unsigned argc = 0, envc = 0, pid = 0;
  while (argv && argv[argc]) argc++;
  while (envp && envp[envc]) envc++;
  int e = wx_proc_spawn3(path, (unsigned)strlen(path), argv, argc, envp, envc, ops, (unsigned)count, 0, 0, 1, 0, 0, &pid);
  TR("proc_spawn3 %s argc=%u envc=%u ops=%d = %d pid=%u", path, argc, envc, count, e, pid);
  while (opened_count) close(opened[--opened_count]);
  if (e != 0) return linux_errno(e);
  struct kid *k = kid_of(0);
  if (k) *k = (struct kid){ .pid = (int)pid };
  *pid_out = (int)pid;
  return 0;
}

// 1 when the child has ended (its code is in the table), 0 when it runs, -1 when it is no child.
static int kid_join(int pid, int no_wait) {
  struct kid *k = kid_of(pid);
  if (!k || pid <= 0) return -1;
  if (k->done) return 1;
  unsigned char who[8] = { 1 }, status[8] = { 0 };
  memcpy(who + 4, &pid, 4);
  int e = wx_proc_join(who, no_wait ? 1 : 0, status);
  TR("proc_join pid=%d nowait=%d = %d code=%d", pid, no_wait, e, (int)status[2]);
  if (e == 6) return 0;
  if (e != 0) { k->pid = 0; return -1; }
  unsigned short code;
  memcpy(&code, status + 2, 2);
  k->done = 1; k->code = code & 255;
  return 1;
}
int BL(waitpid)(int pid, int *status, int options) {
  int r = kid_join(pid, options & 1);
  if (r < 0) return fail_with(L_ECHILD);
  if (r == 0) return 0;
  struct kid *k = kid_of(pid);
  if (status) *status = k->code << 8;
  k->pid = 0; k->done = 0;
  return pid;
}
int BL(wait4)(int pid, int *status, int options, void *usage) { (void)usage; return BL(waitpid)(pid, status, options); }
// Linux's siginfo for a child: signal at 0, code at 8, pid at 16, exit status at 24.
int BL(waitid)(int kind, int id, void *info, int options) {
  if (kind != 1) return fail_with(L_ECHILD);
  int r = kid_join(id, options & 1);
  if (r < 0) return fail_with(L_ECHILD);
  if (r == 0) return 0;
  struct kid *k = kid_of(id);
  int words[32] = { 17, 0, 1, 0, id, 0, k->code };
  memcpy(info, words, 128);
  if (!(options & 0x01000000)) { k->pid = 0; k->done = 0; }
  return 0;
}
int BL(kill)(int pid, int sig) {
  struct kid *k = pid > 0 ? kid_of(pid) : 0;
  if (k && kid_join(pid, 1) != 0) return fail_with(L_ESRCH);
  int e = wx_proc_signal(pid, sig);
  return e ? fail_with(linux_errno(e)) : 0;
}

// ---- waiting for descriptors. Linux's poll bits differ from the libc's.
static short poll_in(int linux_bits) { return (short)(((linux_bits & 1) ? POLLIN : 0) | ((linux_bits & 4) ? POLLOUT : 0)); }
static int poll_out(short bits) {
  return ((bits & POLLIN) ? 1 : 0) | ((bits & POLLOUT) ? 4 : 0) | ((bits & POLLERR) ? 8 : 0) | ((bits & POLLHUP) ? 16 : 0) | ((bits & POLLNVAL) ? 32 : 0);
}
struct l_pollfd { int fd; short events, revents; };
int BL(poll)(struct l_pollfd *fds, unsigned count, int timeout_ms) {
  struct pollfd p[64];
  unsigned at[64], asked = 0;
  int ready = 0;
  if (count > 64) return fail_with(L_EINVAL);
  for (unsigned i = 0; i < count; i++) {
    fds[i].revents = 0;
    if (fds[i].fd >= 0 && always_ready(fds[i].fd)) { fds[i].revents = fds[i].events & 5; ready += fds[i].revents != 0; continue; }
    at[asked] = i;
    p[asked++] = (struct pollfd){ .fd = fds[i].fd, .events = poll_in(fds[i].events) };
  }
  if (asked == 0 && ready) return ready;
  int r = poll(p, asked, ready ? 0 : timeout_ms);
  if (r < 0) return fail();
  for (unsigned i = 0; i < asked; i++) fds[at[i]].revents = (short)poll_out(p[i].revents);
  return ready + r;
}
// ppoll: the limit is a timespec of two 64-bit numbers, rounded up to a millisecond. No signal mask is kept.
int BL(ppoll)(struct l_pollfd *fds, unsigned count, const i64 *limit, const void *mask) {
  (void)mask;
  return BL(poll)(fds, count, limit ? (int)(limit[0] * 1000 + (limit[1] + 999999) / 1000000) : -1);
}

#include "net.c"
#include "signals.c"
#include "term.c"
int BL(close)(int fd) { if (fd >= 0 && fd < MODES) fd_status[fd] = 0; signal_closed(fd); return ret(close(fd)); }

// ---- raw system calls, by Linux x86-64 number
// getdents64 over the WASI directory read: one cursor per descriptor.
#define DIRS 64
static struct { int fd; __wasi_dircookie_t cookie; } dirs[DIRS];
static i64 getdents64(int fd, unsigned char *out, unsigned cap) {
  int slot = -1;
  for (int i = 0; i < DIRS; i++) if (dirs[i].fd == fd + 1) { slot = i; break; }
  if (slot < 0) for (int i = 0; i < DIRS; i++) if (!dirs[i].fd) { slot = i; dirs[i].fd = fd + 1; dirs[i].cookie = 0; break; }
  if (slot < 0) return fail_with(L_ENOMEM);
  unsigned char raw[4096];
  __wasi_size_t used = 0;
  __wasi_errno_t e = __wasi_fd_readdir(fd, raw, sizeof raw, dirs[slot].cookie, &used);
  if (e != 0) { dirs[slot].fd = 0; bl_errno = linux_errno(e); return -1; }
  unsigned in = 0, n = 0;
  while (in + sizeof(__wasi_dirent_t) <= used) {
    __wasi_dirent_t d;
    memcpy(&d, raw + in, sizeof d);
    if (in + sizeof d + d.d_namlen > used) break; // a cut entry: the next call reads it whole
    unsigned rec = (19 + d.d_namlen + 1 + 7) & ~7u;
    if (n + rec > cap) break;
    u64 ino = d.d_ino; i64 off = (i64)d.d_next; unsigned short reclen = (unsigned short)rec;
    unsigned char type = d.d_type == __WASI_FILETYPE_DIRECTORY ? 4 : d.d_type == __WASI_FILETYPE_REGULAR_FILE ? 8
      : d.d_type == __WASI_FILETYPE_SYMBOLIC_LINK ? 10 : d.d_type == __WASI_FILETYPE_CHARACTER_DEVICE ? 2 : 0;
    memset(out + n, 0, rec);
    memcpy(out + n, &ino, 8); memcpy(out + n + 8, &off, 8); memcpy(out + n + 16, &reclen, 2); out[n + 18] = type;
    memcpy(out + n + 19, raw + in + sizeof d, d.d_namlen);
    n += rec; in += sizeof d + d.d_namlen; dirs[slot].cookie = d.d_next;
  }
  if (n == 0 && used < sizeof raw) dirs[slot].fd = 0; // the end: the cursor is free again
  return n;
}

static void say_once(const char *what, i64 number);
i64 BL(syscall)(i64 number, ...) {
  va_list ap;
  va_start(ap, number);
  i64 r;
  switch (number) {
    case 217: { // getdents64(fd, buf, count)
      int fd = (int)va_arg(ap, i64); unsigned char *buf = (unsigned char *)(uintptr_t)va_arg(ap, i64); unsigned cap = (unsigned)va_arg(ap, i64);
      r = getdents64(fd, buf, cap); break;
    }
    case 186: r = BL(getpid)(); break;  // gettid
    case 288: {              // accept4(fd, addr, len, flags)
      int fd = (int)va_arg(ap, i64); void *addr = (void *)(uintptr_t)va_arg(ap, i64); unsigned *len = (unsigned *)(uintptr_t)va_arg(ap, i64);
      r = BL(accept4)(fd, addr, len, (int)va_arg(ap, i64)); break;
    }
    case 441: {              // epoll_pwait2(ep, events, max, timeout, sigmask, size)
      int ep = (int)va_arg(ap, i64); void *events = (void *)(uintptr_t)va_arg(ap, i64); int max = (int)va_arg(ap, i64);
      r = epoll_pwait2(ep, events, max, (const struct l_timespec *)(uintptr_t)va_arg(ap, i64)); break;
    }
    case 332:                // statx: std then asks fstat
    case 327:                // preadv2: std waits for the descriptor and then reads
      bl_errno = L_ENOSYS; r = -1; break;
    case 328: {              // pwritev2(fd, vec, count, low, high, flags): std asks for one that never waits, and the host takes each write
      // Its iovec has 64-bit words.
      int fd = (int)va_arg(ap, i64); const u64 *vec = (const u64 *)(uintptr_t)va_arg(ap, i64); int count = (int)va_arg(ap, i64);
      r = 0;
      for (int i = 0; i < count; i++) {
        i64 n = fd_out(fd, (const void *)(uintptr_t)vec[2 * i], (size_t)vec[2 * i + 1]);
        if (n < 0) { if (r == 0) r = fail(); break; }
        r += n;
        if ((u64)n < vec[2 * i + 1]) break;
      }
      break;
    }
    case 202: {              // futex(addr, op, val, timeout, ...)
      // One thread: nobody can wake a wait, so it sleeps its time and times out. One with no limit times out at once.
      // Its arguments have the C types of std's declaration (std/rt/futex.blood), not the 64-bit words of the other calls.
      unsigned *addr = (unsigned *)(uintptr_t)va_arg(ap, i64); int op = va_arg(ap, int) & 0x7f; unsigned val = va_arg(ap, unsigned);
      const struct l_timespec *limit = va_arg(ap, const struct l_timespec *);
      if (op == 0 || op == 9) {
        int same = *addr == val;
        if (same && op == 0 && limit) BL(nanosleep)(limit, 0);
        bl_errno = same ? 110 : L_EAGAIN;
        r = -1;
      } else r = 0;
      break;
    }
    case 318: {              // getrandom(buf, len, flags)
      void *buf = (void *)(uintptr_t)va_arg(ap, i64); size_t len = (size_t)va_arg(ap, i64);
      size_t done = 0;
      while (done < len) { size_t n = len - done > 256 ? 256 : len - done; if (getentropy((char *)buf + done, n) != 0) break; done += n; }
      r = (i64)done; break;
    }
    default: say_once("syscall", number); bl_errno = L_ENOSYS; r = -1;
  }
  va_end(ap);
  return r;
}

// One line on stderr for the first use of each unanswered call.
static void say_once(const char *what, i64 number) {
  static i64 seen[64]; static int count;
  for (int i = 0; i < count; i++) if (seen[i] == number) return;
  if (count < 64) seen[count++] = number;
  char digits[24], *d = digits + sizeof digits;
  *--d = '\n';
  do *--d = (char)('0' + number % 10); while (number /= 10);
  fd_out(2, "blood-linux: no ", 16); fd_out(2, what, strlen(what)); fd_out(2, " ", 1);
  fd_out(2, d, (size_t)(digits + sizeof digits - d));
}
void __blood_linux_unanswered(const char *name, int *flag) {
  bl_errno = L_ENOSYS;
  if (*flag) return;
  *flag = 1;
  fd_out(2, "blood-linux: no ", 16); fd_out(2, name, strlen(name)); fd_out(2, "\n", 1);
}

// ---- program entry
// Blood reads the argument table as 8-byte slots, as on x86-64. The link wraps the C entry, so
// the program gets a table of that shape.
// The program's file from its first argument: a path as given, a bare name by the PATH folders.
static void find_self(const char *arg0) {
  char found[1024];
  if (strchr(arg0, '/')) {
    char full[PATH_MAX];
    if (arg0[0] != '/' && join(full, cwd, strlen(cwd), arg0)) arg0 = full;
    if (realpath(arg0, found)) strcpy(self_exe, found);
    return;
  }
  const char *path = env_get("PATH");
  while (path && *path) {
    size_t n = strcspn(path, ":");
    char one[PATH_MAX];
    if (n && join(one, path, n, arg0) && access(one, F_OK) == 0 && realpath(one, found)) {
      strcpy(self_exe, found);
      return;
    }
    path += n + (path[n] == ':');
  }
}
// A table of C strings as 8-byte slots with a zero slot at the end.
static u64 *wide_table(char **narrow, size_t count) {
  u64 *wide = calloc(count + 1, sizeof(u64));
  for (size_t i = 0; i < count; i++) wide[i] = (u64)(uintptr_t)narrow[i];
  return wide;
}
extern char **__wasilibc_environ;
void __wasilibc_initialize_environ(void);
void __wasilibc_populate_preopens(void);
int __real___main_argc_argv(int argc, char **argv);
int __wrap___main_argc_argv(int argc, char **argv) {
  // The libc reads the variables of the host into its own table; the layer's table starts there.
  __wasilibc_initialize_environ();
  env_start(__wasilibc_environ);
  // The libc lists the host's folders at its first need and stops at an open file, so it lists them now.
  __wasilibc_populate_preopens();
  find_root();
  // A WASI program starts at the root; the shell's folder arrives in PWD.
  const char *pwd = env_get("PWD");
  if (pwd) BL(chdir)(pwd);
  if (argc > 0) find_self(argv[0]);
  return __real___main_argc_argv(argc, (char **)wide_table(argv, (size_t)argc));
}
