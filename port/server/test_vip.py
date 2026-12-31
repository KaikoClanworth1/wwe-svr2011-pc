"""Checks VIP accounts (supporters.Vips) and Discovery's Backstage type on a private server of its own: loopback, a
throwaway data folder, fake Ko-fi calls. Nothing reaches Ko-fi or the live server.

    python test_vip.py [--port 8537] [--keep]
"""
import argparse
import json
import os
import secrets
import shutil
import sqlite3
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from test_discovery_show import upload  # noqa: E402
from test_discovery_social import FAILS, Player, anon, check, jpeg, request  # noqa: E402
from test_supporters import call, kofi_data  # noqa: E402

NEW = "kinds=weapon,title,backstage"


def vip(url, data, token):
    tag = secrets.token_hex(2)
    a, b, c = (Player(url, n + tag) for n in ("vipann_", "vipbob_", "vipcat_"))
    me = lambda p: p.call("GET", "/api/vip")[1]  # noqa: E731
    admin = lambda name, action: call(url, "/api/admin/vip", "POST", {"name": name, "action": action})  # noqa: E731
    size = lambda p, mb: p.call("GET", "/api/mods/upload_check?size=%d" % (mb << 20))[0]  # noqa: E731

    def kofi(message, kind="Donation", mid=None, tok=token, public=False):
        d = json.loads(kofi_data(tok, mid or secrets.token_hex(6), "Some Donor", public, kind)["data"])
        d["message"] = message
        return call(url, "/api/supporters/kofi", form={"data": json.dumps(d)})[0]
    st, _ = anon(url, "/api/vip")
    check(st == 401, "/api/vip: only for a signed-in player (%s)" % st)
    ma, mb, mc = me(a), me(b), me(c)
    check(not ma["vip"] and ma["max_mod_mb"] == 250 and [x["name"] for x in (ma, mb, mc)] == [a.name, b.name, c.name], "nobody is VIP at first; each is told its own name")
    last = lambda: call(url, "/api/admin/supporters")[1]["kofi_last"]  # noqa: E731
    check(last() is None, "the dashboard: Ko-fi has not called yet")
    check(size(a, 250) == 200 and size(a, 251) == 413, "250 MB for everybody")

    check(kofi("Hi! " + a.name, tok="wrong") == 403 and not me(a)["vip"], "a Ko-fi call with a wrong token gives nothing")
    check("REFUSED" in last()["result"], "the dashboard says so: %s" % last())
    check(kofi("Hi!") == 200 and kofi(None) == 200 and kofi("x" + a.name + "x") == 200 and not me(a)["vip"] and last()["result"] == "taken", "a donation without a known name gives nothing")
    check(kofi(a.name, "Shop Order") == 200 and not me(a)["vip"], "a shop order isn't a donation")
    check(kofi("great port! " + a.name.upper() + ". Keep it up", "Tip", mid="once") == 200 and me(a)["vip"], "a donation with the name: VIP (capitals, a full stop after it)")
    check(me(a)["max_mod_mb"] == 1024 and size(a, 1024) == 200 and size(a, 1025) == 413, "...up to 1024 MB")
    check(not me(b)["vip"] and size(b, 251) == 413, "...and only that account")
    check(kofi("x" + b.name + "\n(" + c.name + ")", "Subscription") == 200 and me(c)["vip"] and not me(b)["vip"], "a membership with another's name: that one; a name inside a word: no")
    st, d = admin(a.name, "take")
    check(st == 200 and not me(a)["vip"] and size(a, 251) == 413, "taken on the dashboard: 250 MB again")
    check(kofi(a.name, mid="once") == 200 and not me(a)["vip"], "Ko-fi sending the same message again changes nothing")
    st, _ = call(url, "/api/admin/vip", "POST", {"name": b.name.upper(), "action": "give", "why": "PayPal"})
    check(st == 200 and me(b)["vip"], "given on the dashboard with its reason (any capitals)")
    users = {u["name"]: u["vip"] for u in call(url, "/api/admin/users")[1]}
    check(users[b.name] and not users[a.name], "the Players tab knows who is VIP")
    st, d = admin(b.name, "give")
    check(st == 400 and "already" in d["error"], "given twice: %s" % d.get("error"))
    check(admin(a.name, "take")[0] == 400 and admin("nobody_" + tag, "give")[0] == 404 and admin(a.name, "x")[0] == 400, "not VIP, no such name, a wrong action: refused")
    st, _ = call(url, "/api/admin/settings", "POST", {"discovery_max_mod_vip_mb": 300})
    check(st == 200 and size(b, 300) == 200 and size(b, 301) == 413 and size(a, 251) == 413, "the VIP limit set to 300 on the dashboard, everybody's unchanged")
    call(url, "/api/admin/settings", "POST", {"discovery_max_mod_vip_mb": 100})
    check(size(b, 250) == 200, "a VIP limit below everybody's: everybody's counts")
    call(url, "/api/admin/settings", "POST", {"discovery_max_mod_vip_mb": 1024})
    st, out = b.call("GET", "/api/mods/upload_check?size=%d" % (1025 << 20))
    check(st == 413 and out["error"] == "This mod is 1025 MB. One mod may be 1024 MB at most.", "a VIP over their limit: %s" % out["error"])
    st, out = a.call("GET", "/api/mods/upload_check?size=%d" % (344 << 20))
    check(st == 413 and out["error"] == "This mod is 344 MB. One mod may be 250 MB at most (VIP: 1024 MB, see Supporters).", "not VIP: %s" % out["error"])
    have = {s["key"]: s["value"] for s in call(url, "/api/admin/settings")[1]["settings"]}
    check(int(have["discovery_quota_vip_mb"]) == 10240 and int(have["discovery_quota_mb"]) == 1024, "a VIP's total is 10 GB by default")
    # the total: a VIP's own (the limits made small for it)
    call(url, "/api/admin/settings", "POST", {"discovery_quota_mb": 60, "discovery_quota_vip_mb": 900})
    why = lambda p, mb: p.call("GET", "/api/mods/upload_check?size=%d" % (mb << 20))[1].get("error", "")  # noqa: E731
    check("60 MB in all" in why(a, 61) and why(b, 899) == "" and "900 MB in all" in why(b, 901), "a VIP's own total: %s" % why(b, 901))
    call(url, "/api/admin/settings", "POST", {"discovery_quota_mb": 1000, "discovery_quota_vip_mb": 900})
    check(why(b, 999) == "", "a VIP total below everybody's: everybody's counts")
    call(url, "/api/admin/settings", "POST", {"discovery_quota_mb": 4196, "discovery_quota_vip_mb": 10240})  # (as live)
    check(why(b, 1024) == "" and why(a, 250) == "", "the live numbers: taken")
    st, d = call(url, "/api/admin/vips")
    names = [r["name"] for r in d["rows"]]
    check(sorted(names) == sorted([b.name, c.name]), "the list: %s" % d["rows"])
    log = [(n["name"], n["action"], n["how"]) for n in d["log"]]
    check(log == [(b.name, "given", "PayPal"), (a.name, "taken", "by hand"), (c.name, "given", "Ko-fi message"), (a.name, "given", "Ko-fi message")] + [("Some Donor", "not given", "Ko-fi: no online name found")] * 3, "the log, newest first")
    db = sqlite3.connect(os.path.join(data, "community.db"))
    dump = "\n".join(db.iterdump())
    check("great port" not in dump and "someone@example" not in dump, "no message and no email in the database")
    check(db.execute("SELECT COUNT(*) FROM supporters WHERE public = 1").fetchone()[0] == 0, "a private donation gives VIP and is still not listed")
    aid = db.execute("SELECT id FROM accounts WHERE name = ?", (c.name,)).fetchone()[0]
    db.close()
    with open(os.path.join(data, "server.log"), encoding="utf-8") as f:
        text = f.read()
    check("great port" not in text and "vip: given to " + a.name in text, "the server's log: who, never the message")
    st, d = call(url, "/api/admin/user/%d/delete" % aid, "POST", {})
    if st == 200:
        db = sqlite3.connect(os.path.join(data, "community.db"))
        left = [db.execute("SELECT COUNT(*) FROM %s WHERE account = ?" % t, (aid,)).fetchone()[0] for t in ("vips", "vip_log")]
        db.close()
        check(left == [0, 0], "a deleted account leaves nothing here")
    else:
        check(False, "the account couldn't be deleted (%s %s)" % (st, d))


