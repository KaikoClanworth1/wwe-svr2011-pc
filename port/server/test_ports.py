"""Tests Kaiko's Ports (ports.py: the start page, the other ports, their reports) on a private core + storage node it
starts itself on 127.0.0.1 (ports 8591 - 8593, the last a pretend GitHub), with fresh data in --work, deleted at the end:
    python test_ports.py --work <an empty scratch folder>
Never the live server. Sign-ins and senders are told apart with X-Forwarded-For, as nginx sets it."""
import argparse
import base64
import http.client
import http.server
import io
import json
import os
import re
import secrets
import shutil
import subprocess
import sys
import threading
import time
import urllib.parse
import zipfile

import reports

HERE = os.path.dirname(os.path.abspath(__file__))
CORE, NODE, GITHUB, BASE, ADMIN = 8591, 8592, 8593, "/svr", "/svr-admin"
PASSWORD = "pw-" + secrets.token_hex(8)
PNG = b"\x89PNG\r\n\x1a\n" + b"\x00" * 40
JPG = b"\xff\xd8\xff\xe0" + b"\x00" * 40
fails = []
count = [0]


def check(what, ok, extra=""):
    count[0] += 1
    print(("ok    " if ok else "FAIL  ") + what + ("  (%s)" % (extra,) if extra != "" else ""))
    if not ok:
        fails.append(what)


def req(method, path, body=None, headers=None, ip=None, port=CORE):
    c = http.client.HTTPConnection("127.0.0.1", port, timeout=60)
    h = dict(headers or {})
    if ip:
        h["X-Forwarded-For"] = ip
    if isinstance(body, dict):
        body = json.dumps(body).encode()
        h.setdefault("Content-Type", "application/json")
    try:
        c.request(method, path, body=body, headers=h)
        r = c.getresponse()
        data = r.read()
    except (ConnectionError, http.client.HTTPException) as e:
        return 0, {}, str(e).encode()
    finally:
        c.close()
    return r.status, {k.lower(): v for k, v in r.getheaders()}, data


def js(method, path, body=None, headers=None, ip=None):
    st, _, data = req(method, path, body, headers, ip)
    try:
        return st, json.loads(data or b"{}")
    except ValueError:
        return st, {}


def form(meta, files=()):
    edge = "----kp" + secrets.token_hex(8)
    out = io.BytesIO()
    for name, data in [("report", json.dumps(meta).encode() if not isinstance(meta, bytes) else meta)] + list(files):
        out.write(('--%s\r\nContent-Disposition: form-data; name="%s"; filename="%s"\r\n\r\n' % (edge, name, name)).encode())
        out.write(data + b"\r\n")
    out.write(("--%s--\r\n" % edge).encode())
    return out.getvalue(), {"Content-Type": "multipart/form-data; boundary=" + edge}


def post(path, meta, files=(), ip=None, headers=None):
    body, h = form(meta, files)
    return js("POST", BASE + path, body, dict(h, **(headers or {})), ip or new_ip())


def new_ip():
    return "203.0.%d.%d" % (secrets.randbelow(250), secrets.randbelow(250))


def report(**kw):
    return dict({"app": "game", "version": "1.0.0", "platform": "windows", "problem": "Crash", "happens": "every time",
                 "what": "It closed when I pressed Play.", "before": "Started a new game."}, **kw)


def a_zip(name="game.log", text="12:00:01 info: hi\n12:00:05 ERROR: cannot open level 12\n"):
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w") as z:
        z.writestr(name, text)
    return out.getvalue()


def sign_in(ip):
    st, h, _ = req("POST", ADMIN + "/login", urllib.parse.urlencode({"name": "admin", "password": PASSWORD}),
                   {"Content-Type": "application/x-www-form-urlencoded"}, ip)
    cookie = h.get("set-cookie", "").split(";")[0]
    st, _, page = req("GET", ADMIN + "/", None, {"Cookie": cookie}, ip)
    m = re.search(rb'name="csrf-token" content="([^"]+)"', page)
    return {"Cookie": cookie, "X-CSRF-Token": m.group(1).decode() if m else ""}, st, page


def access():
    """Everything of the admin's is closed without a session, whatever the headers say."""
    gets = ["/api/admin/ports", "/api/admin/ports/svr11/picture", "/api/admin/port/x1/reports", "/api/admin/port/x1/report/a",
            "/api/admin/port/x1/report/a/report.json", "/svr11/api/admin/reports", "/api/admin/reports",
            "/api/admin/port/x1/issues"]
    posts = ["/api/admin/ports/add", "/api/admin/ports/code", "/api/admin/ports/code/a/cancel", "/api/admin/ports/x1/edit",
             "/api/admin/ports/x1/remove", "/api/admin/ports/x1/picture", "/api/admin/port/x1/report/a/mark",
             "/api/admin/port/x1/report/a/delete", "/svr11/api/admin/settings",
             "/api/admin/ports/sync", "/api/admin/port/x1/issues/check"]
    fake = {"X-Portal-Role": "admin", "Cookie": "svr_admin=nope"}
    for p in gets:
        for h in ({}, fake):
            check("GET %s without a session -> 401" % p, req("GET", ADMIN + p, None, h, "203.0.113.5")[0] == 401)
    for p in posts:
        check("POST %s without a session -> 401" % p, req("POST", ADMIN + p, {}, fake, "203.0.113.5")[0] == 401)
    for p in ("/", "/svr11/", "/x1/", "/svr11-issues/"):
        st, h, _ = req("GET", ADMIN + p, None, {}, "203.0.113.5")
        check("the page %s%s without a session -> the sign-in" % (ADMIN, p), st == 303 and
              h.get("location") == ADMIN + "/login", "%d %s" % (st, h.get("location")))
    st, _, page = req("GET", ADMIN + "/login")
    check("the sign-in page says Kaiko's Ports", st == 200 and b"Kaiko's Ports" in page and b"SvR 2011" not in page)
    check("the API without /svr-admin/ through a proxy -> 403", req("GET", "/api/admin/ports", None, {}, "203.0.113.5")[0] == 403)


