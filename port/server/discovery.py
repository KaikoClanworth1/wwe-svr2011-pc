"""Discovery: players' .svrmod mods for everyone (the launcher's Mods -> Discovery).

A mod is one .svrmod (a zip with a manifest.txt: docs/SVRMOD_FORMAT.md) and four pictures, 1024 x 768 JPEG
(the launcher makes them), with a name, types, tags, a version and a description. The uploader is a signed-in
account: its online name is the author. Uploads are public at once; the dashboard hides or deletes them, and
owners may edit (name, version, tags, description, types, the pictures), update the file (the same id and
download count: "updated") or delete their own (docs/DISCOVERY_API.md). The bytes are blobs of the Community Creations store (gamespy.Store: here, or on
the storage node), so they share its de-duplication and its node.
"""
import io
import json
import os
import re
import struct
import time
import zipfile
import zlib

import discovery_social

TYPES = {"entrance": 1, "superstar": 2, "arena": 4, "moveset": 8, "show": 16,  # (show: a Universe show, type=show)
         "weapon": 32,  # (weapon: a weapon mod, type=weapon - 2.3.0)
         "title": 64,  # (title: a championship mod, type=title - the tick 2.3.0's; new=1 files are 2.3.0's)
         "backstage": 128}  # (backstage: rooms, type=backstage - 2.3.0)
# Types a client sees only when it says it takes them (kinds=weapon,title,backstage: 2.3.0 on). An older client is never
# offered a mod it can't install. weapon, backstage: a mod whose every type is one of these is left out of its lists,
# totals and pages.
# title (BY_FILE): by the FILE, not the tick - a new title (new=1, needs 2.3.0) is left out; a stock title's edit
# (new=0) plays on 2.2.x and stays in every list, ticked Title or not.
OPT_IN = {"weapon": 32, "title": 64, "backstage": 128}
BY_FILE = 64
OWN_KIND = ("weapon", "backstage")  # (ticked alone, and only for a file of that type)


def hidden_kinds(kinds):
    """The OPT_IN bits a client did NOT ask for: kinds, "weapon,xyz" (unknown names ignored)."""
    asked = {k.strip().lower() for k in (kinds or "").split(",")}
    return sum(v for k, v in OPT_IN.items() if k not in asked)


def hides(types, hide, new_title=False):
    """A mod hidden from a client that hides `hide`: by its ticks (every one of its types a hidden tick: weapon), or
    a new title's file (new_title) when the client doesn't take titles."""
    tick = hide & ~BY_FILE
    return (bool(tick) and bool(types & tick) and not (types & ~tick)) or (bool(new_title) and bool(hide & BY_FILE))


def kept_types(sent, old_bits, hide, new_title=False):
    """An edit's types from a client that hides `hide`: it can't send what it doesn't know - those of the mod's bits
    stay; a mod hidden from it keeps its types as they are."""
    if hides(old_bits, hide, new_title):
        return old_bits
    return (sent & ~hide) | (old_bits & hide)


MAX_MOD = 250 << 20          # (the user's limit, 20 Oct; the dashboard's discovery_max_mod_mb)
MAX_MOD_VIP = 1024 << 20     # (a VIP account's, 25 Dec: discovery_max_mod_vip_mb. nginx lets 1100 MB through)
IMG_W, IMG_H, IMAGES = 1024, 768, 4
MAX_IMG = 1 << 20            # (a 1024 x 768 JPEG of the launcher's: ~150-400 KB)
# A title mod's file (check_title): a new title is a page-made mod of about 4 MB (9 belts, stored); a stock title's
# edit (new=0) may carry big textures: MAX_MOD, a VIP's too. Every title file: no program, no unsafe or repeated name, and
# the sizes its zip declares are the bytes read (a small zip can't unpack to something huge).
TITLE_MAX = 16 << 20
TITLE_UNPACKED = 4 * (250 << 20)  # (new=0: what its entries may unpack to in all - four times MAX_MOD when that is more)
TITLE_PACK_LINES = 12
BELT_MAX = 1 << 20
PICTURE_MAX = 128 << 10
NO_EXT = {"exe", "dll", "com", "scr", "bat", "cmd", "ps1", "psm1", "vbs", "vbe", "js", "jse", "wsf", "wsh", "msi",
          "msp", "lnk", "url", "py", "pyw", "sh", "jar", "apk", "so", "dylib", "sys", "cpl", "hta", "reg"}
