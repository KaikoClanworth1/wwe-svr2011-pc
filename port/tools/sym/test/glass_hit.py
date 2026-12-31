"""glass_hit.py <update log> [model, 5] - the user's point 10: does the weapon leave his hands before the glass's act starts, and what do both do then? Reads only.

For every start of act 12516 (or 13916): what he held 1 to 3 updates before and at the start, the weapon's act, the biggest step of the man and of the weapon in an update
over 240 updates, how far each went in all, how near the loose weapon's middle came to his, and whether he stands again.
The man is measured along the floor: at an act's first update the log has his middle on the floor, in every such act (m32_glasstable, 8.9 to 9.8 'up', also without a weapon).
'pushed': how far the spot he stands on (pos=) went while the act played; the act itself leaves it where it is and carries the body 12.0.
FAULT: still held at the start or later in the act; a step over 6 of the weapon or 4 of the man; the weapon over 40 from where it left him"""
import math
import re
import sys

P = re.compile(r'^u (\d+) i=(\d) room=(\S+) act=(\d+)\S* .*?pos=([-\d.]+),[-\d.]+,([-\d.]+) body=([-\d.]+),([-\d.]+),([-\d.]+) .*? weapon=(-?\d+) ')
W = re.compile(r'^w (\d+) slot=(\d+) model=(\d+) .*? act=(\d+)\S* .*? holder=(-?\d+) body=([-\d.]+),([-\d.]+),([-\d.]+)')
model = int(sys.argv[2]) if len(sys.argv) > 2 else 5
men, wep, notes = {}, {}, []
touch = {}
for line in open(sys.argv[1], encoding='utf-8', errors='replace'):
    if line.startswith('u ') and ' att=FD ' in line:        # (2011's mark of a table's surface)
        q = line.split()
        touch.setdefault(int(q[2][2:]), set()).add(int(q[1]))
    if m := P.match(line):
        men.setdefault(int(m[2]), {})[int(m[1])] = (int(m[4]), (float(m[7]), float(m[8]), float(m[9])), int(m[10]), (float(m[7]), float(m[9])), (float(m[5]), float(m[6])))
    elif (m := W.match(line)) and int(m[3]) == model:
        wep.setdefault(int(m[2]), {})[int(m[1])] = (int(m[4]), int(m[5]), (float(m[6]), float(m[7]), float(m[8])))
    elif line.startswith('note ') and re.search(r'drops |hits g\d+_', line):
        notes.append(line.strip()[:200])
print('\n'.join(notes))


def step(d, a, b, k):
    """the biggest step from update to update, and where"""
    return max(((math.dist(d[n][k], d[n + 1][k]), n + 1) for n in range(a, b) if n in d and n + 1 in d), default=(0, 0))


for i, u in sorted(men.items()):
    for n in sorted(u):
        if u[n][0] not in (12516, 13916) or n - 1 not in u or u[n - 1][0] == u[n][0]:
            continue
        slots = [u[k][2] for k in range(n - 3, n + 1) if k in u]
        during = [k for k in range(n, n + 240) if k in u and u[k][0] == u[n][0] and u[k][2] >= 0]
        up = next((k for k in range(n + 1, n + 900) if k in u and 20400 <= u[k][0] < 20600), None)
        big = step(u, n, n + 240, 3)
        end = next((k - 1 for k in range(n, n + 400) if k in u and u[k][0] != u[n][0]), n)
        push = sum(math.dist(u[k][4], u[k + 1][4]) for k in range(n, end) if k in u and k + 1 in u)
        say, bad = '', []
        if during:
            bad.append(f'HELD in {len(during)} updates of the act')
        if big[0] > 4:
            bad.append('the man JUMPS')
        slot = next((q for q in slots if q in wep), None)
        if slot is not None:
            w = wep[slot]
            ws = step(w, n - 1, n + 240, 2)
            loose = [k for k in range(n, n + 240) if k in w and k in u and w[k][1] < 0]
            far = max((math.dist(w[k][2], w[loose[0]][2]) for k in loose), default=0)
            near = min((math.dist(w[k][2], u[k][1]) for k in loose), default=0)
            say = (f' | weapon slot {slot}: acts {[w[k][0] for k in (n - 1, n, n + 1) if k in w]}, first loose {loose[0] - n if loose else "NEVER"} updates after the start, '
                   f'biggest step {ws[0]:.1f} at +{ws[1] - n}, {far:.0f} away at most, {near:.1f} from his middle at the nearest')
            if ws[0] > 6 or far > 40:
                bad.append('the weapon FLIES')
            if not loose:
                bad.append('it NEVER leaves him')
        if slot is not None:
            for j, v in men.items():
                on = [k for k in range(n, n + 120) if j != i and k in touch.get(j, ()) and k in v and k - 1 in v and k in wep[slot] and wep[slot][k][1] < 0]
                if j != i:
                    say += (f' | the other man {j}: touched by it in {len(on)} updates, moved {sum(math.dist(v[k - 1][4], v[k][4]) for k in on):.1f} in them, '
                            f'acts {sorted({v[k][0] for k in on})}' if on else f' | the other man {j}: never touched by it')
        print(f'fighter {i}, update {n}, act {u[n][0]}: held before and at the start {slots}; the man\'s biggest step {big[0]:.1f} at +{big[1] - n}, pushed {push:.1f}, '
              f'on his feet again {f"after {up - n} updates" if up else "NOT within 900"}{say} -> {"FAULT: " + ", ".join(bad) if bad else "no fault" if slot is not None else "no weapon, no fault"}')
