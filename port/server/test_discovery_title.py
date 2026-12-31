"""Checks Discovery's "title" type (a championship mod, type=title; the tick 2.3.0's) on a private server of its own:
loopback, a throwaway data folder, --test-open-accounts. Nothing reaches the live server.

  files (check_svrmod, no server): a made-up new title (new=1) is taken, also re-zipped (deflated, in a folder) and
  with preview/ + .mm_project.txt; refused: a dll, "..", an absolute name, a name twice, a zip that declares less than
  it holds, a bad pack line, a belt outside hundreds 7-9, a pack line naming a missing file, a 512 picture, needs
  2.2.9, no name, over 16 MB; a stock title's edit (new=0) keeps the outer cap. --real <file.svrmod>...: real files
  (the Mod Maker's) checked the same, with their re-zipped and preview copies - never stored in the repo.
  uploads: a new title typed title (taken); typed arena, or title,arena (refused); an arena file typed title (refused).
  A 2.2.9 client (no kinds=): a new=0 title uploaded under arena (taken), listed for it and for 2.3.0; the new title
  not in its rows, total, page or file. A 2.3.0 client (kinds=weapon,title) sees both; type=title lists the new title
  and a Title-ticked stock edit. Owner edits: an old client's edit keeps Title; a new title can't go to arena; an arena
  mod can't be ticked Title; a new=0 title's file can add the tick. File updates: a new title stays type=title.
  The search answer lists kinds (a 2.3.0 client shows Title only when "title" is there).

    python test_discovery_title.py [--port 8535] [--data-root <folder>] [--keep] [--real <file.svrmod> ...]
"""
import argparse
import io
import json
import os
import secrets
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import discovery  # noqa: E402
from test_discovery_social import FAILS, Player, anon, check, jpeg, request  # noqa: E402


def dds(w=256, h=256):
    head = bytearray(128)
    head[0:4] = b"DDS "
    struct.pack_into("<IIII", head, 4, 124, 0x1007, h, w)
    struct.pack_into("<I", head, 76, 32)
    head[84:88] = b"DXT5"
    return bytes(head) + bytes(w * h)


def belt():
    return b"PACH" + os.urandom(2000)


MANIFEST_NEW = ("type=title\nnew=1\nid=%s\nname=%s\nneeds=2.3.0\npicture_aspect=30:11\nchampion_id=139\nversion=1.0\n"
                "belt_band=8\nbelt_ids=2803,2813\n")


def new_title(name="Test Title", ident="test_title", files=None, manifest=None, pack=None, prefix="",
              method=zipfile.ZIP_STORED):
    """A made-up new title (2 belts) as the Mod Maker writes one; files: extra / replaced entries (None drops one)."""
    entries = {"manifest.txt": (manifest or MANIFEST_NEW % (ident, name)).encode(),
               "picture.dds": dds(),
               "belt/2803.bin": belt(), "belt/2813.bin": belt(),
               "pack.txt": (pack if pack is not None else
                            "pacentry evt\\evtobj.pac SOBJ 2803 belt/2803.bin\n"
                            "pacentry evt\\evtobj.pac SOBJ 2813 belt/2813.bin\n").encode()}
    for k, v in (files or {}).items():
        if v is None:
            entries.pop(k, None)
        else:
            entries[k] = v
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w", method) as z:
        for k, v in entries.items():
            z.writestr(prefix + k, v)
    return out.getvalue()


def stock_title(name="Stock Edit", big=0):
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("manifest.txt", "type=title\ntitle=WHC\nname=%s\nversion=1.0\n" % name)
        z.writestr("3000_01.dds", dds())
        if big:
            z.writestr("huge.dds", bytes(big))  # (zeros: deflates to almost nothing)
    return out.getvalue()


def rezip(data, prefix="", method=zipfile.ZIP_DEFLATED, add=None):
    """The same file re-saved by another zip tool: deflated, maybe in a folder, maybe with more files."""
    src = zipfile.ZipFile(io.BytesIO(data))
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w", method) as z:
        for n in reversed(src.namelist()):
            if n not in (add or {}):  # (a file given in add replaces the file's own)
                z.writestr(prefix + n, src.read(n))
        for k, v in (add or {}).items():
            z.writestr(prefix + k, v)
    return out.getvalue()


