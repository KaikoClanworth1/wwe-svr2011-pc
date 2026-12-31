"""The launcher's own upload and download code (test_discover_transfer.exe: launcher/discover_tab.c) with a big mod
against a private core + storage node, over a line that breaks, a node or proxy that refuses, a full stop half way.

    python test_discover_transfer.py <test_discover_transfer.exe> <work folder> [--mb 344] [--ports 8576]
(ports: core, node, the bad line. Build line: see test_discover_transfer.c's top; clang with
-DDISCOVER_BACKSTAGE=1, no launcher build)
"""
import argparse
import hashlib
import json
import os
import secrets
import shutil
import socket
import subprocess
import sys
import threading
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
SERVER = HERE.parent.parent / "server"
sys.path.insert(0, str(SERVER))
from test_discovery_big import big_mod  # noqa: E402
from test_mod_admin_file import FAILS, check, jpeg, register, request, wait_up  # noqa: E402


class BadLine:
    """client -> here -> the core: every connection cut after `cut` bytes of answer; `most`: no more than that in all."""

    def __init__(self, port, to):
        self.port, self.to = port, to
        self.cut, self.most, self.refuse = 0, 0, None
        self.total, self.ranges, self.conns, self.sent_up = 0, [], 0, 0
        self.s = socket.create_server(("127.0.0.1", port))
        threading.Thread(target=self.serve, daemon=True).start()

    def reset(self, cut=0, most=0, refuse=None):
        self.cut, self.most, self.refuse = cut, most, refuse
        self.total, self.ranges, self.conns, self.sent_up = 0, [], 0, 0

    def serve(self):
        while True:
            c, _ = self.s.accept()
            threading.Thread(target=self.one, args=(c,), daemon=True).start()

    def one(self, c):
        self.conns += 1
        if self.most and self.total >= self.most:
            c.close()
            return
        head = b""
        while b"\r\n\r\n" not in head:
            d = c.recv(65536)
            if not d:
                return
            head += d
        for line in head.split(b"\r\n"):
            if line.lower().startswith(b"range:"):
                self.ranges.append(line.decode())
        if self.refuse and head.split(b" ", 1)[0] in (b"POST", b"PUT"):  # (nginx's own no: its page, then it hangs up)
            c.sendall(self.refuse)
            time.sleep(0.2)
            c.close()
            return
        up = socket.create_connection(("127.0.0.1", self.to))
        up.sendall(head)

        def rest():
            try:
                while True:
                    d = c.recv(1 << 18)
                    if not d:
                        break
                    if self.refuse and d.startswith((b"POST ", b"PUT ")):  # (the next request on the same connection)
                        c.sendall(self.refuse)
                        time.sleep(0.2)
                        c.shutdown(socket.SHUT_RDWR)
                        break
                    self.sent_up += len(d)
                    up.sendall(d)
            except OSError:
                pass
        threading.Thread(target=rest, daemon=True).start()
        got = 0
        try:
            while True:
                d = up.recv(1 << 18)
                if not d:
                    break
                c.sendall(d)
                got += len(d)
                self.total += len(d)
                if (self.cut and got >= self.cut) or (self.most and self.total >= self.most):
                    break
        except OSError:
            pass
        for x in (c, up):
            try:
                x.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass
            x.close()


