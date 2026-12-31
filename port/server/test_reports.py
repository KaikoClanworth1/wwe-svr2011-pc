"""Checks POST /api/reports and the dashboard's report routes against a running private server
(never the live one): py test_reports.py --url http://127.0.0.1:8495 --node-data <the node's --data>

The server needs --local-admin (the dashboard routes from this PC). Each request gives its own X-Forwarded-For
(from loopback the server takes it as the sender), so the rate limit is tested on one address only."""
import argparse
import io
import json
import os
import secrets
import struct
import subprocess
import sys
import urllib.error
import urllib.request
import zipfile
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import reports  # noqa: E402

FAILS = []


def check(what, ok):
    print(("ok   " if ok else "FAIL ") + what)
    if not ok:
        FAILS.append(what)


def png(w=4, h=3):
    raw = b"".join(b"\x00" + b"\x80\x20\x20" * w for _ in range(h))
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + \
        chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b"")


JPG = b"\xff\xd8\xff\xe0" + b"\x00" * 64 + b"\xff\xd9"


import datetime  # noqa: E402

CRASH_NAME = "crashes/crash_%s.txt" % datetime.datetime.now().strftime("%Y%m%d_%H%M%S")  # (dated: it counts)


def report_zip(crash=None, log=None):
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w") as z:
        z.writestr("system.txt", "Windows 10.0.19045\n")
        if crash:
            z.writestr(CRASH_NAME, crash)
        if log:
            z.writestr("logs/svr2011.log", log)
    return out.getvalue()


def multipart(parts):
    boundary = "----svr" + secrets.token_hex(8)
    body = io.BytesIO()
    for part in parts:  # ((name, data, type), or (name, file name, type, data))
        name, filename, ctype, data = part if len(part) == 4 else (part[0], part[0], part[2], part[1])
        body.write(("--%s\r\nContent-Disposition: form-data; name=\"%s\"; filename=\"%s\"\r\nContent-Type: %s\r\n\r\n" %
                    (boundary, name, filename, ctype)).encode())
        body.write(data)
        body.write(b"\r\n")
    body.write(("--%s--\r\n" % boundary).encode())
    return body.getvalue(), "multipart/form-data; boundary=" + boundary


def post(url, meta, zip_bytes=None, images=(), ip=None, raw_parts=None, token=None):
    parts = raw_parts if raw_parts is not None else (
        [("report", json.dumps(meta).encode(), "application/json")] +
        ([("zip", zip_bytes, "application/zip")] if zip_bytes is not None else []) +
        [("image%d" % n, img, "image/png") for n, img in enumerate(images)])
    body, ctype = multipart(parts)
    r = urllib.request.Request(url + "/api/reports", data=body, method="POST",
                               headers=dict({"Content-Type": ctype, "X-Forwarded-For": ip or "10.9.%d.%d" % (
                                   secrets.randbelow(250), secrets.randbelow(250))},
                                   **({"Authorization": "Bearer " + token} if token else {})))
    try:
        with urllib.request.urlopen(r, timeout=120) as f:
            return f.status, json.loads(f.read())
    except urllib.error.HTTPError as e:
        try:
            return e.code, json.loads(e.read())
        except ValueError:
            return e.code, {}


def get(url, path):
    try:
        with urllib.request.urlopen(url + path, timeout=60) as f:
            return f.status, f.read()
    except urllib.error.HTTPError as e:
        return e.code, b""


def meta(**kw):
    m = {"format": 1, "app": "launcher", "version": "2.1.5", "platform": "windows", "os": "10.0.19045",
         "problem": "Crash", "happens": "every time", "what": "It closed when I pressed Play.",
         "before": "Installed a mod.", "contact": ""}
    m.update(kw)
    return m


def post_json(url, path, body, token=None):
    headers = {"Content-Type": "application/json"}
    if token:
        headers["Authorization"] = "Bearer " + token
    r = urllib.request.Request(url + path, data=json.dumps(body).encode(), method="POST", headers=headers)
    try:
        with urllib.request.urlopen(r, timeout=60) as f:
            return f.status, json.loads(f.read() or b"{}")
    except urllib.error.HTTPError as e:
        try:
            return e.code, json.loads(e.read() or b"{}")
        except ValueError:
            return e.code, {}


def reply(url, rid, secret, text, images=(), ip=None, token=None):
    parts = [("report", json.dumps({"id": rid, "secret": secret, "text": text}).encode(), "application/json")]
    parts += [("image%d" % n, img, "image/png") for n, img in enumerate(images)]
    body, ctype = multipart(parts)
    headers = {"Content-Type": ctype, "X-Forwarded-For": ip or "10.9.%d.%d" % (secrets.randbelow(250),
                                                                               secrets.randbelow(250))}
    if token:
        headers["Authorization"] = "Bearer " + token
    r = urllib.request.Request(url + "/api/reports/reply", data=body, method="POST", headers=headers)
    try:
        with urllib.request.urlopen(r, timeout=60) as f:
            return f.status, json.loads(f.read() or b"{}")
    except urllib.error.HTTPError as e:
        try:
            return e.code, json.loads(e.read() or b"{}")
        except ValueError:
            return e.code, {}


def edit(url, rid, secret, what="", before="", contact="", images=(), ip=None, token=None):
    parts = [("report", json.dumps({"id": rid, "secret": secret, "what": what, "before": before,
                                    "contact": contact}).encode(), "application/json")]
    parts += [("image%d" % n, img, "image/png") for n, img in enumerate(images)]
    body, ctype = multipart(parts)
    headers = {"Content-Type": ctype, "X-Forwarded-For": ip or "10.8.%d.%d" % (secrets.randbelow(250),
                                                                               secrets.randbelow(250))}
    if token:
        headers["Authorization"] = "Bearer " + token
    r = urllib.request.Request(url + "/api/reports/edit", data=body, method="POST", headers=headers)
    try:
        with urllib.request.urlopen(r, timeout=60) as f:
            return f.status, json.loads(f.read() or b"{}")
    except urllib.error.HTTPError as e:
        try:
            return e.code, json.loads(e.read() or b"{}")
        except ValueError:
            return e.code, {}


def flagged_word(url):
    """A word the server's saved name list flags (found through the dashboard's tester), or None."""
    for line in json.loads(get(url, "/api/admin/names")[1] or b"{}").get("words", [])[:40]:
        w = "".join(ch for ch in str(line).lower() if "a" <= ch <= "z")
        if len(w) >= 4 and not post_json(url, "/api/admin/names/test", {"text": w})[1].get("passes", True):
            return w
    return None


