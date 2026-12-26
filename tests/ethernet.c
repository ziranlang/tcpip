/* Exercise the bundled lwIP Ethernet protocols at their netif boundary.
 * The production interface carries IP packets and has no Ethernet device. */
#include "lwip/init.h"
#include "lwip/dhcp.h"
#include "lwip/etharp.h"
#include "lwip/inet_chksum.h"
#include "netif/ethernet.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

const struct eth_addr ethbroadcast = {{255, 255, 255, 255, 255, 255}}, ethzero = {{0}};
static const uint8_t mac[] = {2, 0, 0, 0, 0, 1};
static uint8_t payload[1500];
static unsigned length, protocol;
static struct eth_addr destination;

u32_t sys_now(void) {
  return 0;
}

err_t ethernet_output(struct netif *n, struct pbuf *p, const struct eth_addr *src,
                      const struct eth_addr *dst, u16_t type) {
  assert(!memcmp(src, mac, 6) && p->tot_len <= sizeof payload);
  destination = *dst;
  protocol = type;
  length = pbuf_copy_partial(p, payload, p->tot_len, 0);
  return ERR_OK;
}

err_t ethernet_input(struct pbuf *p, struct netif *n) {
  if (p->len && (*(uint8_t *)p->payload >> 4) == 6) {
    return ip6_input(p, n);
  }
  if (p->len == 28) {
    etharp_input(p, n);
    return ERR_OK;
  }
  return ip4_input(p, n);
}

static err_t capture6(struct netif *n, struct pbuf *p, const ip6_addr_t *dst) {
  assert(p->tot_len <= sizeof payload);
  length = pbuf_copy_partial(p, payload, p->tot_len, 0);
  return ERR_OK;
}

static err_t setup(struct netif *n) {
  n->name[0] = 'e';
  n->name[1] = 't';
  n->mtu = 1500;
  n->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP;
  n->hwaddr_len = 6;
  memcpy(n->hwaddr, mac, 6);
  n->output = etharp_output;
  n->output_ip6 = capture6;
  return ERR_OK;
}

static void inject(struct netif *n, const uint8_t *data, unsigned size) {
  struct pbuf *p = pbuf_alloc(PBUF_RAW, size, PBUF_RAM);
  assert(p && !pbuf_take(p, data, size));
  length = 0;
  assert(!n->input(p, n));
}

static void reply(struct netif *n, uint8_t type) {
  // IPv4 broadcast, UDP 67 -> 68, BOOTREPLY. Copy the client's xid.
  uint8_t packet[300] = {0x45, 0,   1,   44,  0, 0,  0, 0,  64, 17, 0, 0, 10, 0, 0, 2,
                         255,  255, 255, 255, 0, 67, 0, 68, 1,  24, 0, 0, 2,  1, 6, 0};
  uint16_t sum = inet_chksum(packet, 20);
  memcpy(packet + 10, &sum, 2);
  memcpy(packet + 32, payload + 32, 4);
  memcpy(packet + 44, "\x0a\0\0\x07", 4);
  memcpy(packet + 56, mac, 6);
  const uint8_t options[] = {99, 130, 83, 99, 53, 1,  type, 54, 4,   10,  0,   0, 2,
                             51, 4,   0,  0,  14, 16, 1,    4,  255, 255, 255, 0, 255};
  memcpy(packet + 264, options, sizeof options);
  inject(n, packet, sizeof packet);
}

static void check_request(int type) {
  assert(protocol == ETHTYPE_IP && length >= 271 && payload[9] == 17);
  assert(!memcmp(payload + 20, "\0\x44\0\x43", 4));
  assert(!memcmp(payload + 56, mac, 6));
  assert(!memcmp(payload + 264, "\x63\x82\x53\x63\x35\x01", 6) && payload[270] == type);
}

static void neighbor(struct netif *n) {
  ip6_addr_t local, peer;
  assert(ip6addr_aton("fd00::1", &local) && ip6addr_aton("fd00::2", &peer));
  netif_ip6_addr_set(n, 1, &local);
  netif_ip6_addr_set_state(n, 1, IP6_ADDR_PREFERRED);
  uint8_t ns[72] = {0x60, 0, 0, 0, 0, 32, 58, 254};
  memcpy(ns + 8, peer.addr, 16);
  memcpy(ns + 24, local.addr, 16);
  ns[40] = 135;
  memcpy(ns + 48, local.addr, 16);
  memcpy(ns + 64, "\x01\x01\x02\0\0\0\0\x02", 8);
  struct pbuf *message = pbuf_alloc_reference(ns + 40, 32, PBUF_REF);
  assert(message);
  uint16_t sum = ip6_chksum_pseudo(message, 58, 32, &peer, &local);
  memcpy(ns + 42, &sum, 2);
  inject(n, ns, sizeof ns);
  assert(!length);
  ns[7] = 255;
  inject(n, ns, sizeof ns);
  assert(length == 72 && payload[6] == 58 && payload[7] == 255 && payload[40] == 136 &&
         payload[44] == 0x60);
  assert(!memcmp(payload + 24, peer.addr, 16) && !memcmp(payload + 48, local.addr, 16));
  assert(payload[64] == 2 && payload[65] == 1 && !memcmp(payload + 66, mac, 6));
  message->payload = payload + 40;
  assert(!ip6_chksum_pseudo(message, 58, 32, &local, &peer));
  pbuf_free(message);
  puts("PASS IPv6 neighbor solicitation hop limit and solicited advertisement");
}

int main(void) {
  struct netif n = {0};
  lwip_init();
  assert(netif_add_noaddr(&n, NULL, setup, ethernet_input));
  netif_set_up(&n);
  netif_set_link_up(&n);
  assert(!dhcp_start(&n));
  check_request(1);
  reply(&n, 2);
  check_request(3);
  reply(&n, 5);
  assert(dhcp_supplied_address(&n) &&
         ip4_addr_get_u32(netif_ip4_addr(&n)) == PP_HTONL(0x0a000007));
  const uint8_t request[28] = {0,  1, 8, 0, 6, 4, 0, 1, 2, 0, 0,  0, 0, 2,
                               10, 0, 0, 2, 0, 0, 0, 0, 0, 0, 10, 0, 0, 7};
  inject(&n, request, sizeof request);
  assert(protocol == ETHTYPE_ARP && length == 28 && payload[7] == 2);
  assert(!memcmp(&destination, request + 8, 6) && !memcmp(payload + 8, mac, 6));
  assert(!memcmp(payload + 14, request + 24, 4) &&
         !memcmp(payload + 18, request + 8, 10));
  neighbor(&n);
  puts("PASS lwIP DHCP discover/offer/request/ack and ARP reply for leased address");
}
