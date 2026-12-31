"""Which HCTP act is the same motion as a SYM act?  Compares body poses, not numbers.

    python matchacts.py <folder with HCTP's MOT_GAME 0000N.bin> <act>[-<act>] ...

For each SYM act: the HCTP act of the same number (if any) and the nearest one of all, with the mean difference of
the joint angles in degrees at 9 even points of the motion, the frames of both and the way the root goes.
Needs the banks of getdata.py in <work>/rules/data/m.  The HCTP side is cached in <work>/rules/hctp_poses.pkl.
"""
import glob, os, pickle, sys
from concurrent.futures import ProcessPoolExecutor
import numpy as np
H = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(H, '../../..')]
import hctp_motion as M
import sym_entrance as SE
W = os.environ.get('SYM_WORK', 'E:/SvR2011 Work/sym') + '/rules'
hctp_records = M.records


def sym_records(d):
    return [(f, SE.strip_pad('char', r)) for f, r in SE.records_hw(d)]


def bank(a):
    path, sym, lo, hi = a
    out = []
    for e in M.read_bank(open(path, 'rb').read())[1]:
        n = e['frames']
        if not lo <= e['id'] <= hi or not 1 < n < 500 or not e['data']:
            continue
        for wide in ((True,) if sym else (False, True)):
            try:
                M.records = sym_records if sym else hctp_records
                fr = M.sample(e['data'], n, wide)
                at = [min(len(fr) - 1, round(i * (n - 1) / 8)) for i in range(9)]
                ang = np.array([fr[i][1] for i in at], np.float32)
                r = np.array([fr[i][0] for i in (0, -1)], np.float32) / 100
                if not np.abs(ang).any():
                    break
                out.append((e['id'], e['x'], e['y'], n, ang, r[1] - r[0], os.path.basename(path)))
                break
            except Exception:
                pass
    return out


def run(jobs):
    with ProcessPoolExecutor(4) as p:
        return [x for r in p.map(bank, jobs) for x in r]


def main():
    want = [tuple(map(int, (a.split('-') * 2)[:2])) for a in sys.argv[2:]]
    c = W + '/hctp_poses.pkl'
    if os.path.exists(c):
        h = pickle.load(open(c, 'rb'))
    else:
        h = run([(p, False, 0, 65535) for p in sorted(glob.glob(sys.argv[1] + '/0000[0-4].bin'))])
        pickle.dump(h, open(c, 'wb'))
    A = np.stack([x[4] for x in h])
    s = run([(p, True, lo, hi) for lo, hi in want for p in (W + '/data/m/MOT_TAG.bin', W + '/data/m/MOT_APP.bin')])
    print(len(h), 'HCTP tracks,', len(s), 'SYM tracks')
    for i, x, y, n, ang, r, b in sorted(s, key=lambda t: t[:3]):
        d = np.abs(((A - ang + 32768) % 65536 - 32768).reshape(len(A), -1)).mean(1) * 360 / 65536
        o = np.argsort(d)
        same = [k for k in range(len(h)) if h[k][:3] == (i, x, y)]
        t = lambda k: f'{h[k][0]}.{h[k][1]}.{h[k][2]} {d[k]:.1f}deg {h[k][3]}fr go {h[k][5].round(1).tolist()}'
        print(f'{i}.{x}.{y} {n}fr go {r.round(1).tolist()} | same no: {t(same[0]) if same else "-"} | nearest: ' +
              '; '.join(t(k) for k in o[:2]))


if __name__ == '__main__':
    main()
