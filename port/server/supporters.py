"""Supporters: the people who support the project, for the launcher's SUPPORTERS tab (docs/SUPPORTERS_SETUP.md).

The port is free and supporting is optional; it adds one thing, VIP (below). This lists the names the supporters chose to show:

- Ko-fi: its webhook (POST /api/supporters/kofi) - a form with one field, `data`, a JSON object. Its
  verification_token is checked against the secret file (--kofi-token-file). Kept per supporter: the name
  (from_name), the type (Tip, once called Donation / Subscription / Shop Order / Commission), when, and whether the supporter made it public
  (is_public). Never the email, the amount or the message. Each message_id is taken once (Ko-fi retries).
  A supporter is listed only once one of their payments was public.
- Patreon: every 6 hours, API v2 /campaigns/{id}/members (full_name, patron_status) with the creator's access
  token (--patreon-token-file). Active patrons only ("active_patron"); names only - no amounts, no tiers.
  No token file: Patreon is off, quietly.
- By hand (the dashboard): PayPal donors (or others) who ask to be listed.

VIP (class Vips, 2.3.0; the user's decision, 25 Dec): an account that may send Discovery mods above the limit for
everybody, and more of them in all (discovery_max_mod_vip_mb, discovery_quota_vip_mb). Whoever donates once gets
it: a Ko-fi donation or membership whose message has an account's online name makes that account VIP (find_account;
the user's choice, 25 Dec: a name, no code). The message is only searched for a name: it is still never kept or
logged. No name found, or more than one: the VIP log says so, and it is given by hand on the dashboard, as for PayPal
and Patreon donors.

The dashboard's Supporters tab hides a name (a hidden one is never listed again, whatever comes in later) and adds
or removes the hand-added ones. GET /api/supporters (public) lists [{name, platform, since}], newest first, at most
LIST_MAX, cached LIST_CACHE seconds: no amounts, no emails, nothing hidden, nothing private.

Tokens are never logged, stored in the database or sent anywhere but where they belong.
"""
import hmac
import json
import os
import re
import threading
import time
import unicodedata
import urllib.error
import urllib.parse
import urllib.request

LIST_MAX = 500
LIST_CACHE = 60
NAME_MAX = 60
PLATFORMS = ("kofi", "patreon", "paypal", "other")
HAND_PLATFORMS = ("paypal", "other")
PATREON_API = "https://www.patreon.com/api/oauth2/v2"
PATREON_EVERY = 6 * 3600
EVENTS_KEEP = 90 * 86400  # (Ko-fi message ids kept this long for the duplicate check)

VIP_KINDS = ("Tip", "Donation", "Subscription")  # (Ko-fi's types that are support; "Donation" was "Tip"'s older name)
VIP_LOG_KEEP = 500
VIP_WHYS = ("by hand", "Ko-fi", "Patreon", "PayPal")  # (why it is given on the dashboard; the first: no reason named)

_SPACES = re.compile(r"\s+")
_WORD = re.compile(r"[A-Za-z0-9][A-Za-z0-9_.\-]*")   # (what an online name is made of, server.py NAME_RE; spaces between)
_NAMED = re.compile(r"\b(?:\w*name|account|user|vip|id)\b\s*(?:is\b|[:=\-])[\s\"'@(\[]*", re.I)
NAME_CHARS = 15
# Words of a thank-you that are never taken for a name by themselves (some account may well be called "Thanks"). After
# "name:" they are.
_TALK = frozenset("""a about account all also always am amazing an and are as at awesome back be beautiful been best big bless bro
brother but buy by can cheers christmas coffee come cool could day dear did discovery do doing done dont dude enjoy
ever every excellent fan fans fantastic favorite for from fun game games gaming get give god going good got great guy
guys had happy hard has have hello help hey hi his hope how i id if im in incredible is it its job just keep kofi ko-fi
legend like lol love luck made make man many me merry mod mods more most much my name new nice no not now of ok on one
online or our out pc people perfect play playing please port ports project really respect say see should smackdown so
some somebody someone soon stay still such super support supporter supporting svr sweet take thank thanks that the
their them then there they this thx time to too top uk up us usa user username very vip want was way we welcome well
were what when who will wish with wonderful work working works world worth wow would wrestling wwe year years yes yo
you your youre""".split())


