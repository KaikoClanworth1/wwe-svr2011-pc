"""Kaiko's Ports: the dashboard's start page (/svr-admin/) and the other ports that send their reports here
(port/docs/KAIKOS_PORTS.md is the guide for them).

SvR 2011 (svr11) and SvR Anthology are the two built-in ports: their dashboards and clients are as they always were.
Every other port is a line in <data>/ports.json - never in code, so adding one needs no new server:

    {"ports": [{"id", "name", "about", "added", "by", "paused", "quota_mb", "day_limit", "english_only", "picture"}],
     "builtin": {"svr11": {"name", "about", "picture"}, ...},     (a built-in card's own words / picture)
     "removed": ["id", ...],                                       (taken off the list; their reports stay)
     "codes": [{"key", "hash", "made", "until", "by", "note"}],    (one-time codes: only their SHA-256)
     "sync": {"hash", "made", "by"}}                               (the RecompLauncher sync's key: only its SHA-256)

A port or a built-in one may also have "github": "owner/name" and "recomp": "<its id on RecompLauncher>" - where
players leave issues elsewhere (issues.py: copied here to be read; its KNOWN is used for a port that has none).

and its picture is <data>/port_pictures/<id>.<png|jpg|webp>. The file may be edited by hand while the server runs (it
is read again when it changed).

A port is added by the signed-in admin: by hand on the page, or with a one-time code the page makes, which the other
project sends once (POST <base>/api/ports/register). Nothing public adds a port, changes one or reads its reports. A
port's id is no secret and gives nothing but sending reports and asking about the ones you have the receipt of.

The public routes are SvR 2011's own with ?port=<id> (nginx matches the address without its query, so the body limits
it has for /svr/api/reports, /reply and /edit hold and a new port needs no new rule). Without ?port= those routes are
exactly what the released clients have. Each port has its own store (reports.py port_store), its own limits here, and
they share a few upload places and threads of their own, so a busy or broken port can't hold SvR 2011's up."""
import asyncio
import base64
import collections
import concurrent.futures
import hashlib
import html
import json
import os
import re
import secrets
import threading
import time

from aiohttp import web

import admin_auth as aa
import gamespy as gs
import issues
import reports

BUILTIN = {
    "svr11": {"name": "WWE SmackDown vs. Raw 2011", "about": "The PC, Android and Switch port: reports, suggestions, "
              "online, Community Creations, Discovery.", "url": "svr11/"},
    "anthology": {"name": "SvR Anthology", "about": "The launcher and phone app's reports.", "url": "svr11/#anthology"},
}
RESERVED = set(BUILTIN) | {"svr", "svr2011", "admin", "api", "login", "logout", "ports", "port", "new", "static", "assets"}
# (names Windows keeps for devices: a port's id is a folder on the storage node)
RESERVED |= {pid + "-issues" for pid in BUILTIN}  # (a built-in port's issues from elsewhere: a page of its own)
RESERVED |= {"con", "prn", "aux", "nul"} | {d + str(n) for d in ("com", "lpt") for n in range(10)}
MAX_PORTS = 50
MAX_CODES = 10
CODE_LIFE = 24 * 3600
MAX_PICTURE = 700 << 10      # (nginx passes 1 MB under /svr-admin/)
QUOTA_MB = 1024              # one port's reports together (reports.PORTS_QUOTA: all the ports')
DAY_LIMIT = 300              # reports and suggestions a day, one port, every player together
# one address, one port
SEND_LIMITS = ((600, 5), (86400, 20))        # reports and suggestions
CHANGE_LIMITS = ((600, 5), (86400, 20))      # answers and changes
ASK_LIMITS = ((600, 60),)                    # receipt lookups, /api/ports/<id>
CODE_LIMITS = ((900, 10),)                   # wrong codes from one address
CODE_LIMITS_ALL = ((3600, 100),)             # ... and from everywhere
MAX_ZIP = 15 << 20
MAX_IMAGE = 5 << 20
MAX_IMAGES = reports.MAX_IMAGES              # (5)
MAX_REPLY_IMAGES = reports.MAX_REPLY_IMAGES  # (3)
MAX_JSON = 64 << 10
MAX_REGISTER = 1 << 20       # (a picture as base64)
UPLOADS = 4                  # port uploads read at once (each up to 40 MB, in memory)
UPLOADS_PER_IP = 2
UPLOAD_TIME = 600            # seconds one may take
HERE = os.path.dirname(os.path.abspath(__file__))


def now():
    return time.time()


def one_line(text, cap):
    """Text as the page keeps it: no control characters, one line."""
    return " ".join("".join(c if ord(c) >= 32 and ord(c) != 127 else " " for c in str(text or "")).split())[:cap]


class Refused(Exception):
    """A request refused: (HTTP status, code, the words)."""
    def __init__(self, status, code, why):
        super().__init__(why)
        self.status, self.code, self.why = status, code, why


