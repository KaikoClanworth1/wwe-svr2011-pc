import sys, struct
sys.path[:0] = [sys.argv[1], sys.argv[1] + '/hctp']
import discfs, hctp_unpack
d = discfs.open(sys.argv[2])
print(d.info())
for p, sz in sorted(d.walk('')):
    print('%12d %s' % (sz, p))
for p in ('PAC/BG.PAC', 'PAC/GM.PAC', 'PAC/M.PAC', 'BG.PAC', 'GM.PAC', 'M.PAC'):
    if not d.exists(p): continue
    head = d.read(p, 0, 0x4000)
    print(p, head[:4])
    t = hctp_unpack.dpac(head)
    groups = {}
    for (g, n), (o, s) in t.items():
        groups.setdefault(g, []).append((n, s))
    for g, l in groups.items():
        print('  ', g, len(l), ' '.join('%s:%x' % x for x in l[:80]))
