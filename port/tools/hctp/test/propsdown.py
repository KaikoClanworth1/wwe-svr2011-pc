"""propsdown.py - a diagnostic copy of a built room mod with some of its props put 5000 below the floor.

    py propsdown.py <mod folder> <out folder> <prop name>[,<prop name>...] [--tag <short name>]

The props are hctp.txt prop names (e.g. 705_3,706_4); their records (recs=) get y = 5000 in the gimmick package's
locator list (GMGB entry 3 / 10000), so the game loads and places them out of sight. The copy gets its own id / row
("<row> <tag>") so it installs beside the original. Which prop group makes a picture fault: run each copy with room.ps1
and look (17 Dec: room 35's dark bars). Test data only - never commit a built mod. After the converter's noprops.py.
"""
import argparse
import os
import shutil
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import roomdata as R  # noqa: E402
import svrfmt as f  # noqa: E402
import svr08_gimmick as G  # noqa: E402


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('src')
    ap.add_argument('dst')
    ap.add_argument('props')
    ap.add_argument('--tag')
    a = ap.parse_args()
    names = set(a.props.split(','))
    man = R.manifest(a.src)
    recs = set()
    for r in R.hctp_txt(a.src):
        for p in r['props']:
            if p['name'] in names:
                recs.update(p['recs'])
    if not recs:
        raise SystemExit('propsdown: no records for %s' % a.props)
    entry = man.get('gimmick', '78H3').encode()
    shutil.rmtree(a.dst, ignore_errors=True)
    shutil.copytree(a.src, a.dst)
    (h, g, t), _, pk = G.find(os.path.join(a.src, 'gimmick.pac'), b'GMGB', entry)
    topd = dict(f.pach_read(pk))
    out, moved = [], 0
    for k, v in f.pach_read(topd[0]):
        if k == 3:
            L = dict(f.pach_read(G.unpack(v)))
            loc = bytearray(G.unpack(L[10000]))
            n = struct.unpack_from('<I', loc, 0)[0]
            for i in range(n):
                o = 16 + 32 * i
                idx = struct.unpack_from('<I', loc, o + 12)[0]
                rid = idx & 0xFFFF if idx < 65536 else idx >> 17
                if idx in recs or rid in recs:
                    struct.pack_into('<f', loc, o + 4, 5000.0)
                    moved += 1
            L[10000] = bytes(loc)
            v = f.bpe_encode(f.pach_write(sorted(L.items())), compress=True)
        out.append((k, v))
    pkg = f.pach_write([(0, f.pach_write(out))] + [(k, v) for k, v in topd.items() if k != 0])
    open(os.path.join(a.dst, 'gimmick.pac'), 'wb').write(f.epac_write(h, [(b'GMGB', [(entry, pkg)])], t))
    tag = a.tag or 'down'
    item = os.path.basename(a.dst.rstrip('/\\'))
    lines = []
    for line in open(os.path.join(a.src, 'manifest.txt'), encoding='utf-8'):
        k = line.split('=', 1)[0]
        if k == 'id':
            line = 'id=%s\n' % item
        elif k in ('name', 'row'):
            line = '%s=%s %s\n' % (k, line.split('=', 1)[1].strip(), tag)
        lines.append(line)
    open(os.path.join(a.dst, 'manifest.txt'), 'w', newline='').write(''.join(lines))
    print('%s: %d locator records of %s put 5000 below (recs %s)' % (a.dst, moved, a.props, sorted(recs)))


if __name__ == '__main__':
    main()
