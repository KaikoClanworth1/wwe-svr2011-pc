import sys, struct, os
sys.stdout.reconfigure(encoding='utf-8', errors='replace')
sys.path[:0] = [sys.argv[1], sys.argv[1] + '/hctp']
import discfs, hctp_unpack as U
d = discfs.open(sys.argv[2]); out = sys.argv[3]
head = d.read('PAC/BG.PAC', 0, 0x4000)
t = U.dpac(head)
for (g, n), (o, s) in sorted(t.items()):
    if g != 'STG' or int(n) < 19: continue
    b = U.unbpe(d.read('PAC/BG.PAC', o, s))
    print('=====', n)
    for id_, x in U.pac(b):
        if id_ >= 50000 and id_ < 50100 or id_ in (301, 60100):
            y = U.unbpe(x)
            print('--- %d (%d bytes)' % (id_, len(y)))
            print(y.decode('shift_jis', 'replace').replace('\r', ''))
