// Sockets, epoll, eventfd and signalfd of the Linux layer, answered by the host's WASIX calls. It is
// a part of linux.c, which includes it: the errno helpers, l_timespec and BL come from there.
#include <sys/socket.h>
WX(resolve) int wx_resolve(const char *host, unsigned len, unsigned short port, void *addrs, unsigned max, unsigned *count);
WX(sock_open) int wx_sock_open(int family, int type, int protocol, int *fd);
WX(sock_pair) int wx_sock_pair(int family, int type, int protocol, int *a, int *b);
WX(sock_bind) int wx_sock_bind(int fd, const void *addr);
WX(sock_listen) int wx_sock_listen(int fd, int backlog);
WX(sock_accept_v2) int wx_sock_accept(int fd, int flags, int *out, void *addr);
WX(sock_connect) int wx_sock_connect(int fd, const void *addr);
WX(sock_addr_local) int wx_sock_addr_local(int fd, void *addr);
WX(sock_addr_peer) int wx_sock_addr_peer(int fd, void *addr);
WX(sock_recv_from) int wx_sock_recv_from(int fd, const void *iovs, int count, int flags, unsigned *size, unsigned short *out_flags, void *addr);
WX(sock_send_to) int wx_sock_send_to(int fd, const void *iovs, int count, int flags, const void *addr, unsigned *size);
WX(sock_get_opt_flag) int wx_sock_opt_flag(int fd, int option, unsigned char *value);
WX(sock_get_opt_size) int wx_sock_opt_size(int fd, int option, u64 *value);
WX(fd_event) int wx_fd_event(u64 initial, int flags, int *fd);
WX(epoll_create) int wx_epoll_create(int *fd);
WX(epoll_ctl) int wx_epoll_ctl(int ep, int op, int fd, const void *event);
WX(epoll_wait) int wx_epoll_wait(int ep, void *events, int max, i64 timeout_ns, unsigned *count);

// A host call's answer: 0, or -1 with Linux's errno.
static int host(int e) { return e ? fail_with(linux_errno(e)) : 0; }

// ---- addresses. The host's: the kind at 0 (1 IPv4, 2 IPv6, 3 unix), then at 2 the path, or the
// port (low byte first) and the address. Linux's: the family at 0, then the path, or the port (high
// byte first) at 2 and the address at 4 (IPv4) or 8 (IPv6).
struct wx_addr { unsigned char at[112]; };
static int addr_in(struct wx_addr *o, const unsigned char *a, unsigned len) {
  memset(o, 0, sizeof *o);
  int family = len >= 2 ? a[0] | a[1] << 8 : 0;
  if (family == 1) {
    if (len > 110) return fail_with(L_EINVAL);
    o->at[0] = 3;
    memcpy(o->at + 2, a + 2, len - 2);
  } else if ((family == 2 && len >= 16) || (family == 10 && len >= 28)) {
    o->at[0] = family == 2 ? 1 : 2;
    o->at[2] = a[3]; o->at[3] = a[2];
    memcpy(o->at + 4, a + (family == 2 ? 4 : 8), family == 2 ? 4 : 16);
  } else return fail_with(L_EINVAL);
  return 0;
}
static void addr_out(const struct wx_addr *h, unsigned char *a, unsigned *len) {
  if (!a || !len) return;
  unsigned char l[112] = { 0 };
  unsigned size;
  if (h->at[0] == 3) {
    l[0] = 1;
    memcpy(l + 2, h->at + 2, 108);
    size = 2 + (unsigned)strlen((char *)l + 2);
    if (size > 2) size++;
  } else {
    int six = h->at[0] == 2;
    l[0] = six ? 10 : 2;
    l[2] = h->at[3]; l[3] = h->at[2];
    memcpy(l + (six ? 8 : 4), h->at + 4, six ? 16 : 4);
    size = six ? 28 : 16;
  }
  memcpy(a, l, size < *len ? size : *len);
  *len = size;
}