def edits(url, node_data, r1, r2):
    """The sender's "Edit / add pictures": POST /api/reports/edit - more text, a new contact, pictures (5 in all),
    kept as a history beside the report as it was sent; closed reports refuse it."""
    def state(r):
        return (post_json(url, "/api/reports/status", {"reports": [{"id": r["id"], "secret": r["secret"]}]})[1]
                .get("reports") or [{}])[0]
    one = state(r1)
    check("status: no edits, its 2 pictures, editable (%s)" % one,
          one.get("edits") == 0 and one.get("pictures") == 2 and one.get("editable") is True)
    st, d = edit(url, r1["id"], "wrong", what="more")
    check("edit: a wrong secret -> 404", st == 404)
    st, d = edit(url, r1["id"], r1["secret"])
    check("edit: nothing to add -> 400 (%s)" % d.get("error"), st == 400)
    st, d = edit(url, r1["id"], r1["secret"], what="It also happens in the Cell.", before="I had changed the arena.",
                 contact="discord: tester", images=[png(), png(5, 4)])
    check("edit: text, contact and 2 pictures -> 200, 4 pictures now (%s)" % d,
          st == 200 and d.get("ok") and d.get("edits") == 1 and d.get("pictures") == 4)
    st, d = edit(url, r1["id"], r1["secret"], images=[png(), png()])
    check("edit: 2 more pictures would make 6 -> 409 (%s)" % d.get("error"), st == 409 and "5 pictures" in d.get("error", ""))
    st, d = edit(url, r1["id"], r1["secret"], images=[png(6, 2)])
    check("edit: the 5th picture -> 200 (%s)" % d, st == 200 and d.get("edits") == 2 and d.get("pictures") == 5)
    folder = os.path.join(node_data, "reports", reports._day(r1["id"]), r1["id"])
    log = [json.loads(l) for l in open(os.path.join(folder, "edits.jsonl"), encoding="utf-8")]
    check("edits.jsonl: both changes, their pictures on disk (%s)" % [sorted(e) for e in log],
          len(log) == 2 and log[0]["what"] == "It also happens in the Cell." and log[0]["before"] == "I had changed the arena."
          and log[0]["contact"] == "discord: tester" and log[0]["images"] == ["edit0_0.png", "edit0_1.png"]
          and log[1]["images"] == ["edit1_0.png"] and "what" not in log[1]
          and all(os.path.isfile(os.path.join(folder, n)) for n in ("edit0_0.png", "edit0_1.png", "edit1_0.png")))
    rec = json.load(open(os.path.join(folder, "report.json"), encoding="utf-8"))
    check("report.json: as it was sent", rec["what"] == "It closed when I pressed Play." and len(rec["images"]) == 2)
    one = state(r1)
    check("status: 2 edits, 5 pictures (%s)" % one, one.get("edits") == 2 and one.get("pictures") == 5)
    rows = json.loads(get(url, "/api/admin/reports")[1])["reports"]
    row = next((x for x in rows if x["id"] == r1["id"]), {})
    check("the dashboard's list: edits 2 and when (%s %s)" % (row.get("edits"), row.get("edited")),
          row.get("edits") == 2 and len(row.get("edited", "")) == 19)
    st, body = get(url, "/api/admin/report/%s/edits.jsonl" % r1["id"])
    check("the dashboard reads the changes", st == 200 and b"in the Cell" in body)
    st, body = get(url, "/api/admin/report/%s/edit0_1.png" % r1["id"])
    check("the dashboard shows an added picture", st == 200 and body == png(5, 4))
    import subprocess
    cli = [sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), "reports.py"), "--data", node_data]
    out = subprocess.run(cli + ["show", r1["id"]], capture_output=True, text=True).stdout
    check("reports.py show: the edits", "edit 1 (" in out and "It also happens in the Cell." in out
          and "edit1_0.png" in out and "discord: tester" in out)
    out = subprocess.run(cli + ["list"], capture_output=True, text=True).stdout
    check("reports.py list: + 2 edit(s)", any(l.startswith(r1["id"]) and "+ 2 edit(s)" in l for l in out.splitlines()))
    bad = flagged_word(url)
    if bad:
        st, d = edit(url, r1["id"], r1["secret"], before="you are a %s" % bad)
        check("edit: the name filter refuses a flagged word (%s)" % d.get("error"), st == 400)
    # closed: done (and duplicate) refuse changes; open again, they take them
    mark(url, r1["id"], "done")
    st, d = edit(url, r1["id"], r1["secret"], what="once more")
    check("edit: done -> 409 (%s)" % d.get("error"), st == 409)
    check("status: done, not editable", state(r1).get("editable") is False)
    mark(url, r1["id"], "looking")
    # rate limit: 5 changes in 10 minutes from one address
    ip = "10.252.%d.%d" % (secrets.randbelow(250), secrets.randbelow(250))
    codes = [edit(url, r2["id"], r2["secret"], what="note %d" % n, ip=ip)[0] for n in range(6)]
    check("edit: 5 from one address, the 6th 429 (%s)" % codes, codes == [200] * 5 + [429])


def mark(url, rid, status, fix=None):
    return post_json(url, "/api/admin/report/%s/mark" % rid, {"status": status, "fix": fix})


def receipts(url, node_data, r1, r2, ver):
    """The senders' side: a secret per report, POST /api/reports/status, needs-info questions and replies."""
    check("a receipt: a secret in the answer, not stored as it is",
          len(r1.get("secret", "")) >= 20 and r1["secret"] != r2.get("secret"))
    day = "%s-%s-%s" % (r1["id"][0:4], r1["id"][4:6], r1["id"][6:8])
    text = open(os.path.join(node_data, "reports", day, r1["id"], "report.json"), encoding="utf-8").read()
    check("report.json: the secret's hash only", r1["secret"] not in text and "secret_hash" in text)
    st, d = post_json(url, "/api/reports/status", {"reports": [{"id": r1["id"], "secret": r1["secret"]},
                                                                {"id": r2["id"], "secret": "wrong"},
                                                                {"id": "20990101-000000-abcdef", "secret": "x"}]})
    rows = {x["id"]: x for x in d.get("reports", [])}
    check("status: the right secret -> received (%s)" % rows.get(r1["id"]),
          st == 200 and rows.get(r1["id"], {}).get("state") == "received")
    check("status: a wrong secret or no such report -> unknown, nothing else said",
          rows.get(r2["id"]) == {"id": r2["id"], "state": "unknown"} and
          rows.get("20990101-000000-abcdef") == {"id": "20990101-000000-abcdef", "state": "unknown"})
    one = rows.get(r1["id"], {})
    check("status: only the public fields (%s)" % sorted(one),
          set(one) <= {"id", "state", "received", "app", "problem", "what", "note", "version", "question", "date",
                       "replies", "from_account", "edits", "pictures", "editable", "kind"}
          and "contact" not in one and "signature" not in one)
    st, d = post_json(url, "/api/reports/status", {"reports": "nope"})
    check("status: not a list -> 400", st == 400)
    # a reply before any question: refused
    st, d = reply(url, r1["id"], r1["secret"], "here is more")
    check("reply: not asked yet -> 409 (%s)" % d.get("error"), st == 409)
    # the question (dashboard / reports.py mark --needs-info)
    st, d = mark(url, r1["id"], "needs_info", {"question": "Which arena was it?"})
    check("mark needs_info with a question: 200", st == 200)
    st, d = mark(url, r1["id"], "needs_info", {"question": ""})
    check("mark needs_info without a question: refused", st == 404)
    st, d = post_json(url, "/api/reports/status", {"reports": [{"id": r1["id"], "secret": r1["secret"]}]})
    one = (d.get("reports") or [{}])[0]
    check("status: needs_info with the question (%s)" % one,
          one.get("state") == "needs_info" and one.get("question") == "Which arena was it?" and one.get("replies") == 0)
    st, d = reply(url, r1["id"], "wrong", "an answer")
    check("reply: a wrong secret -> 404", st == 404)
    st, d = reply(url, r1["id"], r1["secret"], "", [])
    check("reply: empty -> 400", st == 400)
    st, d = reply(url, r1["id"], r1["secret"], "It was the RAW arena, after a ladder match.", [png()])
    check("reply: the answer with a picture -> 200 (%s)" % d, st == 200 and d.get("ok"))
    st, d = post_json(url, "/api/reports/status", {"reports": [{"id": r1["id"], "secret": r1["secret"]}]})
    one = (d.get("reports") or [{}])[0]
    check("status: replied, one answer (%s)" % one, one.get("state") == "replied" and one.get("replies") == 1)
    folder = os.path.join(node_data, "reports", day, r1["id"])
    got = [json.loads(l) for l in open(os.path.join(folder, "replies.jsonl"), encoding="utf-8")]
    check("replies.jsonl: the text and its picture", got and got[0]["text"].startswith("It was the RAW arena")
          and got[0]["images"] == ["reply0_0.png"] and os.path.isfile(os.path.join(folder, "reply0_0.png")))
    st, body = get(url, "/api/admin/report/%s/replies.jsonl" % r1["id"])
    check("the dashboard reads the answers", st == 200 and b"RAW arena" in body)
    st, d = mark(url, r1["id"], "replied")
    check("replied: only a player's answer sets it", st == 404)
    # fixed: the note and version
    st, d = mark(url, r1["id"], "fixed", {"note": "Ladder matches in RAW no longer crash.", "version": "2.1.9"})
    st, d = post_json(url, "/api/reports/status", {"reports": [{"id": r1["id"], "secret": r1["secret"]}]})
    one = (d.get("reports") or [{}])[0]
    check("status: fixed with the note and version (%s)" % one, one.get("state") == "fixed"
          and one.get("note") == "Ladder matches in RAW no longer crash." and one.get("version") == "2.1.9")
    st, d = reply(url, r1["id"], r1["secret"], "more")
    check("reply: once fixed -> 409", st == 409)
    st, d = mark(url, r1["id"], "looking")
    st, d = post_json(url, "/api/reports/status", {"reports": [{"id": r1["id"], "secret": r1["secret"]}]})
    check("status: looking", (d.get("reports") or [{}])[0].get("state") == "looking")
    # the dashboard's list: no secret hashes, the question / answers count
    st, body = get(url, "/api/admin/reports")
    check("the dashboard's list: no secret hashes", st == 200 and b"secret_hash" not in body)
    # the name filter on answers
    mark(url, r2["id"], "needs_info", {"question": "Again?"})
    bad = None  # (a word the saved list flags, found through the dashboard's tester)
    for line in json.loads(get(url, "/api/admin/names")[1] or b"{}").get("words", [])[:40]:
        w = "".join(ch for ch in str(line).lower() if "a" <= ch <= "z")
        if len(w) >= 4 and not post_json(url, "/api/admin/names/test", {"text": w})[1].get("passes", True):
            bad = w
            break
    if bad:
        st, d = reply(url, r2["id"], r2["secret"], "you are a %s" % bad)
        check("reply: the name filter refuses a flagged word (%s)" % d.get("error"), st == 400)
    # rate limit: 5 answers in 10 minutes from one address
    ip = "10.251.%d.%d" % (secrets.randbelow(250), secrets.randbelow(250))
    codes = [reply(url, r2["id"], r2["secret"], "answer %d" % n, ip=ip)[0] for n in range(6)]
    check("reply: 5 at most per report (%s)" % codes, codes[:5] == [200] * 5 and codes[5] in (409, 429))