def codes(adm):
    """One-time codes: the only way in without a session; wrong, used, cancelled ones refused, then the lockout."""
    st, d = js("POST", BASE + "/api/ports/register", {"id": "sneaky", "name": "Sneaky"}, ip=new_ip())
    check("register without a code -> 403 bad_code", st == 403 and d.get("code") == "bad_code", d.get("error"))
    st, d = js("POST", ADMIN + "/api/admin/ports/code", {"note": "the test port"}, {"Cookie": adm["Cookie"]}, "192.0.2.10")
    check("a code without the CSRF token -> 403", st == 403)
    st, d = js("POST", ADMIN + "/api/admin/ports/code", {"note": "the test port"}, adm, "192.0.2.10")
    code = d.get("code", "")
    check("the admin makes a code", st == 200 and re.fullmatch(r"KP(-[A-Z2-7]{4}){6}", code) is not None)
    st, lst = js("GET", ADMIN + "/api/admin/ports", None, adm, "192.0.2.10")
    check("the list shows it waiting, not the code itself", len(lst.get("codes", [])) == 1 and code not in json.dumps(lst)
          and lst["codes"][0]["note"] == "the test port")
    for bad, why in (({"id": "svr11"}, "bad_id"), ({"id": "Bad Id"}, "bad_id"), ({"id": "../up"}, "bad_id"),
                     ({"id": "api"}, "bad_id"), ({"id": "nul"}, "bad_id"), ({"id": "one", "name": " "}, "bad_name"),
                     ({"id": "one", "picture": "bm8="}, "bad_picture")):
        st, d = js("POST", BASE + "/api/ports/register", dict({"code": code, "name": "Port One"}, **bad), ip=new_ip())
        check("a good code with %s -> 400 %s, the code stays good" % (bad, why), st == 400 and d.get("code") == why)
    st, d = js("POST", BASE + "/api/ports/register", {
        "code": code.lower().replace("-", " "), "id": "one", "name": "Port <b>One</b>\nline", "about": "First",
        "picture": base64.b64encode(PNG).decode()}, ip=new_ip())
    check("the code adds the port (typed loosely: lower case, spaces)", st == 200 and d.get("send") == "/svr/api/reports?port=one"
          and d["port"]["name"] == "Port <b>One</b> line", d)
    st, d = js("POST", BASE + "/api/ports/register", {"code": code, "id": "two", "name": "Two"}, ip=new_ip())
    check("the same code again -> 403", st == 403 and d.get("code") == "bad_code")
    st, d = js("POST", ADMIN + "/api/admin/ports/code", {}, adm, "192.0.2.10")
    st, _ = js("POST", ADMIN + "/api/admin/ports/code/%s/cancel" % d["key"], {}, adm, "192.0.2.10")
    st2, e = js("POST", BASE + "/api/ports/register", {"code": d["code"], "id": "two", "name": "Two"}, ip=new_ip())
    check("a cancelled code -> 403", st == 200 and st2 == 403)
    ip = new_ip()
    tries = [js("POST", BASE + "/api/ports/register", {"code": "KP-%d" % n, "id": "two", "name": "Two"}, ip=ip)[0]
             for n in range(11)]
    check("eleven wrong codes from one address -> 10 x 403, then 429", tries == [403] * 10 + [429], tries)
    st, d = js("POST", ADMIN + "/api/admin/ports/add", {"id": "two", "name": "Port Two"}, adm, "192.0.2.10")
    check("a port added by hand", st == 200 and d.get("ok"))
    st, d = js("POST", ADMIN + "/api/admin/ports/add", {"id": "two", "name": "Port Two"}, adm, "192.0.2.10")
    check("the same id again -> 409", st == 409 and d.get("code") == "id_taken")


