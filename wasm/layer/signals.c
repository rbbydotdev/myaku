// The signals of the Linux layer. The host enters __wasm_signal with a signal's number after one of the program's calls,
// as WASIX does, and the program's own handler, mask or signalfd takes it from there.
WX(callback_signal) int wx_callback_signal(const char *name, unsigned long len);

#define SIGNALS 32
#define SA_SIGINFO_BIT 4
#define SA_RESETHAND_BIT ((int)0x80000000)
struct l_sigaction { u64 handler; u64 mask[16]; int flags, pad; u64 restorer; };
_Static_assert(sizeof(struct l_sigaction) == 152, "Linux sigaction size");
static struct l_sigaction action_of[SIGNALS];
// Bit n - 1 stands for signal n, as in Linux's signal sets.
static u64 blocked, waiting;
#define BIT_OF(sig) (1ull << ((sig) - 1))

// A signalfd is an event descriptor that stays ready while a signal of its set waits.
static struct { int fd; u64 set; } signal_fds[8];
static void signal_fds_ring(int sig) {
  u64 one = 1;
  for (int i = 0; i < 8; i++) if (signal_fds[i].fd && (signal_fds[i].set & BIT_OF(sig))) fd_out(signal_fds[i].fd - 1, &one, 8);
}

// Runs the handler, or does what the signal does without one.
static void signal_act(int sig) {
  struct l_sigaction act = action_of[sig];
  if (act.handler == 1) return;
  if (act.handler == 0) {
    // CHLD, CONT, URG and WINCH do nothing; a program here cannot stop, so STOP, TSTP, TTIN and TTOU do nothing either.
    if (sig >= 17 && sig <= 23) return;
    if (sig == 28) return;
    _Exit(128 + sig);
  }
  if (act.flags & SA_RESETHAND_BIT) action_of[sig].handler = 0;
  int had = bl_errno;
  u64 mask = blocked;
  blocked = ~0ull; // One handler at a time.
  if (act.flags & SA_SIGINFO_BIT) ((void (*)(int, u64, u64))(uintptr_t)act.handler)(sig, 0, 0);
  else ((void (*)(int))(uintptr_t)act.handler)(sig);
  blocked = mask;
  bl_errno = had;
}
static void signals_run(void) {
  for (u64 now; (now = waiting & ~blocked); ) {
    int sig = __builtin_ctzll(now) + 1;
    waiting &= ~BIT_OF(sig);
    signal_act(sig);
  }
}
static void signal_come(int sig) {
  if (sig < 1 || sig >= SIGNALS) return;
  if ((blocked & BIT_OF(sig)) && !(waiting & BIT_OF(sig))) signal_fds_ring(sig);
  waiting |= BIT_OF(sig);
  signals_run();
}
__attribute__((export_name("__wasm_signal"))) void blood_wasm_signal(int sig) { signal_come(sig); }

int BL(sigaction)(int sig, const struct l_sigaction *act, struct l_sigaction *old) {
  if (sig < 1 || sig >= SIGNALS || (act && (sig == 9 || sig == 19))) return fail_with(L_EINVAL);
  if (old) *old = action_of[sig];
  if (!act) return 0;
  static int told;
  if (!told) { told = 1; wx_callback_signal("__wasm_signal", 13); }
  action_of[sig] = *act;
  return 0;
}
i64 BL(signal)(int sig, i64 handler) {
  struct l_sigaction act = { .handler = (u64)handler }, old;
  return BL(sigaction)(sig, &act, &old) ? -1 : (i64)old.handler;
}
int BL(sigprocmask)(int how, const u64 *set, u64 *old) {
  u64 to = set ? *set : 0, was = blocked;
  if (set && (how < 0 || how > 2)) return fail_with(L_EINVAL);
  if (set) blocked = (how == 0 ? was | to : how == 1 ? was & ~to : to) & ~(BIT_OF(9) | BIT_OF(19));
  if (old) *old = was;
  signals_run();
  return 0;
}
int BL(pthread_sigmask)(int how, const u64 *set, u64 *old) { return BL(sigprocmask)(how, set, old); }
int BL(sigpending)(u64 *set) { *set = waiting; return 0; }
int BL(raise)(int sig) { signal_come(sig); return 0; }
int BL(alarm)(unsigned s) { (void)s; return 0; }

static int signal_take(u64 set) {
  u64 now = waiting & set;
  if (!now) return 0;
  int sig = __builtin_ctzll(now) + 1;
  waiting &= ~BIT_OF(sig);
  return sig;
}
// Only what already waits: no caller of the standard library gives it time.
int BL(sigtimedwait)(const u64 *set, u64 info, const void *timeout) {
  (void)info; (void)timeout;
  int sig = signal_take(*set);
  return sig ? sig : fail_with(L_EAGAIN);
}
int BL(signalfd)(int fd, const u64 *mask, int flags) {
  int at = -1;
  for (int i = 0; i < 8 && at < 0; i++) if (fd >= 0 ? signal_fds[i].fd == fd + 1 : !signal_fds[i].fd) at = i;
  if (at < 0) return fail_with(fd >= 0 ? L_EINVAL : L_ENOMEM);
  if (fd < 0 && (fd = BL(eventfd)((waiting & *mask) != 0, 0x800 | flags)) < 0) return -1;
  signal_fds[at].fd = fd + 1;
  signal_fds[at].set = *mask;
  return fd;
}
// A read of `fd` when it is a signalfd: one 128-byte record that starts with the number. -2: it is none.
static ssize_t signal_read(int fd, void *buf, size_t len) {
  for (int i = 0; i < 8; i++) {
    if (signal_fds[i].fd != fd + 1) continue;
    int sig = len < 128 ? 0 : signal_take(signal_fds[i].set);
    u64 count;
    if (!(waiting & signal_fds[i].set)) fd_in(fd, &count, 8);
    if (len < 128) return fail_with(L_EINVAL);
    if (!sig) return fail_with(L_EAGAIN);
    memset(buf, 0, 128);
    memcpy(buf, &sig, 4);
    return 128;
  }
  return -2;
}
static void signal_closed(int fd) { for (int i = 0; i < 8; i++) if (signal_fds[i].fd == fd + 1) signal_fds[i].fd = 0; }
