#!/usr/bin/env python3
"""The private https server for connecttest. server.py <kit folder>: on 127.0.0.1 only, three ports.

The kit folder gets a test authority and certificates made for this run (needs openssl, Git for Windows has it), and
card/SvR2011_connecttest with servers.txt and nx_test_ca.pem for the emulator's card. Ends by itself after 15 minutes.
"""
import os
import shutil
import socket
import ssl
import subprocess
import sys
import threading
import time


def openssl(kit, *args):
    subprocess.run(['openssl', *args], cwd=kit, check=True, capture_output=True)


def authority(kit, name):
    openssl(kit, 'req', '-x509', '-newkey', 'ec', '-pkeyopt', 'ec_paramgen_curve:prime256v1', '-nodes', '-days', '2', '-subj',
            '/CN=' + name, '-keyout', name + '.key', '-out', name + '.crt')
    return name


def context(kit, name, ca, names):
    openssl(kit, 'req', '-newkey', 'ec', '-pkeyopt', 'ec_paramgen_curve:prime256v1', '-nodes', '-subj', '/CN=' + name,
            '-keyout', name + '.key', '-out', name + '.csr')
    with open(os.path.join(kit, name + '.ext'), 'w') as f:
        f.write('subjectAltName=%s\nbasicConstraints=CA:FALSE\n' % names)
    openssl(kit, 'x509', '-req', '-in', name + '.csr', '-CA', ca + '.crt', '-CAkey', ca + '.key', '-CAcreateserial', '-days', '2',
            '-extfile', name + '.ext', '-out', name + '.crt')
    c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    c.load_cert_chain(os.path.join(kit, name + '.crt'), os.path.join(kit, name + '.key'))
    return c


class Echo:  # what /up gets, /down gives
    def __init__(self):
        self.data, self.over, self.ready = b'', False, threading.Condition()


echo = Echo()


def head_of(s):
    data = b''
    while b'\r\n\r\n' not in data:
        got = s.recv(4096)
        if not got:
            return None, b''
        data += got
    head, rest = data.split(b'\r\n\r\n', 1)
    return head.decode('latin-1').split(' ')[1], rest


def serve(raw, ctx):
    global echo
    try:
        with ctx.wrap_socket(raw, server_side=True) as s:
            path, rest = head_of(s)
            if path == '/hello':
                s.sendall(b'HTTP/1.0 200 OK\r\n\r\nhello from the test')
                s.unwrap()
            elif path == '/big':
                body = bytes(i * 7 & 255 for i in range(256)) * ((6 << 20) // 256)
                s.sendall(b'HTTP/1.0 200 OK\r\nContent-Length: %d\r\n\r\n' % len(body) + body)
                s.unwrap()
            elif path == '/cut':
                s.sendall(b'HTTP/1.0 200 OK\r\nContent-Length: 1000\r\n\r\n' + b'x' * 300)
                s.shutdown(socket.SHUT_WR)  # (no goodbye)
            elif path == '/down':
                mine = echo = Echo()
                s.sendall(b'HTTP/1.0 200 OK\r\n\r\n')
                while True:
                    with mine.ready:
                        mine.ready.wait_for(lambda: mine.data or mine.over, 20)
                        data, mine.data = mine.data, b''
                        if not data:
                            break
                    s.sendall(data)
                s.unwrap()
            elif path == '/up':
                mine, buf = echo, rest
                while True:
                    while b'\r\n' not in buf:
                        buf += s.recv(4096)
                    size, buf = buf.split(b'\r\n', 1)
                    n = int(size, 16)
                    while len(buf) < n + 2:
                        buf += s.recv(4096)
                    with mine.ready:
                        mine.data += buf[:n]
                        mine.over = n == 0
                        mine.ready.notify()
                    buf = buf[n + 2:]
                    if n == 0:
                        break
    except (ssl.SSLError, OSError) as e:
        print('  connection:', e, flush=True)


def listen(ctx):
    l = socket.create_server(('127.0.0.1', 0))

    def loop():
        while True:
            s, _ = l.accept()
            threading.Thread(target=serve, args=(s, ctx), daemon=True).start()
    threading.Thread(target=loop, daemon=True).start()
    return l.getsockname()[1]


def main():
    kit = sys.argv[1]
    card = os.path.join(kit, 'card', 'SvR2011_connecttest')
    os.makedirs(card, exist_ok=True)
    ours, other = authority(kit, 'test-authority'), authority(kit, 'somebody-else')
    here = 'DNS:localhost,IP:127.0.0.1'
    ports = [listen(context(kit, 'good', ours, here)), listen(context(kit, 'othername', ours, 'DNS:example.invalid')),
             listen(context(kit, 'unknown', other, here))]
    shutil.copyfile(os.path.join(kit, ours + '.crt'), os.path.join(card, 'nx_test_ca.pem'))
    with open(os.path.join(card, 'servers.txt'), 'w', newline='\n') as f:
        f.write(''.join('https://localhost:%d\n' % p for p in ports))
    print('ready', ports, flush=True)
    time.sleep(900)


main()