// ---- names. Linux's addrinfo holds 64-bit addresses; its codes are negative. A name has the IPv4
// address the host gives first, in one block with its addrinfo.
struct l_addrinfo { int flags, family, socktype, protocol; unsigned addrlen, pad; u64 addr, canonname, next; };
struct l_found { struct l_addrinfo info; unsigned char addr[16]; };
int BL(getaddrinfo)(const char *node, const char *service, const struct l_addrinfo *hints, u64 *res) {
  unsigned char got[1][32];
  unsigned count = 0;
  (void)service;
  if (!node) return -2;
  int e = wx_resolve(node, (unsigned)strlen(node), 0, got, 1, &count);
  if (e != 0) return linux_errno(e) == 2 ? -2 : -4;
  if (count == 0 || got[0][0] != 1) return -2;
  struct l_found *f = calloc(1, sizeof *f);
  if (!f) return -10;
  f->info = (struct l_addrinfo){ .family = 2, .socktype = hints && hints->socktype ? hints->socktype : 1, .addrlen = 16, .addr = (u64)(uintptr_t)f->addr };
  f->addr[0] = 2;
  memcpy(f->addr + 4, got[0] + 2, 4);
  *res = (u64)(uintptr_t)f;
  return 0;
}
void BL(freeaddrinfo)(void *res) { free(res); }

// ---- sockets. Linux keeps two flags in the type: non-blocking 0x800, close on exec 0x80000.
static void set_nonblock(int fd, int linux_flags) { if (linux_flags & 0x800) fcntl(fd, F_SETFL, O_NONBLOCK); }
static int host_family(int family) { return family == 1 ? 3 : family == 10 ? 2 : 1; }
int BL(socket)(int family, int type, int protocol) {
  int fd = -1;
  if (family != 1 && family != 2 && family != 10) return fail_with(97);
  if (host(wx_sock_open(host_family(family), type & 15, protocol, &fd))) return -1;
  set_nonblock(fd, type);
  return fd;
}
int BL(socketpair)(int family, int type, int protocol, int *fds) {
  if (host(wx_sock_pair(host_family(family), type & 15, protocol, fds, fds + 1))) return -1;
  set_nonblock(fds[0], type);
  set_nonblock(fds[1], type);
  return 0;
}
int BL(bind)(int fd, const void *addr, unsigned len) {
  struct wx_addr h;
  return addr_in(&h, addr, len) ? -1 : host(wx_sock_bind(fd, &h));
}
int BL(connect)(int fd, const void *addr, unsigned len) {
  struct wx_addr h;
  return addr_in(&h, addr, len) ? -1 : host(wx_sock_connect(fd, &h));
}
int BL(listen)(int fd, int backlog) { return host(wx_sock_listen(fd, backlog)); }
int BL(accept4)(int fd, void *addr, unsigned *len, int flags) {
  struct wx_addr h = { { 0 } };
  int out = -1;
  if (host(wx_sock_accept(fd, flags & 0x800 ? __WASI_FDFLAGS_NONBLOCK : 0, &out, &h))) return -1;
  addr_out(&h, addr, len);
  return out;
}
int BL(accept)(int fd, void *addr, unsigned *len) { return BL(accept4)(fd, addr, len, 0); }
int BL(getsockname)(int fd, void *addr, unsigned *len) {
  struct wx_addr h;
  if (host(wx_sock_addr_local(fd, &h))) return -1;
  addr_out(&h, addr, len);
  return 0;
}
int BL(getpeername)(int fd, void *addr, unsigned *len) {
  struct wx_addr h;
  if (host(wx_sock_addr_peer(fd, &h))) return -1;
  addr_out(&h, addr, len);
  return 0;
}
int BL(shutdown)(int fd, int how) { return ret(shutdown(fd, how == 0 ? SHUT_RD : how == 1 ? SHUT_WR : SHUT_RDWR)); }