class PortList:
    """<data>/ports.json and the pictures."""

    def __init__(self, data, log):
        self.path = os.path.join(data, "ports.json")
        self.pictures = os.path.join(data, "port_pictures")
        self.log = log
        self.lock = threading.RLock()
        self.data, self.stamp, self.broken = self._empty(), None, False
        self.read()

    @staticmethod
    def _empty():
        return {"ports": [], "builtin": {}, "removed": [], "codes": [], "sync": {}}

    def _stamp(self):
        try:
            st = os.stat(self.path)
            return st.st_mtime_ns, st.st_size
        except OSError:
            return None

    @staticmethod
    def _links(p):
        """Its "github" and "recomp" when it has them ("": switched off), else neither key."""
        got = {"github": issues.clean_repo(p["github"]) if p.get("github") is not None else None,
               "recomp": issues.clean_recomp_id(p["recomp"]) if p.get("recomp") is not None else None}
        return {k: v for k, v in got.items() if v is not None}

    def read(self):
        """The file again when it changed. A file that can't be read keeps the list as it was and stops writes (so a
        slip in a hand edit is never overwritten)."""
        with self.lock:
            stamp = self._stamp()
            if stamp == self.stamp:
                return
            self.stamp = stamp
            if stamp is None:
                self.data, self.broken = self._empty(), False
                return
            try:
                with open(self.path, encoding="utf-8-sig") as f:
                    raw = json.load(f)
                data = self._empty()
                seen = set()
                for p in raw.get("ports") or []:
                    pid = str(p.get("id") or "")
                    if not re.fullmatch(reports.PORT_ID, pid) or pid in RESERVED or pid in seen:
                        self.log("ports: ports.json: the id %r can't be used - left out" % pid[:40])
                        continue
                    seen.add(pid)
                    data["ports"].append({
                        "id": pid, "name": one_line(p.get("name"), 60) or pid, "about": one_line(p.get("about"), 200),
                        "added": int(p.get("added") or 0), "by": one_line(p.get("by"), 60),
                        "paused": bool(p.get("paused")), "english_only": bool(p.get("english_only", True)),
                        "quota_mb": max(1, min(10240, int(p.get("quota_mb") or QUOTA_MB))),
                        "day_limit": max(1, min(5000, int(p.get("day_limit") or DAY_LIMIT))),
                        "picture": str(p.get("picture") or ""), **self._links(p)})
                for pid, p in (raw.get("builtin") or {}).items():
                    if pid in BUILTIN and isinstance(p, dict):
                        data["builtin"][pid] = {"name": one_line(p.get("name"), 60), "about": one_line(p.get("about"), 200),
                                                "picture": str(p.get("picture") or ""), **self._links(p)}
                data["removed"] = [str(x) for x in raw.get("removed") or []]
                data["codes"] = [c for c in raw.get("codes") or [] if isinstance(c, dict) and c.get("hash")]
                sync = raw.get("sync")
                data["sync"] = sync if isinstance(sync, dict) and sync.get("hash") else {}
                self.data, self.broken = data, False
            except (OSError, ValueError, TypeError, AttributeError) as e:
                self.broken = True
                self.log("ports: %s can't be read (%s) - the list stays as it was, nothing is written over it" % (
                    self.path, e))

    def _write(self):
        if self.broken:
            raise Refused(409, "list_broken", "ports.json on the server can't be read - fix it there first.")
        tmp = self.path + ".tmp"
        with open(tmp, "w", encoding="utf-8") as f:
            json.dump(self.data, f, indent=1, ensure_ascii=False)
        os.replace(tmp, self.path)
        self.stamp = self._stamp()

    def get(self, pid):
        """Another port's entry (a copy), or None - never a built-in one."""
        with self.lock:
            self.read()
            return next((dict(p) for p in self.data["ports"] if p["id"] == pid), None)

    def cards(self):
        with self.lock:
            self.read()
            out = []
            for pid, b in BUILTIN.items():
                mine = self.data["builtin"].get(pid, {})
                out.append({"id": pid, "builtin": True, "url": b["url"], "name": mine.get("name") or b["name"],
                            "about": mine.get("about") or b["about"], "picture": self.picture(pid)[1],
                            **{k: mine[k] for k in ("github", "recomp") if k in mine}})
            for p in self.data["ports"]:
                out.append(dict(p, builtin=False, url=p["id"] + "/", picture=self.picture(p["id"])[1]))
            return out

    def any(self, pid):
        """A port's entry with its name, a built-in one's too, or None."""
        return next((c for c in self.cards() if c["id"] == pid), None)

    # pictures
    def picture(self, pid):
        """-> (its file, a version for its address) or (None, "")"""
        with self.lock:
            if pid in BUILTIN:
                name = self.data["builtin"].get(pid, {}).get("picture", "")
            else:
                name = next((p["picture"] for p in self.data["ports"] if p["id"] == pid), "")
            if re.fullmatch(re.escape(pid) + r"\.(png|jpg|webp)", name or ""):
                path = os.path.join(self.pictures, name)
            elif pid in BUILTIN:
                path = os.path.join(HERE, "ports_%s.png" % pid)
            else:
                return None, ""
        try:
            return path, "%x" % os.stat(path).st_mtime_ns
        except OSError:
            return None, ""

    def set_picture(self, pid, data):
        ext = reports.image_ext(data)
        if not ext:
            raise Refused(400, "bad_picture", "The picture must be a PNG, JPEG or WebP.")
        if len(data) > MAX_PICTURE:
            raise Refused(413, "too_large", "The picture is too large (%d KB at most)." % (MAX_PICTURE >> 10))
        with self.lock:
            self.read()
            entry = self._entry(pid)
            os.makedirs(self.pictures, exist_ok=True)
            name = "%s.%s" % (pid, ext)
            tmp = os.path.join(self.pictures, name + ".tmp")
            with open(tmp, "wb") as f:
                f.write(data)
            os.replace(tmp, os.path.join(self.pictures, name))
            for other in ("png", "jpg", "webp"):
                if other != ext and os.path.exists(os.path.join(self.pictures, "%s.%s" % (pid, other))):
                    os.remove(os.path.join(self.pictures, "%s.%s" % (pid, other)))
            entry["picture"] = name
            self._write()

    def _entry(self, pid):
        if pid in BUILTIN:
            return self.data["builtin"].setdefault(pid, {"name": "", "about": "", "picture": ""})
        entry = next((p for p in self.data["ports"] if p["id"] == pid), None)
        if entry is None:
            raise Refused(404, "no_such_port", "No port is called %s." % one_line(pid, 40))
        return entry

    # the admin's changes
    def _new(self, raw, by, again):
        """A new entry from {id, name, about} (the lock held). again: a removed id may come back (the admin's own)."""
        pid = str(raw.get("id") or "").strip().lower()
        if not re.fullmatch(reports.PORT_ID, pid) or pid in RESERVED:
            raise Refused(400, "bad_id", "The id must be 2-24 characters: a-z first, then a-z, 0-9 and dashes (and not a "
                                         "name this server uses itself).")
        name = one_line(raw.get("name"), 60)
        if not name:
            raise Refused(400, "bad_name", "The port needs a name (60 characters at most).")
        if any(p["id"] == pid for p in self.data["ports"]):
            raise Refused(409, "id_taken", "There is a port called %s already." % pid)
        if pid in self.data["removed"] and not again:
            raise Refused(409, "id_taken", "The id %s was used before - the owner can add it again by hand." % pid)
        if len(self.data["ports"]) >= MAX_PORTS:
            raise Refused(409, "list_full", "The list is full (%d ports)." % MAX_PORTS)
        return {"id": pid, "name": name, "about": one_line(raw.get("about"), 200), "added": int(now()), "by": by,
                "paused": False, "quota_mb": QUOTA_MB, "day_limit": DAY_LIMIT, "english_only": True, "picture": ""}

    def add(self, raw, by):
        with self.lock:
            self.read()
            entry = self._new(raw, by, True)
            self.data["ports"].append(entry)
            self.data["removed"] = [x for x in self.data["removed"] if x != entry["id"]]
            self._write()
        self.log("ports: %s added by %s" % (entry["id"], by))
        return dict(entry)

    def edit(self, pid, raw, by):
        with self.lock:
            self.read()
            entry, links = self._entry(pid), {}
            if "name" in raw:
                name = one_line(raw["name"], 60)
                if not name and pid not in BUILTIN:
                    raise Refused(400, "bad_name", "The port needs a name (60 characters at most).")
                entry["name"] = name
            if "about" in raw:
                entry["about"] = one_line(raw["about"], 200)
            for k, clean, why in (("github", issues.clean_repo, "GitHub: the repository's address, or owner/name."),
                                  ("recomp", issues.clean_recomp_id, "RecompLauncher: the game's address there, or its id.")):
                if k in raw:
                    got = clean(raw[k])
                    if got is None:
                        raise Refused(400, "bad_" + k, why)
                    links[k] = got
            entry.update(links)
            if pid not in BUILTIN:
                for k in ("paused", "english_only"):
                    if k in raw:
                        entry[k] = raw[k] is True
                for k, low, high in (("quota_mb", 1, 10240), ("day_limit", 1, 5000)):
                    if k in raw:
                        try:
                            entry[k] = max(low, min(high, int(raw[k])))
                        except (TypeError, ValueError):
                            raise Refused(400, "bad_number", "%s must be a number." % k)
            self._write()
        self.log("ports: %s changed by %s" % (pid, by))

    def remove(self, pid, by):
        with self.lock:
            self.read()
            if pid in BUILTIN:
                raise Refused(400, "builtin", "That one is part of the server.")
            self._entry(pid)
            self.data["ports"] = [p for p in self.data["ports"] if p["id"] != pid]
            if pid not in self.data["removed"]:
                self.data["removed"].append(pid)
            self._write()
        self.log("ports: %s removed by %s (its reports stay on the storage node)" % (pid, by))

    # one-time codes
    def _live_codes(self):
        return [c for c in self.data["codes"] if float(c.get("until") or 0) > now()]

    def codes(self):
        with self.lock:
            self.read()
            return [{k: c.get(k) for k in ("key", "made", "until", "by", "note")} for c in self._live_codes()]

    def make_code(self, by, note=""):
        """-> the code: shown once, only its hash is kept."""
        raw = base64.b32encode(secrets.token_bytes(15)).decode("ascii")  # (24 characters, 120 bits)
        code = "KP-" + "-".join(raw[i:i + 4] for i in range(0, 24, 4))
        with self.lock:
            self.read()
            live = self._live_codes()
            if len(live) >= MAX_CODES:
                raise Refused(409, "codes_full", "%d codes are waiting already - cancel one first." % MAX_CODES)
            c = {"key": secrets.token_hex(4), "hash": self._hash(code), "made": int(now()), "until": int(now() + CODE_LIFE),
                 "by": by, "note": one_line(note, 60)}
            self.data["codes"] = live + [c]
            self._write()
        self.log("ports: %s made a one-time code (%s)" % (by, c["key"]))
        return code, c

    def drop_code(self, key, by):
        with self.lock:
            self.read()
            keep = [c for c in self.data["codes"] if c.get("key") != key]
            if len(keep) == len(self.data["codes"]):
                raise Refused(404, "no_such_code", "That code is gone already.")
            self.data["codes"] = keep
            self._write()
        self.log("ports: %s cancelled the one-time code %s" % (by, key))

    @staticmethod
    def _hash(code):
        return hashlib.sha256("".join(c for c in str(code or "").upper() if c.isalnum()).encode("utf-8")).hexdigest()

    # the RecompLauncher sync's key (port/tools/recomplauncher_sync): one at a time, a new one ends the old
    def make_sync(self, by):
        """-> the key: shown once, only its hash is kept."""
        key = "RL-" + secrets.token_urlsafe(32)
        with self.lock:
            self.read()
            self.data["sync"] = {"hash": hashlib.sha256(key.encode()).hexdigest(), "made": int(now()), "by": by}
            self._write()
        self.log("ports: %s made a RecompLauncher sync key" % by)
        return key

    def drop_sync(self, by):
        with self.lock:
            self.read()
            self.data["sync"] = {}
            self._write()
        self.log("ports: %s switched the RecompLauncher sync off" % by)

    def sync_made(self):
        with self.lock:
            self.read()
            return self.data["sync"].get("made") or 0

    def sync_ok(self, key):
        with self.lock:
            self.read()
            want = str(self.data["sync"].get("hash") or "")
        return bool(want) and secrets.compare_digest(want, hashlib.sha256(str(key or "").encode("utf-8", "replace")).hexdigest())

    def register(self, code, raw):
        """A port added with a one-time code: the code goes with it. A code with a refused entry stays good."""
        h = self._hash(code)
        with self.lock:
            self.read()
            hit = next((c for c in self._live_codes() if secrets.compare_digest(str(c.get("hash")), h)), None)
            if not hit:
                raise Refused(403, "bad_code", "That code isn't valid: wrong, used already, cancelled or over a day old. "
                                               "Ask the owner for a new one.")
            entry = self._new(raw, "code %s" % hit["key"], False)
            self.data["ports"].append(entry)
            self.data["codes"] = [c for c in self._live_codes() if c is not hit]
            self._write()
        self.log("ports: %s added with the one-time code %s" % (entry["id"], hit["key"]))
        return dict(entry)


