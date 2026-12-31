import sys, struct
sys.path[:0] = [sys.argv[1], sys.argv[1] + '/hctp']
import discfs, hctp_unpack as U
def show(img, stages):
    d = discfs.open(img)
    head = d.read('PAC/BG.PAC', 0, 0x4000)
    t = U.dpac(head)
    for (g, n), (o, s) in sorted(t.items()):
        if g != 'STG' or (stages and n not in stages): continue
        raw = d.read('PAC/BG.PAC', o, s)
        try:
            b = U.unbpe(raw)
        except Exception as e:
            print(n, 'unbpe fail', e, raw[:8]); continue
        if b[:4] != b'PAC ':
            print(n, 'magic', b[:8], len(b)); continue
        out = []
        for id_, x in U.pac(b):
            y = U.unbpe(x)
            m = y[:4]
            tag = m.decode('latin-1') if m in (b'YOBJ', b'HMD ', b'PAC ') else ''
            sub = ''
            if m == b'PAC ':
                sub = '[' + ','.join(str(i) for i, _ in U.pac(y)) + ']'
            out.append('%d%s%s:%x' % (id_, ('=' + tag.strip()) if tag else '', sub, len(y)))
        print(n, len(b), ' '.join(out)[:1400])
show(sys.argv[2], sys.argv[3:])
