"""geometry_check.py - is every floor, step, slope and wall of the disc in a finished set: same place, same height, same facing?

    py geometry_check.py <SYM's unpacked folder> <mods folder> [<mod> ...]        (all mods of ours without names)

Reads the collision out of the finished arena.pac. A disc triangle at (x, y, z) must stand at (dx - x, y, dz - z), its corners within
0.05, its front (the side a man is pushed to: the record's own matrix, as the game takes it - not the order of the corners) turned
the same way, its attribute byte the same (the ring's F5 and F9 are plain walls on purpose). Then the parked cars' and other
gimmicks' shapes in the same way, and what the set has more: a thin wall's second face, 3 units behind it.
On its own, for the disc and the set alike: floors that face down, and the steps (two floors that meet, at different heights).
Exit 1 when anything differs."""
import collections
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, '..'), os.path.join(HERE, '../../hctp/test'), os.path.join(HERE, '../../hctp'), os.path.join(HERE, '../..')]
import hctp_coll  # noqa: E402
import roomdata as R  # noqa: E402
import svr08_stage as s8  # noqa: E402
import sym_gimmicks  # noqa: E402
import sym_lines  # noqa: E402
import sym_stage  # noqa: E402
import sym_tables as T  # noqa: E402

TURN = np.array([-1.0, 1.0, -1.0])


def attr(r):
    return struct.unpack('<I', struct.pack('<f', float(r[23])))[0] & 0xFF


def faces(recs, d=None):
    """[(corners, front, attribute)]; d = (dx, dz): the disc's turned into the set's places"""
    out = []
    for r in recs:
        C, n = np.array(s8.tri_corners(np.asarray(r))), hctp_coll.front(np.asarray(r))
        if d is not None:
            C, n = C * TURN + [d[0], 0, d[1]], n * TURN
        out.append((C, n, attr(r)))
    return out


def kind(f):
    return 'floor' if f[1][1] < -0.98 else 'slope' if f[1][1] < -0.5 else 'ceiling' if f[1][1] > 0.5 else 'wall'


def match(want, have, free):
    """the free face of have with the same corners (in any order) -> its number or None"""
    for k in free:
        if np.abs(have[k][0].mean(0) - want[0].mean(0)).max() > 0.05:
            continue
        if all(min(np.abs(c - e).max() for e in have[k][0]) < 0.05 for c in want[0]):
            return k
    return None


def inside(P, C):
    a, b, c = (C[i][[0, 2]] for i in range(3))
    cr = lambda u, v: u[0] * v[1] - u[1] * v[0]  # noqa: E731
    s = [cr(q - p, P - p) for p, q in ((a, b), (b, c), (c, a))]
    return min(s) > -1e-6 or max(s) < 1e-6


def near(P, w):
    """does the wall w stand within 1.5 of the point (x, z), seen from above?"""
    Q = w[:, [0, 2]]
    a, b = max(((Q[i], Q[j]) for i in range(3) for j in range(i)), key=lambda e: np.linalg.norm(e[0] - e[1]))
    t = np.clip((P - a) @ (b - a) / max((b - a) @ (b - a), 1e-9), 0, 1)
    return np.linalg.norm(a + (b - a) * t - P) < 1.5


def steps(F):
    """{(height here, the next floor down 1 unit beyond the edge): the edge's length} of the level floors' outer edges"""
    fl = [f[0] for f in F if kind(f) == 'floor' and np.ptp(f[0][:, 1]) < 0.2]
    wall = [f[0] for f in F if kind(f) == 'wall']
    out = collections.Counter()
    for C in fl:
        y, mid = C[:, 1].mean(), C[:, [0, 2]].mean(0)
        for k in range(3):
            p, q = C[k][[0, 2]], C[(k + 1) % 3][[0, 2]]
            long = np.linalg.norm(q - p)
            if long < 0.5:
                continue
            o = np.array([q[1] - p[1], p[0] - q[0]]) / long
            o = -o if o @ (mid - p) > 0 else o
            n = max(2, int(long / 2))
            for t in (np.arange(n) + 0.5) / n:
                P = p + (q - p) * t + o
                there = [D[:, 1].mean() for D in fl if inside(P, D)]
                if any(abs(h - y) < 0.3 for h in there):
                    continue
                under = [h for h in there if h > y]     # (y counts down)
                # (no floor there on the disc: the game's own ground at 0 - Station's track, The World's lower half - unless a wall
                # goes up from the edge)
                if not under and y < -0.3 and not any(w[:, 1].min() < y - 5 and near(P - o, w) for w in wall):
                    under = [0.0]
                if under:
                    out[round(float(y), 1), round(float(min(under)), 1)] += long / n
    return {k: round(v) for k, v in out.items() if v >= 3}


