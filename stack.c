#include "stack.h"
#include "lwip/init.h"
#include "lwip/ip.h"
#include "lwip/tcp.h"
#include "lwip/udp.h"
#include "lwip/timeouts.h"
#include <string.h>

enum { SLOTS = 32, DEPTH = 8 };

typedef struct {
  struct pbuf *items[DEPTH];
  unsigned count;
} Queue;

typedef struct {
  int id, listener, parent, eof;
  struct udp_pcb *udp;
  struct tcp_pcb *tcp;
  Queue inbox;
} Endpoint;

static Endpoint endpoints[SLOTS];
static struct netif link_if;
static Queue packets;
static err_t emit_error;
static int started, serial;
static uint32_t now;

u32_t sys_now(void) {
  return now;
}

static int take(Queue *q, uint8_t *out) {
  if (!q->count) {
    return 0;
  }
  struct pbuf *p = q->items[0];
  int n = p->tot_len > ZT_MTU ? ZT_MTU : p->tot_len;
  if (out) {
    pbuf_copy_partial(p, out, n, 0);
  }
  if (out && n < p->tot_len) {
    q->items[0] = pbuf_free_header(p, n);
  } else {
    pbuf_free(p);
    --q->count;
    memmove(q->items, q->items + 1, q->count * sizeof *q->items);
  }
  return n;
}

static err_t emit(struct pbuf *p) {
  if (packets.count == DEPTH || p->tot_len > ZT_MTU) {
    emit_error = ERR_BUF;
    return ERR_BUF;
  }
  struct pbuf *copy = pbuf_clone(PBUF_RAW, PBUF_RAM, p);
  if (!copy) {
    emit_error = ERR_MEM;
    return ERR_MEM;
  }
  packets.items[packets.count++] = copy;
  return ERR_OK;
}

static err_t emit4(struct netif *n, struct pbuf *p, const ip4_addr_t *a) {
  (void)n;
  (void)a;
  return emit(p);
}

static err_t emit6(struct netif *n, struct pbuf *p, const ip6_addr_t *a) {
  (void)n;
  (void)a;
  return emit(p);
}

static err_t setup(struct netif *n) {
  n->name[0] = 'z';
  n->name[1] = 't';
  n->mtu = ZT_MTU;
  n->output = emit4;
  n->output_ip6 = emit6;
  return ERR_OK;
}

int zt_start(const char *v4, const char *v6) {
  ip4_addr_t a, mask;
  ip6_addr_t b;
  if (!v4 || !v6 || !ip4addr_aton(v4, &a) || !ip6addr_aton(v6, &b) ||
      ip4_addr_isany(&a) || ip6_addr_isany(&b) || ip4_addr_ismulticast(&a) ||
      ip6_addr_ismulticast(&b)) {
    return ERR_ARG;
  }
  if (started) {
    return ip4_addr_eq(netif_ip4_addr(&link_if), &a) &&
                   ip6_addr_cmp_zoneless(netif_ip6_addr(&link_if, 1), &b)
               ? 0
               : ERR_USE;
  }
  lwip_init();
  IP4_ADDR(&mask, 255, 255, 255, 0);
  if (!netif_add(&link_if, &a, &mask, NULL, NULL, setup, ip_input)) {
    return ERR_IF;
  }
  netif_ip6_addr_set(&link_if, 1, &b);
  netif_ip6_addr_set_state(&link_if, 1, IP6_ADDR_PREFERRED);
  netif_set_default(&link_if);
  netif_set_link_up(&link_if);
  netif_set_up(&link_if);
  started = 1;
  return 0;
}

int zt_poll(int elapsed) {
  if (!started || elapsed < 0 || elapsed > 60000) {
    return ERR_ARG;
  }
  do {
    int step = elapsed > 100 ? 100 : elapsed;
    now += step;
    elapsed -= step;
    sys_check_timeouts();
    netif_poll(&link_if);
  } while (elapsed);
  return 0;
}

int zt_output(uint8_t *out) {
  return out ? take(&packets, out) : ERR_ARG;
}

