# TCP/IP for Ziran

This package uses the [lwIP 2.2.1 release](https://github.com/lwip-tcpip/lwip/tree/STABLE-2_2_1_RELEASE)
under BSD-3-Clause (see COPYING and individual notices). The unchanged upstream
`src/core`, `src/include/lwip` and `src/include/netif/ethernet.h` are stored as
`src/core`, `lwip` and `netif/ethernet.h`. Ziran's HTTP and WebSocket providers
operate above IP. Neither implements a transport stack. lwIP supplies both IP
versions, checksums, TCP state and retransmission in C with fixed memory pools.