def room(stage, number, have, say):
    raw = s8.hmd_read(open(os.path.join(stage, '00999.hmd'), 'rb').read())
    d, bad = T.offset(stage), 0
    want = faces(raw, d)
    free, seen, hit = list(range(len(have))), collections.Counter(), []
    lists = [('object', l) for l in sym_gimmicks.collision(stage)] + [('broken', l) for l in sym_gimmicks.broken(stage).values()] + [
        ('train', l) for l in sym_lines.collision(stage)]
    objs = [(n, f) for n, l in lists for f in faces(l, d)]
    for n, w in [('room', f) for f in want] + objs:
        k = match(w, have, free)
        at = '%s %s at (%.1f %.1f %.1f) attribute %02X' % (n, kind(w), *w[0].mean(0), w[2])
        seen[n.split()[0], kind(w)] += 1
        if k is None:
            say('    MISSING ' + at)
            bad += 1
            continue
        free.remove(k)
        if n == 'room':
            hit.append(have[k])
        if have[k][1] @ w[1] < 0.99:
            say('    TURNED  %s: front %s, on the disc %s' % (at, np.round(have[k][1], 2) + 0.0, np.round(w[1], 2) + 0.0))
            bad += 1
        if have[k][2] != w[2] and w[2] not in sym_stage.PLAIN:
            say('    BYTE    %s: %02X in the set' % (at, have[k][2]))
            bad += 1
    base = [have[k] for k in range(len(have)) if k not in free]
    second, other = [], []
    for k in free:
        c, n, _ = have[k]
        (second if any(n @ b[1] < -0.99 and np.abs(c.mean(0) - (b[0].mean(0) - 3 * b[1])).max() < 0.1 for b in base) else other).append(have[k])
    down = [f for f in want if kind(f) == 'ceiling']
    a, b = steps(want), steps(hit)
    if a != b:
        say('    STEPS differ: disc %s, set %s' % (a, b))
        bad += 1
    low = [f for f in second if np.ptp(f[0][:, 1]) < 15]
    say('  %d: %s; second faces %d (%d of them lower than 15), others of ours %d, facing down %d' % (
        number, ', '.join('%d %s %ss' % (v, k[0], k[1]) for k, v in sorted(seen.items(), reverse=True)), len(second), len(low), len(other), len(down)))
    if a:
        say('      steps, in units up (length): ' + ', '.join('%.1f from %.1f (%d)' % (l - u, -l + 0.0, v) for (u, l), v in sorted(a.items(), key=lambda q: -q[1])[:10]))
    for f in low:
        say('      low second face at (%.1f %.1f %.1f), front %s, attribute %02X' % (*f[0].mean(0), np.round(f[1], 1) + 0.0, f[2]))
    return bad


def main():
    unpacked, mods = sys.argv[1:3]
    names = sys.argv[3:] or sorted(n for n in os.listdir(mods) if n.startswith('sym') and os.path.exists(os.path.join(mods, n, 'arena.pac')))
    bad = 0
    for name in names:
        m = R.load_mod(os.path.join(mods, name))
        rooms = [r['number'] for r in m.rooms if r.get('number')] or [int(m.manifest['hctp'])]
        print(name, flush=True)
        for n in rooms:
            mask = R.room_tris(m, n if len(rooms) > 1 else None)
            have = faces([r for r, ok in zip(m.hmd, mask) if ok])
            b = room(os.path.join(unpacked, 'bg', 'stg_%04d' % n), n, have, print)
            bad += b
    print('%d differences' % bad)
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