def init(store):
    with store.lock:
        store.db.executescript("""
            CREATE TABLE IF NOT EXISTS supporters (
                id INTEGER PRIMARY KEY, platform TEXT NOT NULL, ext_id TEXT NOT NULL, name TEXT NOT NULL,
                kind TEXT DEFAULT '', since REAL NOT NULL, last REAL NOT NULL, public INTEGER DEFAULT 0,
                active INTEGER DEFAULT 1, hidden INTEGER DEFAULT 0, by_hand INTEGER DEFAULT 0,
                UNIQUE (platform, ext_id));
            CREATE TABLE IF NOT EXISTS supporter_events (message_id TEXT PRIMARY KEY, at REAL NOT NULL);
            CREATE TABLE IF NOT EXISTS supporter_calls (source TEXT PRIMARY KEY, at REAL NOT NULL, result TEXT NOT NULL);
        """)
        store.db.commit()


def clean_name(name):
    """A name as listed: printable, single spaces, NAME_MAX characters at most ('' = nothing to list)."""
    if not isinstance(name, str):
        return ""
    s = "".join(c for c in unicodedata.normalize("NFC", name) if unicodedata.category(c)[0] != "C")
    return _SPACES.sub(" ", s).strip()[:NAME_MAX].strip()


def _key(name):
    return clean_name(name).casefold()


def read_secret(path):
    """The secret file's first line, or '' (no file = that source is off). A list: the first file that has one
    (server.py: the dashboard's copy in <data>/secrets, then the command line's file)."""
    if isinstance(path, (list, tuple)):
        for p in path:
            got = read_secret(p)
            if got:
                return got
        return ""
    if not path:
        return ""
    try:
        with open(path, encoding="utf-8") as f:
            return f.readline().strip()
    except OSError:
        return ""


