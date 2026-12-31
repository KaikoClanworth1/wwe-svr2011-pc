"""armed_feet.py <update log> [..] - do the legs of a man who walks or runs with a weapon stand still or jump? (NB63). Reads only.

Both feet about the body's middle, turned by his yaw, from update to update, while he has a weapon and his body goes on (0.12 or more an update).
still: spans of 4 updates or more in which neither foot moves 0.12 (that limit tells old from new: b54's old walks, tm29b54_aw200, 9 spans up to 11 updates and 23 steps above 2.5; the new ones, tm29_aw200, 0 and 4); jump: the biggest step of a foot, and how many above 2.5"""
import math
import re
import sys

P = re.compile(r'^u (\d+) i=(\d) .*? act=(\d+)\S* .*?body=(\S+?),(\S+?),(\S+) yaw=(\S+) .*? weapon=(-?\d+) .*? lfoot=(\S+?),(\S+?),(\S+) rfoot=(\S+?),(\S+?),(\S+)')
for path in sys.argv[1:]:
    last, spans, cur = {}, {}, {}
    for line in open(path, encoding='utf-8', errors='replace'):
        m = P.match(line)
        if not m:
            continue
        n, i, act, w = int(m[1]), int(m[2]), int(m[3]), int(m[8])
        bx, by, bz, yaw = (float(m[k]) for k in (4, 5, 6, 7))
        c, s = math.cos(yaw), math.sin(yaw)
        feet = []
        for k in (9, 12):
            x, y, z = float(m[k]) - bx, float(m[k + 1]) - by, float(m[k + 2]) - bz
            feet += [c * x - s * z, y, s * x + c * z]
        was = last.get(i)
        last[i] = (n, act, w, bx, bz, feet)
        ok = was and was[0] == n - 1 and w >= 0 and was[2] == w and act == was[1] and 20400 <= act < 20600 and math.hypot(bx - was[3], bz - was[4]) >= 0.12
        if ok:
            cur.setdefault(i, []).append((n, math.dist(feet[:3], was[5][:3]), math.dist(feet[3:], was[5][3:]), math.hypot(bx - was[3], bz - was[4])))
        elif i in cur:
            spans.setdefault(i, []).append(cur.pop(i))
    for i, c in cur.items():
        spans.setdefault(i, []).append(c)
    print(path.replace('\\', '/').split('/')[-1])
    for i, all_ in sorted(spans.items()):
        good = [s for s in all_ if len(s) >= 20]
        ups, stills, jumps, top, at = sum(map(len, good)), [], 0, 0.0, 0
        for s in good:
            k = 0
            while k < len(s):
                j = k
                while j < len(s) and max(s[j][1], s[j][2]) < 0.12:
                    j += 1
                if j - k >= 4:
                    stills.append((s[k][0], j - k))
                k = max(j, k + 1)
            for q in s:
                d = max(q[1], q[2])
                jumps += d > 2.5
                if d > top:
                    top, at = d, q[0]
        print(f'  fighter {i}: {ups} updates on the way with a weapon in {len(good)} spans, body {sum(q[3] for s in good for q in s) / max(1, ups):.2f} an update; '
              f'legs still {len(stills)} times {stills[:8]}; biggest step of a foot {top:.2f} at {at}, above 2.5: {jumps}')
