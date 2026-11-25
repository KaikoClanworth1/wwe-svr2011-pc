"""Checks Discovery's "show" type (a Universe show mod, type=show: docs/EXTRA_UNIVERSE.md 15-17) on a private server
of its own: loopback, a throwaway data folder, --test-open-accounts.

  an upload typed show; the list filtered by type=show (only it) and by type=superstar (not it); the mod page's
  types; an owner's edit of the types (show,arena); an unknown type left out.

    python test_discovery_show.py [--port 8533] [--keep]
"""
import argparse
import io
import json
import os
import secrets
import shutil
import subprocess
import sys
import tempfile
import time
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from test_discovery_social import FAILS, Player, anon, check, jpeg, request  # noqa: E402


def svrmod(name, kind):
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w", zipfile.ZIP_STORED) as z:
        z.writestr("manifest.txt", "type=%s\nname=%s\nversion=1.0\n%s" % (kind, name, "base=raw\n" if kind == "show" else ""))
        z.writestr("data.bin", os.urandom(4 << 10))
    return out.getvalue()


def upload(p, name, kind, types, img):
    boundary = "----dv" + secrets.token_hex(8)
    body = io.BytesIO()
    for n, v in {"name": name, "version": "1.0", "types": types, "tags": "test"}.items():
        body.write(('--%s\r\nContent-Disposition: form-data; name="%s"\r\n\r\n%s\r\n' % (boundary, n, v)).encode())
    files = dict({"svrmod": (name + ".svrmod", svrmod(name, kind), "application/zip")},
                 **{"img%d" % n: ("img%d.jpg" % n, img, "image/jpeg") for n in range(4)})
    for n, (fn, data, ctype) in files.items():
        body.write(('--%s\r\nContent-Disposition: form-data; name="%s"; filename="%s"\r\nContent-Type: %s\r\n\r\n' % (
            boundary, n, fn, ctype)).encode())
        body.write(data + b"\r\n")
    body.write(("--%s--\r\n" % boundary).encode())
    st, out = request(p.url + "/api/mods", "POST", body.getvalue(),
                      {"Authorization": "Bearer " + p.token, "X-Forwarded-For": p.ip,
                       "Content-Type": "multipart/form-data; boundary=" + boundary})
    try:
        return st, json.loads(out)
    except ValueError:
        return st, {"raw": out[:200]}


def names(url, query):
    st, r = anon(url, "/api/mods?" + query)
    return st, [m.get("name") for m in r.get("mods", r.get("items", []))]


def run(url):
    tag = secrets.token_hex(2)
    a = Player(url, "showann_" + tag)
    check(bool(a.token), "a test account")
    img = jpeg()
    st, r = upload(a, "Show NXT " + tag, "show", "show", img)
    show = r.get("id")
    check(st == 200 and show, "a show mod uploaded, typed show (%s %s)" % (st, r))
    st, r = upload(a, "Star " + tag, "superstar", "superstar", img)
    star = r.get("id")
    check(st == 200 and star, "a superstar mod uploaded (%s)" % st)
    st, r = anon(url, "/api/mods/%d" % show)
    check(st == 200 and r.get("types") == ["show"], "the show's page: types %s" % r.get("types"))
    st, n = names(url, "type=show")
    check(st == 200 and n == ["Show NXT " + tag], "list type=show: %s" % n)
    st, n = names(url, "type=superstar")
    check(st == 200 and "Show NXT " + tag not in n and "Star " + tag in n, "list type=superstar leaves the show out: %s" % n)
    st, r = a.call("PATCH", "/api/mods/%d" % show, {"types": "show,arena"})
    st2, r2 = anon(url, "/api/mods/%d" % show)
    check(st == 200 and sorted(r2.get("types", [])) == ["arena", "show"], "owner's edit to show,arena: %s %s" % (st, r2.get("types")))
    st, r = upload(a, "Odd " + tag, "show", "show,wrestlemania", img)
    st2, r2 = anon(url, "/api/mods/%d" % r.get("id", 0)) if r.get("id") else (0, {})
    check(st == 200 and r2.get("types") == ["show"], "an unknown type is left out: %s" % r2.get("types"))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=8533)
    ap.add_argument("--keep", action="store_true", help="leave the data folder")
    args = ap.parse_args()
    data = tempfile.mkdtemp(prefix="svr_show_")
    url = "http://127.0.0.1:%d" % args.port
    proc = subprocess.Popen([sys.executable, os.path.join(HERE, "server.py"), "--host", "127.0.0.1", "--port",
                             str(args.port), "--data", data, "--local-admin", "--test-open-accounts",
                             "--log", os.path.join(data, "server.log")],
                            stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
    try:
        for _ in range(150):
            if proc.poll() is not None:
                break
            try:
                if request(url + "/api/status")[0] == 200:
                    break
            except OSError:
                pass
            time.sleep(0.2)
        check(proc.poll() is None, "private server up on 127.0.0.1:%d" % args.port)
        run(url)
    finally:
        proc.terminate()
        try:
            proc.wait(10)
        except subprocess.TimeoutExpired:
            proc.kill()
    if not args.keep:
        shutil.rmtree(data, ignore_errors=True)
    else:
        print("data folder kept:", data)
    print("all passed" if not FAILS else "%d FAILED" % len(FAILS))
    return 0 if not FAILS else 1


if __name__ == "__main__":
    sys.exit(main())
