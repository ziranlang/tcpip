// Generated from the ZX01 image descriptor table.
export declare function outputPacket(): string;

export declare function inputPacket(arg0: string): number;

export declare function closeEndpoint(arg0: number): number;

export declare function receive(arg0: number): string;

export declare function tcpWrite(arg0: number, arg1: string): number;

export declare function tcpAccept(arg0: number): number;

export declare function tcpConnect(arg0: string, arg1: number): number;

export declare function tcpListen(arg0: string, arg1: number): number;

export declare function udpSend(
  arg0: number,
  arg1: string,
  arg2: number,
  arg3: string
): number;

export declare function udpBind(arg0: string, arg1: number): number;

export declare function poll(arg0: number): number;

export declare function start(arg0: string, arg1: string): number;
