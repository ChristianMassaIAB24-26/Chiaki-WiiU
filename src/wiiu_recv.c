// Aligned receive for nsysnet, see include/wiiu_compat.h. Approach from GreenU (GPL-3.0-or-later), plat_wiiu.c.
#include "wiiu_compat.h"

// the header is also force-included by the build, so its macros are always active: here we want the real functions
#undef recv
#undef recvfrom

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <coreinit/time.h>

// A datagram of the stream fits in 1500 bytes; aligned to its own size the buffer never crosses a 4 KB page.
#define CHUNK 2048
#define ALIGNED_BUFFER(name) \
  uint8_t name##_raw[2 * CHUNK]; \
  uint8_t *name = (uint8_t *) (((uintptr_t) name##_raw + CHUNK - 1) & ~(uintptr_t) (CHUNK - 1))

// Datagrams: always offer the whole chunk (what GreenU proved on the console) and truncate afterwards.
ssize_t chiaki_wiiu_recvfrom(int s, void *buf, size_t len, int flags, struct sockaddr *addr, socklen_t *addr_len)
{
  ALIGNED_BUFFER(tmp);
  struct sockaddr_in from;  // always recvfrom with an address: the call proven on the console
  socklen_t from_len = sizeof(from);
  if (!addr) {
    addr = (struct sockaddr *) &from;
    addr_len = &from_len;
  }
  ssize_t n = recvfrom(s, tmp, CHUNK, flags, addr, addr_len);
  uint8_t *big = NULL;
  if (n < 0 && errno == EMSGSIZE) {
    // a datagram that really is larger than the chunk: take it out, or it would block the queue for good
    big = aligned_alloc(CHUNK, 65536);
    if (big)
      n = recvfrom(s, big, 65536, flags, addr, addr_len);
  }
  if (n > 0) {
    if ((size_t) n > len)
      n = (ssize_t) len;
    memcpy(buf, big ? big : tmp, (size_t) n);
  }
  free(big);
  return n;
}

// Streams: never take more than asked, the surplus would be lost. Callers already loop on short reads.
ssize_t chiaki_wiiu_recv(int s, void *buf, size_t len, int flags)
{
  ALIGNED_BUFFER(tmp);
  ssize_t n = recv(s, tmp, len < CHUNK ? len : CHUNK, flags);
  if (n > 0)
    memcpy(buf, tmp, (size_t) n);
  return n;
}

static int largest_rcvbuf(int s, bool user_memory)
{
  static const int SIZES[] = { 1024 * 1024, 512 * 1024, 256 * 1024, 128 * 1024, 64 * 1024, 32 * 1024 };
  for (size_t i = user_memory ? 0 : 2; i < sizeof(SIZES) / sizeof(SIZES[0]); i++) {
    if (setsockopt(s, SOL_SOCKET, SO_RCVBUF, &SIZES[i], sizeof(SIZES[i])) == 0)
      return SIZES[i];
  }
  return 0;
}

// Never fails: whatever the console refuses is left as it was. `info` says what was obtained, for the log.
int chiaki_wiiu_grow_rcvbuf(int s, char *info, size_t info_size)
{
  // The memory given to the network with somemopt (app/net.c) is only used by the sockets that ask for it; without
  // it 256 KB is the most the console takes.
  int on = 1;
  bool user_memory = setsockopt(s, SOL_SOCKET, SO_RUSRBUF, &on, sizeof(on)) == 0;
  int user_error = user_memory ? 0 : errno;
  bool bound = false;
  int asked = largest_rcvbuf(s, user_memory);
  int size_error = asked ? 0 : errno;
  if (!asked) {  // GreenU, where this works, has the socket bound by now
    struct sockaddr_in any;
    memset(&any, 0, sizeof(any));
    any.sin_family = AF_INET;
    any.sin_addr.s_addr = htonl(INADDR_ANY);
    bound = bind(s, (struct sockaddr *) &any, sizeof(any)) == 0;
    if (bound) {
      if (!user_memory)
        user_memory = setsockopt(s, SOL_SOCKET, SO_RUSRBUF, &on, sizeof(on)) == 0;
      asked = largest_rcvbuf(s, user_memory);
    }
  }
  int size = 0;
  socklen_t len = sizeof(size);
  if (getsockopt(s, SOL_SOCKET, SO_RCVBUF, &size, &len) != 0)
    size = -1;
  snprintf(info, info_size, "%d KB (asked %d KB, somemopt %s, errors %d/%d%s)", size > 0 ? size / 1024 : size, asked / 1024,
           user_memory ? "yes" : "no", user_error, size_error, bound ? ", bound" : "");
  return size;
}

// Where the delays come from, see chiaki_wiiu_net_take() in app/app.h. Written by one thread, read by another: the odd
// count lost between both does not matter.
static volatile unsigned net_packets, net_gap_us, net_busy_us, net_backlog;
static OSTime net_last, net_back;

void chiaki_wiiu_net_waiting(void)
{
  if (!net_back)
    return;
  unsigned us = (unsigned) OSTicksToMicroseconds(OSGetSystemTime() - net_back);
  if (us > net_busy_us)
    net_busy_us = us;
  net_back = 0;
}

void chiaki_wiiu_net_received(int s)
{
  OSTime now = OSGetSystemTime();
  if (net_last) {
    unsigned us = (unsigned) OSTicksToMicroseconds(now - net_last);
    if (us > net_gap_us)
      net_gap_us = us;
  }
  net_last = net_back = now;
  if (net_packets++ % 16 == 0) {
    int waiting = 0;
    socklen_t len = sizeof(waiting);
    if (getsockopt(s, SOL_SOCKET, SO_RXDATA, &waiting, &len) == 0 && waiting > 0 && (unsigned) waiting > net_backlog)
      net_backlog = (unsigned) waiting;
  }
}

void chiaki_wiiu_net_take(unsigned out[4])
{
  out[0] = net_packets; out[1] = net_gap_us; out[2] = net_busy_us; out[3] = net_backlog;
  net_packets = net_gap_us = net_busy_us = net_backlog = 0;
}
