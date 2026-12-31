"""py steer_halts.py <run> [--lines]   NB58, NB65: where does a computer man halt near a lying weapon, and what steered him then?
Reads the "steer:" lines (SVR2011_TEST_COM_STEER=<distance>) of the run's hctp_updates.log(.gz). A halt: speed under 0.05 for 20 updates or more in a row in a
stand or walk (sym-code's guide, 29 Dec 2026). For each: from which update, how long, where, how far from the weapon and from his goal, how often each by / plan
stood there, in how many updates a stick was pushed in word / got / his AI's, and which case of the guide most of it is. --lines: all its steer lines too.
"word" and "got" can be one update apart, so only the majority of a run counts. A line has no number of its own: it gets the last "u" line's."""
import collections
import math
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from stands import R, text  # noqa: E402

LINE = re.compile(r'steer: fighter (\d) at \((\S+) (\S+)\) yaw \S+ speed (\S+) act (\d+) \| goal \((\S+) (\S+)\) plan "(.*?)" \| by (.*?) \| '
                  r"word (\w+) got (\w+) his AI's (\w+) \| (.*)")
PUSHED = 0x00800000


def walks(act):
    return act in (65, 66, 1700) or 20400 <= act < 20600


def case(h):
    """the guide's case for most of a halt's updates, and whose it is"""
    n = len(h)
    by, plan = (collections.Counter(q[k] for q in h).most_common(1)[0][0] for k in ('by', 'plan'))
    own_way = "the room's own way" in plan
    if by in ('waits', 'ride', 'door scene'):
        return '6: meant, probably (core)'
    if by.startswith('rest'):
        return '5: the core gave him back: judge the stretch BEFORE it'
    if 2 * sum(q['got'] & PUSHED > 0 for q in h) > n:
        return '1: he WANTS to walk, something holds him: the pushes, the place'
    if by == 'chosen':
        return "3: the computer's choice, comchoice.cpp (core)"
    if by == 'his AI':
        return "4: 2011's own AI stands still" if "his AI's own" in plan else '4: following is on but gives no word: ' + ("sym-code, the room's own way" if own_way else 'core')
    return '2: we steer: ' + ("sym-code, ways.cpp" if own_way else 'core, follow.cpp')


def halts(lines, need=20):
    """-> (halts [[line, ..]], steer lines in all)"""
    run, out, u, seen = {}, [], -1, 0

    def close(i):
        h = run.pop(i, [])
        if len(h) >= need:
            out.append(h)

    for l in lines:
        m = re.match(r'u (\d+) ', l)
        if m:
            u = int(m[1])
            continue
        m = LINE.search(l)
        if not m:
            continue
        seen += 1
        i, x, z, v, act, gx, gz = int(m[1]), *map(float, m.group(2, 3, 4)), int(m[5]), *map(float, m.group(6, 7))
        w = re.search(r'model (\d+).*?, (\S+) from him, (\S+) off his way', m[13])
        q = dict(u=u, i=i, x=x, z=z, act=act, goal=math.hypot(gx - x, gz - z), plan=m[8], by=m[9], word=int(m[10], 16), got=int(m[11], 16), ai=int(m[12], 16),
                 model=w and w[1], off=float(w[2]) if w else 999.0, text=l.strip())
        h = run.get(i)
        if h and u - h[-1]['u'] > 2:      # (the log paused: another halt)
            close(i)
        if v < 0.05 and walks(act):
            run.setdefault(i, []).append(q)
        else:
            close(i)
    for i in list(run):
        close(i)
    return out, seen


def main(run, show):
    hs, seen = halts(text(f'{R}/{run}/hctp_updates.log*'))
    if not seen:
        print('STEER: no "steer:" line in the log: NOT VALID (the switch, or no weapon near his way)')
        return
    for h in hs:
        a, n = h[0], len(h)
        print(f'HALT fighter {a["i"]}: updates {a["u"]} to {h[-1]["u"]} ({n / 60:.1f} s) at ({a["x"]:.1f} {a["z"]:.1f}), {a["off"]:.1f} from weapon model {a["model"]}, '
              f'{a["goal"]:.1f} from his goal, act {collections.Counter(q["act"] for q in h).most_common(1)[0][0]}')
        print('     by ' + ', '.join(f'{k} {c}' for k, c in collections.Counter(q['by'] for q in h).most_common())
              + ' | plan ' + ', '.join(f'"{k}" {c}' for k, c in collections.Counter(q['plan'] for q in h).most_common(4)))
        print(f'     stick pushed: word {sum(q["word"] & PUSHED > 0 for q in h)}, got {sum(q["got"] & PUSHED > 0 for q in h)}, his AI\'s {sum(q["ai"] & PUSHED > 0 for q in h)} of {n}'
              f' | CASE {case(h)}')
        if show:
            print('\n'.join('       %d %s' % (q['u'], q['text']) for q in h))
    print(f'STEER: {seen} lines, {len(hs)} halts, {sum(map(len, hs)) / 60:.1f} s in all; the longest {max(map(len, hs), default=0) / 60:.1f} s')


if __name__ == '__main__':
    main(sys.argv[1], '--lines' in sys.argv)
