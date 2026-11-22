"""The storage audit ("Audit failed: 504" on the dashboard's Run audit): private, local only - never the live server.

    py test_blob_audit.py [--files 6247] [--zips 530] [--ports 8571]

Part 1 (no server): gamespy.LocalBlobs.list() on a folder shaped like the laptop node's (that many blob files,
that many zips): the rows are the same as the old list's (every file and every zip read), the second list opens
no file and reads no zip (each file's kind + title kept by its name in .list_cache.json), a new file is read
and a deleted one dropped, a broken cache file is only a slower list.
Part 2 (servers on loopback, a temporary folder): a core (--local-admin) with a real storage node holding those
files - POST /api/admin/blobs/audit answers at once with "running", GET polls to "done" with the node's file
count; then a core in front of a slow fake node (its /blobs answers after 8 s): POST and GET answer within a
second while it runs, a second POST doesn't start a second listing, and a node that fails gives "failed"."""
import argparse
import http.server
import io
import json
import lzma
import os
import secrets
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import urllib.request
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import gamespy as gs  # noqa: E402

PY = sys.executable
FAILS = []


def check(ok, what):
    print(("ok   " if ok else "FAIL ") + what, flush=True)
    if not ok:
        FAILS.append(what)


def old_list(folder):
    """The list before the cache (reference): every file opened, every zip's directory read."""
    out = []
    for d in sorted(os.listdir(folder)):
        sub = os.path.join(folder, d)
        if len(d) != 2 or not os.path.isdir(sub):
            continue
        for f in os.listdir(sub):
            sha, _, ext = f.partition(".")
            if ext not in ("bin", "xz") or len(sha) != 64:
                continue
            path = os.path.join(sub, f)
            st = os.stat(path)
            with open(path, "rb") as fh:
                head = fh.read(12)
            kind = ("xz" if head[:6] == b"\xfd7zXZ\x00" else "zip" if head[:4] == b"PK\x03\x04" else
                    "jpeg" if head[:3] == b"\xff\xd8\xff" else "mp4" if head[4:8] == b"ftyp" else
                    "mp3" if head[:3] == b"ID3" or head[:2] in (b"\xff\xfb", b"\xff\xf3") else "other")
            row = {"sha": sha, "size": st.st_size, "packed": ext == "xz", "mtime": st.st_mtime, "kind": kind}
            if kind == "zip":
                row["name"] = gs.zip_title(path)
            out.append(row)
    return out


def a_zip(n):
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w", zipfile.ZIP_STORED) as z:
        z.writestr("Mod %d/manifest.txt" % n, "type=superstar\nname=Audit test %d\nversion=1.%d\n" % (n, n % 7))
        for k in range(20):  # (a directory to read, as a real mod's)
            z.writestr("Mod %d/file%02d.pac" % (n, k), os.urandom(64))
    return b.getvalue()


def fill(folder, files, zips):
    heads = [b"\xff\xd8\xff\xe0" + os.urandom(200), b"ID3\x04" + os.urandom(300), b"\x00\x00\x00\x18ftypmp42" +
             os.urandom(200), os.urandom(250)]
    for i in range(files):
        sha = secrets.token_hex(32)
        packed = i % 9 == 0 and i >= zips
        data = (a_zip(i) if i < zips else lzma.compress(os.urandom(100)) if packed else heads[i % len(heads)])
        p = Path(folder) / sha[:2] / (sha + (".xz" if packed else ".bin"))
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data)


def key(rows):
    return sorted((r["sha"], r["size"], r["packed"], r["mtime"], r["kind"], r.get("name")) for r in rows)