int zt_input(const uint8_t *data, int len) {
  if (!started || !data || len < 20 || len > ZT_MTU) {
    return ERR_ARG;
  }
  int version = data[0] >> 4;
  if (version == 4) {
    if ((data[0] & 15) < 5 || (data[0] & 15) * 4 > len ||
        data[2] * 256 + data[3] != len) {
      return ERR_ARG;
    }
  } else if (version != 6 || len < 40 || data[4] * 256 + data[5] + 40 != len) {
    return ERR_ARG;
  }
  struct pbuf *p = pbuf_alloc(PBUF_RAW, len, PBUF_RAM);
  if (!p) {
    return ERR_MEM;
  }
  err_t err = pbuf_take(p, data, len);
  if (!err) {
    err = link_if.input(p, &link_if);
  }
  if (err) {
    pbuf_free(p);
  }
  return err;
}

static Endpoint *lookup(int id) {
  for (int i = 0; i < SLOTS; i++) {
    if (id > 0 && endpoints[i].id == id) {
      return endpoints + i;
    }
  }
  return NULL;
}

static Endpoint *reserve(void) {
  for (int i = 0; i < SLOTS; i++) {
    if (!endpoints[i].id && serial < INT_MAX) {
      endpoints[i].id = ++serial;
      return endpoints + i;
    }
  }
  return NULL;
}

static void datagram(void *arg, struct udp_pcb *pcb, struct pbuf *p,
                     const ip_addr_t *addr, u16_t port) {
  (void)pcb;
  (void)addr;
  (void)port;
  Queue *q = &((Endpoint *)arg)->inbox;
  if (q->count == DEPTH || p->tot_len > ZT_MTU) {
    pbuf_free(p);
  } else {
    q->items[q->count++] = p;
  }
}

static err_t stream(void *arg, struct tcp_pcb *pcb, struct pbuf *p, err_t err) {
  (void)pcb;
  (void)err;
  Endpoint *e = arg;
  if (!p) {
    e->eof = 1;
    return ERR_OK;
  }
  if (e->inbox.count == DEPTH) {
    return ERR_MEM;
  }
  e->inbox.items[e->inbox.count++] = p;
  return ERR_OK;
}

static void failed(void *arg, err_t err) {
  (void)err;
  Endpoint *e = arg;
  e->tcp = NULL;
  e->eof = 1;
  if (e->parent) {
    zt_close(e->id);
  }
}

static void attach(Endpoint *e, struct tcp_pcb *pcb) {
  e->tcp = pcb;
  tcp_arg(pcb, e);
  tcp_recv(pcb, stream);
  tcp_err(pcb, failed);
}

static err_t accepted(void *arg, struct tcp_pcb *pcb, err_t err) {
  if (!pcb || err) {
    return ERR_MEM;
  }
  Endpoint *e = reserve();
  if (!e) {
    return ERR_MEM;
  }
  e->parent = ((Endpoint *)arg)->id;
  attach(e, pcb);
  return ERR_OK;
}

static int address(ip_addr_t *a, const char *s, int port) {
  return started && s && port > 0 && port <= 65535 && ipaddr_aton(s, a);
}

int zt_bind(const char *s, int port) {
  ip_addr_t a;
  if (!address(&a, s, port)) {
    return ERR_ARG;
  }
  Endpoint *e = reserve();
  if (!e) {
    return ERR_MEM;
  }
  e->udp = udp_new_ip_type(IP_GET_TYPE(&a));
  int err = e->udp ? udp_bind(e->udp, &a, port) : ERR_MEM;
  if (err) {
    zt_close(e->id);
    return err;
  }
  udp_recv(e->udp, datagram, e);
  return e->id;
}