def names():
    """find_account on a made-up list of accounts, some of them ordinary words."""
    import supporters
    db = sqlite3.connect(":memory:")
    db.execute("CREATE TABLE accounts (id INTEGER PRIMARY KEY, name TEXT UNIQUE COLLATE NOCASE)")
    db.executemany("INSERT INTO accounts (name) VALUES (?)", [(n,) for n in (
        "SmackKing99", "Thanks", "Love", "The Rock", "Rock", "John", "Toronto", "Great Game", "Mr. X", "A-Train", "x_X_x", "Keep It Up",
        "King", "Dead Man Inc", "J.R.", "Game")])
    v = supporters.Vips.__new__(supporters.Vips)
    v.store = type("S", (), {"db": db})()
    for text, want in (
            ("SmackKing99", "SmackKing99"), ("smackking99", "SmackKing99"), ("@SmackKing99!", "SmackKing99"), ('"SmackKing99"', "SmackKing99"),
            ("Thanks for the great game! SmackKing99", "SmackKing99"), ("Love the game, my name is SmackKing99.", "SmackKing99"),
            ("Thanks!", None), ("Great game, keep it up", None), ("Love it", None), ("name: Thanks", "Thanks"), ("Online name - Love", "Love"),
            ("The Rock", "The Rock"), ("the  rock", "The Rock"), ("my account is the rock thanks", "The Rock"), ("Mr. X", "Mr. X"), ("I am Mr. X.", "Mr. X"),
            ("SmackKing99\nThanks from Toronto", "SmackKing99"), ("John and SmackKing99", None), ("John\nSmackKing99", None),
            ("John here, username: SmackKing99", "SmackKing99"), ("VIP: A-Train", "A-Train"), ("VIP for x_X_x please", "x_X_x"),
            ("Dead Man Inc", "Dead Man Inc"), ("J.R.", "J.R."), ("SmackKing999", None), ("SmackKing 99", None), ("make me vip please", None),
            ("", None), (None, None), ({"x": 1}, None), ("\u200b", None), ("'; DROP TABLE accounts; --", None), ("a " * 5000, None),
            ("SmackKing99 " * 40, "SmackKing99")):
        got = v.find_account(text)
        check((got[1] if got else None) == want, "%r: %s" % (text[:44] if isinstance(text, str) else text, got[1] if got else "nobody"))


