"""HCTP's Slobber Knocker "ANYWHERE" (audit ALL-75, re/re_play_rules.md 12.1c): its tables, from the player's own disc.

The game keeps them in its program: who comes in which room, where men 2 to 4 run in and from where each is seen, and the ten best
times it starts with. They are looked for by their form, not by an address, which is another one in another release. No number of
them is written here. The order of the rooms is code there (12.1c), so it is here.

slobber.txt lies beside hctp.txt in the worlds' folders, one record a line; it decides nothing online (match_file.py leaves it out):

    course <rooms, in order>
    man <room> <1 to 4; 5: comes for the one the player has picked himself> <HCTP's number of the man>
    place <room> <man 2 to 4> <x> <y> <z> <yaw> <the camera's x> <y> <z>      as in hctp.txt; the yaw in degrees, as start= has it
    best <1 to 10> <HCTP's number of the man> <minutes> <seconds> <initials, - if none>

    py hctp_slobber.py <disc image>        prints it
"""
import math
import os
import struct
import sys

COURSE = (35, 33, 34, 31, 30, 32)
MEN, RUNS, BEST = 5, 3, 10
MAN = 100          # (the program has a man's number times 100)
RECORD = 48        # (of a best time: name, initials at +22, man at +44, minutes at +46, seconds at +47)


def _one(found, what):
    if len(found) != 1:
        raise SystemExit("slobber: the table of %s is in this disc's program %d times, not once" % (what, len(found)))
    return found[0]


def men(d):
    """[room's place in the course][man 1 to 5] -> his number"""
    n, out = MEN * len(COURSE), []
    for o in range(0, len(d) - 2 * n, 4):
        if struct.unpack_from('<H', d, o)[0] % MAN:
            continue
        v = struct.unpack_from('<%dH' % n, d, o)
        # (each man once, and in no order: a row of rising numbers is something else)
        if len(set(v)) == n and max(v) < 128 * MAN and not any(x % MAN for x in v) and list(v) != sorted(v) and list(v) != sorted(v, reverse=True):
            out.append([[x // MAN for x in v[MEN * r:MEN * (r + 1)]] for r in range(len(COURSE))])
    return _one(out, 'men')


def places(d):
    """[room's place in the course][man 2 to 4] -> ((x, y, z, angle in radians), (the camera's x, y, z))"""
    n, out = RUNS * len(COURSE), []
    for o in range(0, len(d) - 32 * n, 4):
        if any(d[o + 16 * n + 12:o + 16 * n + 16]) or any(d[o + 16 * n + 28:o + 16 * n + 32]):     # (a camera's fourth word is 0)
            continue
        a, = struct.unpack_from('<f', d, o + 12)
        if not abs(a) < 3.2:
            continue
        v = struct.unpack_from('<%df' % (8 * n), d, o)
        at, cam = ([v[k + 4 * i:k + 4 * i + 4] for i in range(n)] for k in (0, 4 * n))
        if (all(abs(p[3]) < 3.2 and abs(p[3] / (math.pi / 4) - round(p[3] / (math.pi / 4))) < 1e-3 for p in at)
                and all(c[3] == 0 and c[1] < -10 for c in cam) and any(p[3] for p in at) and all(p[0] or p[2] for p in at + cam)
                and all(abs(x) < 1000 and (x == 0 or abs(x) > 0.01) for p in at + cam for x in p[:3])
                and all(c[1] < p[1] for p, c in zip(at, cam))):          # (y goes down: each camera is higher than its man)
            out.append([[(at[RUNS * r + k], cam[RUNS * r + k][:3]) for k in range(RUNS)] for r in range(len(COURSE))])
    return _one(out, 'places')


def best(d):
    """[(his number, minutes, seconds, initials)], the best first"""
    out = []
    for o in range(0, len(d) - RECORD * BEST, 4):
        if not (0 < d[o + 46] < 60 and d[o + 47] < 60 and 65 <= d[o] <= 90):
            continue
        rows = [d[o + RECORD * i:o + RECORD * (i + 1)] for i in range(BEST)]
        man, when = ([f(r) for r in rows] for f in (lambda r: struct.unpack_from('<h', r, 44)[0], lambda r: 60 * r[46] + r[47]))
        step = when[1] - when[0]
        if (step > 0 and all(b - a == step for a, b in zip(when, when[1:])) and all(0 <= m < 128 for m in man) and all(r[47] < 60 for r in rows)
                and len(set(man)) == BEST and all(r[:22].rstrip(b'\0').isascii() and r[0] > 32 for r in rows)):
            out.append([(m, r[46], r[47], r[22:44].split(b'\0')[0].decode('ascii', 'replace').replace(' ', '') or '-') for m, r in zip(man, rows)])
    return _one(out, 'best times')


def text(disc):
    import build_room
    import hctp_blows
    d = hctp_blows.program(disc)
    out = ['# Slobber Knocker ANYWHERE, from the player\'s own disc (hctp_slobber.py)', 'course ' + ' '.join(map(str, COURSE))]
    for room, row in zip(COURSE, men(d)):
        out += ['man %d %d %d' % (room, i + 1, m) for i, m in enumerate(row)]
    for room, row in zip(COURSE, places(d)):
        dx, dz = build_room.ROOMS[room][:2]          # (the room is turned half round, as everything in it)
        for i, ((x, y, z, a), (cx, cy, cz)) in enumerate(row):
            out.append('place %d %d %.2f %.2f %.2f %g %.2f %.2f %.2f' % (room, i + 2, dx - x, y, dz - z, round(math.degrees(a) + 180, 1) % 360, dx - cx, cy, dz - cz))
    out += ['best %d %d %d %d %s' % (i + 1, *b) for i, b in enumerate(best(d))]
    return '\n'.join(out) + '\n'


def write(disc, folder):
    lines = text(disc)     # (first: a disc without the tables leaves no empty file)
    with open(os.path.join(folder, 'slobber.txt'), 'w', newline='\n', encoding='utf-8') as f:
        f.write(lines)


if __name__ == '__main__':
    sys.path[:0] = [os.path.dirname(os.path.dirname(os.path.abspath(__file__))), os.path.dirname(os.path.abspath(__file__))]
    import convert
    with convert.open_disc(sys.argv[1]) as disc_:
        print(text(disc_), end='')
