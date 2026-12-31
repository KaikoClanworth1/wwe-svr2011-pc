"""SYM's placed gimmicks (50100/10000.bin + the room's table 50103: re/re_sym_vs_hctp.md 1) -> 2011 props, collision, motions
and one 'gim' line each for the code that runs them.

What a record shows (CCharaAtackParam and its children, 0x294f80 .. 0x297030): at rest its model plays motion p1 (its shut
or whole pose) and its collision p0 is solid; types 53, 54, 55 are not drawn until switched on. Hit: motion p2, model p4 in
its place (types 8, 9, 46, 53-55), fading between frames p5 and p6; the types that end lose their collision.

Lines of hctp.txt (docs/sym_modding/20_rooms.md):
  prop g<id>_<n> <model> sym 0 x y z a recs= tris= box= [still= mry=]       drawn and solid on any core
  prop g<id>_<n>_m<model> <model> symoff 0 ...                              a model shown later, kept HIDE under the floor
  gkey <m> <key>                                                            object motion m (act 50 part m) of this room
  gcar <variant> <part> <key>                                               act 0's (parked cars)
  gim <prop name> <id> <type> x y z a rx rz h=.. f=.. p=.. [b<2nnn>=cx,cz,ux,uz,hx,hz,y0,y1]
     (b: an area or a collision as a box on the floor: centre, its x direction, half sizes along it and across, heights)"""
import math
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path[:0] = [HERE, TOOLS, os.path.join(TOOLS, 'hctp'), os.path.join(TOOLS, 'hctp', 'mot')]
import numpy as np  # noqa: E402

import hctp_props  # noqa: E402
import svr08_stage as s8  # noqa: E402
import sym_motion  # noqa: E402

HIDE = 1000.0
EMITTERS = (0, 1, 2, 3, 5, 48, 61, 70)
SKIP = (6, 63, 64, 65)            # (made for the wrestlers by the code, not by a place in the room)
CARS = (100, 101, 102, 103)       # (CCarGimmick 0x291ef0: ids made by code; model 1000 + id, broken + 10)
LATER = (53, 54, 55)
SOLID = (4, 8, 9, 42, 43, 44, 45, 46, 49, 52, 59)


def num(v):
    """a parameter the game reads as a float and turns to an int: the same bits stand for small ints in some rooms"""
    f, = struct.unpack('<f', struct.pack('<i', v))
    return float(v) if abs(v) < 100000 else f


def table(stage):
    p = os.path.join(stage, '50103.bin')
    if not os.path.exists(p):
        return {}
    b = open(p, 'rb').read()
    out = {}
    for i in range(struct.unpack_from('<H', b)[0]):
        at = 16 + 124 * i
        h = struct.unpack_from('<8H', b, at)
        out[200 + i] = dict(type=h[0], model=h[1], h=h[2:7], f=struct.unpack_from('<16f', b, at + 16),
                            fly=struct.unpack_from('<3i', b, at + 0x50), p=[num(v) for v in struct.unpack_from('<8i', b, at + 0x5C)])
    return out


def placed(stage):
    """[dict(id, n, pos, rot, type, rec)] in the file's order; the ones made for wrestlers left out"""
    p = os.path.join(stage, '50100', '10000.bin')
    if not os.path.exists(p):
        return []
    b, t, out = open(p, 'rb').read(), table(stage), []
    for i in range(struct.unpack_from('<I', b)[0]):
        x, y, z, k, _, rx, ry, rz, _ = struct.unpack_from('<3f2h3fi', b, 16 + 32 * i)
        k &= 0x7FFF
        r = t.get(k)
        if r and r['type'] == 66:      # (newspapers: as SYM's first update leaves them, CNewsPaperParam::FrameActive 0x29b200)
            y = y * 0.098 if y < -1.8 else y
            z = min(z, 30.0) if os.path.basename(os.path.normpath(stage)) == 'stg_0122' else z
        if r is None:
            if k in CARS:
                out.append(dict(id=k, n=i, pos=(x, y, z), rot=(rx, ry, rz), type=k, rec=None))
            continue
        if r['type'] not in SKIP:
            out.append(dict(id=k, n=i, pos=(x, y, z), rot=(rx, ry, rz), type=r['type'], rec=r))
    return out


def models(g):
    """(the model drawn at rest or 0, [models shown later])"""
    r, t = g['rec'], g['type']
    if t in CARS:
        return 1000 + t, [1010 + t]
    if t in EMITTERS or t in (41, 47, 50, 56, 57, 58, 60):
        return 0, []
    if t == 40:
        return 0, list(dict.fromkeys(int(v) for v in (r['model'], r['p'][6], r['p'][7]) if v))
    m, more = r['model'], []
    if t in (8, 9, 46) + LATER and r['p'][4] and int(r['p'][4]) != m:
        more.append(int(r['p'][4]))
    if t == 42 and r['h'][4]:
        more.append(r['h'][4])
    return (0, [m] + more) if t in LATER else (m, more)


def beams(g):
    """{a driving car's body: its headlight beams, drawn at its place while it drives} (its records pair them by number)"""
    if g['type'] != 40:
        return {}
    r = g['rec']
    return {int(a): int(b) for a, b in zip((r['model'], r['p'][6], r['p'][7]), (r['h'][4], r['f'][0], r['f'][1])) if a and b}


def shape(stage, k):
    f = os.path.join(stage, '50101', '%05d.hmd' % k)
    return s8.hmd_read(open(f, 'rb').read()) if os.path.exists(f) else []


def solid(g):
    """the collision that stands at rest"""
    r, t = g['rec'], g['type']
    if t in CARS:
        return 2000 + t
    if t not in SOLID or (t == 49 and r['h'][1] == 255):
        return 0
    return int(r['p'][0])