int zt_send(int id, const char *s, int port, const uint8_t *data, int len) {
  ip_addr_t a;
  Endpoint *e = lookup(id);
  if (!e || !e->udp || !address(&a, s, port) || !data || len < 1 || len > ZT_MTU) {
    return ERR_ARG;
  }
  struct pbuf *p = pbuf_alloc(PBUF_TRANSPORT, len, PBUF_RAM);
  if (!p) {
    return ERR_MEM;
  }
  int err = pbuf_take(p, data, len);
  if (!err) {
    // lwIP fragmenters ignore the output callback result. Keep each send
    // atomic even when only the first fragment fits in the packet queue.
    unsigned before = packets.count;
    emit_error = ERR_OK;
    err = udp_sendto(e->udp, p, &a, port);
    if (emit_error) {
      err = emit_error;
    }
    if (err) {
      while (packets.count > before) {
        pbuf_free(packets.items[--packets.count]);
      }
    }
  }
  pbuf_free(p);
  return err;
}

static int open_tcp(const char *s, int port, int listen) {
  ip_addr_t a;
  if (!address(&a, s, port)) {
    return ERR_ARG;
  }
  Endpoint *e = reserve();
  if (!e) {
    return ERR_MEM;
  }
  struct tcp_pcb *pcb = tcp_new_ip_type(IP_GET_TYPE(&a));
  if (!pcb) {
    e->id = 0;
    return ERR_MEM;
  }
  int err = listen ? tcp_bind(pcb, &a, port) : tcp_connect(pcb, &a, port, NULL);
  if (!err && listen) {
    struct tcp_pcb *l = tcp_listen(pcb);
    if (l) {
      e->tcp = l;
      e->listener = 1;
      tcp_arg(l, e);
      tcp_accept(l, accepted);
      return e->id;
    }
    err = ERR_MEM;
  }
  if (err) {
    tcp_abort(pcb);
    e->id = 0;
    return err;
  }
  attach(e, pcb);
  return e->id;
}

int zt_listen(const char *s, int port) {
  return open_tcp(s, port, 1);
}

int zt_connect(const char *s, int port) {
  return open_tcp(s, port, 0);
}

int zt_accept(int id) {
  Endpoint *e = lookup(id);
  if (!e || !e->listener) {
    return ERR_ARG;
  }
  Endpoint *oldest = NULL;
  for (int i = 0; i < SLOTS; i++) {
    Endpoint *c = endpoints + i;
    if (c->parent == id && (!oldest || c->id < oldest->id)) {
      oldest = c;
    }
  }
  if (!oldest) {
    return 0;
  }
  oldest->parent = 0;
  return oldest->id;
}

int zt_write(int id, const uint8_t *data, int len) {
  Endpoint *e = lookup(id);
  if (!e || !e->tcp || e->listener || !data || len < 1 || len > ZT_MTU) {
    return ERR_ARG;
  }
  if (e->tcp->state != ESTABLISHED && e->tcp->state != CLOSE_WAIT) {
    return ERR_CONN;
  }
  int err = tcp_write(e->tcp, data, len, TCP_WRITE_FLAG_COPY);
  if (!err) {
    tcp_output(e->tcp);
  }
  return err;
}

int zt_receive(int id, uint8_t *out) {
  Endpoint *e = lookup(id);
  if (!e || e->listener || !out) {
    return ERR_ARG;
  }
  int n = take(&e->inbox, out);
  if (n && e->tcp) {
    tcp_recved(e->tcp, n);
  }
  return !n && e->eof ? ERR_CLSD : n;
}

int zt_close(int id) {
  Endpoint *e = lookup(id);
  if (!e) {
    return ERR_ARG;
  }
  if (e->udp) {
    udp_remove(e->udp);
  }
  if (e->tcp) {
    tcp_arg(e->tcp, NULL);
    if (e->listener) {
      tcp_accept(e->tcp, NULL);
      for (int i = 0; i < SLOTS; i++) {
        if (endpoints[i].parent == id) {
          zt_close(endpoints[i].id);
        }
      }
    } else {
      tcp_recv(e->tcp, NULL);
      tcp_err(e->tcp, NULL);
    }
    if (tcp_close(e->tcp) != ERR_OK) {
      tcp_abort(e->tcp);
    }
  }
  while (e->inbox.count) {
    take(&e->inbox, NULL);
  }
  memset(e, 0, sizeof *e);
  return 0;
}