def part_one(tmp, files, zips):
    folder = tmp / "blobs"
    fill(folder, files, zips)
    (folder / "README.txt").write_text("not a blob")  # (a stray file at the top: skipped, as before)
    ref = old_list(str(folder))
    t = time.time()
    b = gs.LocalBlobs(str(folder))
    first = b.list()
    t1 = time.time() - t
    check(key(first) == key(ref), "the first list = the old list (%d rows, %d zips named)" % (
        len(first), sum(1 for r in first if r.get("name"))))
    check((folder / gs.LocalBlobs.LIST_CACHE).exists(), "the cache file is written")

    opens, titles = [0], [0]
    real_open, real_title = open, gs.zip_title

    def counting_open(*a, **k):
        if str(a[0]).endswith((".bin", ".xz")):
            opens[0] += 1
        return real_open(*a, **k)

    def counting_title(p):
        titles[0] += 1
        return real_title(p)

    gs.open, gs.zip_title = counting_open, counting_title
    try:
        t = time.time()
        b2 = gs.LocalBlobs(str(folder))  # (a fresh one: the cache from the file, as after a node restart)
        second = b2.list()
        t2 = time.time() - t
        check(key(second) == key(ref) and opens[0] == 0 and titles[0] == 0,
              "the second list (a new process): same rows, %d blob files opened, %d zips read" % (opens[0], titles[0]))
        print("     list times here (the files in the OS cache, so not a cold disk): first %.2f s, second %.2f s" % (
            t1, t2))

        gone = first[5]
        os.remove(folder / gone["sha"][:2] / (gone["sha"] + (".xz" if gone["packed"] else ".bin")))
        sha = secrets.token_hex(32)
        (folder / sha[:2]).mkdir(exist_ok=True)
        (folder / sha[:2] / (sha + ".bin")).write_bytes(a_zip(99999))
        opens[0] = titles[0] = 0
        third = b2.list()
        n_open, n_title = opens[0], titles[0]
        cache = json.loads((folder / gs.LocalBlobs.LIST_CACHE).read_text())
        new = [r for r in third if r["sha"] == sha]
        check(key(third) == key(old_list(str(folder))) and n_open == 1 and n_title == 1,
              "a new zip is read (%d opened, %d zip read), the list = the old list" % (n_open, n_title))
        check(bool(new) and new[0].get("name") == "Audit test 99999 1.4 (superstar)" and
              (gone["sha"] + (".xz" if gone["packed"] else ".bin")) not in cache and len(cache) == len(third),
              "its title is right, the deleted file left the cache (%d entries, %d files)" % (len(cache), len(third)))

        (folder / gs.LocalBlobs.LIST_CACHE).write_text("{not json")
        opens[0] = 0
        fourth = gs.LocalBlobs(str(folder)).list()
        check(key(fourth) == key(third) and opens[0] == len(third),
              "a broken cache file: every file read again, same rows (%d opened)" % opens[0])
    finally:
        gs.zip_title = real_title
        del gs.open
    return folder, len(fourth)


def get(url, method="GET"):
    r = urllib.request.Request(url, method=method, data=b"" if method == "POST" else None)
    t = time.time()
    with urllib.request.urlopen(r, timeout=30) as f:
        return json.loads(f.read()), time.time() - t


def wait_up(url, proc, timeout=30):
    end = time.time() + timeout
    while time.time() < end:
        if proc.poll() is not None:
            return False
        try:
            urllib.request.urlopen(url, timeout=1).read()
            return True
        except urllib.error.HTTPError:
            return True
        except Exception:
            time.sleep(0.3)
    return False


def start(cmd):
    return subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def core(tmp, name, port, node_port):
    (tmp / name).mkdir()
    return start([PY, str(HERE / "server.py"), "--role", "core", "--local-admin", "--host", "127.0.0.1",
                  "--port", str(port), "--data", str(tmp / name), "--storage-url", "http://127.0.0.1:%d" % node_port,
                  "--storage-key", str(tmp / "key.txt"), "--log", str(tmp / (name + ".log"))])


def poll(url, limit):
    """GET until not running: -> (last answer, slowest GET, seconds, states seen)."""
    t0, slow, seen = time.time(), 0.0, []
    while time.time() - t0 < limit:
        d, dt = get(url)
        slow = max(slow, dt)
        seen.append(d["state"])
        if d["state"] != "running":
            return d, slow, time.time() - t0, seen
        time.sleep(0.5)
    return d, slow, time.time() - t0, seen


class FakeNode(http.server.BaseHTTPRequestHandler):
    """A slow storage node: /blobs after `delay` seconds (or a 500 when `fail`)."""
    delay, fail, hits = 8.0, False, 0
    rows = [{"sha": "ab" * 32, "size": 10, "packed": False, "mtime": 1.0, "kind": "other"}]

    def do_GET(self):
        if self.path == "/blobs":
            FakeNode.hits += 1
            time.sleep(FakeNode.delay)
            if FakeNode.fail:
                self.send_response(500)
                self.end_headers()
                return
            body = json.dumps(FakeNode.rows).encode()
        else:
            body = b"{}"
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *a):
        pass


