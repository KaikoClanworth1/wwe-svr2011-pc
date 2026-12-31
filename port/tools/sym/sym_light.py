"""The hctp.txt lines for the light that changes in a SYM room (src/sym/sym_effects.cpp; docs/sym_modding/80_effects.md 4.3):

    symlight <x0> <z0> <x1> <z1> <ambient r g b> <light 1: dir x y z, r g b> <light 2: ..> <light 3: ..>
        a rectangle of table 50003 (CAreaLight 0x150240) and the light in its middle; from the edge in, SYM goes over to it
    symlight weapons <ambient r g b> <light 1 ..> <light 2 ..> <light 3 ..>
        SYM's own light for the weapons, only where the men's line had to be changed for 2011's skin (sym_stage.no_edge_glow)
    symflash <stage r g b> <ambient r g b> <light 1 ..> <light 2 ..> <light 3 ..>
        a room with an alarm (type 50, cbCRedFlash2 0x254fb0): while it goes, three lights and the ambient one are all one colour. Every
        number is for the colour 1 1 1; stage: what 2011's stage light set is to be multiplied by, as the room's own light is in
        its vertices already

The men's part is written as sym_stage.men_line writes the room's 'light' line.

    python sym_light.py <unpacked> <room> ..          shows a room's lines"""
import glob
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path[:0] = [HERE, TOOLS, os.path.join(TOOLS, 'hctp'), os.path.join(TOOLS, 'hctp', 'mot')]
import numpy as np  # noqa: E402

import hctp_light  # noqa: E402
import sym_gimmicks as K  # noqa: E402
import sym_motion  # noqa: E402
import sym_stage  # noqa: E402
import sym_tables as T  # noqa: E402
import yobj  # noqa: E402

ALARM = 50


def still(unpacked, n):
    """light motion n of M.PAC STG at rest -> (direction, colour): hctp_light.lights_in's reading of a record"""
    _, ents = sym_motion.entries(open(os.path.join(unpacked, 'm', 'STG.bin'), 'rb').read())
    e = next(q for q in ents if q['id'] == n and not q['x'] and not q['y'])
    r = next(r for _, r in sym_motion.E.records_hw(e['data']) if len(r) >= 13)
    ry, rz = (v * 2 * np.pi / 65536 for v in struct.unpack_from('<2h', r, 3))
    return np.array([-np.cos(ry) * np.cos(rz), -np.cos(ry) * np.sin(rz), np.sin(ry)]), np.array(struct.unpack_from('<3H', r, 7)) / 4096


def numbers(L, A, skin=True):
    """as sym_stage.men_line: the ambient, then each light's direction in 2011's axes and its colour"""
    if skin:
        L, A = sym_stage.no_edge_glow(L, A)
    v = list(A)
    for d, c in L:
        v += [-d[0], d[1], -d[2], *c]
    return ' '.join('%.4f' % (x + 0.0) for x in v)


def area_lines(unpacked, room, dx, dz):
    stage, out = os.path.join(unpacked, 'bg', 'stg_%04d' % room), []
    if not glob.glob(os.path.join(stage, '50003*')):
        return out
    for row in T.text(stage, 50003).splitlines():
        v = row.split('//')[0].split(';')[0].split()
        if len(v) < 8:
            continue
        x0, z0, x1, z1 = map(float, v[:4])
        L, A = sym_stage.lights(unpacked, room, 0)
        L = [still(unpacked, int(n)) if int(n) else q for n, q in zip(v[4:7], L)]
        A = still(unpacked, int(v[7]))[1] if int(v[7]) else A
        x, z = sorted((dx - x0, dx - x1)), sorted((dz - z0, dz - z1))
        out.append('symlight %.2f %.2f %.2f %.2f %s' % (x[0], z[0], x[1], z[1], numbers(L, A)))
    return out


def weapon_line(unpacked, room):
    """2011's plain shader has no bright edge, so a weapon needs none of no_edge_glow's changes: where it puts a light out, SYM's own"""
    L, A = sym_stage.lights(unpacked, room, 0)
    changed = np.abs(np.array(sym_stage.no_edge_glow(L, A)[1]) - np.array(A)).max() > 0.001    # (a light made a hair stronger isn't one)
    return ['symlight weapons ' + numbers(L, A, skin=False)] if changed else []


def vertex_light(M, L, A):
    B = hctp_light.bake(M, (L, A))
    return np.array([c[:3] for m in B.meshes for s in m['subs'] for p in s['strips'] for _, _, c in p]).reshape(-1, 3)


def flash_line(unpacked, room, probe=0.25):
    """the stage's factor: the least-squares one over all vertices of the still, lit models (at a colour of 'probe', so that nothing
    is cut off at full white)"""
    stage = os.path.join(unpacked, 'bg', 'stg_%04d' % room)
    if not any(g['type'] == ALARM for g in K.placed(stage)):
        return []
    L, A = sym_stage.lights(unpacked, room)
    C = np.full(3, probe)
    flags, _ = T.model_flags(stage)
    own, red = [], []
    for p in sorted(glob.glob(os.path.join(stage, '000[0-9][0-9].yobj'))):
        if flags.get(int(os.path.basename(p)[:5]), {'n'}) & {'a', 'e'}:
            continue
        M = yobj.read(open(p, 'rb').read())
        own.append(vertex_light(M, L, A))
        red.append(vertex_light(M, [(d, C) for d, _ in L], C))
    own, red = np.concatenate(own), np.concatenate(red)
    k = (own * red).sum(0) / (own * own).sum(0) / probe
    return ['symflash %.4f %.4f %.4f %s' % (*k, numbers([(d, np.ones(3)) for d, _ in L], np.ones(3)))]


def lines(unpacked, room, dx, dz):
    return weapon_line(unpacked, room) + area_lines(unpacked, room, dx, dz) + flash_line(unpacked, room)


if __name__ == '__main__':
    for n in sys.argv[2:]:
        print('\n'.join(lines(sys.argv[1], int(n), 0.0, 0.0)) or '%s: none' % n)