MAX_TEXT = {"name": 60, "version": 20, "tags": 200, "description": 2000}
PAGE = 24


def init(store):
    with store.lock:
        store.db.executescript("""
            CREATE TABLE IF NOT EXISTS mods (
                id INTEGER PRIMARY KEY AUTOINCREMENT, owner INTEGER, author TEXT, name TEXT, types INTEGER,
                tags TEXT, version TEXT, description TEXT, size INTEGER, sha TEXT, images TEXT, file_name TEXT,
                hidden INTEGER DEFAULT 0, created REAL, downloads INTEGER DEFAULT 0);
            CREATE INDEX IF NOT EXISTS mods_created ON mods (created);
        """)
        # (owner edits: updated = the last file update, edited = the last info / picture edit,
        # pics = a counter of picture changes for the clients' image URLs)
        have = {r[1] for r in store.db.execute("PRAGMA table_info(mods)")}
        # (needs: the manifest's needs=, the oldest game version that plays the file - docs/SVRMOD_FORMAT.md)
        # (new_title / file_type: the file's own - a new title is hidden from clients without kinds=title; the Title tick
        # only for a type=title file)
        for col, kind in (("updated", "REAL"), ("edited", "REAL"), ("pics", "INTEGER DEFAULT 0"), ("needs", "TEXT"),
                          ("new_title", "INTEGER DEFAULT 0"), ("file_type", "TEXT")):
            if col not in have:
                store.db.execute("ALTER TABLE mods ADD COLUMN %s %s" % (col, kind))
        store.db.commit()
    discovery_social.init(store)  # (comments, ratings: their tables, the mods' rating columns)


def jpeg_size(data):
    """A JPEG's (width, height) from its SOF marker, or None."""
    if data[:2] != b"\xff\xd8":
        return None
    i = 2
    while i + 9 < len(data):
        if data[i] != 0xFF:
            return None
        marker = data[i + 1]
        if marker in (0xD8, 0x01) or 0xD0 <= marker <= 0xD7:
            i += 2
            continue
        length = struct.unpack(">H", data[i + 2:i + 4])[0]
        if 0xC0 <= marker <= 0xCF and marker not in (0xC4, 0xC8, 0xCC):
            h, w = struct.unpack(">HH", data[i + 5:i + 9])
            return w, h
        i += 2 + length
    return None


class Upload:
    """A .svrmod on its way in: a temporary file, never whole in memory."""

    def __init__(self, path, sha, size):
        self.path, self.sha, self.size = path, sha, size


def check_svrmod(src, most=None):
    """(manifest dict, None) for a .svrmod (a path, or its bytes) with a manifest.txt (top level or one folder down),
    else (None, why). most: its sender's limit in bytes (default MAX_MOD). A type=title file is checked further
    (check_title)."""
    if isinstance(src, (bytes, bytearray)):
        return _check_svrmod(io.BytesIO(src), len(src), most or MAX_MOD)
    with open(src, "rb") as f:
        return _check_svrmod(f, os.fstat(f.fileno()).st_size, most or MAX_MOD)


def _check_svrmod(f, size, most):
    if size > most:
        return None, "larger than %d MB" % (most >> 20)
    try:
        z = zipfile.ZipFile(f)
        names = [n for n in z.namelist() if n.replace("\\", "/").count("/") <= 1 and
                 n.replace("\\", "/").rsplit("/", 1)[-1].lower() == "manifest.txt"]
        if not names:
            return None, "not a .svrmod: no manifest.txt in it"
        name = sorted(names, key=len)[0]
        with z.open(name) as m:  # (1 MB at most: a manifest is a few lines, whatever size its zip declares)
            text = m.read(1 << 20).decode("utf-8", "replace")
    except (zipfile.BadZipFile, OSError, RuntimeError, ValueError, EOFError):
        return None, "not a .svrmod: not a zip"
    manifest = {}
    for line in text.splitlines():
        if "=" in line:
            k, v = line.split("=", 1)
            manifest[k.strip().lower()] = v.strip()
    if not manifest.get("type"):
        return None, "not a .svrmod: its manifest has no type="
    if manifest["type"].lower() == "title":
        root = name.replace("\\", "/").rsplit("/", 1)[0] + "/" if "/" in name.replace("\\", "/") else ""
        try:
            why = check_title(z, root, manifest, size)
        except (zipfile.BadZipFile, OSError, RuntimeError, ValueError, EOFError, NotImplementedError) as e:
            why = "its zip is damaged (%s)" % type(e).__name__
        if why:
            return None, why
    return manifest, None


