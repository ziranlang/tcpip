#pragma once
#include <stdint.h>
#define ZT_MTU 1500
int zt_start(const char *ipv4, const char *ipv6);
int zt_poll(int elapsed);
int zt_bind(const char *addr, int port);
int zt_send(int id, const char *addr, int port, const uint8_t *data, int length);
int zt_listen(const char *addr, int port);
int zt_connect(const char *addr, int port);
int zt_accept(int id);
int zt_write(int id, const uint8_t *data, int length);
int zt_receive(int id, uint8_t *out);
int zt_close(int id);
int zt_input(const uint8_t *packet, int length);
int zt_output(uint8_t *out);
