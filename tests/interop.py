"""Run Linux kernel sockets against the lwIP peer through an isolated TUN."""
import fcntl
import select
import socket
import struct
import subprocess
import sys
import threading


def read_exact(stream, size):
    data = bytearray()
    while len(data) < size:
        chunk = stream.recv(size - len(data))
        assert chunk, 'premature EOF'
        data.extend(chunk)
    return data


def exercise():
    payload = bytes(range(256)) * 4 + b'\x00\xff'
    for family, local, remote in [(socket.AF_INET, '10.27.0.1', '10.27.0.2'),
                                  (socket.AF_INET6, 'fd27::1', 'fd27::2')]:
        with socket.socket(family, socket.SOCK_DGRAM) as udp:
            udp.settimeout(4)
            udp.bind((local, 9081))
            udp.connect((remote, 9080))
            # Permit source fragmentation even when path MTU discovery is on.
            level, option = (socket.IPPROTO_IP, 10) if family == socket.AF_INET else (socket.IPPROTO_IPV6, 23)
            udp.setsockopt(level, option, 0)
            for message in (payload, bytes(range(250)) * 6):
                udp.send(message)
                assert udp.recv(1501) == message
        with socket.socket(family, socket.SOCK_STREAM) as refused:
            refused.settimeout(4)
            try:
                refused.connect((remote, 9082))
            except ConnectionRefusedError:
                pass
            else:
                raise AssertionError('expected TCP reset')
        with socket.socket(family, socket.SOCK_STREAM) as tcp:
            tcp.settimeout(4)
            tcp.connect((remote, 9080))
            burst = bytes(range(251)) * 12
            tcp.sendall(burst)
            assert read_exact(tcp, len(burst)) == burst
            for _ in range(12):
                tcp.sendall(payload)
                assert read_exact(tcp, len(payload)) == payload
            tcp.shutdown(socket.SHUT_WR)
            assert tcp.recv(1) == b''
        print(f'PASS Linux {family.name} fragmented UDP, reset, TCP echo and FIN')


def isolated(fd):
    with socket.socket(fileno=fd) as carrier, open('/dev/net/tun', 'r+b', buffering=0) as tun:
        # TUNSETIFF with IFF_TUN | IFF_NO_PI, in a new network namespace.
        fcntl.ioctl(tun, 0x400454ca, struct.pack('16sH22x', b'zt0', 0x1001))
        for args in ['addr add 10.27.0.1/24 dev zt0', '-6 addr add fd27::1/64 dev zt0 nodad',
                     'link set zt0 up']:
            subprocess.run(['ip', *args.split()], check=True)
        stop = threading.Event()
        held, reordered, lost = {}, set(), {}
        recovered = set()

        def segment(packet):
            version = packet[0] >> 4
            if packet[9 if version == 4 else 6] != 6:
                return None
            tcp = packet[20 if version == 4 else 40:]
            if len(tcp) > (tcp[12] >> 4) * 4:
                return version, tcp[4:8]

        def pump():
            while not stop.is_set():
                for source in select.select([tun, carrier], [], [], .05)[0]:
                    if source == tun:
                        packet = tun.read(1500)
                        # Ignore kernel multicast announcements.
                        if packet[0] >> 4 == 6 and packet[24] == 255:
                            continue
                        key = segment(packet)
                        if key and key[0] not in reordered:
                            version = key[0]
                            if version not in held:
                                held[version] = packet
                                continue
                            assert segment(held[version]) != key
                            carrier.send(packet)
                            packet = held.pop(version)
                            reordered.add(version)
                        carrier.send(packet)
                    else:
                        packet = carrier.recv(1500)
                        key = segment(packet)
                        if key and key[0] not in lost:
                            lost[key[0]] = key
                            continue
                        if key and lost[key[0]] == key:
                            recovered.add(key[0])
                        tun.write(packet)
        worker = threading.Thread(target=pump)
        worker.start()
        try:
            exercise()
            assert reordered == recovered == {4, 6}
            print('PASS both families reordered inbound data and retransmitted lost echo')
        finally:
            stop.set()
            worker.join()
            carrier.send(b'\0')


def run(carrier, command, inherited=()):
    peer = subprocess.Popen(command, pass_fds=inherited)
    try:
        carrier.settimeout(8)
        data, addr = carrier.recvfrom(1500)
        assert data == b'ready'
        if addr:
            carrier.connect(addr)
            print('Physical carrier', carrier.getsockname()[0], addr[0], flush=True)
        carrier.setblocking(True)
        fd = carrier.fileno()
        subprocess.run(['unshare', '-Urn', sys.executable, __file__, '--isolated', str(fd)],
                       pass_fds=(fd,), check=True, timeout=22)
        assert peer.wait(timeout=4) == 0
    finally:
        if peer.poll() is None:
            peer.terminate()
            peer.wait()


if __name__ == '__main__':
    if sys.argv[1:2] == ['--isolated']:
        isolated(int(sys.argv[2]))
    elif sys.argv[1:2] == ['--android']:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as carrier:
            carrier.bind((sys.argv[2], 0))
            run(carrier, ['adb', '-s', 'ZE2223BQZT', 'shell', sys.argv[3], sys.argv[2],
                          str(carrier.getsockname()[1])])
    else:
        host, child = socket.socketpair(type=socket.SOCK_DGRAM)
        with host, child:
            run(host, ['build/peer', str(child.fileno())], (child.fileno(),))