def lying_zip():
    """A zip whose central directory says an entry is 10 bytes while it unpacks to 1 MB."""
    data = bytearray(new_title(files={"notes.txt": b"x" * (1 << 20)}, method=zipfile.ZIP_DEFLATED))
    # (patch the uncompressed size in both the local header and the central directory entry of notes.txt)
    name = b"notes.txt"
    i = data.find(b"PK\x03\x04")
    while i >= 0:
        n_len = struct.unpack_from("<H", data, i + 26)[0]
        if data[i + 30:i + 30 + n_len] == name:
            struct.pack_into("<I", data, i + 22, 10)
        i = data.find(b"PK\x03\x04", i + 4)
    i = data.find(b"PK\x01\x02")
    while i >= 0:
        n_len = struct.unpack_from("<H", data, i + 28)[0]
        if data[i + 46:i + 46 + n_len] == name:
            struct.pack_into("<I", data, i + 24, 10)
        i = data.find(b"PK\x01\x02", i + 4)
    return bytes(data)


def raw_zip(names):
    """A stored zip with exactly these names (zipfile writes repeats and odd names as given)."""
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w") as z:
        z.writestr("manifest.txt", MANIFEST_NEW % ("raw_title", "Raw"))
        for n in names:
            zi = zipfile.ZipInfo(n)
            z.writestr(zi, b"x")
    return out.getvalue()


def files_check(real):
    ok = lambda data: discovery.check_svrmod(data)[1]  # noqa: E731
    check(ok(new_title()) is None, "file: a new title is taken (%s)" % ok(new_title()))
    check(ok(rezip(new_title(), "Test Title/")) is None,
          "file: re-zipped, deflated, in a folder: taken (%s)" % ok(rezip(new_title(), "Test Title/")))
    with_extra = new_title(files={"preview/front.png": b"\x89PNG" + bytes(100), ".mm_project.txt": b"# The Mod Maker\n"})
    check(ok(with_extra) is None, "file: with preview/ and .mm_project.txt: taken (%s)" % ok(with_extra))
    commented = new_title(pack="# belts\r\n\r\nformat=1\r\npacentry evt\\evtobj.pac SOBJ 2803 belt/2803.bin\r\n"
                               "; the side plate\r\npacentry evt/evtobj.pac SOBJ 2813 belt\\2813.bin\r\n")
    check(ok(commented) is None, "file: pack.txt with blank lines, comments, a header, CRLF: taken (%s)" % ok(commented))
    refusals = [
        ("a dll", new_title(files={"helper.dll": b"MZ"})),
        ("a script in preview/", new_title(files={"preview/run.ps1": b"x"})),
        ("an unknown file", new_title(files={"data.bin": b"x"})),
        ("\"..\"", raw_zip(["../evil.txt"])),
        ("an absolute name", raw_zip(["/evil.txt"])),
        ("a drive name", raw_zip(["C:/evil.txt"])),
        ("a name twice", raw_zip(["notes.txt", "NOTES.TXT"])),
        ("declared smaller than it unpacks", lying_zip()),
        ("a bad pack line", new_title(pack="motion m.pac X 1 0 0 1 a.bin\n")),
        ("a belt outside hundreds 7-9", new_title(pack="pacentry evt\\evtobj.pac SOBJ 2003 belt/2803.bin\n",
                                                  manifest=(MANIFEST_NEW % ("t", "T")).replace("2803,2813", "2003"))),
        ("a pack line naming a missing file", new_title(pack="pacentry evt\\evtobj.pac SOBJ 2803 belt/2803.bin\n"
                                                             "pacentry evt\\evtobj.pac SOBJ 2813 belt/9999.bin\n")),
        ("a belt that isn't PACH", new_title(files={"belt/2813.bin": b"JUNK" + bytes(10)})),
        ("belt_ids not as pack.txt", new_title(pack="pacentry evt\\evtobj.pac SOBJ 2803 belt/2803.bin\n")),
        ("a 512 picture", new_title(files={"picture.dds": dds(512, 512)})),
        ("needs 2.2.9", new_title(manifest=(MANIFEST_NEW % ("t", "T")).replace("needs=2.3.0", "needs=2.2.9"))),
        ("no name", new_title(manifest=(MANIFEST_NEW % ("t", "")))),
        ("a bad id", new_title(manifest=(MANIFEST_NEW % ("Bad Id!", "T")))),
        ("over 16 MB", new_title(files={"preview/big.png": os.urandom(17 << 20)})),
    ]
    for what, data in refusals:
        why = ok(data)
        check(why is not None, "file: %s is refused: %s" % (what, why))
    check(ok(stock_title()) is None, "file: a stock title's edit (new=0) is taken (%s)" % ok(stock_title()))
    big = stock_title(big=40 << 20)
    check(ok(big) is None, "file: a stock title's edit unpacking to 40 MB keeps the outer cap: taken (%s)" % ok(big))
    check(ok(stock_title() + b"") is None and ok(rezip(stock_title(), add={"x.dll": b"MZ"})) is not None,
          "file: a stock title's edit with a dll is refused (%s)" % ok(rezip(stock_title(), add={"x.dll": b"MZ"})))
    for path in real:
        with open(path, "rb") as f:
            data = f.read()
        base = os.path.basename(path)
        check(ok(data) is None, "real file %s (%d KB): taken (%s)" % (base, len(data) >> 10, ok(data)))
        re1 = rezip(data, os.path.splitext(base)[0] + "/")
        check(ok(re1) is None, "real file %s re-zipped (deflated, in a folder, %d KB): taken (%s)" % (
            base, len(re1) >> 10, ok(re1)))
        re2 = rezip(data, "", zipfile.ZIP_STORED, {"preview/shot.png": b"\x89PNG" + bytes(64),
                                                   ".mm_project.txt": b"# project\nname=x\n"})
        check(ok(re2) is None, "real file %s with preview/ + .mm_project.txt: taken (%s)" % (base, ok(re2)))