def is_new_title(manifest):
    return (manifest.get("type") or "").lower() == "title" and manifest.get("new", "").strip() == "1"


def _version(text):
    """(2, 3, 0) from "2.3.0" ("" / junk: ())."""
    parts = re.findall(r"\d+", text or "")
    return tuple(int(p) for p in parts[:4])


def _read_why(z, info):
    """Why an entry isn't what its zip declares, or None: its bytes as stored are unpacked here (raw deflate, 1 MB
    steps, never more than declared + 1) and counted - a zip that says 10 bytes for 1 GB of zeros is caught; zipfile's
    own reader would stop at the declared size."""
    if info.compress_type not in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED):
        return "%s is packed in a way a title mod can't use (stored or deflated only)" % info.filename[:80]
    if info.flag_bits & 1:
        return "%s is encrypted" % info.filename[:80]
    fp = z.fp
    fp.seek(info.header_offset)
    head = fp.read(30)
    if len(head) != 30 or head[:4] != b"PK\x03\x04":
        return "%s: a damaged zip entry" % info.filename[:80]
    n_len, x_len = struct.unpack("<HH", head[26:30])
    fp.seek(info.header_offset + 30 + n_len + x_len)
    left, got = info.compress_size, 0
    if info.compress_type == zipfile.ZIP_STORED:
        if left > info.file_size + 1:
            got = info.file_size + 1
        while got < left:
            n = len(fp.read(min(left - got, 1 << 20)))
            if not n:
                break
            got += n
    else:
        d = zlib.decompressobj(-15)
        while left > 0 and got <= info.file_size:
            chunk = fp.read(min(left, 1 << 20))
            if not chunk:
                break
            left -= len(chunk)
            got += len(d.decompress(chunk, info.file_size + 1 - got))
            while d.unconsumed_tail and got <= info.file_size:
                got += len(d.decompress(d.unconsumed_tail, info.file_size + 1 - got))
        if got <= info.file_size:
            got += len(d.flush())
    if got != info.file_size:
        return "%s isn't the size its zip says" % info.filename[:80]
    return None


