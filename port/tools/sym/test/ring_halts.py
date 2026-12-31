"""ring_halts.py <game.log> [least s, 2] - the computer man's halts from the game log's place lines (SVR2011_TEST_POS_LOG=1000000), so in the ring as well,
where hctp_updates.log says nothing. The same measure as com_halts.py: his body within 1.0. One line per halt, then per stretch (ring, room) the share. Reads only."""
import bisect
import collections
import math
import re
import sys

LEAST = float(sys.argv[2]) if len(sys.argv) > 2 else 2.0
P = re.compile(r'(\d\d):(\d\d):([\d.]+)\].*pos: person ([01]) motion (\d+) .*body \(([-\d.]+), [-\d.]+, ([-\d.]+)\)')
parts, where = [('ring', {0: [], 1: []})], 'ring'
for line in open(sys.argv[1], encoding='utf-8', errors='replace'):
    if 'pos: person' in line and (m := P.search(line)):
        t = int(m[1]) * 3600 + int(m[2]) * 60 + float(m[3])
        parts[-1][1][int(m[4])].append((t, float(m[6]), float(m[7]), int(m[5])))
    elif m := re.search(r'men (to room \d+|back on the stage)', line):
        parts.append((m[1], {0: [], 1: []}))
for name, who in parts:
    c, p = who[1], who[0]
    for k in range(len(c) - 1, 0, -1):                     # (before the last gap over 5 s: the menus' and the entrance's places, not the match)
        if c[k][0] - c[k - 1][0] > 5:
            c = c[k:]
            break
    if len(c) < 30 or not p:
        continue
    pt = [q[0] for q in p]
    sums, share, i, n = collections.Counter(), collections.Counter(), 0, 0
    for a, b in zip(c, c[1:]):
        if b[0] - a[0] < 1:                                # (a load or the menu between: not counted)
            share['armed' if 20400 <= a[3] < 20500 else 'other'] += b[0] - a[0]
    while i < len(c):
        j = i
        while j + 1 < len(c) and c[j + 1][0] - c[j][0] < 1 and math.dist(c[j + 1][1:3], c[i][1:3]) <= 1.0:
            j += 1
        sec = c[j][0] - c[i][0]
        feet = sum(20400 <= q[3] < 20600 for q in c[i:j + 1]) > 0.8 * (j + 1 - i)
        if sec >= LEAST:
            near = [math.dist(q[1:3], p[max(0, bisect.bisect_right(pt, q[0]) - 1)][1:3]) for q in c[i:j + 1]]
            acts = collections.Counter(q[3] for q in c[i:j + 1]).most_common(3)
            print(f'  {name}: {sec:.1f} s at ({c[i][1]:.0f} {c[i][2]:.0f}), acts {" ".join(f"{a}x{k}" for a, k in acts)}, player {near[0]:.0f}/{min(near):.0f}/{near[-1]:.0f} away{"" if feet else "  (not on his feet)"}')
            if feet:
                n += 1
                sums['armed' if 20400 <= acts[0][0] < 20500 else 'bare'] += sec
        i = max(j, i + 1)
    all_ = sum(share.values())
    print(f'{name}: {all_:.0f} s seen ({share["armed"]:.0f} s in armed acts 204xx), stood on his feet {n} times over {LEAST:.0f} s, {sum(sums.values()):.0f} s = '
          f'{100 * sum(sums.values()) / max(1, all_):.0f} % (armed {sums["armed"]:.0f} s, bare {sums["bare"]:.0f} s)')