class Vips:
    """The VIP accounts and the log of who was given or lost it (never an amount or a message)."""

    def __init__(self, store, log):
        self.store = store
        self.log = log
        with store.lock:
            store.db.executescript("""
                CREATE TABLE IF NOT EXISTS vips (account INTEGER PRIMARY KEY, since REAL NOT NULL, how TEXT NOT NULL);
                CREATE TABLE IF NOT EXISTS vip_log (id INTEGER PRIMARY KEY, at REAL NOT NULL, account INTEGER NOT NULL,
                                                    name TEXT NOT NULL, action TEXT NOT NULL, how TEXT NOT NULL);
            """)
            store.db.commit()

    def is_vip(self, account_id):
        with self.store.lock:
            return self.store.db.execute("SELECT 1 FROM vips WHERE account = ?", (account_id,)).fetchone() is not None

    def _name(self, account_id):
        row = self.store.db.execute("SELECT name FROM accounts WHERE id = ?", (account_id,)).fetchone()
        return row[0] if row else None

    def _note(self, account_id, name, action, how):
        self.store.db.execute("INSERT INTO vip_log (at, account, name, action, how) VALUES (?, ?, ?, ?, ?)",
                              (time.time(), account_id, name, action, how))
        self.store.db.execute("DELETE FROM vip_log WHERE id <= (SELECT MAX(id) FROM vip_log) - ?", (VIP_LOG_KEEP,))

    def give(self, account_id, how):
        """True: it is VIP now and wasn't. how: "Ko-fi message", or the dashboard's reason (VIP_WHYS)."""
        with self.store.lock:
            name = self._name(account_id)
            if name is None or not self.store.db.execute("INSERT OR IGNORE INTO vips (account, since, how) VALUES (?, ?, ?)",
                                                         (account_id, time.time(), how)).rowcount:
                return False
            self._note(account_id, name, "given", how)
            self.store.db.commit()
        self.log("vip: given to %s (account %d, %s)" % (name, account_id, how))
        return True

    def take(self, account_id, how):
        with self.store.lock:
            if not self.store.db.execute("DELETE FROM vips WHERE account = ?", (account_id,)).rowcount:
                return False
            name = self._name(account_id) or "?"
            self._note(account_id, name, "taken", how)
            self.store.db.commit()
        self.log("vip: taken from %s (account %d, %s)" % (name, account_id, how))
        return True

    def drop_account(self, account_id):
        """A deleted account: nothing of it stays here. Caller holds the lock and commits."""
        for table in ("vips", "vip_log"):
            self.store.db.execute("DELETE FROM %s WHERE account = ?" % table, (account_id,))

    def _account(self, name):
        """(id, name) of the account called that (any capitals), or None."""
        return self.store.db.execute("SELECT id, name FROM accounts WHERE name = ?", (name,)).fetchone()

    def _names_at(self, text, words, i):
        """The longest account name that starts with word i: (end in text, (id, name), only thank-you words), or None."""
        for k in range(len(words) - 1, i - 1, -1):
            start, end = words[i].start(), words[k].end()
            if end - start > NAME_CHARS + 3:
                continue
            for s in dict.fromkeys((text[start:end], text[start:end].rstrip("._-"))):  # (a full stop after the name)
                row = 3 <= len(s) <= NAME_CHARS and self._account(s)
                if row:
                    talk = all(w.strip("._-").lower() in _TALK for w in s.split(" "))
                    return start + len(s), tuple(row), talk
        return None

    def find_account(self, message):
        """The one account a donation's message names: (id, name), or None (none, or more than one). First after
        "name:", "account is" and the like, then a line that is only a name, then anywhere. Caller holds the lock."""
        text = re.sub(r"[ \t]+", " ", unicodedata.normalize("NFKC", message))[:1000] if isinstance(message, str) else ""
        said, lines, anywhere = {}, {}, {}
        for line in text.splitlines():
            words = list(_WORD.finditer(line))
            starts = {m.end() for m in _NAMED.finditer(line)}
            done = 0
            for i, w in enumerate(words):
                got = self._names_at(line, words[:i + 6], i) if w.start() >= done or w.start() in starts else None
                if not got:
                    continue
                end, row, talk = got
                if w.start() in starts:
                    said[row[0]] = row
                if talk:
                    continue
                if w.start() >= done:
                    done = end
                anywhere[row[0]] = row
                if not line[:w.start()].strip(" \"'@([") and not line[end:].strip(" \"')].!"):
                    lines[row[0]] = row
        for found in (said, lines, anywhere):
            if len(found) == 1:
                return next(iter(found.values()))
        return None

    def from_message(self, message, donor):
        """A donation's message: the account it names becomes VIP. None named: a line in the log for the dashboard
        (donor: the name Ko-fi gives; None = no line). Returns the account's id or None."""
        with self.store.lock:
            row = self.find_account(message)
            if row:
                self.give(row[0], "Ko-fi message")
                return row[0]
            if donor is not None:
                self._note(0, clean_name(donor) or "(no name)", "not given", "Ko-fi: no online name found")
        if donor is not None:
            self.log("vip: a Ko-fi donation names no online account, or several - give it by hand")
        return None

    def admin_rows(self):
        with self.store.lock:
            rows = self.store.db.execute("SELECT v.account, a.name, v.since, v.how FROM vips v JOIN accounts a "
                                         "ON a.id = v.account ORDER BY v.since DESC").fetchall()
            notes = self.store.db.execute("SELECT at, name, action, how FROM vip_log ORDER BY id DESC LIMIT 100").fetchall()
        return ([dict(zip(("account", "name", "since", "how"), r)) for r in rows],
                [dict(zip(("at", "name", "action", "how"), r)) for r in notes])


