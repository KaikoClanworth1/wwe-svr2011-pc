"""Read from SYM's disc image, once, what the rules work needs (bulk output, never in git):

    python getdata.py <image> <out folder>

out/gm/<group>_<name>/...  GM.PAC GMMC STG0, ST00 and every GMEV entry
out/m/MOT_<name>/...       M.PAC MOT entries
out/arena50000.txt         the 50000 texts of the arenas (stages 0-19)
"""
import os, sys
H = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(H, '../../../hctp'), os.path.join(H, '../../..')]
import discfs, hctp_unpack as U

img, out = sys.argv[1:3]
os.makedirs(out, exist_ok=True)
with discfs.open(img) as d:
    for path, groups in (('PAC/GM.PAC', ('GMMC', 'GMEV')), ('PAC/M.PAC', ('MOT',))):
        for (g, n), (o, s) in sorted(U.dpac(d.read(path, 0, 0x4000)).items()):
            if g not in groups:
                continue
            b = U.unbpe(d.read(path, o, s))
            f = os.path.join(out, path[4].lower() + ('m' if 'GM' in path else ''), f'{g}_{n.strip()}')
            if b[:4] == b'PAC ':
                U.write_pac(b, f)
            else:
                os.makedirs(os.path.dirname(f), exist_ok=True)
                open(f + '.bin', 'wb').write(b)
            print(g, n, len(b), b[:4])
    t = U.dpac(d.read('PAC/BG.PAC', 0, 0x4000))
    with open(os.path.join(out, 'arena50000.txt'), 'w', encoding='utf-8') as f:
        for s in range(20):
            if ('STG', '%04d' % s) in t:
                p = dict(U.pac(U.unbpe(d.read('PAC/BG.PAC', *t[('STG', '%04d' % s)]))))
                f.write(f'===== {s}\n')
                if 50000 in p:
                    f.write(U.unbpe(p[50000]).decode('shift_jis', 'replace').replace('\r', ''))