def check_title(z, root, manifest, size):
    """Why a type=title file can't be in Discovery, or None. root: its manifest's folder ("" or "x/").
    Every title: safe names, no program, declared sizes = the bytes read. A new title (new=1, 2.3.0): at most
    TITLE_MAX; id / name / needs 2.3.0; its files only manifest.txt, pack.txt, picture.dds (256 x 256 DXT5),
    belt/*.bin (PACH, BELT_MAX) named by pack.txt's evtobj SOBJ lines (ids with hundreds 7-9), preview/,
    .mm_project.txt and loose .txt / .dds / .png / .jpg."""
    new = is_new_title(manifest)
    infos, seen, unpacked = {}, set(), 0
    for info in z.infolist():
        n = info.filename.replace("\\", "/")
        parts = n.rstrip("/").split("/")
        if n.startswith("/") or re.match(r"^[A-Za-z]:", n) or ".." in parts or "" in parts[:-1] or ":" in n:
            return "a file in it has an unsafe name: %s" % n[:80]
        low = n.lower()
        if low in seen:
            return "a file is in it twice: %s" % n[:80]
        seen.add(low)
        if n.endswith("/"):
            continue
        if "." in parts[-1] and parts[-1].rsplit(".", 1)[-1].lower() in NO_EXT:
            return "it carries a program or script (%s): a title mod can't" % n[:80]
        unpacked += info.file_size
        infos[low] = info
    if new and size > TITLE_MAX:
        return "a new title's file is at most %d MB (this one: %.1f MB)" % (TITLE_MAX >> 20, size / 1048576)
    if size > MAX_MOD:  # (VIP lifts the limit for the other kinds only)
        return "a title mod is at most %d MB" % (MAX_MOD >> 20)
    if unpacked > (TITLE_MAX if new else max(TITLE_UNPACKED, 4 * MAX_MOD)):
        return "it unpacks to %d MB - too much for a title mod" % (unpacked >> 20)
    for info in infos.values():  # (every entry unpacked and counted against its declared size; no CRC check)
        why = _read_why(z, info)
        if why:
            return why
    if not new:
        return None
    if not re.fullmatch(r"[a-z0-9_]{1,40}", manifest.get("id", "")):
        return "a new title needs id= (a-z, 0-9 and _, up to 40)"
    if not manifest.get("name", "").strip():
        return "a new title needs name="
    if _version(manifest.get("needs")) < (2, 3, 0):
        return "a new title needs needs=2.3.0 (older games have no new titles)"
    files = {}
    for low, info in infos.items():
        if root and not low.startswith(root.lower()):
            return "a file outside the mod's folder: %s" % info.filename[:80]
        rel = low[len(root):]
        files[rel] = info
        ok = (rel in ("manifest.txt", "pack.txt", "picture.dds", ".mm_project.txt") or
              re.fullmatch(r"belt/[a-z0-9_]+\.bin", rel) or rel.startswith("preview/") or
              re.fullmatch(r"[^/]+\.(txt|dds|png|jpg|jpeg)", rel))
        if not ok:
            return "a file a title mod doesn't use: %s" % info.filename[:80]
    if "picture.dds" in files:
        d = z.read(files["picture.dds"])
        if len(d) > PICTURE_MAX or d[:4] != b"DDS " or len(d) < 128 or \
                struct.unpack("<II", d[12:20]) != (256, 256) or d[84:88] != b"DXT5" or len(d) < 128 + 65536:
            return "picture.dds must be a 256 x 256 DXT5 picture (its whole top level)"
    belts = [rel for rel in files if rel.startswith("belt/")]
    ids = []
    if "pack.txt" in files:
        text = z.read(files["pack.txt"]).decode("utf-8", "replace")
        for raw in text.splitlines():
            line = raw.strip()
            if not line or line.startswith(("#", ";", "//")) or ("=" in line and not line.lower().startswith("pacentry")):
                continue  # (blank lines, comments, a key=value header)
            m = re.fullmatch(r"pacentry\s+evt[\\/]evtobj\.pac\s+SOBJ\s+(\d{4})\s+(belt[\\/][A-Za-z0-9_]+\.bin)", line,
                             re.IGNORECASE)
            if not m:
                return "pack.txt: a new title's lines are only \"pacentry evt\\evtobj.pac SOBJ <id> belt/<id>.bin\" (%s)" \
                    % line[:80]
            bid, rel = m.group(1), m.group(2).replace("\\", "/").lower()
            if bid[1] not in "789":
                return "pack.txt: belt %s isn't in a new title's ids (hundreds 7, 8 or 9)" % bid
            if bid in ids:
                return "pack.txt: belt %s twice" % bid
            if rel not in files:
                return "pack.txt names %s, which isn't in the file" % rel
            b = z.read(files[rel])
            if len(b) > BELT_MAX or b[:4] != b"PACH":
                return "%s isn't a belt entry (PACH, at most %d KB)" % (rel, BELT_MAX >> 10)
            ids.append(bid)
        if len(ids) > TITLE_PACK_LINES:
            return "pack.txt: at most %d belts (%d)" % (TITLE_PACK_LINES, len(ids))
    elif belts:
        return "belt files without a pack.txt"
    if manifest.get("belt_ids"):
        listed = [t.strip() for t in manifest["belt_ids"].split(",") if t.strip()]
        if sorted(listed) != sorted(ids):
            return "belt_ids= doesn't match pack.txt"
    return None


def clean_tags(text):
    tags = []
    for t in re.split(r"[,;]", text or ""):
        t = re.sub(r"\s+", " ", t).strip().lower()[:24]
        if t and t not in tags:
            tags.append(t)
    return ",".join(tags[:10])


def _staged(store, up, fn):
    """fn(sha) under the store's lock, with the Upload's bytes in place before the lock was taken."""
    try:
        store.stage_file(up.path, up.sha)
        with store.lock:
            try:
                return fn(store.add_staged(up.path, up.sha, up.size))
            except Exception:
                store.db.rollback()
                raise
    finally:
        store.unstage(up.sha)


def add(store, owner, author, fields, up, file_name, images):
    """Stores a checked upload (Upload); returns its id."""
    def put(sha):
        shas = [store._put_blob(img, compress=False) for img in images]
        cur = store.db.execute(
            "INSERT INTO mods (owner, author, name, types, tags, version, description, size, sha, images, file_name,"
            " created, needs, new_title, file_type) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)",
            (owner, author, fields["name"], fields["types"], fields["tags"], fields["version"],
             fields["description"], up.size, sha, json.dumps(shas), file_name, time.time(), fields.get("needs", ""),
             1 if fields.get("new_title") else 0, fields.get("file_type", "")))
        store.db.commit()
        return cur.lastrowid
    return _staged(store, up, put)