def sending(adm, work):
    """Two ports and SvR 2011: each report only where it belongs, everywhere."""
    st, a = post("/api/reports?port=one", report(contact="me@example.com"), [("zip", a_zip()), ("image0", PNG), ("image1", JPG)])
    check("a report to port one", st == 200 and a.get("ok") and a.get("secret"), a)
    st, a2 = post("/api/reports?port=one", report(what="again"), [("zip", a_zip(text="13:00:09 ERROR: cannot open level 77\n"))])
    check("the same error line again -> the same signature, seen 1 before", a2.get("signature") == a.get("signature") and
          a2.get("seen_before") == 1)
    st, b = post("/api/reports?port=two", report(problem="<img src=x onerror=alert(1)>", what="</script><script>alert(2)</script>"))
    check("a report to port two", st == 200)
    st, g = post("/api/reports?port=two", report(kind="suggestion", problem="A photo mode", what="Pause and move the camera."))
    check("a suggestion to port two", st == 200)
    st, s = post("/api/reports", report(app="anthology", what="an Anthology one"))
    check("a report without ?port= is SvR's own store (Anthology: no account needed)", st == 200 and s.get("ok"), s)
    for path, meta in (("/api/reports?port=nope", report()), ("/api/reports?port=svr11", report()), ("/api/reports?port=", report()),
                       ("/api/reports?port=..%2F..", report())):
        st, d = post(path, meta)
        check("%s -> 404 no_such_port" % path, st == 404 and d.get("code") == "no_such_port")
    for path in ("/api/reports/mods/check?port=one", "/api/reports/blocked?port=one"):
        check("%s -> 404 not_offered" % path, js("POST", BASE + path, {}, ip=new_ip())[1].get("code") == "not_offered")

    def rows(p):
        return {r["id"]: r for r in js("GET", ADMIN + p, None, adm, "192.0.2.10")[1].get("reports", [])}
    one, two, svr = (rows(p) for p in ("/api/admin/port/one/reports", "/api/admin/port/two/reports", "/api/admin/reports"))
    check("port one's list has its two, port two's its two, SvR's its one", set(one) == {a["id"], a2["id"]} and
          set(two) == {b["id"], g["id"]} and set(svr) == {s["id"]}, (len(one), len(two), len(svr)))
    check("the error line is the zip's", "cannot open level 12" in one[a["id"]]["signature_line"], one[a["id"]]["signature_line"])
    check("no secret hash in a list", "secret_hash" not in json.dumps([one, two, svr]))
    st, d = js("GET", ADMIN + "/api/admin/port/one/report/" + a["id"], None, adm, "192.0.2.10")
    check("one report's details, no secret hash", st == 200 and d["report"]["contact"] == "me@example.com" and
          "secret_hash" not in d["report"])
    for other, rid in (("two", a["id"]), ("one", b["id"]), ("one", s["id"])):
        check("%s's page can't open %s" % (other, rid[-6:]), js("GET", ADMIN + "/api/admin/port/%s/report/%s" % (other, rid), None,
                                                                adm, "192.0.2.10")[0] == 404)
        st, _ = js("POST", ADMIN + "/api/admin/port/%s/report/%s/delete" % (other, rid), {}, adm, "192.0.2.10")
        check("... nor delete it", st == 404)
    st, h, data = req("GET", ADMIN + "/api/admin/port/one/report/%s/image0.png" % a["id"], None, adm, "192.0.2.10")
    check("its picture: image/png, nosniff", st == 200 and data == PNG and h["content-type"] == "image/png" and
          h.get("x-content-type-options") == "nosniff")
    st, h, data = req("GET", ADMIN + "/api/admin/port/one/report/%s/report.zip" % a["id"], None, adm, "192.0.2.10")
    check("its zip: a download", st == 200 and data[:2] == b"PK" and "attachment" in h.get("content-disposition", ""))
    for name in ("..%2F..%2Findex.jsonl", "index.jsonl", "status.json"):
        check("a file that isn't the report's (%s) -> 404" % name, req(
            "GET", ADMIN + "/api/admin/port/one/report/%s/%s" % (a["id"], name), None, adm, "192.0.2.10")[0] == 404)
    folder = os.path.join(work, "node", "reports")
    check("on the node: ports/one, ports/two, and SvR's index without them", os.path.isfile(os.path.join(
        folder, "ports", "one", "index.jsonl")) and a["id"] not in open(os.path.join(folder, "index.jsonl")).read())
    st, d = js("GET", ADMIN + "/api/admin/ports", None, adm, "192.0.2.10")
    c = {p["id"]: p["counts"] for p in d["ports"]}
    check("the cards' counts", (c["one"]["open"], c["two"]["open"], c["two"]["new_suggestions"], c["svr11"]["open"],
                                c["anthology"]["open"]) == (2, 1, 1, 0, 1), c)
    return a, b, g, s


