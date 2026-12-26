#include "stack.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static const uint8_t data[] = {0, 0xff, 0x41, 0, 0x80};
static uint8_t buf[ZT_MTU];

static void loop(const char *a) {
  int u = zt_bind(a, 9010), v = zt_bind(a, 9011);
  assert(u > 0 && v > 0 && zt_bind(a, 9010) < 0);
  assert(!zt_send(u, a, 9011, data, sizeof data));
  assert(!zt_poll(0));
  assert(zt_receive(v, buf) == sizeof data && !memcmp(data, buf, sizeof data));
  assert(!zt_close(u) && !zt_close(v) && zt_close(v) < 0);
  int l = zt_listen(a, 9020), c = zt_connect(a, 9020);
  assert(l > 0 && c > 0 && zt_accept(l) == 0);
  assert(!zt_poll(10));
  int s = zt_accept(l);
  assert(s > 0);
  assert(!zt_write(c, data, sizeof data));
  assert(!zt_poll(10));
  assert(zt_receive(s, buf) == sizeof data && !memcmp(data, buf, sizeof data));
  assert(!zt_write(s, data, sizeof data));
  assert(!zt_poll(10));
  assert(zt_receive(c, buf) == sizeof data && !memcmp(data, buf, sizeof data));
  assert(!zt_close(c));
  zt_poll(10);
  assert(zt_receive(s, buf) < 0);
  assert(!zt_close(s) && !zt_close(l));
  zt_poll(10);
}

static void wire(const char *local, const char *peer, int h) {
  int u = zt_bind(local, 9030);
  assert(u > 0);
  assert(!zt_send(u, peer, 9030, data, sizeof data));
  int n = zt_output(buf);
  assert(n == h + 8 + (int)sizeof data);
  assert(buf[0] >> 4 == (h == 20 ? 4 : 6));
  assert(buf[h == 20 ? 9 : 6] == 17);
  assert(!memcmp(buf + h + 8, data, sizeof data));
  // Reverse addresses. The one's-complement pseudo-header sum is unchanged.
  int width = h == 20 ? 4 : 16;
  for (int i = h - 2 * width; i < h - width; i++) {
    uint8_t t = buf[i];
    buf[i] = buf[i + width];
    buf[i + width] = t;
  }
  assert(zt_input(buf, n - 1) < 0);
  buf[n - 1] ^= 1;
  assert(!zt_input(buf, n));
  uint8_t received[ZT_MTU];
  assert(!zt_receive(u, received));
  buf[n - 1] ^= 1;
  assert(!zt_input(buf, n));
  assert(zt_receive(u, received) == sizeof data &&
         !memcmp(received, data, sizeof data));
  uint8_t large[ZT_MTU] = {1};
  for (int i = 0; i < 7; i++) {
    assert(!zt_send(u, peer, 9030, data, sizeof data));
  }
  assert(zt_send(u, peer, 9030, large, sizeof large) < 0);
  for (int i = 0; i < 7; i++) {
    assert(zt_output(buf) == n);
  }
  assert(!zt_output(buf));
  assert(!zt_send(u, peer, 9030, large, sizeof large));
  assert(zt_output(buf) > 1400 && zt_output(buf) > h && !zt_output(buf));
  assert(!zt_close(u));
  int c = zt_connect(peer, 9050);
  assert(c > 0);
  assert(zt_output(buf) >= h + 20 && (buf[h + 13] & 2));
  uint8_t seq[4];
  memcpy(seq, buf + h + 4, 4);
  zt_poll(4000);
  assert(zt_output(buf) >= h + 20 && (buf[h + 13] & 2) && !memcmp(seq, buf + h + 4, 4));
  zt_close(c);
  while (zt_output(buf) > 0) {
  }
}

int main(void) {
  assert(zt_poll(0) < 0);
  assert(zt_start("bad", "fd00::1") < 0);
  assert(!zt_start("10.0.0.1", "fd00::1"));
  loop("10.0.0.1");
  loop("fd00::1");
  wire("10.0.0.1", "10.0.0.2", 20);
  wire("fd00::1", "fd00::2", 40);
  puts("PASS IPv4/IPv6 UDP checksums, TCP streams and SYN retransmission");
}