def collision(stage):
    """one list of records (room space) per placed gimmick, in placed()'s order"""
    out = []
    for g in placed(stage):
        R, k = hctp_props.rot_y(g['rot'][1]), solid(g)
        out.append([s8.hmd_move(r, R, np.array(g['pos'])) for r in shape(stage, k)] if k > 0 else [])
    return out


def broken(stage):
    """{(placed()'s number, model): records} of the collision a parked car has once it is broken (2100 -> 2110 with model 1110)"""
    out = {}
    for i, g in enumerate(placed(stage)):
        if g['type'] in CARS:
            R = hctp_props.rot_y(g['rot'][1])
            out[i, 1010 + g['type']] = [s8.hmd_move(r, R, np.array(g['pos'])) for r in shape(stage, 2010 + g['type'])]
    return {k: v for k, v in out.items() if v}


def areas(g):
    """the 2nnn shapes a record names"""
    r = g['rec']
    if r is None:
        return [2000 + g['id'], 2010 + g['id']]
    vals = list(r['h']) + list(r['f'][:6]) + r['p'] if g['type'] not in EMITTERS else r['p'][:1]
    return sorted({int(v) for v in vals if v == int(v) and 2000 <= v < 3000})


def turned(P, rot):
    """points (rows) turned as SetPosRotZYX does: about x, then y, then z"""
    rx, ry, rz = rot
    X = np.array([[1, 0, 0], [0, math.cos(rx), math.sin(rx)], [0, -math.sin(rx), math.cos(rx)]])
    Z = np.array([[math.cos(rz), math.sin(rz), 0], [-math.sin(rz), math.cos(rz), 0], [0, 0, 1]])
    return np.asarray(P) @ X @ np.array(hctp_props.rot_y(ry)) @ Z


def floor_box(stage, k, g, dx, dz):
    recs = shape(stage, k)
    if not recs:
        return None
    P = turned([c for r in recs for c in s8.tri_corners(r)], g['rot']) + np.array(g['pos'])
    P = P * [-1.0, 1.0, -1.0] + [dx, 0.0, dz]
    u = np.array(hctp_props.rot_y(g['rot'][1]))[0] * [-1.0, 1.0, -1.0]
    along, over = P @ u, P[:, 2] * u[0] - P[:, 0] * u[2]      # (across = the direction (-uz, ux))
    a, b = (along.min() + along.max()) / 2, (over.min() + over.max()) / 2
    return 'b%d=%.2f,%.2f,%.4f,%.4f,%.2f,%.2f,%.2f,%.2f' % (
        k, a * u[0] - b * u[2], a * u[2] + b * u[0], u[0] + 0.0, u[2] + 0.0, np.ptp(along) / 2, np.ptp(over) / 2, P[:, 1].min(), P[:, 1].max())


def motions(stage, first, taken=()):
    """{(id, x, y) of the room's 50102: our key}: act 50's parts, act 0's (cars) and 20's (the train), on the room's free keys"""
    p = os.path.join(stage, '50102.bin')
    if not placed(stage) or not os.path.exists(p):
        return {}
    free = (k for k in range(first, first + 100) if k not in taken)
    out = {}
    gs = placed(stage)
    for e in sym_motion.entries(open(p, 'rb').read())[1]:
        if e['id'] == 50 and any(g['type'] not in CARS for g in gs) or e['id'] == 0 and 100 + e['x'] in {g['type'] for g in gs} or e['id'] == 20:
            out[e['id'], e['x'], e['y']] = next(free)
    return out


def rest_motion(g, keys):
    if g['type'] in CARS:
        return keys.get((0, g['type'] - 100, 0), 0)
    if g['type'] in EMITTERS + (40, 52, 66):
        return 0
    return keys.get((50, 0, int(g['rec']['p'][2 if g['type'] == 43 else 1])), 0)    # (43, 0x296090: p2 rest, p3 hit, p4 out,
    #                                                                                h2 hammer throw, h3 struck while full)


def moves(g, keys):
    """a model with bones: its record names a motion the bank has"""
    if rest_motion(g, keys):
        return True
    if g['rec'] is None or g['type'] in EMITTERS + (40, 52, 66):
        return False
    vals = g['rec']['p'][1:3] + ([g['rec']['h'][2], g['rec']['f'][1]] if g['type'] == 42 else [])
    return any((50, 0, int(v)) in keys for v in vals if v)


def weapons(stage):
    """SYM's numbers of the weapons its gimmicks leave or give (types 47, 60)"""
    return sorted({int(g['rec']['p'][0]) for g in placed(stage) if g['type'] in (47, 60)})


def line(stage, name, g, dx, dz):
    pos, a = hctp_props.to_2011(g['pos'], g['rot'][1], dx, dz)
    r = g['rec']
    s = 'gim %s %d %d %.2f %.2f %.2f %.4f %.4f %.4f' % (name, g['id'], g['type'], *pos, a, g['rot'][0], g['rot'][2])
    if r:
        s += ' m=%d h=%s f=%s p=%s' % (r['model'], ','.join(map(str, r['h'])), ','.join('%g' % round(v, 5) for v in r['f']),
                                       ','.join('%g' % round(v, 5) for v in r['p']))
        s += ' t=%d,%d' % (r['fly'][0] & 0xFFFF, r['fly'][0] >> 16 & 0xFFFF)
    boxes = [floor_box(stage, k, g, dx, dz) for k in areas(g)]
    return ' '.join([s] + [b for b in boxes if b])


if __name__ == '__main__':
    for st in sys.argv[1:]:
        for q in placed(st):
            print(line(st, 'g%d_%d' % (q['id'], q['n']), q, 0, 0), models(q), solid(q))