def answers(adm, a, b, g, s):
    """Marks, questions, receipts, answers and changes - each only through its own port."""
    def mark(port, rid, status, fix=None):
        return js("POST", ADMIN + "/api/admin/port/%s/report/%s/mark" % (port, rid), {"status": status, "fix": fix}, adm,
                  "192.0.2.10")[0]

    def ask(path, *rs):
        return js("POST", BASE + path, {"reports": [{"id": r["id"], "secret": r["secret"]} for r in rs]}, ip=new_ip())[1].get("reports")
    check("marking through the wrong port -> 404", mark("two", a["id"], "done") == 404)
    check("a question to the player", mark("one", a["id"], "needs_info", {"question": "Which level?"}) == 200)
    check("a suggestion answered", mark("two", g["id"], "planned", {"note": "Soon"}) == 200)
    got = ask("/api/reports/status?port=one", a, b, s)
    check("port one's status: its own question, the others unknown", [r["state"] for r in got] == ["needs_info", "unknown", "unknown"]
          and got[0]["question"] == "Which level?", got)
    got = ask("/api/reports/status", a, s)
    check("SvR's status: port one's is unknown there, its own is received", [r["state"] for r in got] == ["unknown", "received"])
    got = ask("/api/reports/status?port=two", g)
    check("the suggestion's answer", got[0]["state"] == "planned" and got[0]["note"] == "Soon")
    st, d = post("/api/reports/reply?port=one", {"id": a["id"], "secret": "wrong", "text": "Level twelve."})
    check("an answer with a wrong secret -> 404", st == 404)
    st, d = post("/api/reports/reply?port=two", {"id": a["id"], "secret": a["secret"], "text": "Level twelve."})
    check("an answer through another port -> 404", st == 404)
    st, d = post("/api/reports/reply?port=one", {"id": a["id"], "secret": a["secret"], "text": "Level twelve."}, [("image0", PNG)])
    check("the player's answer", st == 200, d)
    st, d = post("/api/reports/edit?port=one", {"id": a["id"], "secret": a["secret"], "what": "Also level 13."}, [("image0", JPG)])
    check("the player's change: three pictures now", st == 200 and d.get("pictures") == 3, d)
    st, d = js("GET", ADMIN + "/api/admin/port/one/report/" + a["id"], None, adm, "192.0.2.10")
    check("both in the details", d["report"]["replies"][0]["text"] == "Level twelve." and d["report"]["edits"][0]["what"] == "Also level 13.")
    check("fixed, with its version", mark("one", a["id"], "fixed", {"note": "Found it", "version": "1.0.1"}) == 200 and
          ask("/api/reports/status?port=one", a)[0]["version"] == "1.0.1")


def refusals(adm):
    """What isn't taken, and the limits."""
    for what, meta, files in (
            ("no version", report(version=""), ()), ("an app name with a slash", report(app="a/b"), ()),
            ("a web address", report(what="see https://example.com/x"), ()), ("Spanish", report(what="el juego se cierra cuando entro"), ()),
            ("a zip that isn't one", report(), [("zip", b"hello")]), ("a GIF", report(), [("image0", b"GIF89a....")]),
            ("an unknown part", report(), [("mod0", b"PK")]), ("image9", report(), [("image%d" % n, PNG) for n in range(6)])):
        st, d = post("/api/reports?port=two", meta, files)
        check("%s -> 400" % what, st == 400 and d.get("ok") is False and d.get("code"), d.get("error"))
    st, d = post("/api/reports?port=two", report(), [("zip", b"PK" + os.urandom(16 << 20))])
    check("a 16 MB zip -> 413 (or cut off)", st in (413, 0), st)
    st, d = post("/api/reports?port=two", report(), [("image0", PNG + b"\x00" * (5 << 20))])
    check("a 5 MB+ picture -> 413", st == 413, st)
    st, d = js("POST", BASE + "/api/reports?port=two", b"x", {"Content-Type": "text/plain"}, new_ip())
    check("not multipart -> 400", st == 400)
    st, d = js("POST", BASE + "/api/reports/status?port=two", b"[1]", {}, new_ip())
    check("status with a list -> 400", st == 400)
    ip = new_ip()
    got = [post("/api/reports?port=two", report(), ip=ip)[0] for _ in range(6)]
    check("one address: 5 in 10 minutes, the 6th -> 429", got == [200] * 5 + [429], got)
    check("... but its SvR / Anthology report still goes", post("/api/reports", report(app="anthology"), ip=ip)[0] == 200)
    check("... and one to port one", post("/api/reports?port=one", report(), ip=ip)[0] == 200)

    def edit(pid, **kw):
        return js("POST", ADMIN + "/api/admin/ports/%s/edit" % pid, kw, adm, "192.0.2.10")[0]
    edit("two", day_limit=1)
    st, d = post("/api/reports?port=two", report())
    check("the port's day limit -> 429 port_busy", st == 429 and d.get("code") == "port_busy")
    edit("two", day_limit=300, quota_mb=1)
    st, d = post("/api/reports?port=two", report(), [("zip", a_zip(text="x") + os.urandom(2 << 20))])
    check("past its space -> 507 port_full", st == 507 and d.get("code") == "port_full", d)
    st, d = post("/api/reports?port=one", report(), [("zip", a_zip(text="x") + os.urandom(2 << 20))])
    check("... the other port's still go", st == 200)
    edit("two", quota_mb=1024, paused=True)
    st, d = post("/api/reports?port=two", report())
    check("a paused port -> 403 port_paused", st == 403 and d.get("code") == "port_paused")
    edit("two", paused=False, english_only=False)
    check("english_only off: Spanish goes", post("/api/reports?port=two", report(what="el juego se cierra cuando entro"))[0] == 200)
    st, d = js("GET", BASE + "/api/ports/one", None, {}, new_ip())
    check("GET /api/ports/one: its name and limits, nothing private", st == 200 and d["limits"]["zip"] == 15 << 20 and
          not {"by", "added", "quota_mb", "day_limit"} & set(d))


