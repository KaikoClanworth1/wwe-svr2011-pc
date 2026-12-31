"""Kaiko's Ports: the issues players leave elsewhere, copied here to be read in one place (ports.py shows them).

- GitHub: the public issues and their comments of a port's repository (its "github": "owner/name"), read from GitHub's
  public API without any key. That allows 60 requests an hour from one address, so each repository is asked in turn, less
  often the more there are (every 10 minutes at best): first everything, then only what changed, and everything again
  once a day (an issue deleted or moved there goes here too). Pull requests are left out.
- RecompLauncher: a port's player reports (its "recomp": the id in recomplauncher.com/game/<id>). Only its signed-in
  developer can see them and there is no key for programs, so this server never signs in there: the owner's own browser
  sends them (port/tools/recomplauncher_sync), with a sync key that can do nothing but replace this copy.

These are copies to read: nothing here writes to GitHub or RecompLauncher. All text in them is what a player wrote - the
page shows it as text. The copies are <data>/port_issues/github_<owner>_<name>.json and recomplauncher.json; deleting
one is safe, it is filled again."""
import calendar
import json
import os
import re
import threading
import time
import urllib.error
import urllib.parse
import urllib.request

GITHUB_API = "https://api.github.com"
REPO = r"[A-Za-z0-9](?:[A-Za-z0-9-]{0,38})/[A-Za-z0-9._-]{1,100}"
RECOMP_ID = r"[a-z0-9][a-z0-9._-]{0,99}"
# The ports whose places are known (their ids on the page -> (GitHub, RecompLauncher)): used until the port's own entry
# says something else (the card's Edit; an empty field there switches one off). WWE SvR 2011 and Anthology have their
# issues switched off on GitHub.
KNOWN = {
    "svr11": ("", "wwe-svr2011-pc"),
    "anthology": ("", "svr-anthology-pc"),
    "buffy-chaos-bleeds": ("KaikoClanworth1/buffy-chaos-bleeds-pc", "buffy-chaos-bleeds-pc"),
    "buffy-tvs-xbox-pc": ("KaikoClanworth1/buffy-tvs-xbox-pc", "buffy-tvs-xbox-pc"),
    "mua3": ("KaikoClanworth1/mua3-native", "mua3-native"),
    "wwe-crush-hour": ("KaikoClanworth1/wwe-crush-hour-pc", "wwe-crush-hour-pc"),
    "wwe-raw2": ("KaikoClanworth1/wwe-raw2-pc", "wwe-raw2-pc"),
    "x-men-destiny": ("KaikoClanworth1/x-men-destiny-pc", "x-men-destiny-pc"),
}
EVERY = 600                 # one repository, at best (seconds)
EACH = 120                  # ... and this much longer for every repository
FULL_EVERY = 86400
ASK_AGAIN = 60              # Check now: not more often than this
PAGES = 10                  # of 100
TIMEOUT = 20
MAX_ANSWER = 16 << 20
BODY, COMMENT, COMMENTS = 20000, 8000, 100
OURS = ("OWNER", "MEMBER", "COLLABORATOR")
MAX_PUSH = 7 << 20          # (nginx passes 8 MB under /svr/)
MAX_REPORTS = 5000


class GitHubError(Exception):
    pass


def text(value, cap):
    s = value if isinstance(value, str) else "" if value is None or isinstance(value, (dict, list)) else str(value)
    s = "".join(c for c in s.replace("\r\n", "\n") if c in "\n\t" or (ord(c) >= 32 and ord(c) != 127))
    return s.strip()[:cap]


def clean_repo(value):
    """'owner/name' from that or from the repository's address; "" for nothing, None when it is neither."""
    s = str(value or "").strip()
    s = re.sub(r"^(https?://)?(www\.)?github\.com/", "", s, flags=re.I).strip("/")
    s = re.sub(r"(\.git|/issues)$", "", s)
    return s if not s or (re.fullmatch(REPO, s) and s.split("/")[1] not in (".", "..")) else None


def clean_recomp_id(value):
    """The id from that or from the game's address there; "" for nothing, None when it is neither."""
    s = str(value or "").strip()
    s = re.sub(r"^(https?://)?(www\.)?recomplauncher\.com/game/", "", s, flags=re.I).strip("/").lower()
    return s if not s or re.fullmatch(RECOMP_ID, s) else None