def _row(r, full=False):
    d = {"id": r[0], "owner": r[1], "author": r[2], "name": r[3],
         "types": [k for k, v in TYPES.items() if r[4] & v], "tags": [t for t in (r[5] or "").split(",") if t],
         "version": r[6], "size": r[8], "hidden": bool(r[12]), "created": r[13], "downloads": r[14],
         "updated": r[15], "edited": r[16], "pics": r[17] or 0, "needs": r[18] or "",
         "upvotes": r[21] or 0,  # (discovery_social.py; 2.2.1's stars, r[19] / r[20], are no longer shown)
         "comments_off": bool(r[22])}  # (the author turned its comments off)
    if full:
        d["description"] = r[7]
        d["file_name"] = r[11]
    return d


COLS = ("id, owner, author, name, types, tags, version, description, size, sha, images, file_name, hidden, created,"
        " downloads, updated, edited, pics, needs, rating_sum, rating_count, upvotes, comments_off, new_title, file_type")


def search(store, q="", types=0, tag="", sort="new", page=0, with_hidden=False, rating_min=3, hide=0):
    """sort: new / popular / name / updated / upvotes (most upvoted first; "rating", 2.2.1's, sorts the same).
    rating_min: 2.2.1's, unused. hide: OPT_IN bits the client didn't ask for (hidden_kinds) - such mods left out of
    the rows and the total alike."""
    where, args = [], []
    tick = hide & ~BY_FILE
    if tick:
        where.append("NOT ((types & ?) != 0 AND (types & ~?) = 0)")
        args += [tick, tick]
    if hide & BY_FILE:
        where.append("COALESCE(new_title, 0) = 0")
    if not with_hidden:
        where.append("hidden = 0")
    for word in (q or "").lower().split()[:6]:
        where.append("(lower(name) LIKE ? OR lower(author) LIKE ? OR tags LIKE ?)")
        args += ["%" + word + "%"] * 3
    if types:
        where.append("(types & ?) = ?")
        args += [types, types]
    if tag:
        where.append("(',' || tags || ',') LIKE ?")
        args.append("%," + tag.lower().strip() + ",%")
    sql_where = (" WHERE " + " AND ".join(where)) if where else ""
    order = {"new": "created DESC", "popular": "downloads DESC, created DESC", "name": "lower(name)",
             "updated": "COALESCE(updated, created) DESC",
             "upvotes": "COALESCE(upvotes, 0) DESC, created DESC",
             "rating": "COALESCE(upvotes, 0) DESC, created DESC"}.get(sort, "created DESC")
    with store.lock:
        total = store.db.execute("SELECT COUNT(*) FROM mods" + sql_where, args).fetchone()[0]
        rows = store.db.execute("SELECT %s FROM mods%s ORDER BY %s LIMIT ? OFFSET ?" % (COLS, sql_where, order),
                                args + [PAGE, max(0, page) * PAGE]).fetchall()
    return {"total": total, "page": page, "per_page": PAGE, "mods": [_row(r) for r in rows]}


def get(store, mod_id, with_hidden=False):
    with store.lock:
        r = store.db.execute("SELECT %s FROM mods WHERE id = ?" % COLS, (mod_id,)).fetchone()
    if not r or (r[12] and not with_hidden):
        return None, None
    return _row(r, full=True), {"sha": r[9], "images": json.loads(r[10] or "[]"), "file_name": r[11],
                                "new_title": bool(r[23]), "file_type": (r[24] or "").lower()}


def counted(store, mod_id):
    with store.lock:
        store.db.execute("UPDATE mods SET downloads = downloads + 1 WHERE id = ?", (mod_id,))
        store.db.commit()


def set_hidden(store, mod_id, hidden):
    with store.lock:
        n = store.db.execute("UPDATE mods SET hidden = ? WHERE id = ?", (1 if hidden else 0, mod_id)).rowcount
        store.db.commit()
    return n > 0