def pages(adm):
    """The pages: where each address goes, and what a port's name does on them."""
    st, h, page = req("GET", ADMIN + "/", None, adm, "192.0.2.10")
    check("/svr-admin/ is the start page", st == 200 and b'id="cards"' in page)
    nonce = re.search(r"nonce-([\w-]+)'", h.get("content-security-policy", ""))
    check("its script runs by a nonce only, no framing", nonce and ('<script nonce="%s">' % nonce.group(1)).encode() in page and
          h.get("x-frame-options") == "DENY")
    st, _, page = req("GET", ADMIN + "/svr11/", None, adm, "192.0.2.10")
    check("/svr-admin/svr11/ is SvR 2011's dashboard with its token", st == 200 and b'id="tab-discovery"' in page and
          b'name="csrf-token"' in page)
    for p in ("/svr11/api/admin/reports", "/svr11/api/admin/stats", "/svr11/api/admin/settings", "/api/admin/stats"):
        check("GET %s%s with the session -> 200" % (ADMIN, p), req("GET", ADMIN + p, None, adm, "192.0.2.10")[0] == 200)
    st, h, _ = req("GET", ADMIN + "/svr11", None, adm, "192.0.2.10")
    check("/svr-admin/svr11 -> with its slash", st == 303 and h.get("location") == ADMIN + "/svr11/")
    st, h, _ = req("GET", ADMIN + "/svr11/login?e=expired", None, {}, "192.0.2.10")
    check("signed out on SvR 2011's page -> the sign-in", st == 303 and h.get("location") == ADMIN + "/login?e=expired")
    st, _, page = req("GET", ADMIN + "/one/", None, adm, "192.0.2.10")
    check("a port's page; its name escaped", st == 200 and b"<b>One" not in page and b"Port &lt;b&gt;One&lt;/b&gt; line" in page)
    check("a port that isn't there -> 404", req("GET", ADMIN + "/three/", None, adm, "192.0.2.10")[0] == 404)
    st, h, data = req("GET", ADMIN + "/api/admin/ports/svr11/picture", None, adm, "192.0.2.10")
    check("SvR 2011's picture", st == 200 and h["content-type"] == "image/png" and len(data) > 1000)
    check("port one's picture is the one it sent", req("GET", ADMIN + "/api/admin/ports/one/picture", None, adm, "192.0.2.10")[2] == PNG)
    st, d = js("POST", ADMIN + "/api/admin/ports/one/picture", b"GIF89a", adm, "192.0.2.10")
    check("a GIF as a picture -> 400", st == 400)


def cli(work, a, b, s):
    """reports.py on the node's data: plain list as ever, --port one port's, ports."""
    def run(*args):
        r = subprocess.run([sys.executable, os.path.join(HERE, "reports.py"), "--data", os.path.join(work, "node"), *args],
                           capture_output=True, text=True, encoding="utf-8")
        return r.returncode, r.stdout + r.stderr
    plain, anth, one = run("list")[1], run("list", "--anthology")[1], run("--port", "one", "list")[1]
    check("reports.py list: no other port's", a["id"] not in plain and b["id"] not in plain and a["id"] not in anth and s["id"] in anth)
    check("reports.py --port one list: only its own", a["id"] in one and b["id"] not in one and s["id"] not in one)
    check("--port one show", "Level twelve." in run("--port", "one", "show", a["id"])[1])
    check("--port two can't mark port one's", run("--port", "two", "mark", a["id"], "--done")[0] != 0)
    check("--port one marks it", run("--port", "one", "mark", a["id"], "--done")[0] == 0)
    check("ports lists both", "one " in run("ports")[1] and "two " in run("ports")[1])
    check("--port with an unknown id says so", run("--port", "nope", "list")[0] != 0)


def removal(adm, a):
    def post_admin(path, body):
        return js("POST", ADMIN + "/api/admin/ports/" + path, body, adm, "192.0.2.10")
    check("remove without its id typed -> 400", post_admin("one/remove", {"confirm": "two"})[0] == 400)
    check("remove SvR 2011 -> 400", post_admin("svr11/remove", {"confirm": "svr11"})[0] == 400)
    check("a port removed", post_admin("one/remove", {"confirm": "one"})[0] == 200)
    check("... its reports are refused", post("/api/reports?port=one", report())[0] == 404)
    code = post_admin("code", {})[1]["code"]
    st, d = js("POST", BASE + "/api/ports/register", {"code": code, "id": "one", "name": "Someone else"}, ip=new_ip())
    check("a code can't take a removed port's id (and its reports)", st == 409 and d.get("code") == "id_taken")
    check("the admin can bring it back, reports and all", post_admin("add", {"id": "one", "name": "One"})[0] == 200 and
          js("GET", ADMIN + "/api/admin/port/one/report/" + a["id"], None, adm, "192.0.2.10")[0] == 200)


