"""com_halts.py <update log> [fighter, 1] [least updates, 120] - every halt of the computer man over 2 s, with what stood round him. Reads only. (Main, 29 Dec: point 15)

A halt: his body within 1.0 for that many updates, whatever his act, the player at any distance (com_way.py's halts want him on his feet and the player over 15 away).
Each: updates, room, acts, run/moving, weapon in his hand, the player's distance (first, least, last) and acts, the nearest loose weapon, the steer lines within.
Last: per room, the updates he was seen, stood on his feet in such halts, and the share."""
import collections
import math
import re
import sys

ME = int(sys.argv[2]) if len(sys.argv) > 2 else 1
LEAST = int(sys.argv[3]) if len(sys.argv) > 3 else 120
P = re.compile(r'^u (\d+) i=([01]) room=(\S+) act=(\d+)\S* .*?prev=(\d+) .*?body=([-\d.]+),[-\d.]+,([-\d.]+) .*? weapon=(-?\d+) .*? moving=(\d)')
W = re.compile(r'^w (\d+) slot=(\d+) model=(\d+) .*? holder=(-?\d+) body=([-\d.]+),[-\d.]+,([-\d.]+)')
u, w, steer = {0: {}, 1: {}}, collections.defaultdict(dict), collections.defaultdict(list)
for line in open(sys.argv[1], encoding='utf-8', errors='replace'):
    if m := P.match(line):
        u[int(m[2])][int(m[1])] = (float(m[6]), float(m[7]), int(m[4]), m[3], int(m[8]), int(m[9]))
    elif m := W.match(line):
        w[int(m[1])][int(m[2])] = (float(m[5]), float(m[6]), int(m[3]), int(m[4]))
    elif 'steer: fighter' in line and (m := re.match(r'note (\d+) ', line)):
        steer[int(m[1])].append(line.split('steer:', 1)[1].strip())
c, p = u[ME], u[1 - ME]
ks = sorted(c)
seen, stood, n_ = collections.Counter(c[k][3] for k in ks), collections.Counter(), collections.Counter()


def acts(who, a, b):
    n = collections.Counter(who[k][2] for k in range(a, b + 1) if k in who)
    return ' '.join(f'{x}x{y}' for x, y in n.most_common(4))


i = 0
while i < len(ks):
    a = b = ks[i]
    while b + 1 in c and c[b + 1][3] == c[a][3] and math.dist(c[b + 1][:2], c[a][:2]) <= 1.0:
        b += 1
    if b - a >= LEAST:
        room = c[a][3]
        feet = sum(20400 <= c[k][2] < 20600 for k in range(a, b + 1))
        far = [math.dist(c[k][:2], p[k][:2]) for k in range(a, b + 1) if k in p]
        loose = sorted((math.dist(c[a][:2], v[:2]), v[2], s) for s, v in w[a].items() if v[3] < 0)
        walked = sum(math.dist(p[k][:2], p[k + 1][:2]) for k in range(a, b) if k in p and k + 1 in p)
        print(f'halt {a} to {b} ({(b - a) / 60:.1f} s) room {room} at ({c[a][0]:.0f} {c[a][1]:.0f}) | his acts {acts(c, a, b)} | moving {sum(c[k][5] for k in range(a, b + 1))} | '
              f'weapon {c[a][4]} | player {far[0]:.0f}/{min(far):.0f}/{far[-1]:.0f} away, went {walked:.0f}, acts {acts(p, a, b)} | nearest loose ' +
              (f'{loose[0][0]:.0f} (model {loose[0][1]}, slot {loose[0][2]})' if loose else 'none'))
        s = [x for k in range(a, b + 1) for x in steer.get(k, [])]
        for x in s[:2] + s[-1:] if len(s) > 2 else s:
            print('     steer:', x[:300])
        if feet > 0.8 * (b - a):
            stood[room] += b - a
            n_[room] += 1
    i += max(1, b - a)
for r, n in seen.items():
    print(f'room {r}: seen {n / 60:.0f} s, stood on his feet {n_[r]} times over {LEAST / 60:.0f} s, {stood[r] / 60:.0f} s together = {100 * stood[r] / n:.0f} %')