// The host sizes its own buffers and takes every option as set.
int BL(setsockopt)(int fd, int level, int option, const void *value, unsigned len) {
  (void)level; (void)option; (void)value; (void)len;
  u64 any;
  return host(wx_sock_opt_size(fd, 0, &any));
}
int BL(getsockopt)(int fd, int level, int option, int *value, unsigned *len) {
  u64 size = 0;
  unsigned char flag = 0;
  if (*len < 4) return fail_with(L_EINVAL);
  if (level != 1) return fail_with(92);
  switch (option) {
    case 3: if (host(wx_sock_opt_size(fd, 0, &size))) return -1; *value = 1; break;       // SO_TYPE
    case 4: if (host(wx_sock_opt_size(fd, 11, &size))) return -1; *value = linux_errno((int)size); break; // SO_ERROR
    case 30: if (host(wx_sock_opt_flag(fd, 10, &flag))) return -1; *value = flag; break;  // SO_ACCEPTCONN
    default: return fail_with(92);
  }
  *len = 4;
  return 0;
}

// Linux's flags of one call: PEEK 2, DONTWAIT 0x40, WAITALL 0x100, NOSIGNAL 0x4000. No write raises a signal here.
static int would_wait(int fd, int flags, short want) {
  struct pollfd p = { .fd = fd, .events = want };
  return (flags & 0x40) && poll(&p, 1, 0) == 0;
}
static i64 send_all(int fd, const struct iovec *iov, int count, int flags, const struct wx_addr *to) {
  unsigned size = 0;
  if (would_wait(fd, flags, POLLOUT)) return fail_with(L_EAGAIN);
  return host(wx_sock_send_to(fd, iov, count, 0, to, &size)) ? -1 : (i64)size;
}
i64 BL(send)(int fd, const void *buf, unsigned len, int flags) {
  struct iovec one = { .iov_base = (void *)buf, .iov_len = len };
  return send_all(fd, &one, 1, flags, 0);
}
i64 BL(sendto)(int fd, const void *buf, unsigned len, int flags, const void *addr, unsigned addr_len) {
  struct iovec one = { .iov_base = (void *)buf, .iov_len = len };
  struct wx_addr h;
  if (addr && addr_in(&h, addr, addr_len)) return -1;
  return send_all(fd, &one, 1, flags, addr ? &h : 0);
}
// Linux's msghdr and iovec hold 64-bit addresses and sizes.
struct l_iovec { u64 base, len; };
struct l_msghdr { u64 name; unsigned namelen, pad; u64 iov, iovlen, control, controllen; int flags, pad1; };
i64 BL(sendmsg)(int fd, const struct l_msghdr *msg, int flags) {
  struct iovec iov[16];
  const struct l_iovec *from = (const struct l_iovec *)(uintptr_t)msg->iov;
  int count = 0;
  struct wx_addr h;
  if (msg->controllen) return fail_with(L_EINVAL);
  if (msg->name && addr_in(&h, (const unsigned char *)(uintptr_t)msg->name, msg->namelen)) return -1;
  for (; count < 16 && (u64)count < msg->iovlen; count++) iov[count] = (struct iovec){ .iov_base = (void *)(uintptr_t)from[count].base, .iov_len = (size_t)from[count].len };
  return send_all(fd, iov, count, flags, msg->name ? &h : 0);
}
i64 BL(recv)(int fd, void *buf, unsigned len, int flags) {
  if (would_wait(fd, flags, POLLIN)) return fail_with(L_EAGAIN);
  ssize_t r = recv(fd, buf, len, (flags & 2 ? MSG_PEEK : 0) | (flags & 0x100 ? MSG_WAITALL : 0));
  return r < 0 ? fail() : r;
}
i64 BL(recvfrom)(int fd, void *buf, unsigned len, int flags, void *addr, unsigned *addr_len) {
  struct iovec one = { .iov_base = buf, .iov_len = len };
  struct wx_addr h = { { 0 } };
  unsigned size = 0;
  unsigned short out = 0;
  if (would_wait(fd, flags, POLLIN)) return fail_with(L_EAGAIN);
  if (host(wx_sock_recv_from(fd, &one, 1, 0, &size, &out, &h))) return -1;
  addr_out(&h, addr, addr_len);
  return size;
}
i64 BL(sendfile)(int out, int in, i64 *offset, i64 count) {
  char part[32768];
  size_t want = count > (i64)sizeof part ? sizeof part : (size_t)count;
  ssize_t got = offset ? pread(in, part, want, *offset) : fd_in(in, part, want);
  if (got <= 0) return got < 0 ? fail() : 0;
  ssize_t sent = fd_out(out, part, (size_t)got);
  if (!offset && sent < got) lseek(in, (sent < 0 ? 0 : sent) - got, SEEK_CUR);
  if (sent < 0) return fail();
  if (offset) *offset += sent;
  return sent;
}