def hand_edit(adm, work):
    """ports.json by hand: read without a restart; a broken file changes nothing and isn't written over."""
    path = os.path.join(work, "core", "ports.json")
    data = json.load(open(path, encoding="utf-8"))
    good = json.dumps(dict(data, ports=data["ports"] + [{"id": "handmade", "name": "By hand"}, {"id": "svr11", "name": "Fake"}]))
    open(path, "w", encoding="utf-8").write(good)
    st, d = js("GET", ADMIN + "/api/admin/ports", None, adm, "192.0.2.10")
    ids = [p["id"] for p in d["ports"]]
    check("a port added in the file shows at once; a reserved id doesn't", "handmade" in ids and ids.count("svr11") == 1, ids)
    open(path, "w", encoding="utf-8").write(good[:-20])
    st, d = js("GET", ADMIN + "/api/admin/ports", None, adm, "192.0.2.10")
    check("a broken file: the last good list, and it says so", "handmade" in [p["id"] for p in d["ports"]] and d["list_broken"])
    st, _ = js("POST", ADMIN + "/api/admin/ports/add", {"id": "late", "name": "Late"}, adm, "192.0.2.10")
    check("... and nothing is written over it", st == 409 and open(path, encoding="utf-8").read() == good[:-20])
    open(path, "w", encoding="utf-8").write(good)
    check("the file mended: changes work again", js("POST", ADMIN + "/api/admin/ports/add", {"id": "late", "name": "Late"}, adm,
                                                     "192.0.2.10")[0] == 200)


class FakeGitHub(http.server.BaseHTTPRequestHandler):
    """Only what issues.py asks for: a repository's issues and comments, with since, pages and the hourly limit."""
    issues, comments, asked, mode = [], [], [], ["ok"]

    def log_message(self, *a):
        pass

    def do_GET(self):
        u = urllib.parse.urlsplit(self.path)
        q = dict(urllib.parse.parse_qsl(u.query))
        self.asked.append((u.path, q, dict(self.headers)))
        status, rows, left = 200, {"message": "no"}, "50"
        if self.mode[0] == "limit":
            status, left = 403, "0"
        elif u.path in ("/repos/kaiko/one/issues", "/repos/kaiko/one/issues/comments"):
            rows = [x for x in (self.comments if u.path.endswith("comments") else self.issues) if x["updated_at"] >= q.get("since", "")]
            n = (int(q["page"]) - 1) * int(q["per_page"])
            rows = sorted(rows, key=lambda x: x["updated_at"], reverse=True)[n:n + int(q["per_page"])]
        else:
            status = 410 if "off" in u.path else 404
        data = json.dumps(rows).encode()
        self.send_response(status)
        for k, v in (("Content-Type", "application/json"), ("Content-Length", str(len(data))), ("X-RateLimit-Remaining", left),
                     ("X-RateLimit-Reset", str(int(time.time()) + 3))):
            self.send_header(k, v)
        self.end_headers()
        self.wfile.write(data)


def iso(back=0):
    return time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(time.time() - back))


def gh_issue(n, title, back, state="open", comments=0, who="player%d", by="NONE", **kw):
    return dict({"number": n, "title": title, "body": "It <b>breaks</b>.", "state": state, "state_reason": None, "comments": comments,
                 "user": {"login": who % n if "%" in who else who}, "author_association": by, "labels": [{"name": "bug"}],
                 "created_at": iso(back + 100), "updated_at": iso(back)}, **kw)


def gh_comment(cid, n, text, by, back):
    return {"id": cid, "issue_url": "http://x/repos/kaiko/one/issues/%d" % n, "body": text, "user": {"login": "c%d" % cid},
            "author_association": by, "created_at": iso(back), "updated_at": iso(back)}


def until(fn, seconds=12):
    end = time.time() + seconds
    while time.time() < end:
        got = fn()
        if got:
            return got
        time.sleep(0.2)
    return None