def send(p, path, method, fields, svrmod, img=None, query=""):
    boundary = "----dt" + secrets.token_hex(8)
    body = io.BytesIO()
    for n, v in fields.items():
        body.write(('--%s\r\nContent-Disposition: form-data; name="%s"\r\n\r\n%s\r\n' % (boundary, n, v)).encode())
    files = {"svrmod": (fields.get("name", "mod") + ".svrmod", svrmod, "application/zip")}
    if img:
        files.update({"img%d" % n: ("img%d.jpg" % n, img, "image/jpeg") for n in range(4)})
    for n, (fn, data, ctype) in files.items():
        body.write(('--%s\r\nContent-Disposition: form-data; name="%s"; filename="%s"\r\nContent-Type: %s\r\n\r\n' % (
            boundary, n, fn, ctype)).encode())
        body.write(data + b"\r\n")
    body.write(("--%s--\r\n" % boundary).encode())
    st, out = request(p.url + path + query, method, body.getvalue(),
                      {"Authorization": "Bearer " + p.token, "X-Forwarded-For": p.ip,
                       "Content-Type": "multipart/form-data; boundary=" + boundary})
    try:
        return st, json.loads(out)
    except ValueError:
        return st, {"raw": out[:200]}


def upload(p, name, types, data, img):
    return send(p, "/api/mods", "POST", {"name": name, "version": "1.0", "types": types, "tags": "test"}, data, img)


def listing(url, query):
    st, r = anon(url, "/api/mods?" + query)
    return st, [m.get("name") for m in r.get("mods", [])], r.get("total"), r


def arena_mod(name):
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w") as z:
        z.writestr("manifest.txt", "type=arena\nname=%s\nversion=1.0\n" % name)
        z.writestr("arena.bin", os.urandom(1024))
    return out.getvalue()


