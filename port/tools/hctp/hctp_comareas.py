"""The map a computer man finds his way by: HCTP's own areas of a room, their costs and links (re_play_rules.md 4.1).

HALO.PAC CHIT 'W30 ' .. 'W35 ' are YOBJ models, a box an area, named; 'HIT ' is a PAC of the rooms' graphs (its number is the
room): 16 bytes of head, then 32 an area: u8 index, u8 cost, u8 x 8 the areas it leads to (0xFF none), the name in the last 16.
In hctp.txt (read by comareas.cpp):  comarea <index> <cost> <x0> <y0> <z0> <x1> <y1> <z1> <linked index> ..
in the 2011 room's units, y down. Room 36 has no such model: no lines, he finds his way there as before.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import yobj  # noqa: E402

FILE = 'PAC/HALO.PAC'
GRAPHS = 'HIT.bin'


def unpack(disc, out, rooms):
    """the rooms' boxes into <out>/chit/W<room>.bin and all graphs into <out>/chit/HIT.bin"""
    import hctp_unpack as U
    there = U.dpac(disc.read(FILE, 0, 0x4000)) if disc.exists(FILE) else {}
    want = [(name, fn) for name, fn in [('HIT ', GRAPHS)] + [('W%d ' % r, 'W%d.bin' % r) for r in rooms] if ('CHIT', name) in there]
    for name, fn in want:
        os.makedirs(os.path.join(out, 'chit'), exist_ok=True)
        with open(os.path.join(out, 'chit', fn), 'wb') as f:
            f.write(U.entry(disc, FILE, 'CHIT', name))


def graph(data, room):
    """-> [(index, cost, [linked index], name)] of a room's areas, those with a name"""
    import hctp_unpack as U
    b = dict(U.pac(data)).get(room, b'')
    out = []
    for o in range(16, len(b) - 31, 32):
        name = b[o + 16:o + 32].split(b'\0')[0].decode('latin-1').strip()
        if name:
            out.append((b[o], b[o + 1], [k for k in b[o + 2:o + 10] if k != 0xFF], name))
    return out


def boxes(data):
    """-> {name: ((x, y, z) smallest, (x, y, z) largest)} in HCTP's units"""
    M = yobj.read(data)
    return {M.nodes[k]['name']: (tuple(float(v) for v in m['pos'].min(0)), tuple(float(v) for v in m['pos'].max(0))) for k, m in enumerate(M.meshes)}


def lines(unpacked, room, dx, dz):
    """a line for every area that has both a graph record and a box"""
    paths = [os.path.join(unpacked, 'chit', fn) for fn in (GRAPHS, 'W%d.bin' % room)]
    if not all(map(os.path.exists, paths)):
        return []
    data = [open(p, 'rb').read() for p in paths]
    box, out = boxes(data[1]), []
    for index, cost, links, name in graph(data[0], room):
        if name not in box:
            continue
        lo, hi = box[name]
        at = (dx - hi[0], lo[1], dz - hi[2], dx - lo[0], hi[1], dz - lo[2])   # (the room stands half turned)
        out.append('comarea %d %d %s%s' % (index, cost, ' '.join('%.2f' % (v + 0.0) for v in at), ''.join(' %d' % k for k in links)))
    return out