def rooms(url):
    tag = secrets.token_hex(2)
    a, img = Player(url, "roomann_" + tag), jpeg()
    for types in ("arena", "backstage,arena", "weapon"):
        st, r = upload(a, "Rooms " + tag, "backstage", types, img)
        check(st == 400, "a room file ticked %s: %s" % (types, r.get("error")))
    st, r = upload(a, "Star " + tag, "superstar", "backstage", img)
    check(st == 400, "a superstar ticked Backstage: %s" % r.get("error"))
    st, r = upload(a, "Rooms " + tag, "backstage", "backstage", img)
    mid = r.get("id")
    st2, r2 = upload(a, "Star " + tag, "superstar", "superstar", img)
    star = r2.get("id")
    check(st == 200 and st2 == 200, "a room file ticked Backstage: taken (%s)" % st)
    for q, seen in (("", False), ("&kinds=weapon,title", False), ("&" + NEW, True)):
        st, r = anon(url, "/api/mods?q=" + tag + q)
        st2, r2 = anon(url, "/api/mods?type=backstage&q=" + tag + q)
        ids, only = [m["id"] for m in r["mods"]], [m["id"] for m in r2["mods"]]
        check((mid in ids) == seen and star in ids and r["total"] == len(ids) and only == ([mid] if seen else []), "list with %r: %s" % (q, "both" if seen else "without the rooms"))
    for path in ("", "/file"):
        st, body = request(url + "/api/mods/%d%s" % (mid, path))
        check(st == 404 and b"needs the game version 2.3.0" in body, "an older client on its %s: 404 and why, nothing sent" % (path or "page"))
        check(request(url + "/api/mods/%d%s?%s" % (mid, path, NEW))[0] == 200, "a 2.3.0 client: there")
    check(request(url + "/api/mods/999999")[1] == b"", "a mod that isn't there: a bare 404 as before")
    st, r = a.call("PATCH", "/api/mods/%d" % mid, {"types": "arena", "tags": "x"})
    st2, r2 = anon(url, "/api/mods/%d?%s" % (mid, NEW))
    check(st == 200 and r2["types"] == ["backstage"], "an older client's edit keeps the type")
    st, r = a.call("PATCH", "/api/mods/%d?%s" % (mid, NEW), {"types": "arena"})
    st2, r2 = a.call("PATCH", "/api/mods/%d?%s" % (star, NEW), {"types": "backstage"})
    check(st == 400 and st2 == 400, "Backstage to Arena, Superstar to Backstage: refused (%s | %s)" % (r.get("error"), r2.get("error")))
    return a, mid


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=8537)
    ap.add_argument("--keep", action="store_true", help="leave the data folder")
    args = ap.parse_args()
    data = tempfile.mkdtemp(prefix="svr_vip_")
    url, token = "http://127.0.0.1:%d" % args.port, secrets.token_hex(16)
    with open(os.path.join(data, "kofi.txt"), "w") as f:
        f.write(token)
    proc = subprocess.Popen([sys.executable, os.path.join(HERE, "server.py"), "--host", "127.0.0.1", "--port",
                             str(args.port), "--data", data, "--local-admin", "--test-open-accounts", "--kofi-token-file",
                             os.path.join(data, "kofi.txt"), "--log", os.path.join(data, "server.log")],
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
        vip(url, data, token)
        rooms(url)
        names()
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
