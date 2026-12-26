"""Run Linux kernel sockets against the lwIP peer through an isolated TUN."""
import fcntl
import select
import socket
import struct
import subprocess
import sys
import threading


def exercise():
    payload = bytes(range(256)) * 4 + b'\x00\xff'
    for family, local, remote in [(socket.AF_INET, '10.27.0.1', '10.27.0.2'),
                                  (socket.AF_INET6, 'fd27::1', 'fd27::2')]:
        with socket.socket(family, socket.SOCK_DGRAM) as udp:
            udp.settimeout(4)
            udp.bind((local, 9081))
            udp.connect((remote, 9080))
            udp.send(payload)
            assert udp.recv(1500) == payload
        with socket.socket(family, socket.SOCK_STREAM) as tcp:
            tcp.settimeout(4)
            tcp.connect((remote, 9080))
            for _ in range(12):
                tcp.sendall(payload)
                assert tcp.recv(len(payload), socket.MSG_WAITALL) == payload
            tcp.shutdown(socket.SHUT_WR)
            assert tcp.recv(1) == b''
        print(f'PASS Linux {family.name} UDP and TCP echo, stream and FIN')


def isolated(fd):
    with socket.socket(fileno=fd) as carrier, open('/dev/net/tun', 'r+b', buffering=0) as tun:
        # TUNSETIFF with IFF_TUN | IFF_NO_PI, in a new network namespace.
        fcntl.ioctl(tun, 0x400454ca, struct.pack('16sH22x', b'zt0', 0x1001))
        for args in ['addr add 10.27.0.1/24 dev zt0', '-6 addr add fd27::1/64 dev zt0 nodad',
                     'link set zt0 up']:
            subprocess.run(['ip', *args.split()], check=True)
        stop = threading.Event()
        def pump():
            while not stop.is_set():
                for source in select.select([tun, carrier], [], [], .05)[0]:
                    if source == tun:
                        packet = tun.read(1500)
                        # Ignore kernel multicast announcements.
                        if packet[0] >> 4 == 6 and packet[24] == 255:
                            continue
                        carrier.send(packet)
                    else:
                        tun.write(carrier.recv(1500))
        worker = threading.Thread(target=pump)
        worker.start()
        try:
            exercise()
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