// ---- descriptors to wait with
int BL(eventfd)(unsigned initial, int flags) {
  int fd = -1;
  if (host(wx_fd_event(initial, flags & 1, &fd))) return -1;
  set_nonblock(fd, flags);
  return fd;
}
// No signal is caught here (the host ends the program for one), so this descriptor is never ready.
int BL(signalfd)(int fd, const void *mask, int flags) {
  (void)mask;
  return fd >= 0 ? fd : BL(eventfd)(0, flags & 0x800);
}
int BL(pthread_sigmask)(int how, void *set, void *old) { return BL(sigprocmask)(how, set, old); }
int BL(sigtimedwait)(const void *set, u64 info, const void *timeout) { (void)set; (void)info; (void)timeout; return fail_with(L_EAGAIN); }

// The host's bit of each Linux event: IN, OUT, RDHUP, PRI, ERR, HUP, ET, ONESHOT.
static const unsigned event_bits[8] = { 0x1, 0x4, 0x2000, 0x2, 0x8, 0x10, 0x80000000u, 0x40000000u };
struct wx_event { unsigned events, pad, words[4]; u64 data; };
_Static_assert(sizeof(struct wx_event) == 32, "host epoll event size");
int BL(epoll_create1)(int flags) {
  int fd = -1;
  (void)flags;
  return host(wx_epoll_create(&fd)) ? -1 : fd;
}
// Linux x86-64 packs an epoll event into 12 bytes: the bits at 0, the caller's word at 4.
int BL(epoll_ctl)(int ep, int op, int fd, const void *event) {
  struct wx_event e = { 0 };
  unsigned bits = 0;
  if (op == 1 && always_ready(fd)) return fail_with(L_EPERM);
  if (op != 2) {
    memcpy(&bits, event, 4);
    memcpy(&e.data, (const char *)event + 4, 8);
  }
  for (int i = 0; i < 8; i++) if (bits & event_bits[i]) e.events |= 1u << i;
  return host(wx_epoll_ctl(ep, op, fd, &e));
}
static int epoll_wait_ns(int ep, char *events, int max, i64 timeout_ns) {
  struct wx_event got[128];
  unsigned count = 0;
  if (max <= 0) return fail_with(L_EINVAL);
  if (host(wx_epoll_wait(ep, got, max < 128 ? max : 128, timeout_ns, &count))) return -1;
  for (unsigned n = 0; n < count; n++) {
    unsigned bits = 0;
    for (int i = 0; i < 8; i++) if (got[n].events & 1u << i) bits |= event_bits[i];
    memcpy(events + 12 * n, &bits, 4);
    memcpy(events + 12 * n + 4, &got[n].data, 8);
  }
  return (int)count;
}
int BL(epoll_wait)(int ep, void *events, int max, int timeout_ms) {
  return epoll_wait_ns(ep, events, max, timeout_ms < 0 ? -1 : timeout_ms * 1000000ll);
}
static int epoll_pwait2(int ep, void *events, int max, const struct l_timespec *t) {
  return epoll_wait_ns(ep, events, max, t ? t->sec * 1000000000ll + t->nsec : -1);
}