def run(url):
    tag = secrets.token_hex(2)
    a = Player(url, "titleann_" + tag)
    check(bool(a.token), "a test account")
    img = jpeg()
    nt_name, st_name, ar_name, tk_name = "New Belt " + tag, "Stock Edit " + tag, "Arena " + tag, "Ticked Edit " + tag
    st, r = upload(a, nt_name, "title", new_title(nt_name, "nb_" + tag), img)
    nt = r.get("id")
    check(st == 200 and nt, "a new title uploaded, typed title (%s %s)" % (st, r))
    st, r = upload(a, "x" + tag, "arena", new_title("x", "x_" + tag), img)
    check(st == 400, "a new title typed arena is refused (a 2.2.9 launcher's upload): %s %s" % (st, r.get("error")))
    st, r = upload(a, "y" + tag, "title,arena", new_title("y", "y_" + tag), img)
    check(st == 400, "a new title typed title,arena is refused: %s %s" % (st, r.get("error")))
    st, r = upload(a, "z" + tag, "title", arena_mod("z"), img)
    check(st == 400, "an arena file typed title is refused: %s %s" % (st, r.get("error")))
    st, r = upload(a, "w" + tag, "title", rezip(new_title("w", "w_" + tag), add={"run.bat": b"x"}), img)
    check(st == 400, "a new title with a .bat is refused: %s %s" % (st, r.get("error")))
    # a 2.2.9 client: a stock title's edit under the old ticks, no kinds=
    st, r = upload(a, st_name, "arena", stock_title(st_name), img)
    stock = r.get("id")
    check(st == 200 and stock, "2.2.9-style: a stock title's edit (new=0) typed arena is taken (%s %s)" % (st, r))
    st, r = upload(a, ar_name, "arena", arena_mod(ar_name), img)
    arena = r.get("id")
    check(st == 200 and arena, "an arena mod (%s)" % st)
    st, r = upload(a, tk_name, "title", stock_title(tk_name), img)
    ticked = r.get("id")
    check(st == 200 and ticked, "2.3.0: a stock title's edit typed title is taken (%s %s)" % (st, r))

    # an old client: no kinds=
    st, n_old, total_old, res = listing(url, "q=" + tag)
    check(st == 200 and nt_name not in n_old and st_name in n_old and tk_name in n_old and ar_name in n_old,
          "old client: the new title is not listed; both stock edits are: %s" % n_old)
    check(total_old == len(n_old), "old client: the total counts only what it is shown (%s / %s)" % (total_old, n_old))
    st, n, _, _ = listing(url, "sort=popular&q=" + tag)
    check(nt_name not in n, "old client: not in the popular row either: %s" % n)
    st, r = anon(url, "/api/mods/%d" % nt)
    check(st == 404, "old client: the new title's page is 404 (%s)" % st)
    st, _ = request(url + "/api/mods/%d/file" % nt)
    check(st == 404, "old client: the new title's file is 404 (%s)" % st)
    st, _ = request(url + "/api/mods/%d/file" % stock)
    check(st == 200, "old client: the stock edit's file (%s)" % st)
    check("title" in res.get("kinds", []), "the search answer lists kinds: %s" % res.get("kinds"))

    # a 2.3.0 client
    st, n_new, total_new, _ = listing(url, "kinds=weapon,title&q=" + tag)
    check(st == 200 and {nt_name, st_name, tk_name, ar_name} <= set(n_new) and total_new == len(n_new),
          "new client: all four listed, total %s: %s" % (total_new, n_new))
    st, n, _, _ = listing(url, "kinds=weapon,title&type=title&q=" + tag)
    check(st == 200 and sorted(n) == sorted([nt_name, tk_name]), "new client: type=title: %s" % n)
    st, n, _, _ = listing(url, "kinds=weapon&q=" + tag)
    check(nt_name not in n, "a client asking weapon only doesn't get the new title: %s" % n)
    st, r = anon(url, "/api/mods/%d?kinds=weapon,title" % nt)
    check(st == 200 and r.get("types") == ["title"], "new client: the page, types %s" % r.get("types"))
    st, _ = request(url + "/api/mods/%d/file?kinds=title" % nt)
    check(st == 200, "new client: the file (%s)" % st)

    # owner edits
    st, r = a.call("PATCH", "/api/mods/%d" % ticked, {"types": "arena", "tags": "edit"})
    st2, r2 = anon(url, "/api/mods/%d" % ticked)
    check(st == 200 and sorted(r2.get("types", [])) == ["arena", "title"],
          "2.2.9-style edit of a Title-ticked stock edit: Title stays (%s %s)" % (st, r2.get("types")))
    st, r = a.call("PATCH", "/api/mods/%d" % stock, {"types": "arena", "description": "edited by 2.2.9"})
    check(st == 200, "2.2.9-style edit of a stock title's edit under arena (%s %s)" % (st, r))
    st, r = a.call("PATCH", "/api/mods/%d?kinds=weapon,title" % nt, {"types": "arena"})
    check(st == 400, "new client: a new title -> arena is refused: %s %s" % (st, r))
    st, r = a.call("PATCH", "/api/mods/%d?kinds=weapon,title" % nt, {"types": "title,arena"})
    check(st == 400, "new client: a new title + arena is refused: %s %s" % (st, r))
    st, r = a.call("PATCH", "/api/mods/%d?kinds=weapon,title" % arena, {"types": "title"})
    check(st == 400, "new client: an arena mod can't be ticked Title: %s %s" % (st, r))
    st, r = a.call("PATCH", "/api/mods/%d?kinds=weapon,title" % stock, {"types": "title"})
    check(st == 200, "new client: a stock title's edit can be ticked Title (%s %s)" % (st, r))
    st, r = a.call("PATCH", "/api/mods/%d" % nt, {"name": nt_name, "types": "arena"})
    st2, r2 = anon(url, "/api/mods/%d?kinds=title" % nt)
    check(st == 200 and r2.get("types") == ["title"], "an old client's edit of a new title keeps Title (%s %s)" % (
        st, r2.get("types")))

    # file updates
    st, r = send(a, "/api/mods/%d/file" % nt, "PUT", {"version": "1.1"}, stock_title(), query="?kinds=weapon,title")
    check(st == 200, "a new title's update to a stock edit (still type=title) is taken (%s %s)" % (st, r))
    st, r = send(a, "/api/mods/%d/file" % nt, "PUT", {"version": "1.2"}, arena_mod("a"), query="?kinds=weapon,title")
    check(st == 400, "a title mod's update to an arena file is refused: %s %s" % (st, r.get("error")))
    st, n, _, _ = listing(url, "q=" + tag)
    check(nt_name in n, "after its update to new=0 the mod is listed for an old client too: %s" % n)
    st, r = send(a, "/api/mods/%d/file" % nt, "PUT", {"version": "1.3"}, new_title(nt_name, "nb_" + tag),
                 query="?kinds=weapon,title")
    check(st == 200, "back to a new title (%s %s)" % (st, r))
    st, n, _, _ = listing(url, "q=" + tag)
    check(nt_name not in n, "a new title again: hidden from an old client: %s" % n)
    st, r = send(a, "/api/mods/%d/file" % stock, "PUT", {"version": "1.1"}, new_title("s", "s_" + tag),
                 query="?kinds=weapon,title")
    check(st == 200, "a Title-ticked stock edit can become a new title (%s %s)" % (st, r))
    st, r = send(a, "/api/mods/%d/file" % arena, "PUT", {"version": "1.1"}, new_title("q", "q_" + tag),
                 query="?kinds=weapon,title")
    check(st == 400, "an arena mod's update to a new title (ticked arena) is refused: %s %s" % (st, r.get("error")))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=8535)
    ap.add_argument("--data-root", help="where the throwaway data folder goes (default: the temp folder)")
    ap.add_argument("--keep", action="store_true", help="leave the data folder")
    ap.add_argument("--real", nargs="*", default=[], help="real .svrmod files to check (never kept)")
    args = ap.parse_args()
    files_check(args.real)
    if args.data_root:
        os.makedirs(args.data_root, exist_ok=True)
    data = tempfile.mkdtemp(prefix="svr_title_", dir=args.data_root)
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
