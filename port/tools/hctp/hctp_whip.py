"""The way a computer man whips the other into a wall: HCTP's floor triangles that give it (re_play_rules.md 17.10).

HALO.PAC CHIT 'S30 ' .. 'S35 ' are YOBJ models of the floor; a material's colour is data: red a plane's number, green the
way (247 .. 254, 255 = up or down; 0 none), a direction of the stick, so it is not turned with the room.
In hctp.txt (read by room_data.cpp):  whipdir <way> <y> <x1> <z1> <x2> <z2> <x3> <z3>   in the 2011 room's units.
Room 36 has no such file, room 35 no triangle with a way. All of them are flat and none lies over another [data].
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import yobj

FILE = 'PAC/HALO.PAC'


def unpack(disc, out, rooms):
    """the rooms' files into <out>/chit/S<room>.bin"""
    import hctp_unpack as U
    there = U.dpac(disc.read(FILE, 0, 0x4000)) if disc.exists(FILE) else {}
    for r in rooms:
        if ('CHIT', 'S%d ' % r) in there:
            os.makedirs(os.path.join(out, 'chit'), exist_ok=True)
            with open(os.path.join(out, 'chit', 'S%d.bin' % r), 'wb') as f:
                f.write(U.entry(disc, FILE, 'CHIT', 'S%d ' % r))


def triangles(data):
    """-> [(way, ((x, y, z), (x, y, z), (x, y, z)))] in HCTP's units, those with a way"""
    out = []
    for mesh in yobj.read(data).meshes:
        for sub in mesh['subs']:
            way = round(struct.unpack_from('<f', sub['mat'], 4)[0] * 255)
            if way:
                out += [(way, tuple(tuple(float(v) for v in mesh['pos'][s[j][0]]) for j in t)) for s in sub['strips'] for t in yobj.strip_tris(len(s))]
    return out


def lines(unpacked, room, dx, dz):
    p = os.path.join(unpacked, 'chit', 'S%d.bin' % room)
    if not os.path.exists(p):
        return []
    with open(p, 'rb') as f:
        tris = triangles(f.read())
    return ['whipdir %d %s' % (way, ' '.join('%.2f' % (v + 0.0) for v in [sum(c[1] for c in t) / 3] + [w for c in t for w in (dx - c[0], dz - c[2])]))
            for way, t in tris]
