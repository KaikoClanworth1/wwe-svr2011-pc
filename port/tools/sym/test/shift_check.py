"""A room made again at another place against the room as it was: everything with a place has moved by the shift, nothing else has changed.

    py shift_check.py <old room folder, as mods_12/sym138> <new room folder> <shift in x>

Reads only. Text (manifest.txt, hctp.txt): the numbers that are an x are named here (PLACES), each has to be old + shift, every other word as before.
arena.pac / gimmick.pac: unpacked entry by entry; the collision by its triangles' corners, the rest word by word: a word is the same, or as a float
(either byte order) old + shift. How many moved is printed for each entry, so an entry with none is seen too. The other files: byte by byte.
"""
import filecmp
import os
import re
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
for p in ('..', '../..', '../../hctp'):
    sys.path.insert(0, os.path.join(HERE, p))
import svr08_stage as s8  # noqa: E402
import svrfmt as f  # noqa: E402

NEAR = 0.06        # (the text has one or two decimals)
bad = []


def fault(s):
    bad.append(s)
    if len(bad) <= 40:
        print('FAULT', s)


# ---- text: which words of a line are an x

def manifest_x(key, words):                             # words: (the sign in front, the word)
    if key == 'box':
        return {0}
    if key == 'start':                                  # x,z,turn[,y];..
        return {i for i in range(len(words)) if i == 0 or words[i][0] == ';'}
    if key == 'weapons':                                # name,x,y,z,turn;..
        return {i for i in range(len(words)) if i == 1 or i > 1 and words[i - 1][0] == ';'}
    return set()


def hctp_x(w):
    """w: the line's words -> {number of the word: the parts of it (split at , and =) that are an x}"""
    k = w[0]
    if k in ('gim', 'prop'):
        out = {4 if k == 'gim' else 5: {0}}               # (prop <name> <no> <kind> <?> x y z ..; gim has no kind)
        for i, s in enumerate(w):
            if s.startswith('box='):
                out[i] = {1, 2}
        return out
    if k == 'symspot':
        return {2: {0}}
    if k == 'fx':                                        # (one at 0 0 0 goes with something else)
        return {4: {0}} if any(float(v) for v in w[4:7]) else {}
    if k == 'cam':
        return {i: {1} for i, s in enumerate(w) if s.startswith(('pivot=', 'zero='))}
    return {}


NO_PLACE = {'game', 'name', 'climbattr', 'comrides', 'behind', 'symballs', 'light', 'symstep', 'weapon_spheres', 'music', 'amb', 'doorse=on', 'blow', 'key', 'se',
            'actse', 'wepse'}   # (balls: by the vehicle; a line of any other kind with a place in it has to be added above)


def text(old, new, shift):
    moved = {}
    a, b = (open(os.path.join(d, 'manifest.txt'), encoding='utf-8').read().splitlines() for d in (old, new))
    if len(a) != len(b):
        fault('manifest.txt: %d lines, was %d' % (len(b), len(a)))
    for la, lb in zip(a, b):
        key = la.split('=')[0]
        cut = lambda l: [(m[1], m[2]) for m in re.finditer(r'(^|[,;=])([^,;=]*)', l.split('=', 1)[-1])]  # noqa: E731
        wa, wb = cut(la), cut(lb)
        if len(wa) != len(wb) or lb.split('=')[0] != key:
            fault('manifest.txt: %s | %s' % (la[:80], lb[:80]))
            continue
        xs = manifest_x(key, wa)
        for i, (x, y) in enumerate(zip(wa, wb)):
            if not (abs(float(y[1]) - float(x[1]) - shift) < NEAR if i in xs else x == y):
                fault('manifest.txt %s, word %d: %s -> %s' % (key, i, x[1], y[1]))
        if xs:
            moved[key + '='] = len(xs)
    a, b = (open(os.path.join(d, 'hctp.txt'), encoding='utf-8').read().splitlines() for d in (old, new))
    if len(a) != len(b):
        fault('hctp.txt: %d lines, was %d' % (len(b), len(a)))
    for n, (la, lb) in enumerate(zip(a, b), 1):
        wa, wb = la.split(), lb.split()
        if not wa or len(wa) != len(wb):
            if wa != wb:
                fault('hctp.txt %d: %s | %s' % (n, la[:80], lb[:80]))
            continue
        xs = hctp_x(wa)
        if not xs and wa[0] not in NO_PLACE and wa[0] != 'fx':
            fault('hctp.txt %d: a line "%s" this check does not know' % (n, wa[0]))
        for i, (x, y) in enumerate(zip(wa, wb)):
            pa, pb = re.split('[,=]', x), re.split('[,=]', y)
            for j, (p, q) in enumerate(zip(pa, pb)):
                if not (abs(float(q) - float(p) - shift) < NEAR if j in xs.get(i, ()) else p == q):
                    fault('hctp.txt %d %s, word %d: %s -> %s' % (n, ' '.join(wa[:3]), i, x, y))
            if len(pa) != len(pb):
                fault('hctp.txt %d: %s -> %s' % (n, x, y))
        if xs:
            moved[wa[0]] = moved.get(wa[0], 0) + sum(map(len, xs.values()))
    print('text: moved', ', '.join('%s %d' % kv for kv in sorted(moved.items())))


