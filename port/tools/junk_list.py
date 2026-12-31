#!/usr/bin/env python3
"""launcher/shipped_files.inc: the files older releases of the port shipped and the newest one doesn't, with each size and
CRC-32 they had (docs/JUNK_FILES.md 4.3; read by launcher/junk_files.c, the Android app keeps a list of its own).

  junk_list.py <newest release .zip> <folder with old release zips>...   the zips on this PC
  junk_list.py <newest release .zip> --github [<folder>...]              and every release on the project's GitHub page:
                                                                         only each zip's index (its last few 100 KB)
A zip's index has every file's name, size and CRC-32. Nothing is unpacked."""
import io, json, os, re, sys, urllib.request, zipfile

REPO = "KaikoClanworth1/wwe-svr2011-pc"
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "launcher", "shipped_files.inc")
NAME = re.compile(r"^SvR2011-PC-v([0-9.]+)\.zip$")
# the player's, whatever a zip had (junk_files.c players)
PLAYERS = ("saves\\", "savebackups\\", "userdata\\", "music\\", "logs\\", "mods\\", "dlc\\", "recompdata\\", "custom movies\\",
           "texture packs\\", "screenshots\\")


class Remote(io.RawIOBase):
    """A file on a web server, read in ranges."""
    def __init__(self, url):
        self.url, self.pos, self.read_bytes = url, 0, 0
        self.tail_at, self.tail = None, b""
        self.size = 0
        first = self._get("bytes=-262144")
        self.tail, self.tail_at = first, self.size - len(first)

    def _get(self, rng):
        q = urllib.request.Request(self.url, headers={"Range": rng, "User-Agent": "junk-list"})
        with urllib.request.urlopen(q, timeout=60) as r:
            if r.status != 206:
                raise OSError("the server sent the whole file, not a part of it")
            self.size = int(r.headers["Content-Range"].rsplit("/", 1)[1])
            b = r.read()
        self.read_bytes += len(b)
        return b

    def seekable(self): return True
    def readable(self): return True
    def tell(self): return self.pos

    def seek(self, off, whence=0):
        self.pos = off if whence == 0 else self.pos + off if whence == 1 else self.size + off
        return self.pos

    def read(self, n=-1):
        end = self.size if n is None or n < 0 else min(self.size, self.pos + n)
        if end <= self.pos: return b""
        if self.pos >= self.tail_at: b = self.tail[self.pos - self.tail_at:end - self.tail_at]
        else: b = self._get(f"bytes={self.pos}-{end - 1}")
        self.pos += len(b)
        return b


def index(z, what):
    names = {i.filename.lower() for i in z.infolist()}   # (another port's zip - the Anthology's versions are 1.0.x too - never)
    if "svr2011.exe" not in names or "svr2011 launcher.exe" not in names: sys.exit(f"{what}: not a release of this port")
    return {i.filename.replace("/", "\\"): (i.file_size, i.CRC) for i in z.infolist() if not i.is_dir()}


def key(v): return tuple(int(x) for x in v.split("."))


def main():
    a = sys.argv[1:]
    if len(a) < 2: sys.exit(__doc__)
    github = "--github" in a
    a = [x for x in a if x != "--github"]
    newest = {p.lower() for p in index(zipfile.ZipFile(a[0]), a[0])}
    rel = {}
    for d in a[1:]:
        for f in sorted(os.listdir(d)):
            m = NAME.search(f)
            if m: rel.setdefault(m[1], []).append(index(zipfile.ZipFile(os.path.join(d, f)), f))
    if github:
        total = 0
        for page in range(1, 10):
            q = urllib.request.Request(f"https://api.github.com/repos/{REPO}/releases?per_page=100&page={page}", headers={"User-Agent": "junk-list"})
            with urllib.request.urlopen(q, timeout=60) as r: rs = json.load(r)
            for x in rs:
                for f in x["assets"]:
                    m = NAME.search(f["name"])
                    if not m: continue
                    w = Remote(f["browser_download_url"])
                    rel.setdefault(m[1], []).append(index(zipfile.ZipFile(w), f["name"]))
                    total += w.read_bytes
                    print(f"v{m[1]}: {w.read_bytes // 1024} KB read of {w.size >> 20} MB")
            if len(rs) < 100: break
        print(f"{total // 1024} KB read in all")
    found = {}
    for v in sorted(rel, key=key):
        for files in rel[v]:
            for p, (size, crc) in files.items():
                low = p.lower()
                if low in newest or low.startswith(PLAYERS) or low.endswith((".toml", ".ini")) or ".." in p or ":" in p: continue
                found[(p, size, crc)] = v   # (the last release that had it)
    with open(OUT, encoding="utf-8") as f: head = f.read().split("*/", 1)[0] + "*/\n"
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write(head)
        f.write(f"/* from {len(rel)} releases: {', '.join(sorted(rel, key=key))} */\n")
        for (p, size, crc), v in sorted(found.items(), key=lambda t: (t[0][0].lower(), key(t[1]), t[0])):
            f.write('{ L"%s", %d, 0x%08X, L"%s" },\n' % (p.replace("\\", "\\\\"), size, crc, v))
    print(f"{len(found)} files of {len({k[0].lower() for k in found})} names, from {len(rel)} releases -> {os.path.normpath(OUT)}")


main()