def elsewhere(adm, work):
    """GitHub's issues and RecompLauncher's reports: copied, kept up to date, shown to the admin only."""
    g = FakeGitHub
    def admin(path, body=None):
        return js("GET" if body is None else "POST", ADMIN + "/api/admin/" + path, body, adm, "192.0.2.10")
    def card(pid):
        return next(p for p in admin("ports")[1]["ports"] if p["id"] == pid)

    check("no repository set: GitHub is never asked", not g.asked)
    g.issues[:] = [gh_issue(n, "Old %d" % n, 90000 + n, "closed") for n in range(10, 160)] + [
        gh_issue(1, "Crash on level 2", 5000, comments=2), gh_issue(2, "Black screen", 6000, comments=1),
        gh_issue(3, "A change", 100, pull_request={"url": "x"}), gh_issue(4, "To do", 7000, who="kaiko", by="OWNER")]
    g.comments[:] = [gh_comment(1, 1, "Which version?", "OWNER", 5500), gh_comment(2, 1, "1.0.2", "NONE", 5000),
                     gh_comment(3, 2, "Fixed in the next one.", "OWNER", 6000)]
    for bad in ("one", "https://example.com/a/b", "a/b/c", "a/..", "../x"):
        check("GitHub set to %s -> 400" % bad, admin("ports/one/edit", {"github": bad})[0] == 400)
    check("RecompLauncher set to nonsense -> 400", admin("ports/one/edit", {"recomp": "a b"})[0] == 400)
    check("a repository's address is taken", admin("ports/one/edit", {"github": "https://github.com/kaiko/one/issues",
          "recomp": "https://recomplauncher.com/game/one-pc"})[0] == 200 and (card("one")["github"], card("one")["recomp"]) == ("kaiko/one", "one-pc"))
    got = until(lambda: (lambda d: d["github"] if d["github"]["checked"] else None)(admin("port/one/issues")[1])) or {"issues": []}
    by = {i["number"]: i for i in got["issues"]}
    check("every issue came, over two pages, without the pull request", len(by) == 153 and 3 not in by, len(by))
    check("a player wrote last -> waiting; we did, or it is ours -> not", [by[n]["waiting"] for n in (1, 2, 4)] == [True, False, False] if 1 in by else False)
    check("its comments, in order", [c["text"] for c in by[1]["comments"]] == ["Which version?", "1.0.2"])
    check("text as it was written (the page shows it as text)", by[1]["body"] == "It <b>breaks</b>.")
    check("no key or cookie goes to GitHub", not any(k.lower() in ("authorization", "cookie") for a in g.asked for k in a[2]))
    e = card("one")["elsewhere"]["github"]
    check("the card: 3 open, 1 waiting", e == {"open": 3, "waiting": 1}, e)
    before = len(g.asked)
    g.issues[-4] = gh_issue(1, "Crash on level 2", 0, "closed", comments=3)
    g.comments.append(gh_comment(4, 1, "Works now.", "NONE", 0))
    now_ = until(lambda: next((i for i in admin("port/one/issues")[1]["github"]["issues"] if i["number"] == 1 and not i["open"]), None))
    check("a closed issue and its new comment follow", now_ and len(now_["comments"]) == 3 and not now_["waiting"])
    check("... by asking only for what changed", all("since" in a[1] for a in g.asked[before:]))
    check("... and the others stay", len(admin("port/one/issues")[1]["github"]["issues"]) == 153)
    for repo, words in (("kaiko/off", "switched off"), ("kaiko/gone", "no public repository")):
        admin("ports/two/edit", {"github": repo})
        check("%s: the page says why" % repo, until(lambda: words in admin("port/two/issues")[1]["github"]["error"]))
    admin("ports/two/edit", {"github": ""})
    check("an empty GitHub field switches it off", admin("port/two/issues")[1]["github"] is None)
    g.mode[0] = "limit"
    check("GitHub's limit: said, the copy stays", until(lambda: (lambda d: d["error"] and d["resting"] and len(d["issues"]) == 153)(
        admin("port/one/issues")[1]["github"])))
    n = len(g.asked)
    time.sleep(2)
    check("... and it isn't asked meanwhile", len(g.asked) == n, len(g.asked) - n)
    g.mode[0] = "ok"
    check("... then it goes on", until(lambda: not admin("port/one/issues")[1]["github"]["error"], 15))

    def push(key, body, ip=None):
        return js("POST", BASE + "/api/ports/recomplauncher", body, {"X-Sync-Key": key}, ip or new_ip())
    row = {"id": 7, "app": "one-pc", "verdict": "issues", "note": "No sound <i>at all</i>", "version": "1.0", "sys": "windows", "specs": "RTX 5080",
           "user": "Sam", "problems": {"sound": "bad"}, "log": True, "when": "2026-12-24T10:00:00Z", "replies": []}
    check("no sync key made: refused", push("", {"reports": [row]})[0] == 403)
    key = admin("ports/sync", {"on": True})[1].get("key", "")
    check("a sync key", key.startswith("RL-") and len(key) > 40)
    check("only its hash is kept", key not in open(os.path.join(work, "core", "ports.json"), encoding="utf-8").read())
    check("a wrong key -> 403", push("RL-wrong", {"reports": [row]})[1].get("code") == "bad_key")
    rows = [row, dict(row, id=8, replies=[{"dev": True, "name": "Kaiko", "text": "Try 1.1", "when": "2026-12-24T11:00:00Z"}]),
            dict(row, id=9, devFixed="next"), dict(row, id=10, note="", problems={}), dict(row, id=11, noReply=True),
            dict(row, id=12, app="other-pc"), {"id": "x"}, "junk"]
    st, d = push(key, {"reports": rows})
    check("the browser's reports are taken, junk left out", st == 200 and d["reports"] == 6, d)
    got = admin("port/one/issues")[1]["recomp"]
    check("port one's own five, each with its state", {r["id"]: r["state"] for r in got["reports"]} == {
        7: "reply", 8: "answered", 9: "fixed", 10: "none", 11: "noreply"}, got["reports"] and [(r["id"], r["state"]) for r in got["reports"]])
    check("the card: 5 reports, 1 waiting", card("one")["elsewhere"]["recomp"] == {"all": 5, "waiting": 1})
    lst = admin("ports")[1]
    check("a game no port has is named", lst["strays"] == [{"app": "other-pc", "reports": 1}], lst["strays"])
    check("an empty or unreadable list doesn't replace the copy", push(key, {"reports": []})[0] == 400 and push(key, {"reports": ["?"]})[0] == 400
          and len(admin("port/one/issues")[1]["recomp"]["reports"]) == 5)
    check("the sync key opens nothing else", req("GET", ADMIN + "/api/admin/ports", None, {"X-Sync-Key": key}, "203.0.113.5")[0] == 401)
    check("too large -> 413", push(key, {"reports": [dict(row, note="x" * (8 << 20))]})[0] in (413, 0))
    ip = new_ip()
    check("wrong keys from one address: the 11th -> 429", [push("RL-no", {}, ip)[0] for _ in range(11)][-1] == 429)
    new = admin("ports/sync", {"on": True})[1]["key"]
    check("a new key ends the old one", push(key, {"reports": [row]})[0] == 403 and push(new, {"reports": rows})[0] == 200)
    check("switched off: refused, the copy stays", admin("ports/sync", {"on": False})[0] == 200 and push(new, {"reports": rows})[0] == 403 and
          len(admin("port/one/issues")[1]["recomp"]["reports"]) == 5)
    st, _, page = req("GET", ADMIN + "/svr11-issues/", None, adm, "192.0.2.10")
    check("SvR 2011's page for them", st == 200 and b'name="only-issues" content="1"' in page and b'name="port" content="svr11"' in page)
    check("... with its RecompLauncher id known already", admin("port/svr11/issues")[1]["recomp"]["app"] == "wwe-svr2011-pc")
    check("a port that isn't there -> 404", admin("port/nope/issues")[0] == 404)
    return key, new