def delete(store, mod_id):
    with store.lock:
        r = store.db.execute("SELECT sha, images FROM mods WHERE id = ?", (mod_id,)).fetchone()
        if not r:
            return False
        store._drop_blob(r[0])
        for s in json.loads(r[1] or "[]"):
            store._drop_blob(s)
        store.db.execute("DELETE FROM mods WHERE id = ?", (mod_id,))
        discovery_social.drop_mod(store, mod_id)  # (its comments and ratings)
        store.db.commit()
    return True


def edit(store, mod_id, fields, order=None):
    """The owner's info edit: fields (name / version / tags / description / types, checked already) and / or a
    new picture order (a permutation of 0-3)."""
    sets, args = [], []
    for k in ("name", "version", "tags", "description", "types"):
        if k in fields:
            sets.append("%s = ?" % k)
            args.append(fields[k])
    with store.lock:
        if order is not None:
            r = store.db.execute("SELECT images FROM mods WHERE id = ?", (mod_id,)).fetchone()
            shas = json.loads(r[0] or "[]") if r else []
            if len(shas) == len(order):
                sets.append("images = ?")
                args.append(json.dumps([shas[i] for i in order]))
                sets.append("pics = COALESCE(pics, 0) + 1")
        if not sets:
            return False
        sets.append("edited = ?")
        args.append(time.time())
        store.db.execute("UPDATE mods SET %s WHERE id = ?" % ", ".join(sets), args + [mod_id])
        store.db.commit()
    return True


def replace_file(store, mod_id, up, file_name, fields):
    """The owner's update: the new .svrmod (checked already) is stored first, then the row points at it and the
    old file goes; the id and the download count stay. fields: version (and maybe name / tags / description /
    types). Returns the old version, or None (no such mod)."""
    def put(sha):
        r = store.db.execute("SELECT sha, version FROM mods WHERE id = ?", (mod_id,)).fetchone()
        if not r:
            store.db.rollback()  # (deleted meanwhile: the new file's reference too)
            return None
        sets, args = (["sha = ?", "size = ?", "file_name = ?", "updated = ?", "needs = ?", "new_title = ?",
                       "file_type = ?"],
                      [sha, up.size, file_name, time.time(), fields.get("needs", ""),
                       1 if fields.get("new_title") else 0, fields.get("file_type", "")])
        for k in ("name", "version", "tags", "description", "types"):
            if k in fields:
                sets.append("%s = ?" % k)
                args.append(fields[k])
        store.db.execute("UPDATE mods SET %s WHERE id = ?" % ", ".join(sets), args + [mod_id])
        store.db.commit()
        store._drop_blob(r[0])  # (after the new one is in: refcounted, so the same file again is fine)
        store.db.commit()
        return r[1]
    return _staged(store, up, put)


def replace_picture(store, mod_id, n, img):
    """The owner's new picture n (a checked 1024 x 768 JPEG)."""
    with store.lock:
        r = store.db.execute("SELECT images FROM mods WHERE id = ?", (mod_id,)).fetchone()
        shas = json.loads(r[0] or "[]") if r else []
        if not 0 <= n < len(shas):
            return False
        old, shas[n] = shas[n], store._put_blob(img, compress=False)
        store.db.execute("UPDATE mods SET images = ?, pics = COALESCE(pics, 0) + 1, edited = ? WHERE id = ?",
                         (json.dumps(shas), time.time(), mod_id))
        store.db.commit()
        store._drop_blob(old)
        store.db.commit()
    return True


def account_bytes(store, owner, but=None):
    """The size of an account's Discovery mods (but: leave that mod out - the one being updated)."""
    with store.lock:
        r = store.db.execute("SELECT COALESCE(SUM(size), 0) FROM mods WHERE owner = ? AND id != ?",
                             (owner, but if but is not None else -1)).fetchone()
    return r[0]


def blob_labels(store):
    """sha -> what refers to it in Discovery (the audit's names): "mod 12 'Name' (hidden)" / "... picture 2"."""
    out = {}
    with store.lock:
        rows = store.db.execute("SELECT id, name, hidden, sha, images FROM mods").fetchall()
    for mid, name, hidden, sha, images in rows:
        tag = "mod %d '%s'%s" % (mid, name, " (hidden)" if hidden else "")
        out[sha] = tag
        for n, s in enumerate(json.loads(images or "[]")):
            out.setdefault(s, "%s picture %d" % (tag, n + 1))
    return out


def owner_of(store, mod_id):
    with store.lock:
        r = store.db.execute("SELECT owner FROM mods WHERE id = ?", (mod_id,)).fetchone()
    return r[0] if r else None
