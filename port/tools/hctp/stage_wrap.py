"""svr08_stage.py build with a collision index that BPE can compress: BPE needs a byte
value the block never uses, and a big index (300+ triangles) uses all 256. So no u16 in
the index may end in 0xFF: triangles whose index would end in 0xFF are dummies (far away,
in no cell), and a cell start ending in 0xFF is shifted by repeating the previous cell's
last triangle (tested twice: harmless)."""
import math
import struct
import os
import sys

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import svr08_stage as s8

DUMMY_Y = 5000.0


def with_dummies(recs):
    out = []
    for r in recs:
        while (len(out) & 0xFF) == 0xFF:
            # far below the world: moved in world y (moving the record's own translation y moved a wall's copy
            # sideways - then it was no dummy, sat in the cells and its index, ending in 0xFF, broke the BPE)
            d = s8.hmd_move(recs[0], np.eye(3), np.array([0.0, DUMMY_Y, 0.0]))
            d[22] = 0.0                  # (marker: radius 0)
            out.append(d)
        out.append(r)
    return out


def is_dummy(r):
    return float(r[22]) == 0.0 and np.allclose(np.array(s8.tri_corners(r))[:, 1].mean(), DUMMY_Y, atol=1000)


_hw, _ib = s8.hmd_write, s8.index_build


def hmd_write(recs):
    return _hw(with_dummies(recs))


def index_build(recs):
    recs = with_dummies(recs)
    cells = [[] for _ in range(200)]
    for k, r in enumerate(recs):
        if is_dummy(r):
            continue
        zs = [c[2] for c in s8.tri_corners(r)]
        for c in sorted(s8._cells(min(zs), max(zs))):
            if c < 200:
                cells[c].append(k)
    pairs, lst = [], []
    prev = None
    for c in cells:
        # (a count ending in 0xFF: the cell's last triangle twice; a start ending in 0xFF: an
        # entry no cell counts in front of it)
        if (len(c) & 0xFF) == 0xFF:
            c = c + [c[-1]]
        while (len(lst) & 0xFF) == 0xFF:
            lst.append(lst[-1] if lst else 0)
        pairs += [len(lst), len(c)]
        lst += c
        prev = c
    data = struct.pack(f'<{len(pairs)}H', *pairs) + struct.pack(f'<{len(lst)}H', *lst)
    # (a big room's index barely compresses; the game reads only the cells' ranges, so a zero
    # tail after them lets the entry decompress in place - it needs 64 bytes of slack)
    if len(data) > 2048:
        data += bytes(1024)
    used = set(data)
    if 0xFF in used:
        print('index: byte 0xFF still used', file=sys.stderr)
    return data


if __name__ == '__main__':
    s8.hmd_write, s8.index_build = hmd_write, index_build
    a = sys.argv[1:]
    pos = [x for x in a if not x.startswith('--')]


    def opt(name):
        if name not in a:
            return None
        v = a[a.index(name) + 1]
        pos.remove(v)
        return v


    ov, rv, fv = opt('--offset'), opt('--rotate'), opt('--footprint')
    s8.build(pos[0], pos[1], pos[2], drop_cars='--drop-2011-cars' in a, report='--report' in a,
             footprint=tuple(float(x) for x in fv.split(',')) if fv else s8.FOOTPRINT,
             offset=tuple(float(x) for x in ov.split(',')) if ov else None, rotate=int(rv) if rv else 0)
