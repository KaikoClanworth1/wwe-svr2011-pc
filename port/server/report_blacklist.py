"""The reports blacklist (24 Nov 2026, the user): the admin keeps a player off Report a Problem, Suggestions or both,
with a reason the admin types. The server is the gate (api_report / reply / edit refuse with the message below); the
clients ask /api/reports/blocked when a form opens and show the same message.

Kept on the core, beside the accounts: <data>/report_blacklist.json (the entries) and report_blacklist_audit.jsonl
(one line per add / change / unblock: who did it, to whom, when). Nothing else about the player is stored - only the
account name (and its id) and the Discord name the reports already carry.

An entry: {id, account, account_id, discord, forms: ["report", "suggestion"], reason, by, at}. A player matches it by
the online account (id or name, any case) or by the Discord name (any case) - the account on the form's open check
(a token), either one on a send."""
import json
import os
import secrets
import threading
import time

FORMS = ("report", "suggestion")
LABELS = {"report": "report a problem", "suggestion": "suggestions"}
MAX_REASON = 300
MAX_ENTRIES = 5000


def message(forms, reason):
    """The text the player sees: only the forms they're kept off, with the admin's reason."""
    names = [LABELS[f] for f in FORMS if f in forms]
    return "You have been blacklisted from %s due to %s" % (" and ".join(names), reason)


def _key(s):
    return (s or "").strip().lower()


class Blacklist:
    def __init__(self, data_dir, log=None):
        self.path = os.path.join(str(data_dir), "report_blacklist.json")
        self.audit_path = os.path.join(str(data_dir), "report_blacklist_audit.jsonl")
        self.log = log or (lambda s: None)
        self.lock = threading.Lock()
        self.entries = []
        self.mod_count = {"count": 0, "since": int(time.time()), "last": 0}  # (Suggestions refused as mod requests)
        try:
            with open(self.path, encoding="utf-8") as f:
                got = json.load(f)
            self.entries = [e for e in got.get("entries", []) if isinstance(e, dict) and e.get("id")]
            if isinstance(got.get("mod_requests"), dict):
                self.mod_count.update(got["mod_requests"])
        except (OSError, ValueError, AttributeError):
            pass

    def _save(self):
        tmp = self.path + ".tmp"
        with open(tmp, "w", encoding="utf-8") as f:
            json.dump({"entries": self.entries, "mod_requests": self.mod_count}, f, ensure_ascii=False, indent=1)
        os.replace(tmp, self.path)

    def count_mod_request(self):
        """A suggestion refused as a mod / character request (report_english.MOD_PATTERNS): counted for the dashboard."""
        with self.lock:
            self.mod_count["count"] = int(self.mod_count.get("count", 0)) + 1
            self.mod_count["last"] = int(time.time())
            self._save()

    def mod_requests(self):
        with self.lock:
            return dict(self.mod_count)

    def _audit(self, line):
        line = dict(line, at=int(time.time()))
        with open(self.audit_path, "a", encoding="utf-8") as f:
            f.write(json.dumps(line, ensure_ascii=False) + "\n")

    def add(self, account, account_id, discord, forms, reason, by):
        """-> (entry, None) or (None, why). One entry per account (or per Discord name when there is no account):
        a second add changes it."""
        account, discord, reason = (account or "").strip()[:64], (discord or "").strip()[:64], " ".join(
            (reason or "").split())[:MAX_REASON]
        forms = [f for f in FORMS if f in (forms or ())]
        if not account and not discord:
            return None, "Give an account or a Discord name."
        if not forms:
            return None, "Pick Report a Problem, Suggestions or both."
        if not reason:
            return None, "Type the reason the player will see."
        with self.lock:
            old = next((e for e in self.entries if (account and _key(e.get("account")) == _key(account)) or
                        (not account and not e.get("account") and _key(e.get("discord")) == _key(discord))), None)
            if old is None and len(self.entries) >= MAX_ENTRIES:
                return None, "The blacklist is full."
            e = old if old is not None else {"id": secrets.token_hex(6)}
            e.update({"account": account, "account_id": account_id, "discord": discord, "forms": forms,
                      "reason": reason, "by": by, "at": int(time.time())})
            if old is None:
                self.entries.append(e)
            self._save()
            self._audit({"action": "change" if old else "blacklist", "id": e["id"], "account": account,
                         "discord": discord, "forms": forms, "reason": reason, "by": by})
        self.log("reports: %s blacklisted %s from %s" % (by, account or "Discord " + discord, "+".join(forms)))
        return dict(e), None

    def remove(self, entry_id, by):
        with self.lock:
            e = next((x for x in self.entries if x["id"] == entry_id), None)
            if e is None:
                return False
            self.entries.remove(e)
            self._save()
            self._audit({"action": "unblock", "id": e["id"], "account": e.get("account", ""),
                         "discord": e.get("discord", ""), "forms": e.get("forms", []), "by": by})
        self.log("reports: %s unblocked %s" % (by, e.get("account") or "Discord " + e.get("discord", "")))
        return True

    def list(self):
        with self.lock:
            return [dict(e) for e in sorted(self.entries, key=lambda e: -e.get("at", 0))]

    def audit(self, limit=200):
        try:
            with open(self.audit_path, encoding="utf-8") as f:
                lines = f.readlines()[-limit:]
        except OSError:
            return []
        out = []
        for ln in reversed(lines):
            try:
                out.append(json.loads(ln))
            except ValueError:
                pass
        return out

    def matches(self, account=None, account_id=None, discord=None):
        """-> {form: reason} for this player (empty: not blacklisted)."""
        a, d = _key(account), _key(discord)
        got = {}
        with self.lock:
            for e in self.entries:
                hit = ((account_id is not None and e.get("account_id") == account_id) or
                       (a and _key(e.get("account")) == a) or (d and _key(e.get("discord")) == d))
                if hit:
                    for f in e.get("forms", []):
                        got.setdefault(f, e.get("reason", ""))
        return got

    def blocked(self, kind, account=None, account_id=None, discord=None):
        """The message for a send of this kind ("report" / "suggestion"), or None."""
        got = self.matches(account, account_id, discord)
        return message([kind], got[kind]) if kind in got else None

    def status(self, account=None, account_id=None, discord=None):
        """-> {"report": bool, "suggestion": bool, "message": str} for a form's open check: one message for all the
        forms with the same reason, else one sentence each."""
        got = self.matches(account, account_id, discord)
        reasons = []
        for f in FORMS:
            if f in got and got[f] not in reasons:
                reasons.append(got[f])
        text = " ".join(message([f for f in FORMS if got.get(f) == r], r) for r in reasons)
        return {"report": "report" in got, "suggestion": "suggestion" in got, "message": text}