# (the same list in launcher/report_urls.h's and ReportSend.hasUrl's checks)
URLS = ["http://x.y", "https://example.com/a", "HTTPS://A.B", "ftp://files.host/x", "see https://x.y now", "www.foo.bar",
        "WWW.FOO.COM", "discord.gg/abc", "discord.gg", "Discord.gg/abc", "dsc.gg/x", "join discord.gg/abc please",
        "youtube.com/watch?v=1", "youtu.be/abc", "bit.ly/x", "t.me/foo", "example.co.uk", "mysite.app/path", "see:imgur.com",
        "(imgur.com/a)", "imgur.com.", "DISCORD.GG/ABC", "my-site.net"]
NOT_URLS = ["", "v2.1.9", "2.1.10", "1.2.3", "1.2.3.4", "movie.mp4", "pac/m.pac", "SaveData.dat", "foo.zip", "foo.mov", "svr2011.exe",
            "logs/svr2011_1.log", "C:\\Games\\foo.com", "C://Users/me", "me@gmail.com", "mail me: name.last@mail.gmail.com",
            "discord: tester", ".NET", "the game.It crashed", "the game.Net play broke", "System.Net.Sockets", "Mods/foo.app",
            "mysite.app", "game.py", "crashed...then", "U.S.A", "e.g. this", "i.e.", "a.k.a", "Mr.T", "1.5x", "report.md",
            "shader.gl", "script.gd", "my_game.com", "What happened: it crashed. Then it closed."]


def urls(url, r1):
    """No web addresses in what players write: the rule, the sends, the edits and the answers."""
    check("has_url: web addresses (missed: %s)" % [u for u in URLS if not reports.has_url(u)],
          all(reports.has_url(u) for u in URLS))
    check("has_url: file names, versions, e-mail (caught: %s)" % [u for u in NOT_URLS if reports.has_url(u)],
          not any(reports.has_url(u) for u in NOT_URLS))
    no = "Please dont add urls to bug reports"
    for field in ("what", "before", "contact"):
        st, d = post(url, meta(**{field: "see discord.gg/abc"}), ip="203.0.113.71")
        check("a report with a url in %s -> 400 and our words (%s)" % (field, d.get("error")), st == 400 and d.get("error") == no)
    st, d = post(url, meta(kind="suggestion", problem="An idea", what="like on https://x.y"), ip="203.0.113.71")
    check("a suggestion with a url -> 400, says suggestions (%s)" % d.get("error"),
          st == 400 and d.get("error") == "Please dont add urls to suggestions")
    st, d = post(url, meta(what="movie.mp4 in pac/m.pac on v2.1.9 (SaveData.dat, 1.2.3)", contact="me@gmail.com"), ip="203.0.113.71")
    check("a report with file names, a version, an e-mail -> taken (%s)" % d.get("id"), st == 200 and d.get("id"))
    st, d = edit(url, r1["id"], r1["secret"], what="look at www.foo.bar", ip="203.0.113.72")
    check("an edit with a url -> 400 (%s)" % d.get("error"), st == 400 and d.get("error") == no)
    st, d = edit(url, r1["id"], r1["secret"], contact="discord.gg/abc", ip="203.0.113.72")
    check("an edit's contact with a url -> 400", st == 400 and d.get("error") == no)
    st, d = reply(url, r1["id"], r1["secret"], "see http://x.y", ip="203.0.113.73")
    check("an answer with a url -> 400 (%s)" % d.get("error"), st == 400 and d.get("error") == no)


# English only (report_english.py): made-up texts, not players'.
ENGLISH = ["", "ok", "1v1", "main menu", "black screen", "crashed during match", "Texture replace option",
           "Mod Maker support more format import like OBJ XPS MMD DAE", "CAW crash RTWM week 12",
           "DLC superstars missing after update 2.2.6", "Hell in a Cell door wont open",
           "Alberto Del Rio's entrance crashes the game", "La Parka mod has no face texture", "Sin Cara finisher freezes",
           "Rey Mysterio 619 not working", "Los Guerreros tag team entrance", "Café arena mod, Señor Benjamin",
           "game freezes at the loading screen when I pick Edge vs Kane", "don’t know why it froze",
           "M O D D E D  SvR 2011", "the game crashed.\nEl juego se cerró.\nIt happens every time I play a match."]
NOT_ENGLISH = ["se cerro", "el juego se cierra cuando entro al menu de creacion", "Error en editar movimientos",
               "No puedo jugar online, se queda cargando", "o jogo fecha quando eu entro na partida",
               "le jeu plante quand je lance un combat", "il gioco si blocca dopo la entrata del lottatore",
               "das Spiel stürzt ab wenn ich ein Match starte", "game nya keluar sendiri setelah pertandingan",
               "hindi gumagana ang laro pag naglalaro ako online", "bhai game crash ho raha hai match ke baad",
               "игра вылетает после матча", "اللعبة تتوقف بعد المباراة", "比赛结束后游戏崩溃", "เกมค้างหลังจากจบแมตช์",
               "ゲームがクラッシュします", "EL JUEGO SE CIERRA"]


def english_rule():
    """The rule on made-up texts (offline), and the clients' copies written from report_english.py."""
    import report_english
    check("is_english: English, names, game words pass (refused: %s)" % [t for t in ENGLISH if not reports.is_english(t)],
          all(reports.is_english(t) for t in ENGLISH))
    check("is_english: other languages and scripts refused (passed: %s)" % [t for t in NOT_ENGLISH if reports.is_english(t)],
          not any(reports.is_english(t) for t in NOT_ENGLISH))
    for rel, text in ((report_english.C_PATH, report_english.c_header()),
                      (report_english.JAVA_PATH, report_english.java_class())):
        try:
            with open(report_english._here(rel), encoding="utf-8", newline="") as f:
                same = f.read() == text
        except OSError:
            same = False
        check("%s is as report_english.py writes it (else: py report_english.py --write)" % os.path.basename(rel), same)


def english(url, r1):
    """English only: the sends, the suggestions, the edits and the answers (the server is the gate: old clients)."""
    no, no_s = "Please write your report in English.", "Please write your suggestion in English."
    for field in ("what", "before"):
        st, d = post(url, meta(**{field: "el juego se cierra cuando entro al menu"}), ip="203.0.113.81")
        check("a report in Spanish in %s -> 400 and our words (%s)" % (field, d.get("error")), st == 400 and d.get("error") == no)
    st, d = post(url, meta(what="игра вылетает после матча"), ip="203.0.113.81")
    check("a report in Russian -> 400 (%s)" % d.get("error"), st == 400 and d.get("error") == no)
    st, d = post(url, meta(kind="suggestion", problem="Nuevo modo de juego para crear luchadores",
                           what="Add a create-a-weapon mode, please."), ip="203.0.113.81")
    check("a suggestion with a Spanish title -> 400, says suggestion (%s)" % d.get("error"), st == 400 and d.get("error") == no_s)
    st, d = post(url, meta(what="Sin Cara's entrance crashes the game", before="Picked La Parka, Del Rio. Café arena."),
                 ip="203.0.113.81")
    check("a report in English with Spanish names -> taken (%s)" % (d.get("id") or d.get("error")), st == 200 and d.get("id"))
    st, d = post(url, meta(problem="El juego se cierra", what="It closed when I pressed Play."), ip="203.0.113.81")
    check("a report's picked problem isn't checked (only the text) -> taken (%s)" % (d.get("id") or d.get("error")),
          st == 200 and d.get("id"))
    st, d = edit(url, r1["id"], r1["secret"], what="el juego se cierra otra vez", ip="203.0.113.82")
    check("an edit in Spanish -> 400 (%s)" % d.get("error"), st == 400 and d.get("error") == no)
    st, d = edit(url, r1["id"], r1["secret"], before="o jogo fecha quando eu entro na partida", ip="203.0.113.82")
    check("an edit's before in Portuguese -> 400 (%s)" % d.get("error"), st == 400 and d.get("error") == no)
    st, d = reply(url, r1["id"], r1["secret"], "No puedo jugar online, se queda cargando", ip="203.0.113.83")
    check("an answer in Spanish -> 400 (%s)" % d.get("error"), st == 400 and d.get("error") == no)