class Limits:
    """How many times each key did something lately (memory only)."""

    def __init__(self):
        self.times = collections.defaultdict(collections.deque)
        self.swept = now()

    def over(self, key, limits):
        t, q = now(), self.times[key]
        while q and q[0] < t - limits[-1][0]:
            q.popleft()
        return any(sum(1 for x in q if x >= t - span) >= most for span, most in limits)

    def count(self, key):
        t = now()
        self.times[key].append(t)
        if t - self.swept > 3600:  # (keys of players long gone)
            self.swept = t
            for k in [k for k, q in self.times.items() if not q or q[-1] < t - 86400]:
                del self.times[k]


class Ports:
    """The routes: public ones for the other ports' clients, the dashboard's for the signed-in admin."""

    def __init__(self, server, data):
        self.server = server
        self.list = PortList(data, gs.log)
        self.issues = issues.Issues(data, gs.log)
        self.issue_pool = concurrent.futures.ThreadPoolExecutor(2, thread_name_prefix="issues")  # (GitHub may be slow)
        self.limits = Limits()
        self.uploads = collections.Counter()  # address -> uploads being read
        # (threads of their own: a storage node that hangs on a port's call never takes SvR 2011's)
        self.pool = concurrent.futures.ThreadPoolExecutor(4, thread_name_prefix="ports")
        with open(os.path.join(HERE, "ports.html"), encoding="utf-8") as f:
            self.page_html = f.read()

    def run(self, fn, *args):
        return asyncio.get_running_loop().run_in_executor(self.pool, fn, *args)

    def store(self, port):
        store = self.server.reports.port_store(port["id"])
        store.quota = port["quota_mb"] << 20
        return store

    # -- the public side ------------------------------------------------------------------------------------------

    @staticmethod
    def no(status, code, why):
        return web.json_response({"ok": False, "code": code, "error": why}, status=status)

    def public(self, fn):
        """A public handler's frame: Refused -> its JSON answer; a full disk -> 507; anything else the node did -> 503."""
        async def handler(request):
            try:
                return await fn(request)
            except Refused as e:
                return self.no(e.status, e.code, e.why)
            except (web.HTTPException, asyncio.CancelledError, ConnectionError):
                raise
            except Exception as e:
                gs.log("ports: %s %s failed: %s: %s" % (request.method, request.path, e.__class__.__name__, e))
                if isinstance(e, OSError) and gs.disk_full(e):
                    return self.no(507, "storage_full", "The report storage is full - try again later.")
                return self.no(503, "storage_down", "The report store didn't answer - try again later.")
        return handler

    def the_port(self, pid, sending=False):
        port = self.list.get(pid) if re.fullmatch(reports.PORT_ID, pid or "") else None
        if not port:
            raise Refused(404, "no_such_port", "No such port here.")
        if sending and port["paused"]:
            raise Refused(403, "port_paused", "Reports for this game are switched off at the moment.")
        return port

    def limited(self, key, limits):
        if self.limits.over(key, limits):
            raise Refused(429, "too_many", "Too many from here - try again later.")

    @staticmethod
    async def body(request, cap):
        if (request.content_length or 0) > cap:
            raise Refused(413, "too_large", "Too large (%d KB at most)." % (cap >> 10))
        out = bytearray()
        async for chunk in request.content.iter_chunked(1 << 16):
            out += chunk
            if len(out) > cap:
                raise Refused(413, "too_large", "Too large (%d KB at most)." % (cap >> 10))
        return bytes(out)

    async def json_body(self, request, cap=MAX_JSON):
        try:
            got = json.loads((await self.body(request, cap)).decode("utf-8-sig"))
        except ValueError:
            got = None
        if not isinstance(got, dict):
            raise Refused(400, "bad_request", "Send a JSON object.")
        return got

    async def parts(self, request, images, zip_cap=0):
        """A multipart body -> (the report part's JSON, the zip or b"", [pictures]), each checked. Few are read at
        once: each is held in memory."""
        ip = self.server.client_ip(request)
        cap = zip_cap + images * MAX_IMAGE + (1 << 20)
        if (request.content_length or 0) > cap:
            raise Refused(413, "too_large", "Too large (%d MB at most in all)." % (cap >> 20))
        if sum(self.uploads.values()) >= UPLOADS or self.uploads[ip] >= UPLOADS_PER_IP:
            raise Refused(503, "busy", "Busy at the moment - try again in a minute.")
        self.uploads[ip] += 1
        try:
            return await asyncio.wait_for(self._parts(request, images, zip_cap), UPLOAD_TIME)
        except asyncio.TimeoutError:
            raise Refused(408, "too_slow", "The upload took too long - try again.")
        finally:
            self.uploads[ip] -= 1
            if self.uploads[ip] <= 0:
                del self.uploads[ip]

    async def _parts(self, request, images, zip_cap):
        meta, zip_bytes, pics = None, b"", {}
        try:
            reader = await request.multipart()
            while True:
                part = await reader.next()
                if part is None:
                    break
                name = getattr(part, "name", None) or ""
                cap = (MAX_JSON if name == "report" else zip_cap if name == "zip" else
                       MAX_IMAGE if re.fullmatch(r"image\d", name) else 0)
                if not cap:  # (an unknown part: not read)
                    raise Refused(400, "bad_request", "Unknown part: %s." % one_line(name, 40))
                data = bytearray()
                while True:
                    chunk = await part.read_chunk(1 << 16)
                    if not chunk:
                        break
                    data += chunk
                    if len(data) > cap:
                        raise Refused(413, "too_large", "%s is too large (%s at most)." % (
                            name, "%d MB" % (cap >> 20) if cap >= 1 << 20 else "%d KB" % (cap >> 10)))
                if name == "report":
                    meta = json.loads(bytes(data).decode("utf-8-sig"))
                elif name == "zip":
                    zip_bytes = bytes(data)
                else:
                    pics[int(name[5:])] = bytes(data)
        except (ValueError, AssertionError, KeyError, AttributeError):
            raise Refused(400, "bad_request", "Send multipart/form-data with a JSON part named report.")
        if not isinstance(meta, dict):
            raise Refused(400, "bad_request", "Send multipart/form-data with a JSON part named report.")
        if len(pics) > images:
            raise Refused(400, "bad_request", "%d pictures at most." % images)
        if zip_bytes and zip_bytes[:2] != b"PK":
            raise Refused(400, "bad_zip", "zip: not a zip file.")
        for n, img in sorted(pics.items()):
            if not reports.image_ext(img):
                raise Refused(400, "bad_picture", "image%d: only PNG, JPEG or WebP pictures." % n)
        return meta, zip_bytes, [pics[n] for n in sorted(pics)]

    async def info(self, request):
        """GET /api/ports/<id> -> {ok, id, name, paused, english_only, limits}: a client's check that it's set up."""
        key = "ask:" + self.server.client_ip(request)
        self.limited(key, ASK_LIMITS)
        self.limits.count(key)
        port = self.the_port(request.match_info["port"])
        return web.json_response({"ok": True, "id": port["id"], "name": port["name"], "paused": port["paused"],
                                  "english_only": port["english_only"],
                                  "limits": {"zip": MAX_ZIP, "image": MAX_IMAGE, "images": MAX_IMAGES,
                                             "reply_images": MAX_REPLY_IMAGES, "per_10_minutes": SEND_LIMITS[0][1],
                                             "per_day": SEND_LIMITS[1][1]}})

    async def send(self, request):
        """POST /api/reports?port=<id>: multipart report (JSON), zip, image0-4 -> {ok, id, secret, signature,
        seen_before}."""
        port = self.the_port(request.query["port"], sending=True)
        mine = "send:%s:%s" % (port["id"], self.server.client_ip(request))
        whole = "day:" + port["id"]
        day = ((86400, port["day_limit"]),)
        self.limited(mine, SEND_LIMITS)
        if self.limits.over(whole, day):
            raise Refused(429, "port_busy", "This game has had all the reports it can take today - try again tomorrow.")
        meta, zip_bytes, images = await self.parts(request, MAX_IMAGES, MAX_ZIP)
        meta, why = reports.port_meta(meta, port["english_only"])
        if why:
            raise Refused(400, "bad_report", why)
        self.limited(mine, SEND_LIMITS)  # (others from here may have got in while this one was read)
        self.limits.count(mine)
        self.limits.count(whole)
        got = await self.run(self.store(port).add, meta, zip_bytes, images)
        if got.get("ok") is False:
            gs.log("ports: a report for %s refused: %s" % (port["id"], got.get("code")))
            raise Refused(507, got.get("code") or "storage_full", got.get("error") or "The report storage is full.")
        gs.log("ports: %s: %s %s from %s %s (%d KB zip, %d pictures), seen %d before" % (
            port["id"], meta["kind"], got["id"], meta["app"], one_line(meta["version"], 40), len(zip_bytes) >> 10,
            len(images), got["seen_before"]))
        return web.json_response({"ok": True, "id": got["id"], "secret": got.get("secret", ""),
                                  "signature": got["signature"], "seen_before": got["seen_before"]})

    async def status(self, request):
        """POST /api/reports/status?port=<id> {"reports": [{"id", "secret"}]} -> {ok, reports: [...]}"""
        port = self.the_port(request.query["port"])
        key = "ask:" + self.server.client_ip(request)
        self.limited(key, ASK_LIMITS)
        self.limits.count(key)
        receipts = (await self.json_body(request)).get("reports")
        if not isinstance(receipts, list):
            raise Refused(400, "bad_request", "reports: a list of {id, secret}.")
        return web.json_response({"ok": True, "reports": await self.run(self.store(port).status,
                                                                        receipts[:reports.MAX_STATUS_IDS])})

    def words(self, port, *texts):
        if any(reports.has_url(t) for t in texts):
            raise Refused(400, "bad_report", reports.url_refusal())
        if port["english_only"] and not all(reports.is_english(t) for t in texts):
            raise Refused(400, "bad_report", reports.english_refusal())

    async def reply(self, request):
        """POST /api/reports/reply?port=<id>: multipart report {id, secret, text}, image0-2 -> {ok}"""
        port = self.the_port(request.query["port"], sending=True)
        key = "change:%s:%s" % (port["id"], self.server.client_ip(request))
        self.limited(key, CHANGE_LIMITS)
        meta, _, images = await self.parts(request, MAX_REPLY_IMAGES)
        text = str(meta.get("text") or "").replace("\r\n", "\n").strip()[:reports.MAX_REPLY]
        if not text and not images:
            raise Refused(400, "bad_report", "Write an answer first.")
        self.words(port, text)
        self.limits.count(key)
        ok, why = await self.run(self.store(port).reply, str(meta.get("id") or ""), meta.get("secret"), text, images)
        if not ok:
            raise Refused(404 if why == "No such report." else 409, "refused", why)
        gs.log("ports: %s: %s answered" % (port["id"], meta.get("id")))
        return web.json_response({"ok": True})

    async def edit(self, request):
        """POST /api/reports/edit?port=<id>: multipart report {id, secret, what, before, contact}, image0-4 ->
        {ok, edits, pictures}"""
        port = self.the_port(request.query["port"], sending=True)
        key = "change:%s:%s" % (port["id"], self.server.client_ip(request))
        self.limited(key, CHANGE_LIMITS)
        meta, _, images = await self.parts(request, MAX_IMAGES)
        what, before, contact = (str(meta.get(k) or "").replace("\r\n", "\n").strip() for k in ("what", "before", "contact"))
        self.words(port, what, before)
        if reports.has_url(contact):
            raise Refused(400, "bad_report", reports.url_refusal())
        self.limits.count(key)
        store = self.store(port)
        ok, got = await self.run(lambda: store.edit(str(meta.get("id") or ""), meta.get("secret"), what, before, contact,
                                                    images))
        if not ok:
            raise Refused(404 if got == "No such report." else 409, "refused", got)
        gs.log("ports: %s: %s edited" % (port["id"], meta.get("id")))
        return web.json_response({"ok": True, "edits": got.get("edits", 0), "pictures": got.get("pictures", 0)})

    async def not_here(self, request):
        """The SvR 2011-only report routes with a ?port="""
        raise Refused(404, "not_offered", "That isn't offered to other ports.")

    async def register(self, request):
        """POST /api/ports/register {code, id, name, about, picture (base64)} -> {ok, port, send}"""
        ip = self.server.client_ip(request)
        if self.limits.over("code:" + ip, CODE_LIMITS) or self.limits.over("code", CODE_LIMITS_ALL):
            raise Refused(429, "too_many", "Too many wrong codes - try again later.")
        raw = await self.json_body(request, MAX_REGISTER)
        picture = None
        if raw.get("picture"):
            try:
                picture = base64.b64decode(str(raw["picture"]).split(",")[-1], validate=True)
            except ValueError:
                raise Refused(400, "bad_picture", "picture: base64 of a PNG, JPEG or WebP.")
            if not reports.image_ext(picture):
                raise Refused(400, "bad_picture", "The picture must be a PNG, JPEG or WebP.")
            if len(picture) > MAX_PICTURE:
                raise Refused(413, "too_large", "The picture is too large (%d KB at most)." % (MAX_PICTURE >> 10))
        try:
            port = self.list.register(raw.get("code"), raw)
        except Refused as e:
            if e.code == "bad_code":
                self.limits.count("code:" + ip)
                self.limits.count("code")
                gs.log("ports: a wrong one-time code from %s" % ip)
            raise
        if picture:
            self.list.set_picture(port["id"], picture)
        return web.json_response({"ok": True, "port": {k: port[k] for k in ("id", "name", "about")},
                                  "send": self.server.base + "/api/reports?port=" + port["id"]})

    async def sync(self, request):
        """POST /api/ports/recomplauncher, X-Sync-Key: {reports: [...]} -> {ok, reports}: the owner's browser sends its
        RecompLauncher reports (issues.py). The key can do only this."""
        ip = self.server.client_ip(request)
        if self.limits.over("sync:" + ip, CODE_LIMITS) or self.limits.over("sync", CODE_LIMITS_ALL):
            raise Refused(429, "too_many", "Too many wrong keys - try again later.")
        if not self.list.sync_ok(request.headers.get("X-Sync-Key")):
            self.limits.count("sync:" + ip)
            self.limits.count("sync")
            raise Refused(403, "bad_key", "That sync key isn't valid (any more): make a new one on the Kaiko's Ports page.")
        raw = await self.json_body(request, issues.MAX_PUSH)
        try:
            n = await self.run_issues(self.issues.put_recomp, raw)
        except ValueError as e:
            gs.log("ports: a RecompLauncher sync refused: %s" % e)
            raise Refused(400, "bad_reports", str(e))
        return web.json_response({"ok": True, "reports": n})

    # -- GitHub's issues, in the background ---------------------------------------------------------------------------

    def run_issues(self, fn, *args):
        return asyncio.get_running_loop().run_in_executor(self.issue_pool, fn, *args)

    def repos(self):
        return sorted({issues.links(c)[0] for c in self.list.cards()} - {""})

    async def watch(self):
        """One repository at a time, for as long as the server runs."""
        while True:
            await asyncio.sleep(float(os.environ.get("SVR2011_GITHUB_TICK", 20)))  # (tests: shorter)
            try:
                repo = self.issues.due(self.repos())
                if repo:
                    await self.run_issues(self.issues.pull, repo)
            except Exception as e:
                gs.log("ports: reading GitHub failed: %s: %s" % (e.__class__.__name__, e))

    # -- the dashboard's side (every handler through admin(): server.py admin_only) ----------------------------------

    def who(self, request):
        return (request.get("admin_session") or {}).get("who") or "admin"

    def page(self, request, port=None, only_issues=False):
        nonce = secrets.token_urlsafe(16)
        s = request.get("admin_session") or {}
        head = "".join('<meta name="%s" content="%s">\n' % (k, html.escape(str(v), quote=True)) for k, v in (
            ("csrf-token", s.get("csrf", "")), ("port", port["id"] if port else ""),
            ("port-name", port["name"] if port else ""), ("base", self.server.base),
            ("only-issues", "1" if only_issues else "")))
        body = self.page_html.replace("<!--HEAD-->", head, 1).replace("__NONCE__", nonce)
        return web.Response(text=body, content_type="text/html", charset="utf-8", headers={
            "X-Frame-Options": "DENY", "Cache-Control": "no-store", "Referrer-Policy": "no-referrer",
            "X-Content-Type-Options": "nosniff",
            "Content-Security-Policy": "default-src 'none'; img-src 'self' blob:; style-src 'unsafe-inline'; "
                                       "script-src 'nonce-%s'; connect-src 'self'; base-uri 'none'; form-action 'none'; "
                                       "frame-ancestors 'none'" % nonce})

    async def home_page(self, request):
        return self.page(request)

    async def port_page(self, request):
        pid = request.match_info["port"]
        if pid.endswith("-issues") and pid[:-7] in BUILTIN:
            return self.page(request, self.list.any(pid[:-7]), True)
        port = self.list.get(pid)
        if not port:
            return web.Response(status=404, text="No such port.")
        return self.page(request, port)

    async def admin_list(self, request):
        """Every card, with its counts; what the storage node doesn't answer is left out ("error" says so)."""
        async def svr():
            rows = await asyncio.get_running_loop().run_in_executor(None, self.server.reports.list, 5000)
            return {"svr11": reports.count_rows([r for r in rows if not reports.is_anthology(r)]),
                    "anthology": reports.count_rows([r for r in rows if reports.is_anthology(r)])}

        cards = self.list.cards()
        got = await asyncio.gather(svr(), self.run(self.server.reports.ports_summary), return_exceptions=True)
        none = {"reports": 0, "open": 0, "new": 0, "suggestions": 0, "new_suggestions": 0, "last": 0, "bytes": 0}
        for c in cards:
            answer = got[0 if c["builtin"] else 1]
            c["counts"] = None if isinstance(answer, BaseException) else answer.get(c["id"], none)
            c["elsewhere"] = self.issues.counts(c)
            c["github"], c["recomp"] = issues.links(c)
        error = next(("The storage node runs an older server without other ports: update it." if getattr(
            e, "code", 0) == 404 else "The storage node didn't answer (%s)." % e.__class__.__name__ for e in got
            if isinstance(e, BaseException)), "")
        return self.json({"ok": True, "ports": cards, "codes": self.list.codes(), "error": error,
                          "list_broken": self.list.broken, "strays": self.issues.strays(self.list.cards()),
                          "sync": {"made": self.list.sync_made(), "received": self.issues.received()}})

    @staticmethod
    def json(data, status=200):
        return web.json_response(data, status=status, headers={"Cache-Control": "no-store"})

    async def admin_code(self, request):
        raw = await self.json_body(request)
        code, c = self.list.make_code(self.who(request), raw.get("note"))
        return self.json({"ok": True, "code": code, "until": c["until"], "key": c["key"]})

    async def admin_code_drop(self, request):
        self.list.drop_code(request.match_info["key"], self.who(request))
        return self.json({"ok": True})

    async def admin_sync(self, request):
        """{on: true}: a new sync key (the old one ends); {on: false}: none."""
        if (await self.json_body(request)).get("on") is True:
            return self.json({"ok": True, "key": self.list.make_sync(self.who(request))})
        self.list.drop_sync(self.who(request))
        return self.json({"ok": True})

    def one_of_any(self, request):
        port = self.list.any(request.match_info["port"])
        if not port:
            raise Refused(404, "no_such_port", "No such port here.")
        return port

    async def admin_issues(self, request):
        """A port's issues from elsewhere: {github: {...} or null, recomp: {...} or null}."""
        repo, app = issues.links(self.one_of_any(request))
        return self.json({"ok": True, "github": await self.run_issues(self.issues.github, repo) if repo else None,
                          "recomp": await self.run_issues(self.issues.recomp, app) if app else None})

    async def admin_check(self, request):
        """Check now: its GitHub repository asked at once."""
        repo = issues.links(self.one_of_any(request))[0]
        if not repo:
            raise Refused(400, "no_github", "This port has no GitHub repository set.")
        await self.run_issues(self.issues.check_now, repo)
        return self.json({"ok": True})

    async def admin_add(self, request):
        return self.json({"ok": True, "port": self.list.add(await self.json_body(request), self.who(request))})

    async def admin_edit(self, request):
        self.list.edit(request.match_info["port"], await self.json_body(request), self.who(request))
        return self.json({"ok": True})

    async def admin_remove(self, request):
        pid = request.match_info["port"]
        if (await self.json_body(request)).get("confirm") != pid:
            raise Refused(400, "confirm", "Type the port's id to take it off the list.")
        self.list.remove(pid, self.who(request))
        return self.json({"ok": True})

    async def admin_picture(self, request):
        path, _ = self.list.picture(request.match_info["port"])
        if not path:
            return web.Response(status=404)
        with open(path, "rb") as f:
            data = f.read()
        return web.Response(body=data, content_type={"png": "image/png", "jpg": "image/jpeg", "webp": "image/webp"}.get(
            reports.image_ext(data), "application/octet-stream"), headers={"X-Content-Type-Options": "nosniff",
                                                                           "Cache-Control": "private, max-age=86400"})

    async def admin_picture_set(self, request):
        self.list.set_picture(request.match_info["port"], await self.body(request, MAX_PICTURE))
        return self.json({"ok": True})

    def admin_store(self, request):
        return self.store(self.the_port(request.match_info["port"]))

    async def admin_reports(self, request):
        port = self.the_port(request.match_info["port"])
        rows = await self.run(self.store(port).list, 1000)
        return self.json({"ok": True, "port": port, "reports": rows})

    async def admin_report(self, request):
        """One report with everything in it: its fields, the player's answers and changes."""
        store, rid = self.admin_store(request), request.match_info["id"]
        raw = await self.run(store.file, rid, "report.json")
        if raw is None:
            raise Refused(404, "no_such_report", "No such report.")
        rec = json.loads(raw.decode("utf-8"))
        rec.pop("secret_hash", None)
        for name in ("replies", "edits"):
            lines = await self.run(store.file, rid, name + ".jsonl")
            rec[name] = [json.loads(l) for l in (lines or b"").decode("utf-8").splitlines() if l.strip()]
        return self.json({"ok": True, "report": rec})

    async def admin_file(self, request):
        rid, name = request.match_info["id"], request.match_info["name"]
        data = await self.run(self.admin_store(request).file, rid, name)
        if data is None:
            return web.Response(status=404)
        kind = reports.image_ext(data) if re.search(r"\.(png|jpg|webp)$", name) else None
        headers = {"X-Content-Type-Options": "nosniff", "Cache-Control": "no-store"}
        if kind:
            return web.Response(body=data, content_type="image/" + {"jpg": "jpeg"}.get(kind, kind), headers=headers)
        headers["Content-Disposition"] = 'attachment; filename="%s_%s"' % (rid, name)
        return web.Response(body=data, content_type="application/octet-stream", headers=headers)

    async def admin_mark(self, request):
        raw = await self.json_body(request)
        ids = await self.run(self.admin_store(request).mark_many, request.match_info["id"], str(raw.get("status") or ""),
                             raw.get("fix"))
        return self.json({"ok": bool(ids), "ids": ids}, 200 if ids else 404)

    async def admin_delete(self, request):
        done = await self.run(self.admin_store(request).delete, request.match_info["id"])
        return self.json({"ok": done}, 200 if done else 404)

    # -- the routes -----------------------------------------------------------------------------------------------

    def public_routes(self, app, base):
        app.router.add_post(base + "/api/ports/register", self.public(self.register))
        app.router.add_post(base + "/api/ports/recomplauncher", self.public(self.sync))
        app.router.add_get(base + "/api/ports/{port}", self.public(self.info))

    def switch(self, svr, port):
        """One of SvR 2011's report routes: with a ?port= the other ports' handler, else SvR 2011's, untouched."""
        port = self.public(port)

        async def handler(request):
            return await (port(request) if "port" in request.query else svr(request))
        return handler

    def admin_routes(self, app, prefixes, admin_only):
        server = self.server

        def admin(fn):
            answered = self.public(fn)

            async def inner(_, request):
                return await answered(request)
            wrapped = admin_only(inner)

            async def handler(request):
                return await wrapped(server, request)
            return handler

        one = r"{port:[a-z0-9-]+}"
        for p in prefixes:
            a = p + "/api/admin/ports"
            app.router.add_get(a, admin(self.admin_list))
            app.router.add_post(a + "/add", admin(self.admin_add))
            app.router.add_post(a + "/code", admin(self.admin_code))
            app.router.add_post(a + "/sync", admin(self.admin_sync))
            app.router.add_post(a + "/code/{key}/cancel", admin(self.admin_code_drop))
            app.router.add_post(a + "/" + one + "/edit", admin(self.admin_edit))
            app.router.add_post(a + "/" + one + "/remove", admin(self.admin_remove))
            app.router.add_get(a + "/" + one + "/picture", admin(self.admin_picture))
            app.router.add_post(a + "/" + one + "/picture", admin(self.admin_picture_set))
            b = p + "/api/admin/port/" + one
            app.router.add_get(b + "/issues", admin(self.admin_issues))
            app.router.add_post(b + "/issues/check", admin(self.admin_check))
            app.router.add_get(b + "/reports", admin(self.admin_reports))
            app.router.add_get(b + "/report/{id}", admin(self.admin_report))
            app.router.add_get(b + "/report/{id}/{name}", admin(self.admin_file))
            app.router.add_post(b + "/report/{id}/mark", admin(self.admin_mark))
            app.router.add_post(b + "/report/{id}/delete", admin(self.admin_delete))
        # the pages: under /svr-admin/ only
        app.router.add_get(aa.PREFIX + "/", admin(self.home_page))
        app.router.add_get(aa.PREFIX + "/" + one + "/", admin(self.port_page))

        async def slash(request):
            raise web.HTTPSeeOther(request.path + "/")
        app.router.add_get(aa.PREFIX + "/" + one, slash)
