"""List acts of SYM's motion banks: act.part(sub), data frames, root path, event keys.

    python acts.py list <bank.bin>
    python acts.py show <act>[-<act>] [bank.bin ...]     default banks: MOT TAG and MOT APP from the work folder
"""
import glob, os, struct, sys
H = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(H, '../../../hctp/mot'))
import hbank
W = os.environ.get('SYM_WORK', 'E:/SvR2011 Work/sym')


def load(p):
    return hbank.streams(open(p, 'rb').read())


def show(paths, lo, hi, step=0):
    """every part of the acts lo..hi: frames, keys by data frame, root path (man and object alike)"""
    sys.path.insert(0, os.path.join(H, '../../..'))
    import hctp_motion as M
    import sym_entrance as SE          # records_hw / strip_pad: SYM's half-word framing
    for p in paths:
        T, ents = M.read_bank(open(p, 'rb').read())
        for e in ents:
            if not lo <= e['id'] <= hi:
                continue
            part = e['y']
            print(f"{os.path.basename(p)} act {e['id']} part {part}.{e['x']} frames {e['frames']}")
            ks, path = [], []
            for f, r in SE.records_hw(e['data']):
                if f > e['frames']:
                    break
                try:
                    ev, pose = M.Y.split_record(r)
                    if ev:
                        ks += [f"f{f}:{op}[{b.hex()}]" for op, b in M.Y.parse_events(ev, T)[0]]
                    pose = SE.strip_pad('prop' if part else 'char', pose)
                    dd = (M.decode_obj if part else lambda q: M.decode_body(q, M.H_TYPES_WIDE))(pose) if len(pose) > 1 else None
                    for q in (dd or {}).get('subs', []):
                        t = q.get('root')
                        if t is not None:
                            path.append(f"{f}:" + ','.join(f'{v * 0.01:.1f}' for v in t) + f'/{q["count"]}')
                        if part and q.get('bones'):
                            path.append(f"{f}:bones " + ' '.join(f"{k}={[round(v * 360 / 65536) for v in b.values()]}"
                                                                 for k, b in q['bones'].items() if any(b.values())))
                        if q.get('trans'):
                            path.append(f"{f}:t{q['ref']}=" + ','.join(f'{v * 0.01:.1f}' for v in q['trans']))
                except Exception as x:
                    ks.append(f'f{f}:!{x!r}'[:60])
            print('   keys', ' '.join(ks))
            n = step or max(1, len(path) // 8)
            if path:
                print('   path', ' | '.join(path[::n] + path[-1:]))


if __name__ == '__main__':
    if sys.argv[1] == 'list':
        T, es, data = load(sys.argv[2])
        by = {}
        for e in es:
            by.setdefault(e['id'], []).append(f"{e['y']}.{e['x']}:{e['a']}")
        for k in sorted(by):
            print(k, ' '.join(by[k]))
    elif sys.argv[1] == 'show':
        a = sys.argv[2].split('-')
        ps = sys.argv[3:] or [W + '/rules/data/m/MOT_TAG.bin', W + '/rules/data/m/MOT_APP.bin']
        show(ps, int(a[0]), int(a[-1]))
