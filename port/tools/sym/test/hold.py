"""hold.py <run> [<step>]: every hold of a run (acts 100, 103) from both men's body= in hctp_updates.log: where the hold began, and each step over <step> (3) in one update in its first 90 updates.
NB30 on exe_m16 (5e2b4c28): from the second update on nobody steps over about 3 to 4 and nobody crosses the car; on foot no man does (m15f_gates9). On exe_m15 the grappler steps 14 to 28 at update 23."""
import math, re, sys
run, least = sys.argv[1], float(sys.argv[2]) if len(sys.argv) > 2 else 3.0
last, act, holds = {}, {}, []
for ln in open(f'E:/SvR2011 Work/hctp/runs/{run}/hctp_updates.log', encoding='latin1'):
    m = re.match(r'u (\d+) i=([01]) room=\d+ act=(\d+).*? body=(\S+)', ln)
    if not m:
        continue
    u, i, a, b = int(m[1]), m[2], int(m[3]), [float(v) for v in m[4].split(',')]
    if a in (100, 103) and act.get(i) not in (None, a):
        holds.append(dict(u=u, i=i, a=a, was=act[i], at=b, end=b, steps=[]))
    for h in holds[-4:]:
        if h['i'] == i and u - h['u'] <= 90:
            d = math.hypot(b[0] - last[i][0], b[2] - last[i][2])
            if d > least:
                h['steps'].append(f"+{u - h['u']}: {d:.1f} (act {a}) to {b[0]:.0f},{b[2]:.0f}")
            h['end'] = b
    last[i], act[i] = b, a
for h in holds:
    print(f"{h['u']} man {h['i']} act {h['was']} -> {h['a']}, from ({h['at'][0]:.0f}, {h['at'][2]:.0f}) to ({h['end'][0]:.0f}, {h['end'][2]:.0f}):", '; '.join(h['steps']) or 'no step over it')
