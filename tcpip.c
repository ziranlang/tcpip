#include <ziran_value.h>

static void zx_module_init(void) {
  zxv_export("start", zxv_native("tcpip.start"));
  zxv_export("poll", zxv_native("tcpip.poll"));
  zxv_export("udpBind", zxv_native("tcpip.udpBind"));
  zxv_export("udpSend", zxv_native("tcpip.udpSend"));
  zxv_export("tcpListen", zxv_native("tcpip.tcpListen"));
  zxv_export("tcpConnect", zxv_native("tcpip.tcpConnect"));
  zxv_export("tcpAccept", zxv_native("tcpip.tcpAccept"));
  zxv_export("tcpWrite", zxv_native("tcpip.tcpWrite"));
  zxv_export("receive", zxv_native("tcpip.receive"));
  zxv_export("closeEndpoint", zxv_native("tcpip.closeEndpoint"));
  zxv_export("inputPacket", zxv_native("tcpip.inputPacket"));
  zxv_export("outputPacket", zxv_native("tcpip.outputPacket"));
  zxv_type_source(
      "export declare function start(ipv4: string, ipv6: string): number;\n"
      "export declare function poll(elapsedMs: number): number;\n"
      "export declare function udpBind(address: string, port: number): number;\n"
      "export declare function udpSend(id: number, address: string, port: number, hex: "
      "string): number;\n"
      "export declare function tcpListen(address: string, port: number): number;\n"
      "export declare function tcpConnect(address: string, port: number): number;\n"
      "export declare function tcpAccept(id: number): number;\n"
      "export declare function tcpWrite(id: number, hex: string): number;\n"
      "export declare function receive(id: number): string;\n"
      "export declare function closeEndpoint(id: number): number;\n"
      "export declare function inputPacket(hex: string): number;\n"
      "export declare function outputPacket(): string;\n");
}
