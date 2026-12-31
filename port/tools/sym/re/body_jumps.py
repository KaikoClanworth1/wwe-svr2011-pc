"""NB26: how often a man's physics body jumps onto his place in the middle of an act, from 5 or more beside it, while neither his place nor his head jumps.
    python body_jumps.py <hctp_updates.log> ...
exe_m10: 57 in m10_gaterows, 7 in m9_slidewin2 (exe_m9). Cured: 0."""
import collections
import re
import sys

LINE = re.compile(r'u (\d+) i=(\d+) .*?act=(\d+)\S* .*?pos=(\S+) body=(\S+) .*? head=(\S+)')


def far(a, b):
    return ((a[0] - b[0]) ** 2 + (a[2] - b[2]) ** 2) ** .5


for path in sys.argv[1:]:
    last, acts, where = {}, collections.Counter(), []
    with open(path, errors='replace') as log:
        for line in log:
            m = LINE.match(line) if line.startswith('u ') else None
            if not m:
                continue
            n, i, act = map(int, m.groups()[:3])
            pos, body, head = (tuple(map(float, t.split(','))) for t in m.groups()[3:])
            was, last[i] = last.get(i), (n, act, pos, body, head)
            if was and was[:2] == (n - 1, act) and far(body, pos) < .03 and far(was[2], was[3]) >= 5 and far(pos, was[2]) < 3 and far(head, was[4]) < 3:
                acts[act] += 1
                where.append('%d (man %d, act %d)' % (n, i, act))
    print(path, sum(acts.values()), dict(acts))
    print('   ', ', '.join(where[:20]))
