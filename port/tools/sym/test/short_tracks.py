"""Reading only: do the motion tracks of finished sets last as long as their frame counts say? The game never asks where a track's data ends
(sub_82394360), so one that ends early runs on into the next (NB22).
  py short_tracks.py <mod folder> [...] [--keys]      e.g. "E:/SvR2011 Work/sym/mods_11/sym138"
For each bank: tracks, how many are short, the bytes the rest would add. Ends with 1 if any is short. (armed_walk.ymb is
YMBs, another format: not read here.)"""
import os
import sys

sys.path[:0] = [os.path.join(os.path.dirname(os.path.abspath(__file__)), p) for p in ('..', '../..', '../../hctp')]
import svr08_gimmick as G  # noqa: E402
import svrfmt as f  # noqa: E402
import ymks  # noqa: E402


def banks(path):
    """[(name, bytes)] of the YMKs banks of a gimmick.pac (whatever entry they are in)"""
    d = open(path, 'rb').read()
    out = []
    for t, en in f.epac_read(d)[1]:
        for n, b in en:
            walk(t.decode().strip() + '/' + n.decode().strip(), b, out, 0)
    return out


def walk(name, b, out, deep):
    try:
        b = G.unpack(b) if b[:4] not in (b'PACH', b'YMKs') else b
    except Exception:  # noqa: BLE001 (not packed)
        pass
    if b[:4] == b'YMKs':
        out.append((name, b))
    elif b[:4] == b'PACH' and deep < 4:
        for i, x in f.pach_read(b):
            walk('%s/%X' % (name, i), x, out, deep + 1)


def short(bank):
    """[(id, x, y, frames, frames there are, bytes to add)] of the tracks that end early"""
    out, B = [], ymks.read_bank(bank)
    for e in B.entries:
        if e.get('tail_off') is not None or e['id'] == 0x7fff:
            continue
        there = ymks.parse_stream(e['data']).nframes()
        if there < e['frames']:
            out.append((e['id'], e['x'], e['y'], e['frames'], there, -(-(e['frames'] - there) // 0x5f)))
    return out, len(B.entries)


if __name__ == '__main__':
    bad = 0
    for mod in (a for a in sys.argv[1:] if a[:2] != '--'):
        for bank, b in banks(os.path.join(mod, 'gimmick.pac')):
            s, n = short(b)
            bad += len(s)
            print('%-10s %-22s %8d bytes, %5d tracks, %4d short, %5d bytes more; the most missing %d frames' % (
                os.path.basename(mod), bank, len(b), n, len(s), sum(k[5] for k in s), max((k[3] - k[4] for k in s), default=0)))
            if '--keys' in sys.argv:
                print('   ' + ', '.join('%d x%d y%d (%d of %d)' % (i, x, y, there, fr) for i, x, y, fr, there, _ in s))
    sys.exit(1 if bad else 0)