def who(url, node_data):
    """Who sent it: the online account, else the contact (the sender's last change too), else anonymous."""
    def row(rid):
        return next((x for x in json.loads(get(url, "/api/admin/reports")[1])["reports"] if x["id"] == rid), {})
    st, a = post(url, meta(problem="Crash", what="who: a contact", contact="discord: whotest"), ip="203.0.113.74")
    st, b = post(url, meta(problem="Crash", what="who: nobody", contact=""), ip="203.0.113.74")
    check("who: the contact (%s)" % row(a["id"]).get("who"), row(a["id"]).get("who") == "discord: whotest")
    check("who: nobody said -> anonymous (%s)" % row(b["id"]).get("who"), row(b["id"]).get("who") == "anonymous")
    st, _ = edit(url, b["id"], b["secret"], contact="discord: whotest", ip="203.0.113.75")
    check("who: the sender's edit counts (%s)" % row(b["id"]).get("who"), st == 200 and row(b["id"]).get("who") == "discord: whotest")
    cli = [sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), "reports.py"), "--data", node_data]
    out = subprocess.run(cli + ["list", "--who", "DISCORD: whotest"], capture_output=True, text=True, encoding="utf-8").stdout
    check("reports.py list --who: that person's two, with the name (%s)" % out.strip()[:90],
          a["id"] in out and b["id"] in out and "discord: whotest" in out and len(out.strip().splitlines()) == 2)
    check("the receipts' answer has no contact or who", all(k not in post_json(url, "/api/reports/status", {"reports": [
        {"id": a["id"], "secret": a["secret"]}]})[1]["reports"][0] for k in ("contact", "who")))


def anthology(url, node_data):
    """SvR Anthology's apps go in, keep their app name and receipts, and `list` keeps them apart from the port's."""
    st, a = post(url, meta(app="anthology", version="1.0.0", problem="Crash", what="anthology pc"), ip="203.0.113.76")
    st2, b = post(url, meta(app="anthology-android", version="1.0.0", problem="Crash", what="anthology phone"), ip="203.0.113.76")
    st3, c = post(url, meta(problem="Crash", what="the port's own"), ip="203.0.113.76")
    check("anthology: both apps taken", st == 200 and st2 == 200 and st3 == 200)
    check("anthology: a third app refused", post(url, meta(app="anthology-x"), ip="203.0.113.77")[0] == 400)
    rows = {x["id"]: x for x in json.loads(get(url, "/api/admin/reports")[1])["reports"]}
    check("anthology: the rows keep their app", rows[a["id"]]["app"] == "anthology" and rows[b["id"]]["app"] == "anthology-android")
    got = post_json(url, "/api/reports/status", {"reports": [{"id": a["id"], "secret": a["secret"]}]})[1]["reports"]
    check("anthology: its receipt works", got and got[0]["state"] == "received")
    cli = [sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), "reports.py"), "--data", node_data, "list"]
    run = lambda *x: subprocess.run(cli + list(x), capture_output=True, text=True, encoding="utf-8").stdout
    plain, only = run(), run("--anthology")
    check("anthology: list leaves them out", a["id"] not in plain and b["id"] not in plain and c["id"] in plain)
    check("anthology: list --anthology has only them", a["id"] in only and b["id"] in only and c["id"] not in only)


def set_setting(url, key, value):
    st, d = post_json(url, "/api/admin/settings", {key: value})
    assert st == 200 and d.get("ok"), ("settings", key, st, d)


def accounts(url, node_data):
    """reports_need_account (2.2.1): a signed-in account and a Discord name; older clients told to update. The
    server under test needs --test-open-accounts (a private one on 127.0.0.1)."""
    set_setting(url, "reports_need_account", "on")
    name, password = "rep" + secrets.token_hex(4), "pw-" + secrets.token_hex(6)
    st, d = post_json(url, "/api/register", {"name": name, "password": password})
    token = d.get("token", "")
    check("a test account (%s, %d)" % (name, st), st == 200 and token)
    ip = lambda: "198.51.100.%d" % secrets.randbelow(250)
    good = dict(version="2.2.1", contact="Tester_1.ok")
    st, r = post(url, meta(version="2.2.0", contact="tester"), ip=ip(), token=token)
    check("2.2.0: 426 update_needed, the text says everything (%s)" % r.get("error"),
          st == 426 and r.get("code") == "update_needed" and "2.2.1" in r.get("error", "")
          and "Discord" in r.get("error", "") and "sign in" in r.get("error", ""))
    st, r = post(url, meta(version="2.1.5"), ip=ip())
    check("2.1.5 without an account: the update answer too", st == 426)
    st, r = post(url, meta(**good), ip=ip())
    check("2.2.1 signed out: 401 sign_in_needed (%s)" % r.get("error"), st == 401 and r.get("code") == "sign_in_needed")
    st, r = post(url, meta(**good), ip=ip(), token="not-a-token")
    check("an ended sign-in: 401", st == 401 and r.get("code") == "sign_in_needed")
    for bad in ("", "@tester", "a", "x" * 33, "two words", "dots..here", "discord.gg/abc", "https://x.io/u"):
        st, r = post(url, meta(version="2.2.1", contact=bad), ip=ip(), token=token)
        check("Discord name %r: 400 (%s)" % (bad, r.get("error")), st == 400 and r.get("code") in (
            "discord_needed", None) and not r.get("ok"))
    st, r = post(url, meta(**good), ip=ip(), token=token)
    check("2.2.1 signed in with a Discord name: 200", st == 200 and r.get("ok"))
    h = "ab" * 32
    st, d = post_json(url, "/api/reports/mods/check", {"mods": [{"hash": h, "size": 10}]})
    check("mods check signed out: none asked for (%s)" % d, st == 200 and d.get("missing") == [] and d.get("mods_off"))
    st, d = post_json(url, "/api/reports/mods/check", {"mods": [{"hash": h, "size": 10}]}, token=token)
    check("mods check signed in: asked for as before", st == 200 and d.get("missing") == [h])
    st, s = post(url, meta(version="2.2.1-dev", contact="tester_dev", kind="suggestion", problem="An idea"),
                 ip=ip(), token=token)
    check("a dev version and a suggestion: 200 (%s)" % s, st == 200 and s.get("ok"))
    st, x = post(url, meta(version="2.2.1", contact="tester", kind="suggestion", problem="An idea"), ip=ip())
    check("a suggestion signed out: 401", st == 401)
    st, an = post(url, meta(version="1.0.3", app="anthology", contact=""), ip=ip())
    check("SvR Anthology's apps: not gated (%d)" % st, st == 200)
    rows = [json.loads(l) for l in open(os.path.join(node_data, "reports", "index.jsonl"), encoding="utf-8")]
    row = next((x for x in rows if x.get("id") == r.get("id")), {})
    check("stored: the account and the Discord name, lower case (%s / %s)" % (row.get("account"), row.get("contact")),
          row.get("account") == name and row.get("contact") == "tester_1.ok")
    st, d = post_json(url, "/api/reports/status", {"reports": [{"id": r["id"], "secret": r["secret"]}]}, token=token)
    one = (d.get("reports") or [{}])[0]
    check("status: no Discord name, no account name in the answer",
          st == 200 and "contact" not in one and "who" not in one and "tester_1.ok" not in json.dumps(d))
    st, body = get(url, "/api/admin/reports")
    one = next((x for x in json.loads(body).get("reports", []) if x["id"] == r["id"]), {})
    check("dashboard list: account + Discord name (%s)" % one.get("who"),
          one.get("account") == name and one.get("contact") == "tester_1.ok")
    set_setting(url, "reports_need_account", "off")
    st, r = post(url, meta(version="2.2.0", contact="me"), ip=ip())
    check("off: 2.2.0 signed out with any contact -> 200, as 2.2.0", st == 200 and r.get("ok"))


SUGGESTS = ["I suggest a ladder match mode", "Suggestion: more arenas", "SUGGESTIONS for the next update", "An idea for CAW",
            "Ideas: tag titles", "feature request - a weapon editor", "It would be cool if the crowd sang",
            "would be cool to have 8 man tags", "Please add blood", "pls add the 2K14 roster", "plz add more slots",
            "We suggested this before", "my suggestion's title", "Feature Requests", "can you add ladders",
            "Could you add a mode?", "It would be nice to have more slots"]
MOD_REQUESTS = ["Add Cody Rhodes as a character", "please add The Rock to the roster", "can you mod in Roman Reigns",
                "please make a Cody Rhodes mod", "Can you make a mod of Sting?", "mod request: Bray Wyatt",
                "Could you mod Seth Rollins in?", "please port some new superstars", "add John Cena from WWE 2K19",
                "Please add Demon Kane 2K17 port with entrance.", "Request a character: AJ Styles", "Add new wrestlers",
                "more attitude era mods pls", "add them in the mod section", "add Kevin Owens as a playable superstar",
                "All wrestlemania arenas port from 2k14"]
NOT_MOD_REQUESTS = ["Make a mod maker for Android", "Please make the Mod Maker work on phones", "use the blood mod in RTWM",
                    "Could you make the AI smarter and kick out more?", "Feature Request: a unified character select",
                    "Add support for porting tag team moves from the original SVR 2011", "Add More Created Superstars",
                    "can you make 30 man royal rumble use other arenas", "port menu poses from past games",
                    "please port the mod maker to android", "Make modded superstars playable in RTWM",
                    "add a way to make mods for arenas easier", "mod slots: can you add more mod slots",
                    "I port Rey Mysterio from SvR 2008 and it crashes", "a tool to port from 2K14 in the mod maker",
                    "support to port from WWE 13 arenas", "can the porter port from SvR 2008 too"]
