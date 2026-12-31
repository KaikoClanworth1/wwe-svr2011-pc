"""The disc parts a build reads, kept in a folder (our own rebuilds: less load on the drive with the image).

Only with HCTP_DISC_CACHE=<folder> set: backstage_port.py then reads each part (file, offset, length) from the folder
and goes to the image for a part not there yet, which it adds. The folder is disc data: never in the repo, never in a
release; delete it when the work is done.

    py disc_cache.py <disc image> <cache folder>     fills it once with what rooms 30-36 need, slowly
"""
import hashlib
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, '..'), HERE]


class Cached:
    """a discfs image with its reads kept; everything else is the image's own"""

    def __init__(self, disc, folder, pause=0.0):
        self.disc, self.pause = disc, pause
        self.hits = self.misses = self.hit_bytes = self.miss_bytes = 0
        src = os.path.abspath(disc.path)
        tag = hashlib.sha1(('%s|%d' % (os.path.basename(src), os.path.getsize(src))).encode()).hexdigest()[:8]
        self.folder = os.path.join(folder, tag)
        os.makedirs(self.folder, exist_ok=True)

    def __getattr__(self, name):
        return getattr(self.disc, name)

    def read(self, path, offset=0, length=None):
        size = self.disc.size(path)   # (the image's index, in memory; an unknown path raises as before)
        offset = max(0, min(offset, size))
        n = size - offset if length is None else max(0, min(length, size - offset))
        key = re.sub(r'[^a-z0-9.]+', '_', path.replace('\\', '/').strip('/').lower())
        p = os.path.join(self.folder, '%s@%x+%x' % (key, offset, n))
        if os.path.exists(p) and os.path.getsize(p) == n:
            self.hits, self.hit_bytes = self.hits + 1, self.hit_bytes + n
            with open(p, 'rb') as f:
                return f.read()
        d = self.disc.read(path, offset, length)
        self.misses, self.miss_bytes = self.misses + 1, self.miss_bytes + n
        if len(d) == n:
            t = '%s.%d.tmp' % (p, os.getpid())
            with open(t, 'wb') as f:
                f.write(d)
            os.replace(t, p)
        time.sleep(self.pause)
        return d

    def report(self):
        return 'disc cache: %d parts (%.1f MB) from the cache, %d (%.1f MB) from the image' % (
            self.hits, self.hit_bytes / 1e6, self.misses, self.miss_bytes / 1e6)


def wrap(disc):
    folder = os.environ.get('HCTP_DISC_CACHE')
    return Cached(disc, folder) if folder and os.path.isfile(getattr(disc, 'path', '')) else disc


def fill(disc):
    import shutil
    import tempfile
    import hctp_music
    import hctp_se
    import hctp_unpack
    t = tempfile.mkdtemp(prefix='disc_cache_')
    try:
        for r in range(30, 37):
            hctp_unpack.unpack(disc, os.path.join(t, str(r)), [r])
        hctp_unpack.unpack(disc, os.path.join(t, 'all'), range(30, 37))
    finally:
        shutil.rmtree(t, ignore_errors=True)
    a = hctp_music._afs(disc, hctp_music.MUSIC_AFS)
    for i in range(16):
        a.get(i)
    e = hctp_music._afs(disc, hctp_music.ENV_AFS)
    for r in range(30, 37):
        e.get(hctp_music.env_entry(r))
        hctp_se.Sounds(disc, r)
    o, s = hctp_se._entries(disc)['B8B5']
    disc.read('PAC/SOUND.PAC', o, s)


if __name__ == '__main__':
    import discfs
    with discfs.open(sys.argv[1]) as d:
        c = Cached(d, sys.argv[2], pause=0.5)
        fill(c)
        print(c.report())