def part_two(tmp, blob_folder, files, port):
    (tmp / "key.txt").write_text(secrets.token_hex(32))
    (tmp / "node").mkdir()
    shutil.move(str(blob_folder), str(tmp / "node" / "blobs"))
    os.remove(tmp / "node" / "blobs" / gs.LocalBlobs.LIST_CACHE)  # (the node's first list: cold, no cache)
    procs = []
    fake = http.server.ThreadingHTTPServer(("127.0.0.1", port + 2), FakeNode)
    threading.Thread(target=fake.serve_forever, daemon=True).start()
    try:
        node = start([PY, str(HERE / "server.py"), "--role", "storage", "--host", "127.0.0.1", "--port", str(port + 1),
                      "--data", str(tmp / "node"), "--storage-key", str(tmp / "key.txt"), "--log", str(tmp / "node.log")])
        procs.append(node)
        procs.append(core(tmp, "core", port, port + 1))
        url = "http://127.0.0.1:%d/api/admin/blobs/audit" % port
        check(wait_up("http://127.0.0.1:%d/__health" % (port + 1), node) and
              wait_up("http://127.0.0.1:%d/api/status" % port, procs[1]), "private core %d + node %d up" % (port, port + 1))
        d, dt = get(url)
        check(d.get("state") == "none", "GET before any audit: state none (%s)" % d.get("state"))
        for run in ("cold (no cache on the node)", "warm (the node's cache)"):
            d, dt = get(url, "POST")
            check(d.get("state") in ("running", "done") and dt < 2, "POST %s: answers at once - %s in %.2f s" % (
                run, d.get("state"), dt))
            d, slow, secs, seen = poll(url, 300)
            check(d.get("state") == "done" and d.get("files") == files,
                  "%s: done, %s files (node has %d), %d orphans, polled %.1f s, slowest GET %.2f s, job %.2f s" % (
                      run, d.get("files"), files, len(d.get("orphans", [])), secs, slow, d.get("seconds", -1)))
        log = (tmp / "core.log").read_text(encoding="utf-8", errors="replace")
        check(log.count("admin: blob audit - ") == 2 and "Traceback" not in log,
              "the core's log: two audit lines, no traceback")

        procs.append(core(tmp, "core_slow", port + 3, port + 2))  # (in front of the slow fake node)
        url = "http://127.0.0.1:%d/api/admin/blobs/audit" % (port + 3)
        check(wait_up("http://127.0.0.1:%d/api/status" % (port + 3), procs[2]), "a core in front of the slow node up")
        FakeNode.hits = 0
        d, dt = get(url, "POST")
        time.sleep(1)
        d2, dt2 = get(url, "POST")  # (while it runs: no second job)
        d3, dt3 = get(url)
        check(d["state"] == "running" and d2["state"] == "running" and d3["state"] == "running" and
              max(dt, dt2, dt3) < 1, "slow node: POST, POST again, GET all answer 'running' in under 1 s (%.2f / %.2f / "
              "%.2f s)" % (dt, dt2, dt3))
        d, slow, secs, seen = poll(url, 60)
        check(d["state"] == "done" and d.get("files") == 1 and FakeNode.hits == 1 and slow < 1 and d["seconds"] >= 8,
              "slow node: done after %.1f s (job %.1f s), one listing asked (%d), slowest GET %.2f s, %d polls" % (
                  secs, d["seconds"], FakeNode.hits, slow, len(seen)))
        FakeNode.fail, FakeNode.delay = True, 1.0
        get(url, "POST")
        d, slow, secs, seen = poll(url, 30)
        check(d["state"] == "failed" and "didn't answer" in d.get("error", ""),
              "a node that fails: state failed - %s" % d.get("error"))
    finally:
        fake.shutdown()
        for p in procs:
            if p.poll() is None:
                p.kill()
                p.wait(10)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--files", type=int, default=6247)
    ap.add_argument("--zips", type=int, default=530)
    ap.add_argument("--ports", type=int, default=8571)
    ap.add_argument("--tmp", default=None, help="the folder the temporary one goes in (default: the system's)")
    a = ap.parse_args()
    tmp = Path(tempfile.mkdtemp(prefix="svr_audit_", dir=a.tmp))
    try:
        folder, n = part_one(tmp, a.files, a.zips)
        part_two(tmp, folder, n, a.ports)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    print("FAIL: %d" % len(FAILS) if FAILS else "all ok")
    sys.exit(1 if FAILS else 0)


if __name__ == "__main__":
    main()
