"""HCTP's round shadow under a weapon (re/re_effects.md, section 20): a pool of flat dark squares for a whole world, which the core lays
under the weapons, and each weapon's size.

HCTP [C code]: CWeaponMaruKage 0x20ad50 / 0x20af90 draws entry 2000 of the room (10 x 10, flat, one soft dark spot) under every
weapon it draws. M.PAC WPON / KAGE has a row a weapon: its number, a size n, two points in its own space, all x 0.1. Both points go
through the weapon's matrix, their heights are dropped; the square lies in their middle, turned from one to the other,
n wide and n + their flat distance long. Room 36 has no such model: no shadow there, so no pool.

2011 side, in hctp.txt behind every room line (the core: weaponuse.cpp, WeaponShadows):
    prop weaponshadow_0 2000 weaponshadow .. recs=.. blend=2000:0     the pool: the same records in every room, parked far under the floor
    weapon_shadow <folder> <n> <x y z> <x y z>                        points in the weapon model's own space as built (match_file.LOOKS)
A square's model has two nodes, the root and bone01, both at 0 and unturned; the square hangs on bone01, x its width, z its length:
the core stretches it by that bone's axes (n / 10, length / 10). It is drawn blended (0, see-through).
"""
import os
import re
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

MODEL, POOL, PARKED = 2000, 17, 5000.0   # (17: what room 33 can have at most, its start places and what its objects leave)


def rows(disc):
    """{weapon number: (n, point, point)} of M.PAC WPON / KAGE"""
    import hctp_unpack as U
    text = U.unbpe(U.pac(U.entry(disc, 'PAC/M.PAC', 'WPON', 'KAGE'))[0][1]).decode('cp932', 'replace')
    out = {}
    for m in re.finditer(r'\{([-\d\s,]+)\}', text):
        v = [int(x) for x in m[1].split(',') if x.strip()]
        if len(v) != 8:
            raise SystemExit('WPON / KAGE: a row of %d numbers' % len(v))
        out[v[0]] = (float(v[1]), np.array(v[2:5]) * 0.1, np.array(v[5:8]) * 0.1)
    return out


def line(num, table, frame, folder):
    """'weapon_shadow <folder> ..' of a weapon as built (frame: hctp_weapons, HCTP's space -> the model's), '' without a row"""
    if num not in table or not table[num][0]:
        return ''
    n, a, b = table[num]
    R, t = frame
    return 'weapon_shadow %s %.2f %s' % (folder, n, ' '.join('%.2f' % (v + 0.0) for p in (a, b) for v in np.round(p @ R + t, 2)))


def add(stage, tmpl, spec, tex, folder, record):
    """the pool at the end of a world's spec, its picture into tex; -> its hctp.txt line for every room, or None (rooms without the model)"""
    import hctp2jboy
    import hctp_fake56
    import jboy
    import yobj
    src = os.path.join(stage, '%05d.yobj' % MODEL)
    if not os.path.exists(src):
        return None
    M = yobj.read(open(src, 'rb').read())
    bank = hctp_fake56.texbank(stage)
    root = dict(M.nodes[0], name='root', parent=-1)
    M.nodes = [root, dict(root, name='bone01', parent=0)]
    for m in M.meshes:
        m['node'] = np.ones(len(m['pos']), np.int32)
    J = hctp2jboy.convert(M, tmpl, name='weapon_shadow', keep_nodes=True, double_sided=True)
    hctp2jboy.palette_from_1(J)
    for t in J.textures:
        if t in tex:
            raise SystemExit("the weapon shadow's picture %s has a name that is taken" % t)
        tex[t] = hctp_fake56.dds(bank[t], hctp_fake56.alpha_kind(bank[t], t))
    path = os.path.abspath(os.path.join(folder, 'weapon_shadow.jboy'))
    with open(path, 'wb') as f:
        f.write(jboy.write(J))
    spec += [dict(model=path, pos=(0.0, PARKED, 0.0), ry=0.0, note='weapon shadow %d' % k, idle=0) for k in range(POOL)]
    recs = ','.join(str(record + k) for k in range(POOL))
    return (f'prop weaponshadow_0 {MODEL} weaponshadow 0 0.00 {PARKED:.2f} 0.00 0.0000 recs={recs} tris= '
            f"m={','.join([str(MODEL)] * POOL)} blend={MODEL}:0 still={recs}")