def links(port):
    """-> (its GitHub repository or "", its RecompLauncher id or "")"""
    known = KNOWN.get(port["id"], ("", ""))
    return (port["github"] if port.get("github") is not None else known[0],
            port["recomp"] if port.get("recomp") is not None else known[1])


def when(iso):
    """GitHub's or RecompLauncher's time -> seconds (0: none)."""
    m = re.match(r"(\d{4})-(\d\d)-(\d\d)[T ](\d\d):(\d\d)(?::(\d\d))?(?:\.\d+)?\s*(Z|[+-]\d\d:?\d\d)?", str(iso or ""))
    if not m:
        return 0
    try:
        t = calendar.timegm(tuple(int(x or 0) for x in m.groups()[:6]))
    except (ValueError, OverflowError):
        return 0
    zone = (m.group(7) or "Z").replace(":", "")
    if zone != "Z":
        t -= (1 if zone[0] == "+" else -1) * (int(zone[1:3]) * 3600 + int(zone[3:5]) * 60)
    return max(0, t)


def clean_issue(raw):
    return {"number": int(raw["number"]), "title": text(raw.get("title"), 300), "body": text(raw.get("body"), BODY),
            "who": text((raw.get("user") or {}).get("login"), 60), "ours": raw.get("author_association") in OURS,
            "open": raw.get("state") == "open", "why": text(raw.get("state_reason"), 30),
            "labels": [text(x.get("name") if isinstance(x, dict) else x, 50) for x in (raw.get("labels") or [])[:12]],
            "created": when(raw.get("created_at")), "updated": when(raw.get("updated_at"))}


def clean_comment(raw):
    return {"id": int(raw["id"]), "who": text((raw.get("user") or {}).get("login"), 60),
            "ours": raw.get("author_association") in OURS, "text": text(raw.get("body"), COMMENT),
            "at": when(raw.get("created_at"))}


def clean_report(raw):
    """One of RecompLauncher's reports, as its developer hub gets them; None: not one."""
    if not isinstance(raw, dict) or not isinstance(raw.get("id"), int) or isinstance(raw.get("id"), bool) or raw["id"] <= 0:
        return None
    app = clean_recomp_id(raw.get("app"))
    if not app:
        return None
    problems = raw.get("problems")
    problems = ["%s (%s)" % (text(k, 40), text(v, 30)) if text(v, 30) else text(k, 40) for k, v in list(problems.items())[:12]
                ] if isinstance(problems, dict) else []
    replies = [{"dev": bool(x.get("dev")), "who": text(x.get("name") if x.get("dev") else raw.get("user"), 60),
                "text": text(x.get("text"), 4000), "at": when(x.get("when"))}
               for x in (raw.get("replies") if isinstance(raw.get("replies"), list) else [])[:50] if isinstance(x, dict)]
    r = {"id": raw["id"], "app": app, "verdict": text(raw.get("verdict"), 20), "note": text(raw.get("note"), 8000),
         "helped": text(raw.get("fix"), 2000), "version": text(raw.get("version"), 40), "system": text(raw.get("sys"), 30),
         "specs": text(raw.get("specs"), 1000), "who": text(raw.get("user"), 60), "account": bool(raw.get("account")),
         "problems": problems, "log": bool(raw.get("log")), "at": when(raw.get("when")), "replies": replies,
         "fixed": text(raw.get("devFixed"), 40), "aside": text(raw.get("aside"), 200)}
    # (as its own hub sorts them: Fixed, Set Aside, Answered, No Reply Needed, Needs a Reply; without words: nothing)
    r["state"] = ("fixed" if r["fixed"] else "aside" if r["aside"] else "answered" if any(x["dev"] for x in replies) else
                  "noreply" if raw.get("noReply") else "reply" if r["note"] or problems or r["helped"] else "none")
    return r


