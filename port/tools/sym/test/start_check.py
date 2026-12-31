"""start_check.py - can every man start where the manifest says, in matches of 2, 3, 4 and 6?

    py start_check.py <mods folder> [<mod> ...]        (all mods of ours without names)

The 15 places of start= are 2 + 3 + 4 + 6 (match_types.cpp sub_822AD738, HCTP's fe0d718d); a row with fewer is offered to two only.
Checked too: the places the core works out itself - the partners of a TWO ON TWO (5 behind, 10 beside the first man) and of the three
teams (1.4 beside). For each place, out of the finished arena.pac and manifest.txt: a floor under it at its height (within 1.5; no floor
piece = the game's own ground at 0), no wall or object nearer than 4.6 (what the walking tests keep), inside the manifest's box, a way
on foot to the first man (or a wall in front of him that a run climbs: a note), and no two men of one match nearer than 5 (the three teams' partners: the game's own 1.4). Nearer to a wall
but on its open side, or past the edge of a platform with ground below: a note, no fault - SYM's own table has such places.
Not checked: what 2011 does with them - that is a match. Exit 1 when a place is BAD."""
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, '../../hctp/test'), os.path.join(HERE, '..'), os.path.join(HERE, '../../hctp'), os.path.join(HERE, '../..')]
import geometry_check as G  # noqa: E402
import realmatch  # noqa: E402
import roomdata as R  # noqa: E402

NEAR = 4.6
CLIMB = {0xFB, 0xFC, 0xFD, 0xFE}    # (SYM's walls a man climbs who runs into them: re/sym_audit.md ALL-11; a hop, not a way on foot)


def climb(walls, p, q):
    """does a climbing wall with its open side to p, its foot at his height and within 20 of him, end at q's height, q on its other side?"""
    for t, n, attr in walls:
        side = [(m[0] - t[0][0]) * n[0] + (m[2] - t[0][2]) * n[2] for m in (p, q)]
        if (int(attr) in CLIMB and abs(t[:, 1].max() - p[1]) < 1.5 and abs(t[:, 1].min() - q[1]) < 1.5 and 0 <= side[0] < 20 and side[1] < 0
                and t[:, 0].min() - 1 <= p[0] <= t[:, 0].max() + 1 + abs(n[0]) * 20 and t[:, 2].min() - 1 - abs(n[2]) * 20 <= p[2] <= t[:, 2].max() + 1 + abs(n[2]) * 20):
            return True
    return False


def matches(P):
    out = {'ONE ON ONE': P[:2]}
    if len(P) != 15:
        return out
    out.update({'three': P[2:5], 'four': P[5:9], 'six': P[9:15]})
    two = list(P[:2])
    for side in (0, 1):
        a, b = P[side], P[side ^ 1]
        dx, dz = a[0] - b[0], a[2] - b[2]
        d, across = max(1.0, math.hypot(dx, dz)), 10.0 if side else -10.0
        two.append((a[0] + (dx * 5 - dz * across) / d, a[1], a[2] + (dz * 5 + dx * across) / d))
    out['TWO ON TWO'] = two
    out['three teams'] = P[2:5] + [(P[2 + t][0] + x, P[2 + t][1], P[2 + t][2] + z) for t, (x, z) in enumerate(((1, 1), (-1, 1), (1, -1)))]
    return out


def wall(walls, p):
    """(how far to the nearest wall or object in a man's way, up to 40; is he on its open side?)"""
    best, front = 40.0, True
    for t, n, _ in walls:
        if t[:, 1].min() > p[1] - 3.5 or t[:, 1].max() < p[1] - 14:
            continue
        side = (p[0] - t[0][0]) * n[0] + (p[1] - 7 - t[0][1]) * n[1] + (p[2] - t[0][2]) * n[2] > 0
        for i in range(3):
            a, b = t[i], t[(i + 1) % 3]
            dx, dz = b[0] - a[0], b[2] - a[2]
            s = min(1.0, max(0.0, ((p[0] - a[0]) * dx + (p[2] - a[2]) * dz) / max(dx * dx + dz * dz, 1e-9)))
            d = math.hypot(a[0] + s * dx - p[0], a[2] + s * dz - p[2])
            if d < best - 0.01:
                best, front = d, side
            elif d < best + 0.01:       # (a corner of a post: in front of one of its sides is outside of it)
                front = front or side
    return best, front


def check(mod):
    man = dict(l.split('=', 1) for l in open(os.path.join(mod, 'manifest.txt'), encoding='utf-8').read().splitlines() if '=' in l)
    P = [tuple(map(float, s.split(','))) for s in man['start'].split(';')]
    P = [(p[0], p[3] if len(p) > 3 else 0.0, p[1]) for p in P]
    bx, bz, hx, hz = map(float, man['box'].split(','))
    nav, bad, least, close, notes = realmatch.Nav(mod.replace('\\', '/'), int(man['hctp'])), 0, 40.0, 1e9, []
    nav.STEP, nav.MARGIN = 2.0, NEAR
    m = nav.m
    mask = R.room_tris(m, nav.room if len(m.rooms) > 1 else None)
    walls = [f for f in G.faces([q for q, ok in zip(m.hmd, mask) if ok]) if G.kind(f) == 'wall']
    M = matches(P)
    for name, men in M.items():
        for i, p in enumerate(men):
            said, tight = [], []
            h = min(nav.heights(p[0] / nav.STEP, p[2] / nav.STEP), key=lambda y: abs(y - p[1]))
            drop = h - p[1]
            if drop < -1.5:
                said.append('in the floor, which is at %.1f' % h)
            elif drop > 1.5:
                tight.append('no floor under him, he drops %.0f to the one at %.0f' % (drop, h))
            w, front = wall(walls, p)
            least = min(least, w)
            if w < NEAR:
                (tight if front else said).append('a wall %.1f away%s' % (w, '' if front else ', and he is behind it'))
            if abs(p[0] - bx) > hx or abs(p[2] - bz) > hz:
                said.append('outside the box')
            if i and drop <= 1.5 and nav.path(p, men[0])[1] > 3:
                if climb(walls, p, men[0]):
                    tight.append('a climb up to the first man, no way on foot')
                else:
                    said.append('no way to the first man')
            for q in men[:i]:
                d = math.hypot(p[0] - q[0], p[2] - q[2])
                close = min(close, d)
                if d < 5 and name != 'three teams':
                    said.append('%.1f from another man' % d)
            bad += bool(said)
            if said or tight:
                notes.append('    %s %s, man %d at (%.1f, %.1f, %.1f): %s' % ('BAD' if said else '   ', name, i + 1, *p, '; '.join(said + tight)))
    print('%-9s room %s: %2d places, %s; nearest wall %s, nearest two men %.1f; %s' % (
        os.path.basename(mod), man['hctp'], len(P), 'all matches' if len(P) == 15 else 'two men only', '%.1f' % least if least < 40 else 'over 40', close,
        'ok' if not bad else '%d BAD' % bad))
    print('\n'.join(notes) + '\n' if notes else '', end='', flush=True)
    return bad


def main():
    mods = sys.argv[1]
    names = sys.argv[2:] or sorted(n for n in os.listdir(mods) if re.match(r'sym', n) and os.path.exists(os.path.join(mods, n, 'arena.pac')))
    return 1 if sum(check(os.path.join(mods, n)) for n in names) else 0


if __name__ == '__main__':
    sys.exit(main())