# ---- the packs

def leaves(b, path=''):
    u = s8.unpack(b)
    if u[:4] == b'PACH':
        for i, e in f.pach_read(u):
            yield from leaves(e, '%s/%d' % (path, i))
    else:
        yield path, u


def entries(path):
    out = {}
    for t, en in f.epac_read(open(path, 'rb').read())[1]:
        for name, blob in en:
            for p, u in leaves(blob, '%s/%s' % (t.decode('latin1').strip(), name.decode('latin1').strip('\0 '))):
                while p in out:
                    p += "'"
                out[p] = u
    return out


def words(u, v, shift):
    """-> (moved, others: [(place, old, new)])"""
    n = len(u) // 4 * 4
    moved = np.zeros(n // 4, bool)
    diff = np.frombuffer(u[:n], '<u4') != np.frombuffer(v[:n], '<u4')
    with np.errstate(all='ignore'):
        for t in ('>f4', '<f4'):
            a, b = (np.frombuffer(x[:n], t).astype(np.float64) for x in (u, v))
            moved |= diff & (np.abs(b - a - shift) < 0.02) & (np.abs(a) < 5000)
    rest = np.flatnonzero(diff & ~moved)
    return int(moved.sum()), [(int(k) * 4, u[k * 4:k * 4 + 4].hex(), v[k * 4:k * 4 + 4].hex()) for k in rest] + ([(n, 'end', 'end')] if u[n:] != v[n:] else [])


def packs(name, old, new, shift):
    a, b = entries(os.path.join(old, name)), entries(os.path.join(new, name))
    if a.keys() != b.keys():
        fault('%s: other entries: %s' % (name, sorted(a.keys() ^ b.keys())[:8]))
    same = 0
    for k in sorted(a.keys() & b.keys()):
        u, v = a[k], b[k]
        if u == v:
            same += 1
        elif u[:4] == b'HMD ' == v[:4]:
            ra, rb = s8.hmd_read(u), s8.hmd_read(v)
            far = 0 if len(ra) == len(rb) else 1
            moved = 0
            for x, y in zip(ra, rb):
                if np.array_equal(x, y):                 # (the dummies)
                    continue
                d = np.array(s8.tri_corners(y)) - np.array(s8.tri_corners(x)) - (shift, 0, 0)
                moved += 1
                far = max(far, float(np.abs(d).max()))
            print('%s %s: %d of %d triangles moved, off by %.4f at most' % (name, k, moved, len(ra), far))
            if far > 0.01:
                fault('%s %s: the collision is off by %.3f' % (name, k, far))
        elif len(u) != len(v):
            fault('%s %s: %d bytes, was %d' % (name, k, len(v), len(u)))
        else:
            moved, rest = words(u, v, shift)
            print('%s %s (%s): %d words moved, %d others changed' % (name, k, u[:4].decode('latin1'), moved, len(rest)))
            if rest:
                fault('%s %s: neither the same nor moved: %s' % (name, k, rest[:4]))
    print('%s: %d of %d entries unchanged' % (name, same, len(a)))


def main():
    old, new, shift = sys.argv[1], sys.argv[2], float(sys.argv[3])
    text(old, new, shift)
    for n in ('arena.pac', 'gimmick.pac'):
        packs(n, old, new, shift)
    names = {os.path.relpath(os.path.join(d, x), r) for r in (old, new) for d, _, fs in os.walk(r) for x in fs}
    for n in sorted(names - {'arena.pac', 'gimmick.pac', 'manifest.txt', 'hctp.txt'}):
        p, q = os.path.join(old, n), os.path.join(new, n)
        if not (os.path.exists(p) and os.path.exists(q) and filecmp.cmp(p, q, False)):
            fault('%s is not the same file' % n)
    print('SHIFT CHECK: %s' % ('%d faults' % len(bad) if bad else 'everything with a place moved by %g, nothing else changed' % shift))
    return bool(bad)


if __name__ == '__main__':
    sys.exit(main())
