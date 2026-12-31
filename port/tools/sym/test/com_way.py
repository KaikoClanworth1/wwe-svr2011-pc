"""com_way.py <update log> [from] [to] - how the computer man (fighter 1) walks: halts, stuck, circles. Reads only.

halt    on his feet (acts 20400-20599), the body within 1.0 for 60 updates or more, the other man more than 15 away
stuck   the body stays within 3.0 for 90 updates though he takes steps ('moving=1')
circle  in 240 updates he goes 60 or more, but ends within 12 of where he began
"""
import math
import re
import sys

P = re.compile(r'^u (\d+) i=([01]) room=(\S+) act=(\d+)\S* .*?body=([-\d.]+),[-\d.]+,([-\d.]+) .*? moving=(\d)')
lo, hi = (int(a) for a in (sys.argv[2:4] + [0, 10 ** 9][len(sys.argv[2:4]):]))
u = {0: {}, 1: {}}
for line in open(sys.argv[1], encoding='utf-8', errors='replace'):
    m = P.match(line)
    if m and lo <= int(m[1]) <= hi:
        u[int(m[2])][int(m[1])] = (float(m[5]), float(m[6]), int(m[4]), m[7] == '1', m[3])
c, me = u[1], u[0]
ks = sorted(c)
if not ks:
    sys.exit('no computer man in this log')
feet = lambda k: k in c and 20400 <= c[k][2] < 20600  # noqa: E731
gone = lambda a, b: math.hypot(c[a][0] - c[b][0], c[a][1] - c[b][1])  # noqa: E731
apart = lambda k: math.hypot(c[k][0] - me[k][0], c[k][1] - me[k][1]) if k in me else 0  # noqa: E731


def spans(size, test):
    out, i = [], 0
    while i < len(ks):
        k = ks[i]
        n = k + size
        if all(feet(j) for j in range(k, n + 1)) and test(k, n):
            while feet(n + 1) and test(n + 1 - size, n + 1):
                n += 1
            out.append((k, n))
            while i < len(ks) and ks[i] <= n:
                i += 1
        else:
            i += 1
    return out


still = lambda r: lambda a, b: all(gone(a, j) <= r for j in range(a, b + 1))  # noqa: E731
found = {
    'halt': spans(60, lambda a, b: still(1.0)(a, b) and min(apart(j) for j in range(a, b + 1)) > 15),
    'stuck': spans(90, lambda a, b: gone(a, b) <= 3 and still(3.0)(a, b) and sum(c[j][3] for j in range(a, b + 1)) > 0.7 * (b - a)),
    'circle': spans(240, lambda a, b: gone(a, b) < 12 and sum(gone(j, j + 1) for j in range(a, b)) >= 60),
}
way = sum(gone(a, b) for a, b in zip(ks, ks[1:]) if b == a + 1 and gone(a, b) < 5)
print(f'COM updates {ks[0]} to {ks[-1]}, on his feet {sum(map(feet, ks))}, went {way:.0f} in all; ' + ', '.join(f'{len(v)} {w}(s)' for w, v in found.items()))
for w, v in found.items():
    for a, b in v[:12]:
        print(f'  {w} updates {a} to {b} at ({c[a][0]:.0f} {c[a][1]:.0f}) room {c[a][4]}, the player {apart(a):.0f} away')
