// The terminal of the Linux layer, answered by the host's tty_get and tty_set. It is part of linux.c (included
// there). A host knows the size, the echo and whether lines are cooked; the other bits of a mode are kept here.
struct wx_tty { unsigned cols, rows, width, height; unsigned char in, out, err, echo, cooked, feeds; };
WX(tty_get) int wx_tty_get(struct wx_tty *tty);
WX(tty_set) int wx_tty_set(const struct wx_tty *tty);

// Linux's struct termios: the C library's has 60 bytes, the kernel's the first 17 and 19 control characters.
struct l_termios { unsigned in, out, control, local; unsigned char line, cc[32], pad[3]; unsigned ispeed, ospeed; };
_Static_assert(sizeof(struct l_termios) == 60, "termios size");
#define KERNEL_TERMIOS 36
#define T_ICANON 0x2u
#define T_ECHO 0x8u
static struct l_termios mode = { 0x500, 0x5, 0xbf, 0x8a3b, 0, { 3, 28, 127, 21, 4, 0, 1, 0, 17, 19, 26, 0, 18, 15, 23, 22 }, { 0 }, 15, 15 };

static int mode_get(int fd, void *out, size_t len) {
  struct wx_tty tty = { 0 };
  if (!isatty(fd)) return fail_with(L_ENOTTY);
  if (wx_tty_get(&tty) == 0) mode.local = (mode.local & ~(T_ICANON | T_ECHO)) | (tty.cooked ? T_ICANON : 0) | (tty.echo ? T_ECHO : 0);
  memcpy(out, &mode, len);
  return 0;
}
static int mode_set(int fd, const void *in, size_t len) {
  struct wx_tty tty = { 0 };
  if (!isatty(fd)) return fail_with(L_ENOTTY);
  memcpy(&mode, in, len);
  if (wx_tty_get(&tty) != 0) return fail_with(L_ENOTTY);
  tty.cooked = (mode.local & T_ICANON) != 0;
  tty.echo = (mode.local & T_ECHO) != 0;
  return wx_tty_set(&tty) == 0 ? 0 : fail_with(L_ENOTTY);
}
int BL(tcgetattr)(int fd, struct l_termios *t) { return mode_get(fd, t, sizeof *t); }
int BL(tcsetattr)(int fd, int when, const struct l_termios *t) { (void)when; return mode_set(fd, t, sizeof *t); }
int BL(tcflush)(int fd, int queue) { (void)queue; return isatty(fd) ? 0 : fail_with(L_ENOTTY); }
void BL(cfmakeraw)(struct l_termios *t) {
  t->in &= ~0x5ebu; t->out &= ~1u; t->local &= ~0x804bu; t->control = (t->control & ~0x130u) | 0x30;
  t->cc[6] = 1; t->cc[5] = 0;
}
int BL(cfgetispeed)(const struct l_termios *t) { return (int)t->ispeed; }
int BL(cfgetospeed)(const struct l_termios *t) { return (int)t->ospeed; }
int BL(ioctl)(int fd, i64 request, ...) {
  va_list ap;
  va_start(ap, request);
  void *arg = va_arg(ap, void *);
  va_end(ap);
  struct wx_tty tty = { 0 };
  switch (request) {
    case 0x5401: return mode_get(fd, arg, KERNEL_TERMIOS);                           // TCGETS
    case 0x5402: case 0x5403: case 0x5404: return mode_set(fd, arg, KERNEL_TERMIOS); // TCSETS, TCSETSW, TCSETSF
    case 0x5413: {                                                                   // TIOCGWINSZ
      if (!isatty(fd) || wx_tty_get(&tty) != 0) return fail_with(L_ENOTTY);
      unsigned short size[4] = { (unsigned short)tty.rows, (unsigned short)tty.cols, (unsigned short)tty.width, (unsigned short)tty.height };
      memcpy(arg, size, sizeof size);
      return 0;
    }
    case 0x541b: return ioctl(fd, FIONREAD, arg) == 0 ? 0 : fail();                  // FIONREAD
    default: return fail_with(L_ENOTTY);
  }
}

// ---- a few calls of a program that owns its terminal
int BL(setsid)(void) { return BL(getpid)(); }
int BL(raise)(int sig) { _Exit(128 + sig); }
// Only as a sleep: std asks for no descriptor.
int BL(select)(int count, void *r, void *w, void *e, const i64 *limit) {
  if (count != 0 || r || w || e || !limit) return fail_with(L_ENOSYS);
  struct l_timespec t = { limit[0], limit[1] * 1000 };
  return BL(nanosleep)(&t, 0);
}
// Linux's struct tm ends in the offset and the zone's name, both 64 bits wide.
i64 BL(localtime_r)(const i64 *when, char *out) {
  time_t t = (time_t)*when; struct tm tm;
  if (!localtime_r(&t, &tm)) return 0;
  int v[9] = { tm.tm_sec, tm.tm_min, tm.tm_hour, tm.tm_mday, tm.tm_mon, tm.tm_year, tm.tm_wday, tm.tm_yday, tm.tm_isdst };
  i64 offset = tm.__tm_gmtoff; u64 zone = (u64)(uintptr_t)"UTC";
  memcpy(out, v, sizeof v); memcpy(out + 40, &offset, 8); memcpy(out + 48, &zone, 8);
  return (i64)(uintptr_t)out;
}
