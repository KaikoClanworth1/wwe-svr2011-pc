"""A TEST set with SYM's armed_walk.ymb in each world (70_weapons.md 2.11): how a man stands, walks and runs with a foam hand or the snowball.

    py sym_weapon_walk_trial.py <unpacked folder> <2011 pac folder> <mods folder> <trial mods folder>        e.g. .../mods_10 .../mods_10w

Every file is a hard link to the set's own, so it takes no room and no room is converted. New files: armed_walk.ymb in each world, and the manifests of
symworld (its match starts in the Corridor, 120, where the foam hands lie) and symwinter (in 134, by the heaps of snow): that room's box, start places and
weapons, from the set's own sym120 and sym134. symcity starts where it did. Delete the folder afterwards; the set stays. No release set."""
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.dirname(HERE), os.path.join(HERE, '../hctp'), os.path.join(HERE, '../hctp/mot')]
import sym_tables as T  # noqa: E402
import sym_weapon_motions as M  # noqa: E402

START = {'symworld': 'sym120', 'symwinter': 'sym134'}
WAYS = (10, 11, 13, 14, 15, 16, 17, 40, 41, 100)
FIRST, LAST, FAMILY, DIR = 20410, 20417, 20417, 276      # (the core's armwalk.cpp: its numbers; type 63's)


def look(d):
    """the core's own checks of the file (armwalk.cpp Wrong); -> {(number, x, y)}"""
    n = struct.unpack_from('<I', d, 272)[0]
    if d[:4] != b'YMBs' or not 0 < n <= 1000 or len(d) < DIR + 36 * n + 4:
        raise SystemExit('armed_walk.ymb: no bank the core takes')
    rows, size, got, last = [struct.unpack_from('<4I', d, DIR + 16 * i) for i in range(n)], len(d) - DIR - 16 * n, set(), -1
    for i, (key, at, frames, _) in enumerate(rows):
        end = rows[i + 1][1] if i + 1 < n else size
        bad = key <= last or not 4 + 20 * n <= at <= end <= size
        last = key
        if i + 1 == n:
            bad |= key >> 16 != 0x7FFF
        else:
            bad |= not FIRST <= key >> 16 <= LAST or at == end or frames < 2
            got.add((key >> 16, key >> 8 & 255, key & 255))
        if bad:
            raise SystemExit('armed_walk.ymb: the core would not take motion %d (%08x)' % (i, key))
    return got


def main(unpacked, pac11, src, out):
    if os.path.exists(out):
        raise SystemExit('%s is there already' % out)
    names = [w for w in T.WORLDS if os.path.isdir(os.path.join(src, w))]
    walks = {}
    for w in names:                 # (all of them before the first file is written)
        d = M.armed_walk(unpacked, pac11, T.WORLDS[w][2])
        if d is None:
            raise SystemExit('%s: no weapon with a set of its own' % w)
        got = look(d)
        lost = [x for x in WAYS if (FAMILY, x, 0) not in got]
        if lost:
            raise SystemExit('%s: no motion for the ways %s' % (w, lost))
        walks[w] = d
        print('%s: armed_walk.ymb %d bytes, %d motions, numbers %s' % (w, len(d), len(got), sorted({g[0] for g in got})))
    for mod in names + ['_hctp_weapons', '_sym_music']:
        for at, _, files in os.walk(os.path.join(src, mod)):
            to = os.path.join(out, os.path.relpath(at, src))
            os.makedirs(to)
            for n in files:
                if n != 'armed_walk.ymb' and not (mod in START and n == 'manifest.txt' and at == os.path.join(src, mod)):
                    os.link(os.path.join(at, n), os.path.join(to, n))
    for w in names:
        with open(os.path.join(out, w, 'armed_walk.ymb'), 'wb') as f:
            f.write(walks[w])
        if w not in START:
            continue
        with open(os.path.join(src, w, 'manifest.txt'), encoding='utf-8', newline='') as f:
            text = f.read()
        with open(os.path.join(src, START[w], 'manifest.txt'), encoding='utf-8', newline='') as f:
            one = f.read()
        for key in ('box', 'camera_height', 'hctp', 'weapons', 'start'):
            m = re.search(r'(?m)^%s=[^\r\n]*' % key, one)
            if not m:
                raise SystemExit('%s: no %s=' % (START[w], key))
            text, n = re.subn(r'(?m)^%s=[^\r\n]*' % key, lambda _, s=m.group(0): s, text)
            if n != 1:
                raise SystemExit('%s: %s= is there %d times' % (w, key, n))
        with open(os.path.join(out, w, 'manifest.txt'), 'w', encoding='utf-8', newline='') as f:
            f.write(text)
        print('%s starts in %s' % (w, START[w][3:]))


if __name__ == '__main__':
    main(*sys.argv[1:5])