NOT_SUGGESTS = ["No idea why it crashes", "Any idea? It freezes", "any ideas, it closes at the menu", "The game crashed",
                "suggestive", "ideally it should load", "it would be cool",
                "feature", "requested a refund", "", "the add button does nothing, please help"]


def suggest_rule():
    """The suggestion question (24 Nov 2026): the word list, whole words, its exceptions (offline)."""
    import report_english
    check("suggestion words: asked on (missed: %s)" % [t for t in SUGGESTS if not report_english.looks_like_suggestion(t)],
          all(report_english.looks_like_suggestion(t) for t in SUGGESTS))
    check("suggestion words: not asked on (asked: %s)" % [t for t in NOT_SUGGESTS if report_english.looks_like_suggestion(t)],
          not any(report_english.looks_like_suggestion(t) for t in NOT_SUGGESTS))
    check("the question's words", report_english.SUGGEST_ASK ==
          "Is this message a suggestion? If so, would you like to move over to the suggestions tab?")
    c = open(report_english._here(report_english.C_PATH), encoding="utf-8").read()
    j = open(report_english._here(report_english.JAVA_PATH), encoding="utf-8").read()
    check("the clients' copies have the check and the question", "report_text_suggestion" in c and "REPORT_SUGGEST_ASK" in c
          and "looksLikeSuggestion" in j and "SUGGEST_ASK" in j)
    # (Suggestions: no mod or character requests)
    check("mod requests: refused (missed: %s)" % [t for t in MOD_REQUESTS if not report_english.is_mod_request(t)],
          all(report_english.is_mod_request(t) for t in MOD_REQUESTS))
    check("mod requests: features pass (refused: %s)" % [t for t in NOT_MOD_REQUESTS if report_english.is_mod_request(t)],
          not any(report_english.is_mod_request(t) for t in NOT_MOD_REQUESTS))
    check("the clients' copies have the mod check and its words", "report_text_mod_request" in c and
          "REPORT_MOD_REFUSAL" in c and "REPORT_SUGGEST_ABOUT" in c and "isModRequest" in j and "MOD_REFUSAL" in j)


def mod_requests(url):
    """The server refuses a suggestion that asks for a mod or a character (400, code mod_request, the words), counts it
    for the dashboard, and still takes a feature idea and a report with the same words."""
    def count():
        return (json.loads(get(url, "/api/admin/reports")[1] or b"{}").get("mod_requests_refused") or {}).get("count", -1)
    n0 = count()
    sug = lambda **kw: meta(**dict({"kind": "suggestion", "problem": "A new superstar", "what": "Thanks."}, **kw))
    for field in ("problem", "what", "before"):
        st, r = post(url, sug(**{field: "Please add Cody Rhodes as a character"}), ip="203.0.113.91")
        check("a mod request in a suggestion's %s -> 400 mod_request (%s)" % (field, r.get("error")), st == 400 and
              r.get("code") == "mod_request" and r.get("error") ==
              "Suggestions are not for requesting mods or characters. Mod requests are not accepted here.")
    check("the dashboard's count of refused ones: +3 (%d -> %d)" % (n0, count()), count() == n0 + 3)
    st, r = post(url, sug(problem="A mod maker for Android", what="Please make the Mod Maker work on phones."),
                 ip="203.0.113.92")
    check("a feature idea about the Mod Maker -> taken (%s)" % (r.get("id") or r.get("error")), st == 200 and r.get("ok"))
    st, r = post(url, meta(what="Can you make a mod of Sting? The game crashed when I tried."), ip="203.0.113.92")
    check("a report with the same words -> taken (only Suggestions refuse)", st == 200 and r.get("ok"))


def break_messages(url):
    """The dashboard's two messages (25 Dec 2026): Suggestions closed with a text, a notice on Report a problem. Off
    by default; SvR Anthology's forms aren't touched. Needs --local-admin (a private server)."""
    ip = lambda: "198.51.100.%d" % secrets.randbelow(250)
    sug = lambda **kw: meta(**dict({"kind": "suggestion", "problem": "A ladder mode", "what": "Add ladders."}, **kw))
    check_ = lambda app="launcher": post_json(url, "/api/reports/blocked", {"app": app})[1]
    set_setting(url, "reports_need_account", "off")
    d = check_()
    check("messages: off by default (%s)" % d, d.get("ok") and not d.get("suggestion") and d.get("message") == ""
          and d.get("suggestions_closed") == "" and d.get("notice") == "")
    st, r = post(url, sug(), ip=ip())
    check("messages: a suggestion while open is taken", st == 200 and r.get("ok"))
    rid, rsecret = r.get("id"), r.get("secret")
    set_setting(url, "suggestions_open", "off")
    d = check_()
    default = d.get("suggestions_closed", "")
    check("closed: the text (%s)" % default, "last planned update" in default and not d.get("suggestion")
          and d.get("message") == "" and not d.get("report") and d.get("notice") == "")
    d = post_json(url, "/api/reports/blocked", {})[1]
    check("closed: a form that names no app (old ones, Anthology's released ones) hears nothing", d.get("ok")
          and not d.get("suggestion") and d.get("suggestions_closed") == "" and d.get("notice") == "")
    st, r = post(url, sug(), ip=ip())
    check("closed: a suggestion is refused with it (%s)" % r.get("code"), st == 403 and r.get("error") == default
          and r.get("code") == "suggestions_closed")
    st, r = post(url, meta(), ip=ip())
    check("closed: a report is still taken", st == 200 and r.get("ok"))
    st, r = edit(url, rid, rsecret, what="Add ladders, and a tall one.", ip=ip())
    check("closed: an idea already sent can still be changed (%s)" % (r.get("error") or st), st == 200 and r.get("ok"))
    d = check_("anthology")
    check("closed: Anthology's form isn't", not d.get("suggestion") and d.get("suggestions_closed") == "")
    st, r = post(url, sug(app="anthology"), ip=ip())
    check("closed: Anthology's suggestion is taken", st == 200 and r.get("ok"))
    set_setting(url, "suggestions_closed_text", "Back in spring.\nSee you then!")
    d = check_()
    check("closed: the dashboard's own text, new line kept", d.get("suggestions_closed") == "Back in spring.\nSee you then!")
    set_setting(url, "suggestions_closed_text", "")
    check("closed: an empty text still says so", check_().get("suggestions_closed") == "Suggestions are closed.")
    set_setting(url, "report_notice", "on")
    d = check_()
    check("notice: shown (%s)" % d.get("notice"), "break" in d.get("notice", "") and not d.get("report"))
    set_setting(url, "report_notice_text", "Away until May.")
    check("notice: the dashboard's own text", check_().get("notice") == "Away until May.")
    check("notice: not on Anthology's", check_("anthology-android").get("notice") == "")
    st, r = post(url, meta(), ip=ip())
    check("notice: reports are still taken", st == 200 and r.get("ok"))
    set_setting(url, "suggestions_open", "on")
    set_setting(url, "report_notice", "off")
    d = check_()
    check("messages: off again", not d.get("suggestion") and d.get("suggestions_closed") == "" and d.get("notice") == "")