class Issues:
    """The copies, and GitHub asked for its half."""

    def __init__(self, data, log):
        self.folder = os.path.join(data, "port_issues")
        self.log = log
        self.api = os.environ.get("SVR2011_GITHUB_API", GITHUB_API)  # (tests: a mock)
        self.lock = threading.RLock()
        self.asking = threading.Lock()   # (one repository at a time)
        self.cache = {}                  # name -> its copy
        self.rest = 0                    # GitHub said wait until then
        self.asked = {}                  # repository -> when it was last asked, worked or not

    # the files
    def _load(self, name):
        with self.lock:
            if name not in self.cache:
                try:
                    with open(os.path.join(self.folder, name + ".json"), encoding="utf-8") as f:
                        got = json.load(f)
                except (OSError, ValueError):
                    got = {}
                self.cache[name] = got if isinstance(got, dict) else {}
            return self.cache[name]

    def _save(self, name, data):
        with self.lock:
            os.makedirs(self.folder, exist_ok=True)
            path = os.path.join(self.folder, name + ".json")
            fd = os.open(path + ".tmp", os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
            with os.fdopen(fd, "w", encoding="utf-8") as f:
                json.dump(data, f, ensure_ascii=False)
            os.replace(path + ".tmp", path)
            self.cache[name] = data

    @staticmethod
    def _name(repo):
        return "github_" + repo.lower().replace("/", "_")

    # GitHub
    def _get(self, path, **query):
        """-> every page's rows together, and whether that was all of them."""
        rows = []
        for page in range(1, PAGES + 1):
            url = "%s%s?%s" % (self.api, path, urllib.parse.urlencode(dict(query, per_page=100, page=page)))
            r = urllib.request.Request(url, headers={"Accept": "application/vnd.github+json", "User-Agent": "ports-dashboard",
                                                     "X-GitHub-Api-Version": "2022-11-28"})
            try:
                with urllib.request.urlopen(r, timeout=TIMEOUT) as a:
                    self._limits(a.headers)
                    body = a.read(MAX_ANSWER + 1)
                if len(body) > MAX_ANSWER:
                    raise GitHubError("GitHub's answer was too large.")
                got = json.loads(body)
            except urllib.error.HTTPError as e:
                with e:
                    self._limits(e.headers, e.code)
                    if e.code in (403, 429) and self.rest > time.time():
                        raise GitHubError("GitHub's hourly limit is reached: it goes on by itself.")
                    raise GitHubError({404: "GitHub has no public repository with that name.",
                                       410: "Issues are switched off for this repository on GitHub."}.get(
                                           e.code, "GitHub answered %d." % e.code))
            except (OSError, ValueError) as e:
                raise GitHubError("GitHub didn't answer (%s)." % e.__class__.__name__)
            if not isinstance(got, list):
                raise GitHubError("GitHub's answer can't be read.")
            rows += [x for x in got if isinstance(x, dict)]
            if len(got) < 100:
                return rows, True
        return rows, False

    def _limits(self, headers, status=200):
        """GitHub says how many requests are left: the last few are kept back until its hour is over."""
        def number(name):
            try:
                return int(headers.get(name) or "")
            except ValueError:
                return None
        left, reset, after = number("X-RateLimit-Remaining"), number("X-RateLimit-Reset"), number("Retry-After")
        until = 0
        if status in (403, 429) and after is not None:
            until = time.time() + after
        elif left is not None and left < (1 if status in (403, 429) else 3):
            until = reset or time.time() + 3600
        elif status == 429:
            until = time.time() + 600
        if until:
            self.rest = min(until + 5, time.time() + 3700)

    def pull(self, repo):
        """One repository's news into its copy. -> the copy (its "error" says why nothing new came)."""
        with self.asking:
            name, t = self._name(repo), int(time.time())
            self.asked[repo] = time.time()
            old = self._load(name)
            full = not old.get("full") or t - old["full"] >= FULL_EVERY
            try:
                # (5 minutes' overlap: clocks, and a change while it was being read)
                q = {} if full else {"since": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(old["checked"] - 300))}
                rows, all_in = self._get("/repos/%s/issues" % repo, state="all", sort="updated", direction="desc", **q)
                issues = {} if full else dict(old.get("issues") or {})
                fresh = {}
                for raw in rows:
                    if "pull_request" not in raw:
                        i = clean_issue(raw)
                        i["comments"] = (old.get("issues") or {}).get(str(i["number"]), {}).get("comments", []) if not full else []
                        issues[str(i["number"])] = i
                        fresh[i["number"]] = int(raw.get("comments") or 0)
                if any(fresh.values()):
                    got, _ = self._get("/repos/%s/issues/comments" % repo, sort="updated", direction="desc", **q)
                    for raw in got:
                        m = re.search(r"/issues/(\d+)$", str(raw.get("issue_url") or ""))
                        i = issues.get(m.group(1)) if m else None
                        if i is not None:
                            c = clean_comment(raw)
                            i["comments"] = sorted([x for x in i["comments"] if x["id"] != c["id"]] + [c],
                                                   key=lambda x: (x["at"], x["id"]))[-COMMENTS:]
                new = {"repo": repo, "checked": t, "full": t if full else old["full"], "error": "", "issues": issues,
                       "partial": not all_in if full else bool(old.get("partial"))}
            except GitHubError as e:
                new = dict(old, repo=repo, error=str(e))
                if new["error"] != old.get("error"):
                    self.log("ports: GitHub %s: %s" % (repo, e))
            except (KeyError, ValueError, TypeError, AttributeError) as e:
                new = dict(old, repo=repo, error="GitHub's answer can't be read.")
                self.log("ports: GitHub %s: its answer can't be read (%s)" % (repo, e.__class__.__name__))
            self._save(name, new)
            return new

    def due(self, repos):
        """The repository to ask now, or None: the one asked longest ago, when its turn has come."""
        t = time.time()
        if not repos or t < self.rest:
            return None
        every = float(os.environ.get("SVR2011_GITHUB_EVERY", max(EVERY, EACH * len(repos))))  # (tests: shorter)

        def last(repo):
            return self.asked.get(repo, self._load(self._name(repo)).get("checked") or 0)
        repo = min(repos, key=last)
        return repo if t - last(repo) >= every else None

    def check_now(self, repo):
        """The page's Check now. -> its copy; nothing is asked twice within a minute or while GitHub said wait."""
        if time.time() >= self.rest and time.time() - self.asked.get(repo, 0) >= ASK_AGAIN:
            return self.pull(repo)
        return self._load(self._name(repo))

    # RecompLauncher
    def put_recomp(self, raw):
        """The browser's whole list instead of the copy. -> how many; ValueError: not a list of reports."""
        rows = raw.get("reports")
        if not isinstance(rows, list):
            raise ValueError("reports: a list.")
        good = {}
        for x in rows:
            r = clean_report(x)
            if r:
                good[r["id"]] = r
        if rows and not good:  # (their site changed: the copy stays)
            raise ValueError("None of these reports can be read.")
        if not rows and self._load("recomplauncher").get("reports") and raw.get("empty") is not True:
            raise ValueError("An empty list doesn't replace the copy.")
        keep = sorted(good.values(), key=lambda r: (-r["at"], -r["id"]))[:MAX_REPORTS]
        self._save("recomplauncher", {"received": int(time.time()), "reports": keep, "unread": len(rows) - len(good),
                                      "partial": raw.get("partial") is True or len(good) > len(keep)})
        return len(keep)

    # for the page
    def github(self, repo):
        """-> {repo, checked, error, partial, issues: newest change first, each with "waiting": a player wrote last}"""
        got = self._load(self._name(repo))
        rows = []
        for i in (got.get("issues") or {}).values():
            last = i["comments"][-1] if i["comments"] else i
            rows.append(dict(i, waiting=i["open"] and not last["ours"]))
        rows.sort(key=lambda i: (-i["updated"], -i["number"]))
        return {"repo": repo, "checked": got.get("checked") or 0, "error": got.get("error") or "",
                "partial": bool(got.get("partial")), "resting": max(0, int(self.rest - time.time())), "issues": rows}

    def recomp(self, app):
        got = self._load("recomplauncher")
        return {"app": app, "received": got.get("received") or 0, "partial": bool(got.get("partial")),
                "reports": [r for r in got.get("reports") or [] if r["app"] == app]}

    def counts(self, port):
        """A card's: what is open, and what waits for an answer (None: that place isn't set or never came)."""
        repo, app = links(port)
        out = {"github": None, "recomp": None, "github_error": ""}
        if repo:
            g = self.github(repo)
            out["github_error"] = g["error"]
            if g["checked"]:
                out["github"] = {"open": sum(i["open"] for i in g["issues"]), "waiting": sum(i["waiting"] for i in g["issues"])}
        if app and self._load("recomplauncher").get("received"):
            rows = self.recomp(app)["reports"]
            out["recomp"] = {"all": len(rows), "waiting": sum(r["state"] == "reply" for r in rows)}
        return out

    def strays(self, ports):
        """RecompLauncher ids with reports that no port on the page has. -> [{app, reports}]"""
        mine, n = {links(p)[1] for p in ports}, {}
        for r in self._load("recomplauncher").get("reports") or []:
            if r["app"] not in mine:
                n[r["app"]] = n.get(r["app"], 0) + 1
        return [{"app": a, "reports": c} for a, c in sorted(n.items())]

    def received(self):
        return self._load("recomplauncher").get("received") or 0
