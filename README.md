# TCP/IP for Ziran

This package uses the [lwIP 2.2.1 release](https://github.com/lwip-tcpip/lwip/tree/STABLE-2_2_1_RELEASE)
under BSD-3-Clause (see COPYING and individual notices). The unchanged upstream
`src/core`, `src/include/lwip` and required `src/include/netif` headers are stored as
`src/core`, `lwip` and `netif`. Ziran's HTTP and WebSocket providers
operate above IP. Neither implements a transport stack. lwIP supplies both IP
versions, checksums, TCP state and retransmission in C with fixed memory pools.

## Using the stack

Import `ziran/tcpip/tcpip` in ZX or include `stack.h` for the C99 byte API.
`native.json` links the same C implementation on each host. A single serialized
NO_SYS instance owns one raw IP interface (MTU 1500, IPv4 /24). Call `start`
with local unicast IPv4 and IPv6 literals once. Repeating the same pair succeeds.
No worker, OS socket, device or clock is opened. The host must feed elapsed time
(0–60000 ms per `poll`) and, for external traffic, drain `outputPacket()` into
a layer-3 device and pass incoming packets to `inputPacket`. Input success
means submitted to lwIP. Invalid checksums can still result in silent discard.
Local destinations use lwIP loopback during `poll(0)`.

* `udpBind(address, port)` returns a positive endpoint. `udpSend(id, address,
  port, hex)` sends one nonempty datagram (up to 1500 bytes). lwIP fragments payloads above 1472 bytes for IPv4 or 1452 for IPv6 on this interface. Drain room for both fragments before sending.
* `tcpListen(address, port)` and `tcpConnect(address, port)` return positive
  handles. Poll until `tcpAccept(listener)` returns a peer (zero while idle).
  `tcpWrite(id, hex)` queues 1–1500 bytes once connected. TCP reads are stream
  chunks and do not preserve write boundaries.
* `receive(id)` and `outputPacket()` return lowercase hex, empty while idle.
  `receive` returns `error` for EOF and invalid endpoints. C callers provide a
  ZT_MTU-byte output buffer. Close every handle with `closeEndpoint(id)`.
* Status calls return zero or a negative lwIP error (`lwip/err.h`). Use ports
  1–65535. There are 32 endpoint slots and eight packets per queue. Drain
  regularly. Full UDP queues drop arrivals. TCP uses receive-window pressure.

Run `make test` for both IP families, checksum rejection and retransmission.
The SDK has worked examples in `examples/core/tcpip` and assertions in
`examples/module-libraries/entries/tcpip_tcpip` for all six frontends.

## Kernel interoperability

On Linux with user namespaces and `/dev/net/tun`, run `make interop`. The
harness creates a private network namespace. Linux sockets send binary UDP
datagrams and TCP streams through a TUN interface to the lwIP test peer.
Both address families must return the exact payload and complete TCP shutdown.
No interface or route changes are made in the host namespace.

The same peer builds with an Android NDK compiler using
`make peer CC="$CC" SUFFIX=-android`. For a physical test, place that executable on the attached
Moto, then run `python3 tests/interop.py --android HOST_LAN_IP DEVICE_PATH`.
The phone initiates a short-lived UDP tunnel to the harness over Wi-Fi. Only
test packets cross it. Remove the test executable after the run.

`make test` also runs `make ethernet`. This separate C fixture enables the
bundled lwIP ARP and DHCP modules on a six-byte Ethernet interface, supplies
a lease with conflict detection disabled, and checks ARP and IPv6 neighbor
replies at the netif boundary. The ZX provider remains a raw IP interface.
`make interop` reverses two TCP segments and drops one echo segment per
family, checks recovery, and tests refusal on a closed port and fragmented UDP.
