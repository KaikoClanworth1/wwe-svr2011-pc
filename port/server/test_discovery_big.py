"""Checks a big Discovery mod (344 MB) against a private core + storage node on test ports, throwaway data folders:
the default limit's refusal before anything is sent (upload_check), the limit raised on the dashboard, the upload with
the core's memory and its other answers measured meanwhile (a slow line to the node), the download, its resume
(Range / If-Range), an update, the account's total, an upload cut off, a delete - and that nothing is left behind.

    python test_discovery_big.py [--ports 8566] [--mb 344] [--line 40] [--node-server <an older server.py>]
                                 [--data <folder>]
(ports: the core, the node, the slow line between them; --line: its MB a second)
"""
import argparse
import hashlib
import http.client
import json
import os
import secrets
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time
import zipfile
from pathlib import Path

from test_mod_admin_file import FAILS, check, jpeg, register, request, wait_up

HERE = Path(__file__).resolve().parent


def memory(pid):
    """A process's memory in use now (its working set), 0 when unknown."""
    if os.name != "nt":
        with open("/proc/%d/statm" % pid) as f:
            return int(f.read().split()[1]) * 4096
    import ctypes
    from ctypes import wintypes

    class Counters(ctypes.Structure):
        _fields_ = [("cb", wintypes.DWORD), ("PageFaultCount", wintypes.DWORD)] + [(n, ctypes.c_size_t) for n in (
            "PeakWorkingSetSize", "WorkingSetSize", "a", "b", "c", "d", "PagefileUsage", "PeakPagefileUsage")]
    k = ctypes.WinDLL("kernel32", use_last_error=True)
    k.OpenProcess.restype = wintypes.HANDLE
    k.K32GetProcessMemoryInfo.argtypes = [wintypes.HANDLE, ctypes.c_void_p, wintypes.DWORD]
    k.CloseHandle.argtypes = [wintypes.HANDLE]
    h = k.OpenProcess(0x1000, False, pid)
    if not h:
        return 0
    c = Counters()
    c.cb = ctypes.sizeof(c)
    ok = k.K32GetProcessMemoryInfo(h, ctypes.byref(c), c.cb)
    k.CloseHandle(h)
    return c.WorkingSetSize if ok else 0


KINDS = "kinds=weapon,title,backstage"  # (what a 2.3.0 client asks with)


