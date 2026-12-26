CORE = $(addprefix src/core/,def.c inet_chksum.c init.c ip.c mem.c memp.c netif.c pbuf.c sys.c tcp.c tcp_in.c tcp_out.c timeouts.c udp.c ipv4/icmp.c ipv4/ip4.c ipv4/ip4_addr.c ipv4/ip4_frag.c ipv6/icmp6.c ipv6/inet6.c ipv6/ip6.c ipv6/ip6_addr.c ipv6/ip6_frag.c ipv6/nd6.c)
.PHONY: test
test: ethernet
	@mkdir -p build
	$(CC) -std=c99 -Wall -Wextra -Werror -Wno-unused-parameter -Wno-unused-variable -I. $(CFLAGS) stack.c $(CORE) tests/loop.c -o build/loop
	./build/loop

.PHONY: peer interop
peer:
	@mkdir -p build
	$(CC) -std=c99 -Wall -Wextra -Werror -Wno-unused-parameter -Wno-unused-variable -I. $(CFLAGS) stack.c $(CORE) tests/peer.c -o build/peer$(SUFFIX)
interop: peer
	python3 tests/interop.py

.PHONY: ethernet
ethernet:
	@mkdir -p build
	$(CC) -std=c99 -Wall -Wextra -Werror -Wno-unused-parameter -Wno-unused-variable -I. $(CFLAGS) -DZT_TEST_ETHERNET $(CORE) src/core/ipv4/etharp.c src/core/ipv4/dhcp.c tests/ethernet.c -o build/ethernet
	./build/ethernet
