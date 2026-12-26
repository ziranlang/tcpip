/* Test-only raw IP carrier. Use a connected socket from the harness locally,
 * or connect to the harness over Wi-Fi for a physical Android run. */
#define _POSIX_C_SOURCE 200809L
#include "stack.h"
#include <arpa/inet.h>
#include <assert.h>
#include <poll.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

static uint32_t milliseconds(void) {
  struct timespec t;
  assert(clock_gettime(CLOCK_MONOTONIC, &t) == 0);
  return (uint32_t)t.tv_sec * 1000u + t.tv_nsec / 1000000;
}

int main(int argc, char **argv) {
  assert(argc == 2 || argc == 3);
  int fd;
  if (argc == 3) {
    struct sockaddr_in dst = {.sin_family = AF_INET, .sin_port = htons(atoi(argv[2]))};
    assert(inet_pton(AF_INET, argv[1], &dst.sin_addr) == 1);
    fd = socket(AF_INET, SOCK_DGRAM, 0);
    assert(connect(fd, (struct sockaddr *)&dst, sizeof dst) == 0);
  } else {
    fd = atoi(argv[1]);
  }
  const char *local[] = {"10.27.0.2", "fd27::2"}, *remote[] = {"10.27.0.1", "fd27::1"};
  int udp[2], listen_id[2], client[2] = {0};
  assert(!zt_start(local[0], local[1]));
  for (int i = 0; i < 2; i++) {
    udp[i] = zt_bind(local[i], 9080);
    listen_id[i] = zt_listen(local[i], 9080);
    assert(udp[i] > 0 && listen_id[i] > 0);
  }
  assert(write(fd, "ready", 5) == 5);
  uint32_t start = milliseconds(), last = start;
  struct pollfd p = {.fd = fd, .events = POLLIN};
  uint8_t buf[ZT_MTU];
  while (milliseconds() - start < 30000) {
    int ready = poll(&p, 1, 10);
    assert(ready >= 0);
    if (ready) {
      int len = read(fd, buf, sizeof buf);
      if (len == 1 && buf[0] == 0) {
        return 0;
      }
      assert(len > 0 && !zt_input(buf, len));
    }
    uint32_t now = milliseconds();
    assert(!zt_poll(now - last));
    last = now;
    for (int i = 0; i < 2; i++) {
      int n = zt_receive(udp[i], buf);
      if (n > 0) {
        assert(!zt_send(udp[i], remote[i], 9081, buf, n));
      }
      if (!client[i]) {
        client[i] = zt_accept(listen_id[i]);
      }
      if (client[i] > 0) {
        n = zt_receive(client[i], buf);
        if (n > 0) {
          assert(!zt_write(client[i], buf, n));
        }
        if (n < 0) {
          zt_close(client[i]);
          client[i] = 0;
        }
      }
    }
    int len;
    while ((len = zt_output(buf)) > 0) {
      assert(write(fd, buf, len) == len);
    }
  }
  return 1;
}