def big_mod(path, mb, version):
    """A room mod's shape: type=backstage, stored entries, no two files the same."""
    with zipfile.ZipFile(path, "w", zipfile.ZIP_STORED) as z:
        z.writestr("manifest.txt", "type=backstage\nid=backstage_classics\nname=Big test\nversion=%s\nneeds=2.3.0\n" % version)
        for k in range(8):
            with z.open("rows/r%d/arena.pac" % k, "w", force_zip64=False) as f:
                for _ in range(mb // 8):
                    f.write(os.urandom(1 << 20))
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for piece in iter(lambda: f.read(1 << 20), b""):
            h.update(piece)
    return h.hexdigest(), os.path.getsize(path)


def send(port, method, path, token, fields, mod, images=(), stop_at=None):
    """A multipart request sent from the file as it is read -> (status, answer). stop_at: cut off after so many bytes."""
    b = "----big" + secrets.token_hex(8)
    head = "".join('--%s\r\nContent-Disposition: form-data; name="%s"\r\n\r\n%s\r\n' % (b, k, v) for k, v in fields.items()).encode()
    for n, img in enumerate(images):
        head += ('--%s\r\nContent-Disposition: form-data; name="img%d"; filename="%d.jpg"\r\nContent-Type: image/jpeg\r\n\r\n' % (
            b, n, n)).encode() + img + b"\r\n"
    head += ('--%s\r\nContent-Disposition: form-data; name="svrmod"; filename="big.svrmod"\r\n'
             'Content-Type: application/octet-stream\r\n\r\n' % b).encode()
    tail = ("\r\n--%s--\r\n" % b).encode()
    c = http.client.HTTPConnection("127.0.0.1", port, timeout=600)
    c.putrequest(method, path)
    c.putheader("Authorization", "Bearer " + token)
    c.putheader("Content-Type", "multipart/form-data; boundary=" + b)
    c.putheader("Content-Length", str(len(head) + os.path.getsize(mod) + len(tail)))
    c.endheaders()
    c.send(head)
    sent = 0
    with open(mod, "rb") as f:
        for piece in iter(lambda: f.read(1 << 18), b""):
            c.send(piece)
            sent += len(piece)
            if stop_at and sent >= stop_at:
                c.close()
                return 0, {}
    c.send(tail)
    r = c.getresponse()
    out = r.read()
    c.close()
    try:
        return r.status, json.loads(out)
    except ValueError:
        return r.status, {"raw": out[:200]}


def fetch(port, path, headers=None, most=None):
    """-> (status, headers, sha256, bytes read), read in pieces."""
    c = http.client.HTTPConnection("127.0.0.1", port, timeout=120)
    c.request("GET", path, headers=headers or {})
    r = c.getresponse()
    h, n = hashlib.sha256(), 0
    while most is None or n < most:
        piece = r.read(1 << 18 if most is None else min(1 << 18, most - n))
        if not piece:
            break
        h.update(piece)
        n += len(piece)
    out = r.status, dict(r.getheaders()), h, n
    c.close()
    return out


def slow_line(port, to, mb_s):
    """Core -> node through here at mb_s MB a second (the VPS's line to the PC); the answers at full speed."""
    s = socket.create_server(("127.0.0.1", port))

    def pump(a, b, slow):
        try:
            while True:
                d = a.recv(1 << 16)
                if not d:
                    break
                b.sendall(d)
                if slow:
                    time.sleep(len(d) / (mb_s * 1048576.0))
        except OSError:
            pass
        for x in (a, b):
            try:
                x.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass

    def serve():
        while True:
            a, _ = s.accept()
            try:
                b = socket.create_connection(("127.0.0.1", to))
            except OSError:  # (the node is away)
                a.close()
                continue
            threading.Thread(target=pump, args=(a, b, True), daemon=True).start()
            threading.Thread(target=pump, args=(b, a, False), daemon=True).start()
    threading.Thread(target=serve, daemon=True).start()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ports", type=int, default=8566)
    ap.add_argument("--mb", type=int, default=344)
    ap.add_argument("--line", type=float, default=40)
    ap.add_argument("--node-server", default=str(HERE / "server.py"))
    ap.add_argument("--data")
    a = ap.parse_args()
    core_port, node_port, line_port = a.ports, a.ports + 1, a.ports + 2
    tmp = Path(tempfile.mkdtemp(prefix="svr_big_mod_", dir=a.data))
    key = secrets.token_hex(32)
    (tmp / "key.txt").write_text(key)
    for d in ("core", "node"):
        (tmp / d).mkdir()
    procs, peak, stop = {}, {"core": 0, "node": 0}, threading.Event()
    try:
        slow_line(line_port, node_port, a.line)
        procs["node"] = subprocess.Popen(
            [sys.executable, a.node_server, "--role", "storage", "--host", "127.0.0.1", "--port", str(node_port),
             "--data", str(tmp / "node"), "--storage-key", str(tmp / "key.txt"), "--log", str(tmp / "node.log")],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        procs["core"] = subprocess.Popen(
            [sys.executable, str(HERE / "server.py"), "--role", "core", "--test-open-accounts", "--host", "127.0.0.1",
             "--port", str(core_port), "--data", str(tmp / "core"), "--storage-url", "http://127.0.0.1:%d" % line_port,
             "--storage-key", str(tmp / "key.txt"), "--local-admin", "--log", str(tmp / "core.log")],
            stdout=subprocess.DEVNULL, stderr=open(tmp / "core.err", "wb"))
        url = "http://127.0.0.1:%d" % core_port
        check(wait_up("http://127.0.0.1:%d" % node_port, procs["node"], "/__health") and wait_up(url, procs["core"]),
              "private core %d + node %d up (the node: %s)" % (core_port, node_port, a.node_server))

        def watch():
            while not stop.wait(0.05):
                for k, p in list(procs.items()):
                    peak[k] = max(peak[k], memory(p.pid))
        threading.Thread(target=watch, daemon=True).start()
        one, two = tmp / "one.svrmod", tmp / "two.svrmod"
        sha1, n1 = big_mod(one, a.mb, "1.0")
        sha2, n2 = big_mod(two, a.mb, "1.1")
        me, other = register(url, "bg" + secrets.token_hex(3)), register(url, "bh" + secrets.token_hex(3))
        tok, auth = me["token"], {"Authorization": "Bearer " + me["token"]}

        def ask(size, mid=None, token=None):
            st, out = request(url + "/api/mods/upload_check?size=%d%s" % (size, "&id=%d" % mid if mid else ""),
                              headers={"Authorization": "Bearer " + (token or tok)})
            return st, json.loads(out)

        def left():
            t = tmp / "core" / "tmp" / "mods"
            return sorted(p.name for p in t.iterdir()) if t.exists() else []

        def blobs():
            return sorted(p.name for p in (tmp / "node").rglob("*.bin") if p.stat().st_size > 10 << 20)
        info = {"name": "Big test", "version": "1.0", "types": "backstage", "tags": "test"}
        imgs = [jpeg()] * 4

        st, out = ask(n1)
        check(st == 413 and "250 MB at most" in out["error"], "the default limit: refused before sending: %s" % out.get("error"))
        check(request(url + "/api/mods/upload_check?size=5")[0] == 401, "...and only for a signed-in player")
        try:
            st, out = send(core_port, "POST", "/api/mods", tok, info, one, imgs)
        except OSError as e:  # (it hangs up while the file is still coming)
            st, out = 0, type(e).__name__
        check(st in (0, 413) and not blobs(), "sent all the same: refused (%s %s)" % (st, out))
        st, out = request(url + "/api/admin/vip", "POST", json.dumps({"name": me["name"], "action": "give"}).encode(),
                          {"Content-Type": "application/json"})
        check(st == 200 and ask(n1) == (200, {"ok": True, "max_mod_mb": 1024}), "VIP given on the dashboard: taken now")
        check(ask(n1, None, other["token"])[0] == 413 and ask(249 << 20, None, other["token"]) == (200, {"ok": True, "max_mod_mb": 250}),
              "everybody else: 250 MB as before")

        # the upload, and what the others' requests take meanwhile
        slowest, count = 0.0, 0
        done = threading.Event()

        def others():
            nonlocal slowest, count
            while not done.wait(0.05):
                t = time.time()
                request(url + "/api/mods?page=0")
                request(url + "/api/mods?mine=1", headers={"Authorization": "Bearer " + other["token"]})
                slowest, count = max(slowest, time.time() - t), count + 1
        time.sleep(0.5)
        base = dict(peak)
        check(base["core"] > 10 << 20 and base["node"] > 10 << 20, "(the memory can be read: %.0f and %.0f MB before)" % (
            base["core"] / 1048576, base["node"] / 1048576))
        th = threading.Thread(target=others)
        th.start()
        t = time.time()
        st, out = send(core_port, "POST", "/api/mods", tok, info, one, imgs)
        took = time.time() - t
        done.set()
        th.join()
        mid = out.get("id")
        check(st == 200 and out.get("size") == n1 and out.get("warning"), "%.0f MB uploaded in %.1f s: mod %s (%s)" % (n1 / 1048576, took, mid, out))
        check(count > 5 and slowest < 2.0, "the server kept answering others meanwhile: %d times, the slowest %.2f s" % (count, slowest))
        grew = (peak["core"] - base["core"]) / 1048576
        check(grew < 120, "the core's memory grew by %.0f MB at most (the node's by %.0f)" % (grew, (peak["node"] - base["node"]) / 1048576))
        check(not left() and blobs() == [sha1 + ".bin"], "no temporary file left; the node has the file once")

        st, h, got, n = fetch(core_port, "/api/mods/%d/file?" % mid + KINDS)
        etag = h.get("ETag")
        check(st == 200 and got.hexdigest() == sha1 and etag, "the download is the file, byte for byte")
        half = n1 // 2 + 12345
        st, _, first, n = fetch(core_port, "/api/mods/%d/file?" % mid + KINDS, most=half)
        st, h, rest, n = fetch(core_port, "/api/mods/%d/file?" % mid + KINDS, {"Range": "bytes=%d-" % half, "If-Range": etag})
        whole = hashlib.sha256()
        with open(one, "rb") as f:
            f.seek(half)
            for piece in iter(lambda: f.read(1 << 20), b""):
                whole.update(piece)
        check(st == 206 and n == n1 - half and rest.digest() == whole.digest(), "broken off half way and resumed: the rest only")

        st, out = ask(n1)
        check(st == 200, "a second one that big fits the account's 1024 MB")
        st, out = ask(1100 << 20)
        check(st == 413, "1100 MB: over a VIP's limit too (%s)" % out.get("error"))
        request(url + "/api/admin/settings", "POST", json.dumps({"discovery_quota_mb": 500, "discovery_quota_vip_mb": 500}).encode(), {"Content-Type": "application/json"})
        st, out = ask(n1)
        check(st == 400 and "one account may have 500 MB" in out["error"], "over the account's total: %s" % out.get("error"))
        check(ask(n2, mid)[0] == 200 and ask(n2, mid, other["token"])[0] == 403, "an update of it counts only once; another account: 403")

        st, _ = send(core_port, "PUT", "/api/mods/%d/file" % mid, tok, {"version": "1.1"}, two, stop_at=100 << 20)
        for _ in range(100):
            if not left():
                break
            time.sleep(0.1)
        st, d = request(url + "/api/mods/%d?" % mid + KINDS)
        check(not left() and json.loads(d)["version"] == "1.0" and blobs() == [sha1 + ".bin"], "an update cut off at 100 MB: nothing changed, nothing left")
        st, out = send(core_port, "PUT", "/api/mods/%d/file" % mid, tok, {"version": "1.1"}, two)
        check(st == 200 and out["mod"]["version"] == "1.1" and blobs() == [sha2 + ".bin"], "the update: 1.1, the old file gone (%s)" % st)
        st, h, got, n = fetch(core_port, "/api/mods/%d/file?" % mid + KINDS, {"Range": "bytes=%d-" % half, "If-Range": etag})
        check(st == 200 and got.hexdigest() == sha2, "a download of 1.0 resumed now: all of 1.1, not a mix")
        st, out = send(core_port, "PUT", "/api/mods/%d/file" % mid, tok, {"version": "1.2"}, two)
        check(st == 200 and blobs() == [sha2 + ".bin"], "the same file again as 1.2: kept")
        bad = tmp / "bad.svrmod"
        bad.write_bytes(b"not a zip" * 1000)
        st, out = send(core_port, "PUT", "/api/mods/%d/file" % mid, tok, {"version": "1.3"}, bad)
        check(st == 400 and "not a zip" in out["error"] and not left(), "a file that isn't a mod: refused, nothing left")
        procs["node"].kill()
        procs["node"].wait(10)
        os.truncate(one, n1 - 1)  # (another file, still long enough to be read)
        big_mod(bad, 16, "1.3")
        st, out = send(core_port, "PUT", "/api/mods/%d/file" % mid, tok, {"version": "1.3"}, bad)
        st2, d = request(url + "/api/mods/%d?" % mid + KINDS)
        check(st >= 500 and json.loads(d)["version"] == "1.2" and not left(), "the node away: %d, the mod stays 1.2" % st)
        st, _ = request(url + "/api/mods/%d" % mid, "DELETE", headers=auth)
        check(st == 200, "deleted by its owner")
        err = (tmp / "core.err").read_text(errors="replace")
        print("     peak memory: core %.0f MB, node %.0f MB" % (peak["core"] / 1048576, peak["node"] / 1048576))
        if err.strip():
            print("     core stderr:", err[-1500:])
    finally:
        stop.set()
        for p in procs.values():
            if p.poll() is None:
                p.kill()
                p.wait(10)
        if not FAILS:
            shutil.rmtree(tmp, ignore_errors=True)
    print("--- %s (%s)" % ("all ok" if not FAILS else "%d FAILED" % len(FAILS), tmp))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