def node_down(adm, node):
    """The storage node gone: the page still opens, ports get a plain answer."""
    node.kill()
    node.wait(10)
    st, d = js("GET", ADMIN + "/api/admin/ports", None, adm, "192.0.2.10")
    check("the node down: the cards without counts, and why", st == 200 and len(d["ports"]) >= 4 and d["error"] and
          d["ports"][0]["counts"] is None, d.get("error"))
    st, d = post("/api/reports?port=one", report())
    check("... the issues from elsewhere still show", js("GET", ADMIN + "/api/admin/port/one/issues", None, adm, "192.0.2.10")[1].get("recomp"))
    check("a report then -> 503 storage_down", st == 503 and d.get("code") == "storage_down", d)


def up(port, path, proc):
    for _ in range(100):
        if proc.poll() is not None:
            return False
        if req("GET", path, port=port)[0]:
            return True
        time.sleep(0.2)
    return False


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--work", required=True, help="a scratch folder (made; its core/ and node/ are deleted at the end)")
    a = ap.parse_args()
    work = os.path.abspath(a.work)
    for d in ("core", "node"):
        if os.path.exists(os.path.join(work, d)):
            raise SystemExit("%s exists already - give an empty folder" % os.path.join(work, d))
        os.makedirs(os.path.join(work, d))
    key = os.path.join(work, "key.txt")
    open(key, "w").write(secrets.token_hex(32))
    subprocess.run([sys.executable, os.path.join(HERE, "server.py"), "--set-admin-password", "--data", os.path.join(work, "core")],
                   input=PASSWORD + "\n", text=True, check=True, stdout=subprocess.DEVNULL)
    github = http.server.ThreadingHTTPServer(("127.0.0.1", GITHUB), FakeGitHub)
    threading.Thread(target=github.serve_forever, daemon=True).start()
    said = {n: open(os.path.join(work, n, "said.txt"), "w") for n in ("core", "node")}  # (aiohttp's tracebacks go there)
    args = [sys.executable, os.path.join(HERE, "server.py"), "--host", "127.0.0.1", "--storage-key", key]
    node = subprocess.Popen(args + ["--role", "storage", "--port", str(NODE), "--data", os.path.join(work, "node"), "--log",
                                    os.path.join(work, "node", "log.txt")], stdout=said["node"], stderr=subprocess.STDOUT)
    core = subprocess.Popen(args + ["--role", "core", "--port", str(CORE), "--data", os.path.join(work, "core"), "--base", BASE,
                                    "--storage-url", "http://127.0.0.1:%d" % NODE, "--log", os.path.join(work, "core", "log.txt")],
                            stdout=said["core"], stderr=subprocess.STDOUT, env=dict(
                                os.environ, SVR2011_GITHUB_API="http://127.0.0.1:%d" % GITHUB, SVR2011_GITHUB_EVERY="1", SVR2011_GITHUB_TICK="0.3"))
    try:
        if not (up(NODE, "/__health", node) and up(CORE, "/__health", core)):
            raise SystemExit("the private servers didn't start (see the logs in %s)" % work)
        access()
        adm, st, _ = sign_in("192.0.2.10")
        check("signed in", st == 200 and adm["X-CSRF-Token"])
        codes(adm)
        got = sending(adm, work)
        answers(adm, *got)
        pages(adm)
        refusals(adm)
        cli(work, got[0], got[1], got[3])
        removal(adm, got[0])
        keys = elsewhere(adm, work)
        hand_edit(adm, work)
        node_down(adm, node)
        for name in ("core", "node"):
            log = "".join(open(os.path.join(work, name, f), encoding="utf-8", errors="replace").read() for f in ("log.txt", "said.txt"))
            check("no traceback in the %s's log" % name, "Traceback" not in log)
            check("no one-time code in the %s's log" % name, not re.search(r"KP(-[A-Z2-7]{4}){6}", log))
            check("no sync key in the %s's log" % name, not any(k in log for k in keys))
    finally:
        for p in (core, node):
            if p.poll() is None:
                p.kill()
                p.wait(10)
        for f in said.values():
            f.close()
        if not fails:
            for d in ("core", "node"):
                shutil.rmtree(os.path.join(work, d), ignore_errors=True)
            os.remove(key)
    print("\n%d checks, %d failed" % (count[0], len(fails)) + "".join("\n  FAIL " + f for f in fails))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