class Supporters:
    """The list, the Ko-fi webhook's checks and the Patreon poll. log: one line per event (never a token);
    flagged(name): True for a name the name filter catches (it comes in hidden)."""

    def __init__(self, store, log, kofi_token_file=None, patreon_token_file=None, patreon_api=PATREON_API,
                 patreon_campaign="", flagged=None):
        self.store = store
        self.log = log
        self.kofi_token_file = kofi_token_file
        self.patreon_token_file = patreon_token_file
        self.patreon_api = (patreon_api or PATREON_API).rstrip("/")
        self.patreon_campaign = str(patreon_campaign or "")
        self.flagged = flagged or (lambda name: False)
        self._cache = (0.0, None)
        self._cache_lock = threading.Lock()
        self._kofi_off_said = False
        self.patreon_state = {"last": 0.0, "ok": None, "result": "not polled yet"}
        init(store)
        self.vips = Vips(store, log)

    # -- the public list ----------------------------------------------------------------------------------------

    def changed(self):
        with self._cache_lock:
            self._cache = (0.0, None)

    def public_list(self):
        """[{name, platform, since}] newest first: public, active, not hidden. Cached LIST_CACHE s."""
        with self._cache_lock:
            at, body = self._cache
            if body is not None and time.time() - at < LIST_CACHE:
                return body
        with self.store.lock:
            rows = self.store.db.execute(
                "SELECT name, platform, since FROM supporters WHERE public = 1 AND active = 1 AND hidden = 0 "
                "ORDER BY since DESC, id DESC LIMIT ?", (LIST_MAX,)).fetchall()
        body = [{"name": n, "platform": p, "since": time.strftime("%Y-%m-%d", time.gmtime(s))} for n, p, s in rows]
        with self._cache_lock:
            self._cache = (time.time(), body)
        return body

    # -- Ko-fi --------------------------------------------------------------------------------------------------

    def kofi_on(self):
        return bool(read_secret(self.kofi_token_file))

    def kofi_last(self):
        """{at, result} of Ko-fi's last call here, whatever came of it, or None: none came yet."""
        with self.store.lock:
            row = self.store.db.execute("SELECT at, result FROM supporter_calls WHERE source = 'kofi'").fetchone()
        return {"at": row[0], "result": row[1]} if row else None

    def kofi(self, form_data):
        """One webhook call, its result kept for the dashboard. Returns (http status, answer)."""
        status, answer = self._kofi(form_data)
        result = ("taken" if status == 200 and not answer.get("duplicate") else "the same payment again" if status == 200 else
                  "REFUSED: the verification token here isn't the one Ko-fi sends" if status == 403 else
                  "REFUSED: no verification token is set here" if status == 503 else "REFUSED: not a Ko-fi message")
        with self.store.lock:
            # (anybody can send rubbish here: it never covers a payment that was taken)
            if status in (200, 403, 503) or not self.kofi_last():
                self.store.db.execute("INSERT OR REPLACE INTO supporter_calls (source, at, result) VALUES ('kofi', ?, ?)",
                                      (time.time(), result))
                self.store.db.commit()
        return status, answer

    def _kofi(self, form_data):
        """One webhook call: form_data is the form's `data` field (a JSON string). Returns (http status, answer)."""
        token = read_secret(self.kofi_token_file)
        if not token:
            if not self._kofi_off_said:
                self._kofi_off_said = True
                self.log("supporters: a Ko-fi call came in, but Ko-fi is off (no token file)")
            return 503, {"ok": False, "error": "Ko-fi is off on this server."}
        try:
            d = json.loads(form_data or "")
        except ValueError:
            return 400, {"ok": False, "error": "No data."}
        if not isinstance(d, dict):
            return 400, {"ok": False, "error": "No data."}
        if not hmac.compare_digest(str(d.get("verification_token", "")).encode(), token.encode()):
            self.log("supporters: a Ko-fi call refused - wrong verification token")
            return 403, {"ok": False, "error": "Wrong token."}
        mid = str(d.get("message_id") or "").strip()[:100]
        if not mid:
            return 400, {"ok": False, "error": "No message_id."}
        name = clean_name(d.get("from_name"))
        kind = str(d.get("type") or "")[:20]
        public = d.get("is_public") is True or str(d.get("is_public")).lower() == "true"
        when = time.time()
        with self.store.lock:
            db = self.store.db
            if db.execute("SELECT 1 FROM supporter_events WHERE message_id = ?", (mid,)).fetchone():
                return 200, {"ok": True, "duplicate": True}
            db.execute("INSERT INTO supporter_events (message_id, at) VALUES (?, ?)", (mid, when))
            new = False
            if name:
                key = _key(name)
                row = db.execute("SELECT id, public FROM supporters WHERE platform = 'kofi' AND ext_id = ?",
                                 (key,)).fetchone()
                if row:
                    db.execute("UPDATE supporters SET name = CASE WHEN ? THEN ? ELSE name END, kind = ?, last = ?, "
                               "public = MAX(public, ?), active = 1 WHERE id = ?",
                               (int(public), name, kind, when, int(public), row[0]))
                else:
                    new = True
                    db.execute("INSERT INTO supporters (platform, ext_id, name, kind, since, last, public, active, "
                               "hidden) VALUES ('kofi', ?, ?, ?, ?, ?, ?, 1, ?)",
                               (key, name, kind, when, when, int(public), int(bool(public and self.flagged(name)))))
            db.execute("DELETE FROM supporter_events WHERE at < ?", (when - EVENTS_KEEP,))
            # (in the same lock, before the commit: a message taken once is never looked at again)
            if kind in VIP_KINDS:
                # (a membership's later payments have no message: only its first one is worth a line)
                first = kind != "Subscription" or d.get("is_first_subscription_payment") is True
                self.vips.from_message(d.get("message"), (d.get("from_name") or "") if first else None)
            db.commit()
        self.changed()
        self.log("supporters: Ko-fi %s%s (%s)" % (
            kind or "payment", " from a new supporter" if new else "",
            "public" if public else "private - not listed" if name else "no name"))
        return 200, {"ok": True}

    # -- Patreon ------------------------------------------------------------------------------------------------

    def patreon_on(self):
        return bool(read_secret(self.patreon_token_file))

    def _get(self, url, token):
        req = urllib.request.Request(url, headers={"Authorization": "Bearer " + token,
                                                   "User-Agent": "svr2011-server supporters"})
        with urllib.request.urlopen(req, timeout=30) as r:
            return json.loads(r.read(8 << 20).decode("utf-8"))

    def patreon_poll(self):
        """The active patrons now (blocking; run in a thread). Returns a line for the log / dashboard."""
        token = read_secret(self.patreon_token_file)
        if not token:
            self.patreon_state = {"last": time.time(), "ok": None, "result": "off (no token file)"}
            return self.patreon_state["result"]
        try:
            campaign = self.patreon_campaign
            if not campaign:
                d = self._get(self.patreon_api + "/campaigns", token)
                camps = d.get("data") or []
                if not camps:
                    raise ValueError("the token's account has no campaign")
                campaign = str(camps[0].get("id"))
            q = urllib.parse.urlencode({"fields[member]": "full_name,patron_status", "page[count]": "500"})
            url = "%s/campaigns/%s/members?%s" % (self.patreon_api, urllib.parse.quote(campaign), q)
            active, pages = {}, 0
            while url and pages < 100:
                d = self._get(url, token)
                pages += 1
                for m in d.get("data") or []:
                    a = m.get("attributes") or {}
                    if a.get("patron_status") == "active_patron" and m.get("id"):
                        name = clean_name(a.get("full_name"))
                        if name:
                            active[str(m["id"])] = name
                url = ((d.get("links") or {}).get("next")) or None
                if url and not url.startswith(self.patreon_api):   # (only ever the API's own next page)
                    url = None
        except urllib.error.HTTPError as e:
            self.patreon_state = {"last": time.time(), "ok": False, "result": "Patreon said HTTP %d" % e.code}
            self.log("supporters: Patreon poll failed - HTTP %d" % e.code)
            return self.patreon_state["result"]
        except (OSError, ValueError, AttributeError) as e:
            self.patreon_state = {"last": time.time(), "ok": False, "result": "failed: %s" % type(e).__name__}
            self.log("supporters: Patreon poll failed - %s" % type(e).__name__)
            return self.patreon_state["result"]
        now = time.time()
        new = 0
        with self.store.lock:
            db = self.store.db
            have = {r[0]: r[1] for r in db.execute("SELECT ext_id, id FROM supporters WHERE platform = 'patreon'")}
            for mid, name in active.items():
                if mid in have:
                    db.execute("UPDATE supporters SET name = ?, last = ?, active = 1, public = 1 WHERE id = ?",
                               (name, now, have[mid]))
                else:
                    new += 1
                    db.execute("INSERT INTO supporters (platform, ext_id, name, kind, since, last, public, active, "
                               "hidden) VALUES ('patreon', ?, ?, 'Member', ?, ?, 1, 1, ?)",
                               (mid, name, now, now, int(bool(self.flagged(name)))))
            gone = [i for m, i in have.items() if m not in active]
            for i in gone:
                db.execute("UPDATE supporters SET active = 0 WHERE id = ?", (i,))
            db.commit()
        self.changed()
        line = "%d active patron(s), %d new, %d no longer active" % (len(active), new, len(gone))
        self.patreon_state = {"last": now, "ok": True, "result": line}
        self.log("supporters: Patreon - " + line)
        return line

    # -- the dashboard ------------------------------------------------------------------------------------------

    def admin_rows(self):
        with self.store.lock:
            rows = self.store.db.execute(
                "SELECT id, name, platform, kind, since, last, public, active, hidden, by_hand FROM supporters "
                "ORDER BY since DESC, id DESC").fetchall()
        keys = ("id", "name", "platform", "kind", "since", "last", "public", "active", "hidden", "by_hand")
        return [dict(zip(keys, r)) for r in rows]

    def set_hidden(self, sid, hidden):
        with self.store.lock:
            n = self.store.db.execute("UPDATE supporters SET hidden = ? WHERE id = ?", (int(bool(hidden)), sid)).rowcount
            self.store.db.commit()
        self.changed()
        return n > 0

    def add_by_hand(self, name, platform):
        """(row id, '') or (None, why)."""
        name = clean_name(name)
        if not name:
            return None, "Write a name."
        if platform not in HAND_PLATFORMS:
            return None, "The platform is PayPal or other."
        now = time.time()
        with self.store.lock:
            db = self.store.db
            if db.execute("SELECT 1 FROM supporters WHERE by_hand = 1 AND platform = ? AND ext_id = ?",
                          (platform, "hand:" + _key(name))).fetchone():
                return None, "That name is on the list already."
            cur = db.execute("INSERT INTO supporters (platform, ext_id, name, kind, since, last, public, active, "
                             "hidden, by_hand) VALUES (?, ?, ?, 'By hand', ?, ?, 1, 1, 0, 1)",
                             (platform, "hand:" + _key(name), name, now, now))
            db.commit()
        self.changed()
        return cur.lastrowid, ""

    def remove_by_hand(self, sid):
        with self.store.lock:
            n = self.store.db.execute("DELETE FROM supporters WHERE id = ? AND by_hand = 1", (sid,)).rowcount
            self.store.db.commit()
        self.changed()
        return n > 0
