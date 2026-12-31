"""Checks Discovery's "weapon" type (a weapon mod, type=weapon - 2.3.0) on a private server of its own: loopback, a
throwaway data folder, --test-open-accounts. Nothing reaches the live server.

  uploads: a weapon file typed weapon (taken); typed superstar, or weapon,arena (refused); a superstar file typed
  weapon (refused). Lists: a 2.2.9 client (no kinds=) never sees the weapon mod - not in its rows, its total, a
  type=weapon filter or the mod's page and file; a 2.3.0 client (kinds=weapon, unknown names beside it ignored) sees
  it, also with type=weapon. Owner edits: from an old client (types=superstar, no kinds) the weapon type stays; from a
  new one weapon -> arena is refused; another mod can't be made a weapon.

    python test_discovery_weapon.py [--port 8534] [--keep]
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from test_discovery_social import FAILS, Player, anon, check, jpeg, request  # noqa: E402
from test_discovery_show import upload  # noqa: E402


def listing(url, query):
    st, r = anon(url, "/api/mods?" + query)
    return st, [m.get("name") for m in r.get("mods", [])], r.get("total")


def run(url):
    import secrets
    tag = secrets.token_hex(2)
    a = Player(url, "weapann_" + tag)
    check(bool(a.token), "a test account")
    img = jpeg()
    st, r = upload(a, "Light Tube " + tag, "weapon", "weapon", img)
    tube = r.get("id")
    check(st == 200 and tube, "a weapon mod uploaded, typed weapon (%s %s)" % (st, r))
    st, r = upload(a, "Star " + tag, "superstar", "superstar", img)
    star = r.get("id")
    check(st == 200 and star, "a superstar mod uploaded (%s)" % st)
    st, r = upload(a, "Tube as star " + tag, "weapon", "superstar", img)
    check(st == 400, "a weapon file typed superstar is refused: %s %s" % (st, r.get("error")))
    st, r = upload(a, "Tube mixed " + tag, "weapon", "weapon,arena", img)
    check(st == 400, "a weapon typed weapon,arena is refused: %s %s" % (st, r.get("error")))
    st, r = upload(a, "Star as tube " + tag, "superstar", "weapon", img)
    check(st == 400, "a superstar file typed weapon is refused: %s %s" % (st, r.get("error")))

    # an old client: no kinds=
    st, n_old, total_old = listing(url, "q=" + tag)
    check(st == 200 and "Star " + tag in n_old and "Light Tube " + tag not in n_old,
          "old client: the weapon mod is not listed: %s" % n_old)
    check(total_old == len(n_old), "old client: the total counts only what it is shown (%s / %s)" % (total_old, n_old))
    st, n, total = listing(url, "type=weapon")
    check(st == 200 and n == [] and total == 0, "old client: type=weapon lists nothing (%s, total %s)" % (n, total))
    st, n, _ = listing(url, "sort=popular&q=" + tag)
    check("Light Tube " + tag not in n, "old client: not in the popular row either: %s" % n)
    st, r = anon(url, "/api/mods/%d" % tube)
    check(st == 404, "old client: the weapon mod's page is 404 (%s)" % st)
    st, _ = request(url + "/api/mods/%d/file" % tube)
    check(st == 404, "old client: the weapon mod's file is 404 (%s)" % st)

    # a 2.3.0 client: kinds=weapon (an unknown name beside it is ignored)
    st, n_new, total_new = listing(url, "kinds=weapon,xyz&q=" + tag)
    check(st == 200 and "Light Tube " + tag in n_new and "Star " + tag in n_new and total_new == len(n_new),
          "new client: both listed, total %s: %s" % (total_new, n_new))
    st, n, _ = listing(url, "kinds=weapon&type=weapon")
    check(st == 200 and n == ["Light Tube " + tag], "new client: type=weapon: %s" % n)
    st, r = anon(url, "/api/mods/%d?kinds=weapon" % tube)
    check(st == 200 and r.get("types") == ["weapon"], "new client: the page, types %s" % r.get("types"))
    st, _ = request(url + "/api/mods/%d/file?kinds=weapon" % tube)
    check(st == 200, "new client: the file (%s)" % st)

    # owner edits
    st, r = a.call("PATCH", "/api/mods/%d" % tube, {"types": "superstar", "tags": "tube"})
    st2, r2 = anon(url, "/api/mods/%d?kinds=weapon" % tube)
    check(st == 200 and r2.get("types") == ["weapon"], "an old client's edit keeps the weapon type: %s %s" % (st, r2.get("types")))
    st, r = a.call("PATCH", "/api/mods/%d?kinds=weapon" % tube, {"types": "arena"})
    check(st == 400, "new client: weapon -> arena is refused: %s %s" % (st, r))
    st, r = a.call("PATCH", "/api/mods/%d?kinds=weapon" % star, {"types": "weapon"})
    check(st == 400, "new client: a superstar mod can't be made a weapon: %s %s" % (st, r))
    st, r = a.call("PATCH", "/api/mods/%d" % star, {"types": "superstar,arena"})
    check(st == 200, "other mods' edits as before (%s)" % st)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=8534)
    ap.add_argument("--keep", action="store_true", help="leave the data folder")
    args = ap.parse_args()
    data = tempfile.mkdtemp(prefix="svr_weapon_")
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
