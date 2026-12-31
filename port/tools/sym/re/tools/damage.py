"""Damage of an act in SYM and in HCTP, side by side.

    python damage.py <folder with HCTP's MOT_GAME 0000N.bin> <act>[-<act>][:<HCTP act>] ...

Record = the act's row in tblDefAtk (12 bytes, u16 act first; SYM 0x388d70, HCTP 0x413450) as head / body / arms / legs.
Keys = when it is dealt, in data frames (tick = 2 x): 86 to the partner, or to himself without one; 32 to himself;
95 stun time.  An act with a record and no key deals it only by touching (hit frames, key 87 on).
HCTP_PROGRAM names HCTP's program file.
"""
import glob, os, struct, sys
H = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(H, '../../..'), H]
import hctp_motion as M
import sym_entrance as SE
import symdis
E = symdis.E
W = os.environ.get('SYM_WORK', 'E:/SvR2011 Work/sym')
HELF = os.environ.get('HCTP_PROGRAM', 'D:/Xbox Games Ports/HCTP Extract/SLES_520.36')


def hctp_bytes(addr, n):
    d = open(HELF, 'rb').read()
    off, num = struct.unpack_from('<I', d, 28)[0], struct.unpack_from('<H', d, 44)[0]
    for i in range(num):
        t, o, v, _, fs = struct.unpack_from('<5I', d, off + 32 * i)
        if t == 1 and v <= addr < v + fs:
            return d[o + addr - v:o + addr - v + n]


def table(b):
    t = {}
    for i in range(0, len(b) - 11, 12):
        t.setdefault(struct.unpack_from('<H', b, i)[0], b[i:i + 12])
    return t


def text(b):
    if not b:
        return 'no record'
    w = struct.unpack_from('<I', b, 4)[0]
    return '%d/%d/%d/%d' % (w >> 6 & 63, w >> 12 & 63, b[6] >> 2, b[7] & 63) + ' [' + b.hex() + ']'


def keys(paths, act, recs):
    out = []
    for p in paths:
        T, ents = M.read_bank(open(p, 'rb').read())
        for e in ents:
            if e['id'] != act or not e['data']:
                continue
            for f, r in recs(e['data']):
                if f > e['frames']:
                    break
                try:
                    ev = M.Y.split_record(r)[0]
                    for op, b in (M.Y.parse_events(ev, T)[0] if ev else []):
                        if op in (86, 32, 95, 87):
                            out.append(f"{e['x']}.{e['y']} f{f}:{op}" + (f"={b[0]}" if op == 95 and b else ''))
                except Exception:
                    pass
    seen, r = set(), []
    for k in out:                      # hit frames: the first one of each part is enough
        s = k.split(' ')[0]
        if k.endswith(':87'):
            if s in seen:
                continue
            seen.add(s)
        r.append(k)
    return ' '.join(r) or '-'


def main():
    a, n = E.BY_NAME['tblDefAtk']
    S = table(b''.join(struct.pack('<I', E.u32(a + i)) for i in range(0, n, 4)))
    P = table(hctp_bytes(0x413450, 1907 * 12))
    hb = sorted(glob.glob(sys.argv[1] + '/0000[0-4].bin'))
    sb = [W + '/rules/data/m/' + x for x in ('MOT_TAG.bin', 'MOT_APP.bin')]
    for w in sys.argv[2:]:
        s, _, o = w.partition(':')
        lo, hi = (map(int, (s.split('-') * 2)[:2]))
        for i in range(lo, hi + 1):
            j = int(o) if o else i
            ks, kh = keys(sb, i, SE.records_hw), keys(hb, j, M.records)
            if i in S or j in P or ks != '-' or kh != '-':
                print(f"{i}: SYM {text(S.get(i))} {ks} | HCTP {j} {text(P.get(j))} {kh}")


if __name__ == '__main__':
    main()