def blacklist(url, node_data):
    """The reports blacklist (24 Nov 2026): the dashboard keeps an account off Report a Problem, Suggestions or both
    with a reason; the server refuses its sends with "You have been blacklisted from ... due to <reason>"; the open
    check (/api/reports/blocked) says which. Needs --test-open-accounts and --local-admin (a private server)."""
    set_setting(url, "reports_need_account", "on")
    ip = lambda: "198.51.100.%d" % secrets.randbelow(250)
    accs = []
    for _ in range(3):
        name = "bl" + secrets.token_hex(4)
        st, d = post_json(url, "/api/register", {"name": name, "password": "pw-" + secrets.token_hex(6)})
        accs.append((name, d.get("token", "")))
    (n1, t1), (n2, t2), (n3, t3) = accs
    check("blacklist: three test accounts", all(t for _, t in accs))
    rep_m = lambda **kw: meta(**dict({"version": "2.2.1", "contact": "bl_" + n1}, **kw))
    sug_m = lambda **kw: rep_m(kind="suggestion", problem="A ladder mode", what="Add ladders.", **kw)

    st, d = get(url, "/svr-admin/api/admin/blacklist")
    check("blacklist: the dashboard's list needs a dashboard sign-in under /svr-admin/ (%d)" % st, st == 401)
    for body, want in (({"account": n1, "forms": ["report"]}, 400), ({"account": n1, "reason": "x"}, 400),
                       ({"forms": ["report"], "reason": "x"}, 400), ({"account": "nobody" + n1, "forms": ["report"],
                                                                      "reason": "x"}, 404)):
        st, d = post_json(url, "/api/admin/blacklist", body)
        check("blacklist: %s -> %d (%s)" % (sorted(body), want, d.get("error")), st == want and not d.get("ok"))

    st, d = post_json(url, "/api/reports/blocked", {}, token=t1)
    check("open check before: nothing (%s)" % d, st == 200 and not d.get("report") and not d.get("suggestion")
          and d.get("message") == "")
    st, d = post_json(url, "/api/admin/blacklist", {"account": n1, "forms": ["suggestion"], "reason": "spam"})
    check("blacklist: an account off Suggestions (%s)" % d.get("error"), st == 200 and d.get("ok"))
    eid = (d.get("entry") or {}).get("id")
    st, d = post_json(url, "/api/reports/blocked", {}, token=t1)
    check("open check: Suggestions only, the words (%s)" % d.get("message"), st == 200 and d.get("suggestion")
          and not d.get("report") and d.get("message") == "You have been blacklisted from suggestions due to spam")
    st, r = post(url, sug_m(), ip=ip(), token=t1)
    check("a suggestion from it: 403 blacklisted, the words (%s)" % r.get("error"), st == 403 and r.get("code") ==
          "blacklisted" and r.get("error") == "You have been blacklisted from suggestions due to spam")
    st, r = post(url, rep_m(), ip=ip(), token=t1)
    check("a report from it: still taken (%s)" % (r.get("id") or r.get("error")), st == 200 and r.get("ok"))
    rid, rsecret = r.get("id"), r.get("secret")

    st, d = post_json(url, "/api/admin/blacklist", {"account": n1.upper(), "forms": ["report", "suggestion"],
                                                     "reason": "abuse"})
    check("blacklist: a name typed in another case finds the account, keeps its own name (%s)" % (d.get("entry") or {}).get(
        "account"), st == 200 and (d.get("entry") or {}).get("account") == n1 and (d.get("entry") or {}).get("id") == eid)
    st, d = post_json(url, "/api/admin/blacklist", {"account": n1, "forms": ["report", "suggestion"],
                                                     "reason": "abusive reports"})
    check("blacklist: the same account again changes its entry", st == 200 and (d.get("entry") or {}).get("id") == eid)
    both = "You have been blacklisted from report a problem and suggestions due to abusive reports"
    st, d = post_json(url, "/api/reports/blocked", {}, token=t1)
    check("open check: both, one sentence (%s)" % d.get("message"), d.get("report") and d.get("suggestion")
          and d.get("message") == both)
    st, r = post(url, rep_m(), ip=ip(), token=t1)
    check("a report from it now: 403 (%s)" % r.get("error"), st == 403 and r.get("error") ==
          "You have been blacklisted from report a problem due to abusive reports")
    st, r = reply(url, rid, rsecret, "Here is more about it.", ip=ip(), token=t1)
    check("its answer to a question: 403 (%s)" % r.get("error"), st == 403 and "blacklisted" in r.get("error", ""))
    st, r = edit(url, rid, rsecret, what="More text about the crash.", ip=ip(), token=t1)
    check("its change to the report (its Discord name): 403 (%s)" % r.get("error"), st == 403)
    st, d = post_json(url, "/api/reports/blocked", {}, token=t2)
    check("open check: another account is not on it", st == 200 and not d.get("report") and not d.get("suggestion"))
    st, d = post_json(url, "/api/reports/blocked", {})
    check("open check signed out: nothing", st == 200 and not d.get("report") and d.get("message") == "")

    # by a report's id: its account and Discord name; the Discord name then catches a new account using it
    st, r2 = post(url, rep_m(contact="Bl_Disc_" + n2[:6]), ip=ip(), token=t2)
    st, d = post_json(url, "/api/admin/blacklist", {"report": r2.get("id"), "forms": ["report"], "reason": "fake crashes"})
    e2 = d.get("entry") or {}
    check("blacklist from a report: its account and Discord name (%s / %s)" % (e2.get("account"), e2.get("discord")),
          st == 200 and e2.get("account") == n2 and e2.get("discord") == "bl_disc_" + n2[:6])
    st, r = post(url, rep_m(contact="BL_DISC_" + n2[:6]), ip=ip(), token=t3)
    check("a third account with that Discord name (another case): 403 (%s)" % r.get("error"), st == 403 and
          r.get("error") == "You have been blacklisted from report a problem due to fake crashes")
    st, r = post(url, rep_m(contact="someone_else"), ip=ip(), token=t3)
    check("the third account with its own Discord name: taken", st == 200 and r.get("ok"))
    st, d = post_json(url, "/api/admin/blacklist", {"discord": "only_disc_" + n3[:5], "forms": ["suggestion"],
                                                     "reason": "spam"})
    check("blacklist: a Discord name alone", st == 200 and (d.get("entry") or {}).get("account") == "")
    st, r = post(url, sug_m(contact="only_disc_" + n3[:5]), ip=ip(), token=t3)
    check("a suggestion with that Discord name: 403", st == 403)

    st, body = get(url, "/api/admin/blacklist")
    lst = json.loads(body or b"{}")
    entries, audit = lst.get("entries", []), lst.get("audit", [])
    check("the list: three entries (%d)" % len(entries), st == 200 and len(entries) == 3)
    st, d = post_json(url, "/api/admin/blacklist/%s/remove" % eid, {})
    check("unblock: ok", st == 200 and d.get("ok"))
    st, d = post_json(url, "/api/admin/blacklist/%s/remove" % eid, {})
    check("unblock again: 404", st == 404)
    st, r = post(url, sug_m(), ip=ip(), token=t1)
    check("after the unblock: its suggestion is taken", st == 200 and r.get("ok"))
    st, d = post_json(url, "/api/reports/blocked", {}, token=t1)
    check("after the unblock: the open check says nothing", not d.get("report") and not d.get("suggestion"))
    audit = json.loads(get(url, "/api/admin/blacklist")[1]).get("audit", [])
    acts = [a.get("action") for a in audit if a.get("account") == n1]
    check("the audit: who, when, what - newest first (%s)" % acts, acts == ["unblock", "change", "change", "blacklist"]
          and all(a.get("by") and a.get("at") for a in audit))
    for e in json.loads(get(url, "/api/admin/blacklist")[1]).get("entries", []):
        post_json(url, "/api/admin/blacklist/%s/remove" % e["id"], {})
    set_setting(url, "reports_need_account", "off")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--url", required=True)
    ap.add_argument("--node-data", required=True, help="the --data folder of the server that keeps the reports")
    a = ap.parse_args()
    url = a.url.rstrip("/")
    tag = secrets.token_hex(3)  # (this run's own version: earlier runs don't count as duplicates)
    ver = "9.9." + tag
    accounts(url, a.node_data)  # (it leaves reports_need_account off: the tests below are 2.2.0's, no account)

    # the signature's normalising (offline)
    n1 = reports.normalise("[2026-10-24 15:30:12.123] exception 0xC0000005 at 0x7FF6A1B2C3D4 thread 1234 in D:\\Games\\SvR\\svr2011.exe")
    n2 = reports.normalise("[2026-10-25 01:02:03.999] exception 0xC0000005 at 0x7FF6000000AA thread 77 in C:\\x\\svr2011.exe")
    check("normalise: times, addresses, thread ids and folders out (%s)" % n1, n1 == n2)

    # report zips carry old crash files too: the newest counts, one from before the session doesn't, report.txt
    # is no log (01e167a8: only the reported session - its logs and the crash reports written while it ran)
    stamp = lambda days: (datetime.datetime.now() - datetime.timedelta(days=days)).strftime("%Y%m%d_%H%M%S")
    log_time = lambda days: (datetime.datetime.now() - datetime.timedelta(days=days)).strftime("[%Y-%m-%d %H:%M:%S]")
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w") as z:
        z.writestr("report.txt", "contents: the crashes folder, an error summary\n")
        z.writestr("crashes/crash_%s.txt" % stamp(5), "exception OLD\n")
        z.writestr("crashes/crash_%s.txt" % stamp(0.01), "exception NEW\n")
    check("the newest crash file, not an old one", reports.first_error_line(out.getvalue(), "launcher") == "exception NEW")
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w") as z:
        z.writestr("report.txt", "contents: the crashes folder, an error summary\n")
        z.writestr("crashes/crash_%s.txt" % stamp(5), "exception OLD\n")
        z.writestr("logs/svr2011_7.log", "%s [info] started\n" % log_time(0.01))
    check("a crash file from before the session and report.txt: no line (the client's hint stands in)",
          reports.first_error_line(out.getvalue(), "launcher") == "")
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w") as z:
        z.writestr("game/crashes/crash_%s.txt" % stamp(5), "exception GAME\n")
        z.writestr("logs/modmaker_%s.log" % stamp(0.01).replace("_", "-"), "%s info\nERROR: convert failed\n"
                   % log_time(0.01))
    check("the Mod Maker: its own log, not a game crash from before its session",
          reports.first_error_line(out.getvalue(), "modmaker") == "ERROR: convert failed")

    crash1 = "exception 0xC0000005 at 0x7FF6A1B2C3D4 (svr2011.exe+0x1234)\nstack...\n"
    crash2 = "exception 0xC0000005 at 0x7FF600001111 (svr2011.exe+0x1234)\nother stack\n"
    img = png()
    st, r1 = post(url, meta(version=ver), report_zip(crash1), [img, JPG])
    check("a report with a zip and two pictures: 200 (%s)" % r1, st == 200 and r1.get("ok") and r1.get("seen_before") == 0)
    st, r2 = post(url, meta(version=ver, what="again"), report_zip(crash2))
    check("the same crash at another address: the same signature, seen_before 1",
          st == 200 and r2.get("signature") == r1.get("signature") and r2.get("seen_before") == 1)
    st, r3 = post(url, meta(version=ver, problem="Freeze"), report_zip(crash1))
    check("another problem: another signature", st == 200 and r3.get("signature") != r1.get("signature"))
    log = "12:00:01 info: started\n12:00:05 ERROR: pac load failed: arena.pac (0x80070002)\n12:00:06 ERROR: second\n"
    st, r4 = post(url, meta(version=ver, app="modmaker", problem="Mods"), report_zip(log=log))
    st5, r5 = post(url, meta(version=ver, app="modmaker", problem="Mods"),
                   report_zip(log=log.replace("12:00:05", "23:59:59").replace("0x80070002", "0x80070003")))
    check("a log's first ERROR line, times out: the same signature",
          st == st5 == 200 and r4.get("signature") == r5.get("signature") and r5.get("seen_before") == 1)
    st, r6 = post(url, meta(version=ver, app="android", signature="Game froze on the title screen"))
    st7, r7 = post(url, meta(version=ver, app="android", signature="Game froze on the title screen"))
    check("no zip: the client's hint stands in", st == st7 == 200 and r6.get("signature") == r7.get("signature")
          and r7.get("seen_before") == 1)

    # refused
    st, r = post(url, meta(app="xbox"))
    check("an unknown app: 400 (%s)" % r.get("error"), st == 400 and not r.get("ok"))
    st, r = post(url, meta(problem=""))
    check("no problem: 400", st == 400)
    st, r = post(url, None, raw_parts=[("zip", report_zip(crash1), "application/zip")])
    check("no report part: 400", st == 400)
    st, r = post(url, None, raw_parts=[("report", b"{not json", "application/json")])
    check("bad JSON: 400", st == 400)
    st, r = post(url, meta(version=ver), report_zip(crash1), [b"GIF89a....."])
    check("a GIF picture: 400 (%s)" % r.get("error"), st == 400)
    st, r = post(url, meta(version=ver), None, [img] * 6)
    check("six pictures: 400", st == 400)
    st, r = post(url, meta(version=ver), b"not a zip")
    check("a zip that isn't one: 400", st == 400)
    st, r = post(url, meta(version=ver), b"PK" + os.urandom((25 << 20) + 10))
    check("a 25 MB+ zip: 413 (%s)" % r.get("error"), st == 413)
    st, r = post(url, meta(version=ver), None, [b"\x89PNG\r\n\x1a\n" + b"\x00" * (8 << 20)])
    check("an 8 MB+ picture: 413", st == 413)

    # the rate limit: 5 in 10 minutes from one address
    ip = "10.250.%d.%d" % (secrets.randbelow(250), secrets.randbelow(250))
    codes = [post(url, meta(version=ver, problem="Rate"), ip=ip)[0] for _ in range(6)]
    check("rate limit: 5 accepted, the 6th 429 (%s)" % codes, codes == [200] * 5 + [429])

    # the files on the PC
    day = "%s-%s-%s" % (r1["id"][0:4], r1["id"][4:6], r1["id"][6:8])
    folder = os.path.join(a.node_data, "reports", day, r1["id"])
    files = sorted(os.listdir(folder)) if os.path.isdir(folder) else []
    check("on the node: report.json, report.zip, image0.png, image1.jpg (%s)" % files,
          files == ["image0.png", "image1.jpg", "report.json", "report.zip"])
    if files:
        rec = json.load(open(os.path.join(folder, "report.json"), encoding="utf-8"))
        text = open(os.path.join(folder, "report.json"), encoding="utf-8").read()
        check("report.json: the fields, the signature and its line", rec["what"] == "It closed when I pressed Play."
              and rec["signature"] == r1["signature"] and "0xC0000005" in rec["signature_line"])
        check("report.json: no sender address", "10.9." not in text and "127.0.0.1" not in text and "ip" not in rec)
        check("report.zip: the bytes sent", open(os.path.join(folder, "report.zip"), "rb").read() == report_zip(crash1)
              or zipfile.ZipFile(os.path.join(folder, "report.zip")).read(CRASH_NAME).decode() == crash1)
    index = [json.loads(l) for l in open(os.path.join(a.node_data, "reports", "index.jsonl"), encoding="utf-8")]
    mine = [x for x in index if x.get("version") == ver]
    receipts(url, a.node_data, r1, r2, ver)
    edits(url, a.node_data, r1, r2)
    urls(url, r1)
    english_rule()
    english(url, r1)
    who(url, a.node_data)
    anthology(url, a.node_data)
    suggest_rule()
    mod_requests(url)
    break_messages(url)
    blacklist(url, a.node_data)
    check("index.jsonl: a line for each accepted report (%d)" % len(mine), len(mine) == 12)

    # the dashboard's routes
    st, body = get(url, "/api/admin/reports")
    rows = json.loads(body).get("reports", []) if st == 200 else []
    one = next((x for x in rows if x["id"] == r1["id"]), None)
    check("admin list: the report, its signature's count 2", one is not None and one["count"] == 2)
    st, body = get(url, "/api/admin/report/%s/image0.png" % r1["id"])
    check("admin picture: the PNG", st == 200 and body == img)
    st, body = get(url, "/api/admin/report/%s/report.zip" % r1["id"])
    check("admin zip: 200", st == 200 and body[:2] == b"PK")
    st, _ = get(url, "/api/admin/report/%s/..%%2Fsettings.json" % r1["id"])
    check("admin file outside a report: 404", st == 404)
    req = urllib.request.Request(url + "/api/admin/report/%s/mark" % r1["id"], method="POST",
                                 data=json.dumps({"status": "done"}).encode(), headers={"Content-Type": "application/json"})
    with urllib.request.urlopen(req, timeout=30) as f:
        check("mark done: 200", f.status == 200)
    st, body = get(url, "/api/admin/reports")
    one = next((x for x in json.loads(body)["reports"] if x["id"] == r1["id"]), {})
    check("the mark shows in the list", one.get("status") == "done")

    # fixed: a whole signature group (the admin API), with how / commit / version / date
    def post_json(path, body):
        req = urllib.request.Request(url + path, method="POST", data=json.dumps(body).encode(),
                                     headers={"Content-Type": "application/json"})
        try:
            with urllib.request.urlopen(req, timeout=30) as f:
                return f.status, json.loads(f.read() or b"{}")
        except urllib.error.HTTPError as e:
            return e.code, {}
    fix = {"note": "The pin count no longer repeats.", "commit": "abc1234", "version": "2.1.6", "date": "2026-10-25"}
    st, d = post_json("/api/admin/report/%s/mark" % r1["signature"], {"status": "fixed", "fix": fix})
    check("mark a signature fixed: 200, both its reports (%s)" % d.get("ids"),
          st == 200 and sorted(d.get("ids", [])) == sorted([r1["id"], r2["id"]]))
    st, body = get(url, "/api/admin/reports")
    rows = json.loads(body)["reports"]
    one = next((x for x in rows if x["id"] == r2["id"]), {})
    check("the fix shows in the list (status fixed, note, commit, version, date)",
          one.get("status") == "fixed" and one.get("fix") == fix)
    st, d = post_json("/api/admin/report/%s/mark" % ("0" * 16), {"status": "fixed", "fix": fix})
    check("mark an unknown signature: 404", st == 404)
    st, d = post_json("/api/admin/report/%s/mark" % r3["id"], {"status": "fixed", "fix": {"note": "x" * 5000}})
    rows = json.loads(get(url, "/api/admin/reports")[1])["reports"]
    one = next((x for x in rows if x["id"] == r3["id"]), {})
    check("a long note is cut, no date given -> today",
          st == 200 and len(one.get("fix", {}).get("note", "")) == 1000 and len(one["fix"]["date"]) == 10)

    # delete: the folder, the index line and the mark go
    folder = os.path.join(a.node_data, "reports", reports._day(r2["id"]), r2["id"])
    st, d = post_json("/api/admin/report/%s/delete" % r2["id"], {})
    rows = json.loads(get(url, "/api/admin/reports")[1])["reports"]
    status = json.load(open(os.path.join(a.node_data, "reports", "status.json"), encoding="utf-8"))
    check("delete: 200, the folder, its index line and its mark gone",
          st == 200 and not os.path.isdir(folder) and not any(x["id"] == r2["id"] for x in rows) and r2["id"] not in status)
    one = next((x for x in rows if x["id"] == r1["id"]), {})
    check("delete: its signature's count down to 1 (%s)" % one.get("count"), one.get("count") == 1)
    st, d = post_json("/api/admin/report/%s/delete" % r2["id"], {})
    check("delete it again: 404", st == 404)

    # the CLI on the node's folder (as Main runs it on the node's PC)
    import subprocess
    cli = [sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), "reports.py"), "--data", a.node_data]
    out = subprocess.run(cli + ["mark", r6["id"], "--fixed", "Signed in again.", "--commit", "def5678", "--version",
                                "2.1.6"], capture_output=True, text=True)
    rows = json.loads(get(url, "/api/admin/reports")[1])["reports"]
    one = next((x for x in rows if x["id"] == r6["id"]), {})
    check("CLI mark --fixed: the server lists it (%s)" % out.stdout.strip(),
          out.returncode == 0 and one.get("status") == "fixed" and one["fix"]["commit"] == "def5678")
    out = subprocess.run(cli + ["list", "--fixed"], capture_output=True, text=True)
    check("CLI list --fixed: the fixed ones", out.returncode == 0 and r6["id"] in out.stdout and r1["id"] in out.stdout)
    out = subprocess.run(cli + ["mark", "nope", "--done"], capture_output=True, text=True)
    check("CLI mark an unknown id: an error", out.returncode != 0)

    # the match folder and its mods (the launcher's check, then only the missing mods with the report)
    import hashlib

    def client_hash(files):  # (HCTP's rule, written again here: files {relative path: bytes})
        h = hashlib.sha256()
        keep = {p.encode("utf-8").lower(): b for p, b in files.items()
                if not any(x.startswith(".") for x in p.split("/")) and p.split("/")[-1].lower() != "disabled"}
        for path in sorted(keep):
            h.update(path + b"\0" + len(keep[path]).to_bytes(8, "little") + keep[path])
        return h.hexdigest()

    def mod_zip(files):
        out = io.BytesIO()
        with zipfile.ZipFile(out, "w", zipfile.ZIP_STORED) as z:
            for p_, b in files.items():
                z.writestr(p_, b)
        return out.getvalue()
    mod1 = {"manifest.txt": b"type=superstar\nid=test_" + tag.encode() + b"\nname=TEST ONE\n",
            "Ch.pac": os.urandom(200000), "renders/Big.dds": os.urandom(50000), ".svr2011_marker": b"x", "disabled": b""}
    mod2 = {"manifest.txt": b"type=arena\nid=arena_" + tag.encode() + b"\n", "arena.pac": os.urandom(120000)}
    h1, h2 = client_hash(mod1), client_hash(mod2)
    check("the server's content hash = the launcher's (dot files and 'disabled' left out, paths lower-cased)",
          reports.content_hash(io.BytesIO(mod_zip(mod1))) == h1)
    req = urllib.request.Request(url + "/api/reports/mods/check", method="POST", headers={"Content-Type": "application/json"},
                                 data=json.dumps({"mods": [{"hash": h1, "size": 1}, {"hash": h2, "size": 1}]}).encode())
    with urllib.request.urlopen(req, timeout=30) as f:
        chk = json.loads(f.read())
    check("mods check: both missing, the caps given (%s)" % {k: chk.get(k) for k in ("max_upload", "max_mod", "mods_off")},
          sorted(chk.get("missing", [])) == sorted([h1, h2]) and chk.get("max_mod") == reports.MAX_MOD and not chk.get("mods_off"))
    match_json = {"format": 1, "complete": True, "game": {"version": "2.1.6", "commit": "abc"}, "start": "2026-10-26T10:00:00",
                  "length_s": 312, "result": "won: JEFF HARDY", "rule": {"id": 0x4D, "name": "SINGLE EXTREME RULES MATCH"},
                  "arena": {"id": 9, "name": "ROYAL RUMBLE", "mod": {"type": "Arenas", "id": "arena_" + tag}},
                  "people": [{"index": 0, "name": "JEFF HARDY", "cpu": False, "mod": {"type": "Superstars", "id": "test"}, "caw": None},
                             {"index": 1, "name": "RANDY ORTON", "cpu": True, "mod": None, "caw": None},
                             {"index": 2, "person": 6, "name": "REFEREE", "mod": None, "caw": None}],
                  "frame_rate": 60, "online": False}
    mz = io.BytesIO()
    with zipfile.ZipFile(mz, "w") as z:
        z.writestr("20261026-100000_JEFF HARDY vs RANDY ORTON/match.json", json.dumps(match_json))
        z.writestr("20261026-100000_JEFF HARDY vs RANDY ORTON/inputs.bin", os.urandom(3000))
    rep_meta = meta(version=ver, problem="Match", what="mods report")
    rep_meta["match"] = "20261026-100000_JEFF HARDY vs RANDY ORTON"
    rep_meta["mods"] = [{"hash": h1, "name": "TEST ONE", "type": "Superstars", "id": "test", "size": 250000, "sent": True},
                        {"hash": h2, "name": "ARENA", "type": "Arenas", "id": "arena", "size": 120000, "sent": True}]
    sent1 = mod_zip(mod1)
    parts = [("report", "report.json", "application/json", json.dumps(rep_meta).encode()),
             ("match", "match.zip", "application/zip", mz.getvalue()),
             ("mod0", h1 + ".zip", "application/zip", sent1),
             ("mod1", h2 + ".zip", "application/zip", mod_zip(dict(mod2, extra=b"changed")))]  # (not its hash)
    st, rm = post(url, None, raw_parts=parts, ip="10.9.77.%d" % (int(tag[:2], 16) % 250))
    check("report with a match and two mods: 200, one stored, one refused for its hash (%s)" % rm.get("mods_refused"),
          st == 200 and rm.get("match") and rm.get("mods_stored") == [h1] and rm.get("mods_refused", {}).get(h2) == "hash mismatch")
    with urllib.request.urlopen(urllib.request.Request(url + "/api/reports/mods/check", method="POST",
                                                       headers={"Content-Type": "application/json"},
                                                       data=json.dumps({"mods": [{"hash": h1}, {"hash": h2}]}).encode()),
                                timeout=30) as f:
        chk = json.loads(f.read())
    check("mods check again: only the refused one still missing", chk.get("missing") == [h2])
    st, body = get(url, "/api/admin/reports")
    d = json.loads(body)
    one = next((x for x in d["reports"] if x["id"] == rm.get("id")), {})
    m = one.get("match") or {}
    check("admin list: the match summary (people, rule, arena, version) (%s)" % {k: m.get(k) for k in ("rule", "arena_mod", "version")},
          [p["name"] for p in m.get("people", [])] == ["JEFF HARDY", "RANDY ORTON"] and m.get("rule") == "4D"
          and m.get("arena_mod") == "arena_" + tag and m.get("version") == "2.1.6" and m.get("people")[0]["mod"])
    check("admin list: the mods, stored or not",
          [(x["hash"], x["stored"]) for x in one.get("mods", [])] == [(h1, True), (h2, False)])
    check("admin list: the mod store's use (%s)" % d.get("mod_store"), (d.get("mod_store") or {}).get("bytes", 0) >= len(sent1))
    st, body = get(url, "/api/admin/report-mod/%s?name=test" % h1)
    check("admin mod download: the bytes sent", st == 200 and body == sent1)
    st, body = get(url, "/api/admin/report/%s/match.zip" % rm.get("id"))
    check("admin match zip: the bytes sent", st == 200 and body == mz.getvalue())
    st, body = get(url, "/api/admin/report/%s/replay.zip" % rm.get("id"))
    names = zipfile.ZipFile(io.BytesIO(body)).namelist() if st == 200 else []
    check("replay pack: match folder, the stored mod, mods.txt, report.json (%d files)" % len(names),
          any(n.endswith("/match.json") and n.startswith("match/") for n in names) and
          sum(1 for n in names if n.startswith("mods/") and n.endswith(".svrmod")) == 1 and "mods.txt" in names and "report.json" in names)
    mod_file = os.path.join(a.node_data, "reports", "mods", h1 + ".svrmod")
    req = urllib.request.Request(url + "/api/admin/report/%s/delete" % rm.get("id"), method="POST")
    with urllib.request.urlopen(req, timeout=30) as f:
        pass
    check("delete the report: its mod (no other report has it) goes too", not os.path.exists(mod_file))

    # arena names (match_names.py: the live sessions' arena)
    import match_names
    check("arena names: stock, custom, unnamed and past the stock ones",
          match_names.arena_name("arena 0") == "SMACKDOWN" and match_names.arena_name("arena 11") == "WRESTLEMANIA XXVI"
          and match_names.arena_name("arena 9", "KING OF THE RING 1998") == "KING OF THE RING 1998"
          and match_names.arena_name("arena 33") == "arena 33" and match_names.arena_name("arena 120") == "mod arena 120")

    print("\n%d failed" % len(FAILS) if FAILS else "\nall passed")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
