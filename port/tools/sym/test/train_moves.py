"""py train_moves.py <run>   NB57: what becomes of two men in a move begun inside the Station's train (rooms 123)?
Reads the run's hctp_updates.log(.gz). FAULT: a man whose move began inside and who is past the train's side (x over 98) without having gone through a doorway
(7 to each side of z -458.7, -403.2, -347.6), or a man's hips more than 5 from one update to the next. Also says who changed sides about the other at a move's end."""
import glob
import gzip
import math
import re
import sys

R = 'E:/SvR2011 Work/hctp/runs'
N = r'(-?[\d.]+)'
LINE = re.compile(rf'^u (\d+) i=(\d) room=123 act=(\d+)\S* .*?pos={N},{N},{N} body={N},{N},{N} .*?partner=(-?\d+)')
DOORS, HALF, SIDE = (-458.7, -403.2, -347.6), 7.0, 98.0


def inside(p):
    return 62 < p[0] < 95 and -468 < p[2] < -339 and -30 < p[1] < -7


def read(run):
    now = {}
    for f in sorted(glob.glob(f'{R}/{run}/hctp_updates.log*'))[:1] or sorted(glob.glob(f'{R}/{run}.hctp_updates.log*'))[:1]:
        with (gzip.open if f.endswith('.gz') else open)(f, 'rt', encoding='utf-8', errors='replace') as h:
            for m in map(LINE.match, h):
                if m:
                    g = m.groups()
                    yield int(g[0]), int(g[1]), int(g[2]), tuple(map(float, g[3:6])), tuple(map(float, g[6:9])), int(g[9])


def main(run):
    last, pair, faults, moves, turned, notes = {}, {}, [], 0, 0, set()
    for u, i, act, pos, body, partner in read(run):
        was = last.get(i)
        last[i] = (u, pos, body, act)
        if partner >= 0 and i not in pair:
            if inside(pos):
                o = last.get(partner)
                pair[i] = (u, act, partner, math.atan2(o[2][0] - body[0], o[2][2] - body[2]) if o else None)
                moves += 1
        if i in pair and was and u - was[0] == 1:
            step = math.dist(body, was[2])
            if step > 5:
                faults.append(f'{u} fighter {i} act {act}: hips {step:.1f} in one update, {was[2]} -> {body}')
            if body[0] > SIDE >= was[2][0] and min(abs(body[2] - z) for z in DOORS) > HALF:
                faults.append(f'{u} fighter {i} act {act}: out THROUGH THE SIDE at {body}, the move began at {pair[i][0]} in act {pair[i][1]}')
        if i in pair and partner < 0:
            u0, a0, o, way = pair.pop(i)
            q = last.get(o)
            if way is not None and q:
                d = math.atan2(q[2][0] - body[0], q[2][2] - body[2]) - way
                d = abs(math.degrees(math.atan2(math.sin(d), math.cos(d))))
                turned += d > 120
            if pos[0] > SIDE:
                notes.add(f'{u0} to {u} fighter {i} act {a0}: began inside, ends OUTSIDE at ({pos[0]:.1f}, {pos[2]:.1f})')
    print(f'TRAIN MOVES {run}: {moves} times a man in a move inside, {len(faults)} faults, {len(notes)} ended outside, {turned} ended on the other side of the other')
    for t in faults[:25] + sorted(notes, key=lambda t: int(t.split()[0]))[:15]:
        print('  ' + t)
    print('==== ' + ('NOT VALID, no move inside' if not moves else 'FAULT' if faults else 'nobody through the side'))


if __name__ == '__main__':
    main(sys.argv[1])