def sha(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for d in iter(lambda: f.read(1 << 20), b""):
            h.update(d)
    return h.hexdigest()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("exe")
    ap.add_argument("work")
    ap.add_argument("--mb", type=int, default=344)
    ap.add_argument("--ports", type=int, default=8576)
    a = ap.parse_args()
    core, node, bad = a.ports, a.ports + 1, a.ports + 2
    tmp = Path(a.work) / ("transfer_" + secrets.token_hex(3))
    for d in ("core", "node"):
        (tmp / d).mkdir(parents=True)
    (tmp / "key.txt").write_text(secrets.token_hex(32))
    url, line_url = "http://127.0.0.1:%d" % core, "http://127.0.0.1:%d" % bad
    procs = []

    def run(*args):
        t = time.time()
        r = subprocess.run([a.exe] + [str(x) for x in args], capture_output=True, timeout=900, creationflags=0x08000000)
        st, why, mem = r.stdout.decode("utf-8", "replace").strip().split(" | ") if r.stdout else (str(r.returncode), "", "0")
        return int(st), why, int(mem), time.time() - t
    try:
        for role, port, more in (("storage", node, []), ("core", core, ["--test-open-accounts", "--local-admin", "--storage-url",
                                                                         "http://127.0.0.1:%d" % node])):
            d = "node" if role == "storage" else "core"
            procs.append(subprocess.Popen([sys.executable, str(SERVER / "server.py"), "--role", role, "--host", "127.0.0.1", "--port",
                                           str(port), "--data", str(tmp / d), "--storage-key", str(tmp / "key.txt"), "--log",
                                           str(tmp / (d + ".log"))] + more, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
        check(wait_up("http://127.0.0.1:%d" % node, procs[0], "/__health") and wait_up(url, procs[1]), "private core + node up")
        line = BadLine(bad, core)
        one, two, pic, part = tmp / "one.svrmod", tmp / "two.svrmod", tmp / "pic.jpg", tmp / "discovery_1.part"
        tag = Path(str(part) + ".tag")
        sha1, n1 = big_mod(one, a.mb, "1.0")
        sha2, n2 = big_mod(two, a.mb, "1.1")
        pic.write_bytes(jpeg())
        me = "dt" + secrets.token_hex(3)
        tok = register(url, me)["token"]

        def setting(**kw):
            request(url + "/api/admin/settings", "POST", json.dumps(kw).encode(), {"Content-Type": "application/json"})
        st, why, mem, t = run("zip", one)
        check(st == 1 and int(why) > (a.mb - 8) << 20, "the space a mod needs unpacked: %s bytes" % why)
        line.reset()
        st, why, mem, t = run("up", line_url, tok, one, pic)
        check(st == 413 and "250 MB at most" in why and line.sent_up < 100000, "over the server's limit: its words, nothing sent: %s" % why)
        request(url + "/api/admin/vip", "POST", json.dumps({"name": me, "action": "give"}).encode(), {"Content-Type": "application/json"})
        page = b"<html><head><title>413 Request Entity Too Large</title></head></html>"
        line.reset(refuse=b"HTTP/1.1 413 Request Entity Too Large\r\nContent-Type: text/html\r\nContent-Length: %d\r\n"
                          b"Connection: close\r\n\r\n" % len(page) + page)
        st, why, mem, t = run("up", line_url, tok, one, pic)
        print("     (a proxy's refusal in the middle: %d, %s, %.1f s)" % (st, why, t))
        check(st in (0, 413) and t < 30 and not why.startswith("id"), "a proxy that refuses and hangs up: the launcher ends too")
        st, why, mem, t = run("up", url, tok, one, pic)
        check(st == 200 and why.startswith("id "), "%d MB sent in %.1f s: %s" % (a.mb, t, why))
        mid = int(why.split()[1]) if st == 200 else 1
        check(mem < 100, "the launcher's memory: %d MB at most" % mem)

        cut = 20 << 20
        line.reset(cut=cut)
        st, why, mem, t = run("down", line_url, mid, part)
        check(st == 1 and sha(part) == sha1, "a line that breaks every 20 MB: %d connections, %.0f s, byte for byte (%s)" % (line.conns, t, why))
        check(len(line.ranges) >= a.mb // 20 - 1 and mem < 60, "...each from where it broke, %d MB of memory" % mem)
        part.unlink()
        tag.unlink()

        line.reset(most=150 << 20)
        st, why, mem, t = run("down", line_url, mid, part)
        have = part.stat().st_size
        check(st == 0 and have > 100 << 20 and tag.exists(), "a line that stays away after 150 MB: given up after %.0f s (%s), %d MB kept" % (t, why, have >> 20))
        line.reset()
        st, why, mem, t = run("down", line_url, mid, part)
        check(st == 1 and sha(part) == sha1 and line.ranges == ["Range: bytes=%d-" % have] and line.total < n1 - have + 5000,
              "started again later: only the rest came (%d MB), the file is whole" % (line.total >> 20))

        with open(part, "r+b") as f:  # (a kept part of 1.0, then the author's 1.1)
            f.truncate(100 << 20)
        st, why, mem, t = run("up", url, tok, two, pic, mid, "1.1")
        check(st == 200, "a new version sent: %s" % why)
        line.reset()
        st, why, mem, t = run("down", line_url, mid, part)
        check(st == 1 and sha(part) == sha2, "the mod changed since: all of the new one, not a mix")
        line.reset()
        st, why, mem, t = run("down", line_url, mid, part)
        check(st == 1 and sha(part) == sha2, "a part that is whole already (416): the file again (%.1f s)" % t)
        part.unlink()
        tag.unlink()
        line.reset()
        st, why, mem, t = run("down", line_url, mid, part, 50)
        check(st == 0 and why == "cancelled" and not part.exists() and not tag.exists(), "cancelled at 50 MB: nothing kept")
        setting(discovery_quota_mb=500, discovery_quota_vip_mb=500)
        st, why, mem, t = run("up", url, tok, one, pic)
        check(st == 400 and "500 MB in all" in why, "over the account's total: %s" % why)
        setting(discovery_quota_mb=2048)
        st, why, mem, t = run("up", url, tok, two, pic, mid, "1.1")
        check(st == 400 and "new version" in why, "the server's words after an upload too: %s" % why)
    finally:
        for p in procs:
            p.kill()
            p.wait(10)
        if not FAILS:
            shutil.rmtree(tmp, ignore_errors=True)
    print("--- %s (%s)" % ("all ok" if not FAILS else "%d FAILED" % len(FAILS), tmp))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
