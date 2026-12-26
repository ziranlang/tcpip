#include "stack.h"
#include "zx/runtime.h"
#include <limits.h>

static int integer(ZxValue value) {
  double n = value.number;
  return value.type == ZX_NUMBER && n >= 0 && n <= INT_MAX && (int)n == n ? (int)n : -1;
}

static const char *address(ZxValue v, char out[48]) {
  if (v.type != ZX_STRING || v.heap->length >= 48) {
    return NULL;
  }
  for (size_t i = 0; i < v.heap->length; i++) {
    unsigned c = v.heap->text[i];
    if (c <= 32 || c > 126) {
      return NULL;
    }
    out[i] = (char)c;
  }
  out[v.heap->length] = 0;
  return out;
}

static int digit(unsigned c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  if (c >= 'A' && c <= 'F') {
    return c - 'A' + 10;
  }
  return -1;
}

static int decode(ZxValue v, uint8_t *data) {
  if (v.type != ZX_STRING || v.heap->length > 2 * ZT_MTU || v.heap->length % 2) {
    return -1;
  }
  for (size_t i = 0; i < v.heap->length; i += 2) {
    int a = digit(v.heap->text[i]), b = digit(v.heap->text[i + 1]);
    if (a < 0 || b < 0) {
      return -1;
    }
    data[i / 2] = 16 * a + b;
  }
  return v.heap->length / 2;
}

static ZxValue encode(ZxRuntime *r, const uint8_t *data, int n) {
  const char *digits = "0123456789abcdef";
  char text[ZT_MTU * 2 + 1];
  if (n < 0) {
    return zx_utf8(r, "error");
  }
  for (int i = 0; i < n; i++) {
    text[i * 2] = digits[data[i] >> 4];
    text[i * 2 + 1] = digits[data[i] & 15];
  }
  text[n * 2] = 0;
  return zx_utf8(r, text);
}

static ZxValue call_start(ZxRuntime *r, ZxValue self, const ZxValue *args,
                          size_t count) {
  (void)self;
  (void)r;
  (void)args;
  if (count != 2) {
    return zx_number(-16);
  }
  char a0[48];
  char a1[48];
  return zx_number(zt_start(address(args[0], a0), address(args[1], a1)));
}

static ZxValue call_poll(ZxRuntime *r, ZxValue self, const ZxValue *args,
                         size_t count) {
  (void)self;
  (void)r;
  (void)args;
  if (count != 1) {
    return zx_number(-16);
  }
  return zx_number(zt_poll(integer(args[0])));
}

static ZxValue call_bind(ZxRuntime *r, ZxValue self, const ZxValue *args,
                         size_t count) {
  (void)self;
  (void)r;
  (void)args;
  if (count != 2) {
    return zx_number(-16);
  }
  char a0[48];
  return zx_number(zt_bind(address(args[0], a0), integer(args[1])));
}

static ZxValue call_send(ZxRuntime *r, ZxValue self, const ZxValue *args,
                         size_t count) {
  (void)self;
  (void)r;
  (void)args;
  if (count != 4) {
    return zx_number(-16);
  }
  char a1[48];
  uint8_t data[ZT_MTU];
  int n = decode(args[3], data);
  return zx_number(
      zt_send(integer(args[0]), address(args[1], a1), integer(args[2]), data, n));
}

static ZxValue call_listen(ZxRuntime *r, ZxValue self, const ZxValue *args,
                           size_t count) {
  (void)self;
  (void)r;
  (void)args;
  if (count != 2) {
    return zx_number(-16);
  }
  char a0[48];
  return zx_number(zt_listen(address(args[0], a0), integer(args[1])));
}

static ZxValue call_connect(ZxRuntime *r, ZxValue self, const ZxValue *args,
                            size_t count) {
  (void)self;
  (void)r;
  (void)args;
  if (count != 2) {
    return zx_number(-16);
  }
  char a0[48];
  return zx_number(zt_connect(address(args[0], a0), integer(args[1])));
}

static ZxValue call_accept(ZxRuntime *r, ZxValue self, const ZxValue *args,
                           size_t count) {
  (void)self;
  (void)r;
  (void)args;
  if (count != 1) {
    return zx_number(-16);
  }
  return zx_number(zt_accept(integer(args[0])));
}

static ZxValue call_write(ZxRuntime *r, ZxValue self, const ZxValue *args,
                          size_t count) {
  (void)self;
  (void)r;
  (void)args;
  if (count != 2) {
    return zx_number(-16);
  }
  uint8_t data[ZT_MTU];
  int n = decode(args[1], data);
  return zx_number(zt_write(integer(args[0]), data, n));
}

static ZxValue call_receive(ZxRuntime *r, ZxValue self, const ZxValue *args,
                            size_t count) {
  (void)self;
  (void)r;
  (void)args;
  if (count != 1) {
    return zx_utf8(r, "error");
  }
  uint8_t data[ZT_MTU];
  return encode(r, data, zt_receive(integer(args[0]), data));
}

static ZxValue call_close(ZxRuntime *r, ZxValue self, const ZxValue *args,
                          size_t count) {
  (void)self;
  (void)r;
  (void)args;
  if (count != 1) {
    return zx_number(-16);
  }
  return zx_number(zt_close(integer(args[0])));
}

static ZxValue call_input(ZxRuntime *r, ZxValue self, const ZxValue *args,
                          size_t count) {
  (void)self;
  (void)r;
  (void)args;
  if (count != 1) {
    return zx_number(-16);
  }
  uint8_t data[ZT_MTU];
  int n = decode(args[0], data);
  return zx_number(zt_input(data, n));
}

static ZxValue call_output(ZxRuntime *r, ZxValue self, const ZxValue *args,
                           size_t count) {
  (void)self;
  (void)r;
  (void)args;
  if (count != 0) {
    return zx_utf8(r, "error");
  }
  uint8_t data[ZT_MTU];
  return encode(r, data, zt_output(data));
}

void zx_tcpip_register(ZxRuntime *r, void *platform) {
  (void)platform;
  zx_register_native(r, "tcpip.start", call_start);
  zx_register_native(r, "tcpip.poll", call_poll);
  zx_register_native(r, "tcpip.udpBind", call_bind);
  zx_register_native(r, "tcpip.udpSend", call_send);
  zx_register_native(r, "tcpip.tcpListen", call_listen);
  zx_register_native(r, "tcpip.tcpConnect", call_connect);
  zx_register_native(r, "tcpip.tcpAccept", call_accept);
  zx_register_native(r, "tcpip.tcpWrite", call_write);
  zx_register_native(r, "tcpip.receive", call_receive);
  zx_register_native(r, "tcpip.closeEndpoint", call_close);
  zx_register_native(r, "tcpip.inputPacket", call_input);
  zx_register_native(r, "tcpip.outputPacket", call_output);
}
