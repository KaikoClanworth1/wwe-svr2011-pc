"""SYM's Slobber Knocker ANYWHERE (rule 60; re/re_sym_world.md 3.4): its men, places and first best times, from the player's own disc.

slobber.txt lies beside hctp.txt in the world that has all five rooms (symworld), one record a line; it decides nothing online. A set
without it has no such row in the menu (port/src/sym, sym-weapons):

    course <rooms, in order>
    way <room> <the gate out> <the gate of this room he came in by>      0 = none; out of 133 it goes straight to 132
    man <room> <1 or 2> <SYM's number> <attire>
    or <room> <1> <number> <attire>                     the VIP Room: the other of the two, by luck, or if the player is the first
    instead <1 or 2> <number> <attire>                  for a pair the player belongs to
    place <room> <1 or 2> <x> <y> <z> <facing>          as in hctp.txt; the facing in degrees and y on the room's floor as start= has them
    start <room> <x> <y> <z> <facing>                   the player's own place in the first room: its zero point, facing 0 (SetGameStartPos 0x17d660)
    best <1 to 10> <SYM's number> <minutes> <seconds> <initials>

From the tables tblAnySlobberChar (6 shorts a room: the stage, two men x 10, for each of them the attire in the last digit), tblAnySlobberPos
(4 floats a room: one place and a yaw / 4096) and the men of the first best times. What is code there is code here: MakeAnySlobberChar
0x13e370 (the two men 9 to either side of the place, the VIP Room's one man 15 beside it, who comes there, the pair that comes instead) and
SetSlobberDefault 0x2ba490 (2:50 and 5 seconds more each time; AAA, BBB ...). SetAny 0x13f0b0 puts them there as they are: from the
room's zero point.

    py sym_slobber.py <unpacked disc parts> [world folder]        prints it, or writes it into the folder"""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
if __name__ == '__main__':
    sys.path[:0] = [HERE, TOOLS, os.path.join(TOOLS, 'hctp'), os.path.join(TOOLS, 'hctp', 'mot')]

COURSE = (126, 128, 120, 133, 132)
WAYS = ((128, 0), (139, 126), (138, 119), (133, 133), (0, 132))
VIP = (300, 210)                # (li 300, li 210 at 0x13e4bc and 0x13e4d8; the table's own two for this room are never used)
INSTEAD = 5                     # (the table's sixth line)
ASIDE, VIP_ASIDE = 9.0, 15.0
FIRST, STEP, BEST = 170, 5, 10  # (seconds)


def tables(e):
    """the program's bytes -> ([(stage, man 1, man 2)] x 6, [(x, y, z, yaw)] x 5), each found by what it holds, once or not at all"""
    def one(what, found):
        if len(found) != 1:
            raise SystemExit("slobber: the table of %s is in this disc's program %d times, not once" % (what, len(found)))
        return found[0]

    stages = [r - 100 for r in COURSE]
    at = [i for i in range(0, len(e) - 36, 2) if e[i] == stages[0] and e[i + 1] == 0
          and [struct.unpack_from('<h', e, i + 6 * k)[0] for k in range(5)] == stages]
    men = one('men', [v for i in at for v in [struct.unpack_from('<18h', e, i)] if all(0 < v[3 * k + j] < 1300 for k in range(6) for j in (1, 2) if k != 4)])
    here = one('places', [i for i in at if struct.unpack_from("<18h", e, i) == men])
    # (the places follow the men, on the next 16; looked for in a stretch behind it, not at an address)
    spots = []
    for i in range(here + 36 + (-(here + 36) % 4), min(here + 1024, len(e) - 80), 4):
        v = [struct.unpack_from('<4f', e, i + 16 * k) for k in range(5)]
        if all(p[3] in (1024.0, 2048.0, 3072.0) and all(abs(x) <= 400 and x == round(x) for x in p[:3]) and (p[0] or p[2]) for p in v):
            spots.append(v)
    return [men[3 * k:3 * k + 3] for k in range(6)], one('places', spots)


def best_men(E):
    """the ten men of the first best times: the third short table SetSlobberDefault reads (lui, addiu, then + 2 a place)"""
    if 'SetSlobberDefault__Fv' not in E.syms:
        return None
    a, n = E.syms['SetSlobberDefault__Fv']
    w = struct.unpack('<%dI' % (n // 4), E.at(a, n))
    high, found = {}, []
    for x in w:
        op, rs, rt, im = x >> 26, (x >> 21) & 31, (x >> 16) & 31, x & 0xFFFF
        if op == 15:
            high[rt] = im << 16
        elif op == 9 and rs == rt and rs in high:
            v = high.pop(rs) + (im - 0x10000 if im & 0x8000 else im)
            try:
                m = struct.unpack('<10h', E.at(v, 20))
            except ValueError:
                continue                            # (the game's own memory, not in the file)
            if v not in [f[0] for f in found]:
                found.append((v, m))
    if len(found) != 3 or not all(0 <= m < 130 for m in found[2][1]) or len(set(found[2][1])) != BEST:
        return None
    return found[2][1]


def text(unpacked):
    import build_room as B
    import sym_tables as T
    E = T.elf(unpacked)
    men, spots = tables(E.e)
    out = ['# Slobber Knocker ANYWHERE, from the player\'s own disc (sym_slobber.py)', 'course ' + ' '.join(map(str, COURSE))]
    out += ['way %d %d %d' % (r, *w) for r, w in zip(COURSE, WAYS)]
    for room, row in zip(COURSE, men):
        if room == 132:
            out += ['man 132 1 %d %d' % divmod(VIP[0], 10), 'or 132 1 %d %d' % divmod(VIP[1], 10)]
        else:
            out += ['man %d %d %d %d' % (room, k, *divmod(row[k], 10)) for k in (1, 2)]
    out += ['instead %d %d %d' % (k, *divmod(men[INSTEAD][k], 10)) for k in (1, 2)]
    for room, (x, y, z, a) in zip(COURSE, spots):
        dx, dz = T.offset(os.path.join(unpacked, 'bg', 'stg_%04d' % room))
        floor = B.floor_at(unpacked, room)
        for k, (mx, mz) in enumerate(((-VIP_ASIDE, 0),) if room == 132 else ((0, -ASIDE), (0, ASIDE)), 1):
            out.append('place %d %d %.1f %.1f %.1f %g' % (room, k, dx - x - mx, round(floor(x + mx, y, z + mz), 1) + 0.0, dz - z - mz, (a * 360 / 4096 + 180) % 360))
    dx, dz = T.offset(os.path.join(unpacked, 'bg', 'stg_%04d' % COURSE[0]))
    out.append('start %d %.1f %.1f %.1f 180' % (COURSE[0], dx, B.floor_at(unpacked, COURSE[0])(0.0, 0.0, 0.0), dz))     # (turned half round as everything)
    for i, m in enumerate(best_men(E) or ()):
        out.append('best %d %d %d %d %s' % (i + 1, m, *divmod(FIRST + STEP * i, 60), chr(65 + i) * 3))
    return '\n'.join(out) + '\n'


def write(unpacked, folder):
    lines = text(unpacked)      # (first: a disc without the tables leaves no empty file)
    with open(os.path.join(folder, 'slobber.txt'), 'w', newline='\n', encoding='utf-8') as f:
        f.write(lines)


if __name__ == '__main__':
    if len(sys.argv) > 2:
        write(*sys.argv[1:3])
    else:
        print(text(sys.argv[1]), end='')
