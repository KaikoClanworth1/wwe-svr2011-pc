"""Shared readers for the HCTP test kit: a built backstage mod (collision, props, rooms, doors, stage models,
gimmick objects) and HCTP's own lists for a room (stage models + 50001 flags, 50100/10000 placements, 50101 props,
50000 weapons / move points), in 2011's coordinates.

Paths: HCTP_UNPACKED (default D:/Xbox Games Ports/HCTP Extract/_unpacked), mods in E:/SvR2011 Work/hctp/mods.
"""
import math
import os
import re
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
HCTP = os.path.dirname(HERE)
TOOLS = os.path.dirname(HCTP)
for p in (TOOLS, HCTP):
    if p not in sys.path:
        sys.path.insert(0, p)
os.environ.setdefault('HCTP_UNPACKED', 'D:/Xbox Games Ports/HCTP Extract/_unpacked')
UNPACKED = os.environ['HCTP_UNPACKED']
MODS = os.environ.get('HCTP_MODS', 'E:/SvR2011 Work/hctp/mods_b43')
# (build 5: mods_pal first for the items it has, else mods_still - only when HCTP_MODS isn't set)
MODS_FIRST = None   # (mods_b43 only)

import svr08_stage as s8  # noqa: E402

# build_room.ROOMS offsets (HCTP -> 2011: x' = -x + dx, z' = -z + dz, a' = -a + pi) - read from the converter, so a
# room it moves (33, 35, 36 on 17 Dec) moves here too
def _offsets():
    import ast
    src = open(os.path.join(HCTP, 'build_room.py'), encoding='utf-8').read()
    m = re.search(r'^ROOMS = (\{.*?^\})', src, re.S | re.M)
    rooms = ast.literal_eval(m.group(1))
    return {k: (v[0], v[1]) for k, v in rooms.items()}


OFFSETS = _offsets()
# gimmick class kinds (GM.PAC GMMC_GOBJ tags) -> name (hctp_props.KINDS and re_gimmicks.md)
KIND_NAMES = {
    44: 'CGmShutter', 89: 'gmAttackObjAndWeapon', 47: 'CGmWireNetting', 51: 'CGmThrowObject', 36: 'CGmShutObject',
    37: 'CGmSwitch', 39: 'CGmSwitchOnOffParticle', 46: 'CGmComeOffObject', 49: 'CGmSwitchLight',
    54: 'CGmCrateAndWinch', 70: 'CGmBrokenCar', 81: 'CVehicleForkLift', 97: 'CGmThrowObjectHIdden',
    71: 'CGmThrowObjectRepeat', 61: 'GmLocker', 68: 'gmToilet', 69: 'gmSandBag', 66: 'gmShower', 65: 'gmTrngMch',
    75: 'gmBrokenWall', 76: 'gmTVClash', 77: 'gmRackWithObj', 84: 'gmAttackObjFade', 85: 'gmAttackObjWeapon',
    62: 'GmShowWindow', 60: 'neon sign', 25: 'CGmRion', 27: 'sand', 29: 'CGmFountain', 24: 'CGmTower',
    72: 'CGmPowerSupply', 98: 'gmHammerThrowAtk', 86: 'CForkliftBoxSupply', 74: 'CGmMoveCar path', 73: 'CGmMoveCar',
    96: 'GmFountainThrow', 12: 'GmCarMany', 13: 'GmCarMany anchor', 20: 'GmHeli', 22: 'daisya cart',
    # (re_hctp_rules.md part 2)
    88: 'CGmCollision (starts off)', 95: 'GmWeaponPosRot', 94: 'GmCharAction', 3: 'gmWeaponHitEvent',
    7: 'GmSyoukakiControl', 26: 'CGmFloodObservation', 28: 'GmObjectBase (dead data)', 34: 'GmObjectBase (dead data)'}


def to_2011(room, x, y, z, ry=0.0):
    dx, dz = OFFSETS[room]
    a = (-ry + math.pi + math.pi) % (2 * math.pi) - math.pi
    return (-x + dx, y, -z + dz), a


# ---------------------------------------------------------------- the built mod
class Mod:
    pass


def manifest(moddir):
    out = {}
    for line in open(os.path.join(moddir, 'manifest.txt'), encoding='utf-8', errors='replace'):
        if '=' in line:
            k, v = line.rstrip('\r\n').split('=', 1)
            out[k.strip()] = v.strip()
    return out


def mod_dir(name):
    if os.path.isfile(os.path.join(name, 'manifest.txt')):
        return name
    for first in ([MODS_FIRST + '2', MODS_FIRST] if MODS_FIRST else []):
        if os.path.isfile(os.path.join(first, name, 'manifest.txt')):
            return os.path.join(first, name)
    return os.path.join(MODS, name)


def hctp_txt(moddir):
    """rooms (with their props / doors / weapons), in file order; a single room mod gets one room entry"""
    rooms, cur = [], None
    p = os.path.join(moddir, 'hctp.txt')
    if not os.path.exists(p):
        return rooms
    for line in open(p, encoding='utf-8', errors='replace'):
        w = line.split()
        if not w:
            continue
        if w[0] == 'room':
            v = [float(x) for x in w[1:]]
            cur = dict(number=int(v[0]), model=(int(v[1]), int(v[2])), obj=(int(v[3]), int(v[4])), act=int(v[5]),
                       x=(v[6], v[7]), z=(v[8], v[9]), tri=(int(v[10]), int(v[11])), spot=(int(v[12]), int(v[13])),
                       props=[], doors=[], weapons=[], steam=[], spawn=[])
            rooms.append(cur)
            continue
        if cur is None:
            cur = dict(number=None, props=[], doors=[], weapons=[], steam=[], spawn=[], tri=None)
            rooms.append(cur)
        if w[0] == 'prop':
            pr = dict(name=w[1], hid=int(w[2]) if w[2].lstrip('-').isdigit() else w[2], kind=w[3], attr=w[4],
                      pos=tuple(float(x) for x in w[5:8]), ry=float(w[8]), recs=[], tris=[], box=None, zone=None,
                      extra={})
            for kv in w[9:]:
                if '=' not in kv:
                    continue
                k, v = kv.split('=', 1)
                if k == 'recs':
                    pr['recs'] = [int(x) for x in v.split(',') if x]
                elif k == 'tris':
                    pr['tris'] = [int(x) for x in v.split(',') if x]
                elif k in ('box', 'zone'):
                    pr[k] = tuple(float(x) for x in v.split(','))
                else:
                    pr['extra'][k] = v
            cur['props'].append(pr)
        elif w[0] == 'weapon':
            cur['weapons'].append(dict(hid=int(w[1]), model=weapon_model(w[2]), pos=tuple(float(x) for x in w[3:6])))
        elif w[0] == 'door':
            dd = dict(id=int(w[1]), to=int(w[2]), pos=tuple(float(x) for x in w[3:6]), act=int(w[6]))
            # (newer lines: way out (yaw), 8 arrival spots "x,z;x,z;...", way in (yaw), then leaf / key / fade at / frames / black at)
            try:
                dd['wayout'] = float(w[7])
                dd['spots'] = [tuple(float(v) for v in sp.split(',')) for sp in w[8].split(';')]
                dd['wayin'] = float(w[9])
            except (IndexError, ValueError):
                pass
            cur['doors'].append(dd)
        elif w[0] == 'steam':
            cur['steam'].append(w[1:])
        elif w[0] == 'spawn':
            cur['spawn'].append(dict(model=weapon_model(w[1]), pos=tuple(float(x) for x in w[2:5])))
    return rooms


def weapon_model(v):
    """a weapon in hctp.txt / a manifest: 2011's model number, or the folder name of a ported one (hctp_chair)"""
    try:
        return int(float(v))
    except ValueError:
        return v


def stage_entries(moddir):
    _, _, _, _, e = s8.stage(os.path.join(moddir, 'arena.pac'))
    return {i: s8.unpack(b) for i, b in e}


def collision(d):
    """the room HMD (1004 - the parking pair): (corners N x 3 x 3, unit normals N x 3, raw records)"""
    R = s8.hmd_read(d[1004])
    C, keep = [], []
    for r in R:
        if abs(r[12]) >= 1e5 or r[22] == 0.0 and abs(r[13]) >= 4000:  # (stage_wrap dummies: far below)
            C.append(np.zeros((3, 3)))
            keep.append(False)
            continue
        C.append(np.array(s8.tri_corners(r)))
        keep.append(abs(np.array(s8.tri_corners(r))[:, 1]).max() < 4000)
    C = np.array(C)
    N = np.cross(C[:, 1] - C[:, 0], C[:, 2] - C[:, 0])
    ln = np.linalg.norm(N, axis=1)
    ln[ln == 0] = 1
    return C, N / ln[:, None], np.array(keep), R


def load_mod(name):
    m = Mod()
    m.dir = mod_dir(name)
    m.item = os.path.basename(m.dir.rstrip('/\\'))
    m.manifest = manifest(m.dir)
    m.rooms = hctp_txt(m.dir)
    m.entries = stage_entries(m.dir)
    m.tris, m.normals, m.valid, m.hmd = collision(m.entries)
    b = [float(x) for x in m.manifest.get('box', '0,0,0,0').split(',')]
    m.box = (b[0] - b[2], b[0] + b[2], b[1] - b[3], b[1] + b[3])  # x0 x1 z0 z1 (centre, half sizes)
    m.models = sorted(i for i, u in m.entries.items() if i < 1000 and u[:4] == b'JBOY')
    return m


def room_tris(m, room_number=None):
    """a mask of the triangles that belong to the room (worlds: its tri range; one room: all)"""
    mask = m.valid.copy()
    if room_number is None:
        return mask
    for r in m.rooms:
        if r.get('number') == room_number and r.get('tri'):
            lo, hi = r['tri']
            # (hctp.txt counts triangles after stage_wrap's dummies: k + k // 255)
            sel = np.zeros_like(mask)
            sel[lo:hi + 1] = True
            return mask & sel
    return mask


def gimmick_objects(moddir, man=None):
    """[(record, model id, x, y, z, ry, T type)] from gimmick.pac's T21/T22/T23 records"""
    import svr08_gimmick as G
    import svrfmt as f
    man = man or manifest(moddir)
    entry = man.get('gimmick', '78H3')
    (h, g, t), _, pk = G.find(os.path.join(moddir, 'gimmick.pac'), b'GMGB', entry.encode())
    sub = {i: G.unpack(b) for i, b in f.pach_read(dict(f.pach_read(pk))[0])}
    W = struct.unpack(f'<{len(sub[2]) // 4}I', sub[2])
    recs = {rid: (typ, W[off:off + n]) for rid, typ, n, off in G.records(sub[0])}
    L = G.unpack(dict(f.pach_read(sub[3]))[10000])
    n = struct.unpack_from('<I', L, 0)[0]
    out = []
    for k in range(n):
        x, y, z, idx, rx, ry, rz, _ = struct.unpack_from('<3fI3fI', L, 16 + 32 * k)
        rid = idx & 0xFFFF if idx < 65536 else idx >> 17
        typ, words = recs.get(idx, recs.get(rid, (None, None)))
        mid = int(G.fval(words[0])) if typ == 23 and words else None
        out.append(dict(rec=idx, model=mid, pos=(x, y, z), ry=ry, type=typ,
                        key=int(G.fval(words[2])) if typ in (21, 22) and words and len(words) > 2 else None))
    return out


# ---------------------------------------------------------------- HCTP's own lists
def stage_dir(room):
    return os.path.join(UNPACKED, 'bg', 'stg_%04d' % room)


def hctp_flags(room):
    st = stage_dir(room)
    name = '50001.bin' if os.path.exists(os.path.join(st, '50001.bin')) else '50001.txt'
    fl = {}
    raw = open(os.path.join(st, name), 'rb').read().decode('shift_jis', 'replace')
    for line in raw.splitlines():
        line = line.split(';')[0].split('//')[0].strip()
        mm = re.match(r'(\d+)\s*(.*)', line)
        if mm:
            fl[int(mm.group(1))] = ' '.join(mm.group(2).split()) or 'n'
    return fl


def hctp_models(room):
    st = stage_dir(room)
    return sorted(int(n[:5]) for n in os.listdir(st) if n.endswith('.yobj') and int(n[:5]) < 1000)


def hctp_placements(room):
    st = stage_dir(room)
    p = os.path.join(st, '50100', '10000.bin')
    if not os.path.exists(p):
        return []
    d = open(p, 'rb').read()
    n = struct.unpack_from('<I', d, 0)[0]
    out = []
    for i in range(n):
        x, y, z = struct.unpack_from('<3f', d, 0x10 + 0x20 * i)
        t = struct.unpack_from('<h', d, 0x10 + 0x20 * i + 12)[0] & 0x7FFF
        ry = struct.unpack_from('<f', d, 0x10 + 0x20 * i + 20)[0]
        out.append(dict(index=i, type=t, pos=(x, y, z), ry=ry))
    return out


def hctp_tags(room):
    import hctp_props
    try:
        return hctp_props.gobj_tags(room - 29)
    except OSError:
        return {}


def hctp_prop_models(room):
    p = os.path.join(stage_dir(room), '50101')
    return sorted(int(f[:5]) for f in os.listdir(p) if f.endswith('.yobj')) if os.path.isdir(p) else []


def hctp_weapons(room):
    """50000.txt: (id, pos, rot, extra, flag) - flag 'm' = a move point (gate)"""
    p = os.path.join(stage_dir(room), '50000.txt')
    if not os.path.exists(p):
        return []
    out = []
    for mm in re.finditer(r'\{\s*(\d+)\s*,\s*(\d+)\s*,\s*\(([^)]*)\)\s*,\s*\(([^)]*)\)\s*,\s*(\d+)\s*,\s*([@\w]+)\s*\}',
                          open(p, 'rb').read().decode('cp932', 'replace')):
        out.append(dict(id=int(mm.group(1)), second=int(mm.group(2)),
                        pos=tuple(float(v) for v in mm.group(3).split(',')),
                        rot=tuple(float(v) for v in mm.group(4).split(',')), extra=int(mm.group(5)),
                        flag=mm.group(6)))
    return out


def ground_grid(m, room=None, step=3.0):
    """the ground (y 0) of the room on a grid: (xs, zs, free[z, x]) - free = no wall that reaches the ground within
    2.5, no raised floor over it, no prop box; then only the cells reachable from the box centre"""
    mask = room_tris(m, room if len(m.rooms) > 1 else None)
    C, N = m.tris[mask], m.normals[mask]
    if len(m.rooms) > 1:
        rr = next(r for r in m.rooms if r['number'] == room)
        x0, x1, z0, z1 = rr['x'][0], rr['x'][1], rr['z'][0], rr['z'][1]
    else:
        x0, x1, z0, z1 = m.box
    xs = np.arange(x0, x1 + 0.01, step)
    zs = np.arange(z0, z1 + 0.01, step)
    X, Z = np.meshgrid(xs, zs)
    free = np.ones(X.shape, bool)
    for c, n in zip(C, N):
        if abs(n[1]) < 0.5:
            if c[:, 1].max() < -8:          # (a wall that doesn't come down to the ground)
                continue
            for a, b in ((0, 1), (1, 2), (2, 0)):
                k = max(1, int(np.linalg.norm(c[b] - c[a]) / 1.0))
                for t in np.linspace(0, 1, k + 1):
                    q = c[a] + (c[b] - c[a]) * t
                    free &= np.hypot(X - q[0], Z - q[2]) > 2.5
        elif c[:, 1].mean() < -3:           # (a raised floor: the space under it is not the ground)
            A, B, Cc = c[0], c[1], c[2]
            v0 = (Cc - A)[[0, 2]]; v1 = (B - A)[[0, 2]]
            v2x, v2z = X - A[0], Z - A[2]
            d00 = v0 @ v0; d01 = v0 @ v1; d11 = v1 @ v1
            d02 = v0[0] * v2x + v0[1] * v2z; d12 = v1[0] * v2x + v1[1] * v2z
            den = d00 * d11 - d01 * d01 or 1e-12
            u = (d11 * d02 - d01 * d12) / den; v = (d00 * d12 - d01 * d02) / den
            free &= ~((u >= -0.02) & (v >= -0.02) & (u + v <= 1.02))
    for r in m.rooms:
        if len(m.rooms) > 1 and r['number'] != room:
            continue
        for p in r['props']:
            if p.get('box') and p['box'][2] < -3:
                bx = p['box']
                free &= ~((X > bx[0]) & (X < bx[1]) & (Z > bx[4]) & (Z < bx[5]))
    # reachable from the free cell nearest the centre
    seen = np.zeros_like(free)
    fz, fx = np.nonzero(free)
    if not len(fz):
        return xs, zs, seen
    cz, cx = len(zs) // 2, len(xs) // 2
    k = int(np.argmin((fz - cz) ** 2 + (fx - cx) ** 2))
    stack = [(fz[k], fx[k])]
    seen[fz[k], fx[k]] = True
    while stack:
        i, j = stack.pop()
        for di, dj in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            a, b = i + di, j + dj
            if 0 <= a < free.shape[0] and 0 <= b < free.shape[1] and free[a, b] and not seen[a, b]:
                seen[a, b] = True
                stack.append((a, b))
    return xs, zs, seen


def park_spot(m, room=None, margin=9.0, near=60.0, far=100.0):
    """a reachable ground place with margin of free ground around it, 60-100 from the box centre (the farthest one
    there, else the farthest anywhere) - where room.ps1 -Park auto pins the CPU during a walk test. Not farther: the
    match camera frames both men, and a CPU parked 376 away (room 35, 17 Dec) left the walker a dot in every shot"""
    xs, zs, ok = ground_grid(m, room)
    k = int(round(margin / 3.0))
    best, bd = None, -1
    cx, cz = xs.mean(), zs.mean()
    for i in range(k, ok.shape[0] - k):
        for j in range(k, ok.shape[1] - k):
            if ok[i - k:i + k + 1, j - k:j + k + 1].all():
                d = math.hypot(xs[j] - cx, zs[i] - cz)
                score = d if d <= far else -d   # (in the 60-100 ring: the farthest; past it: the nearest)
                if d >= near and score > bd:
                    best, bd = (round(float(xs[j]), 1), round(float(zs[i]), 1)), score
    if best is None:   # (a small room: the farthest free place)
        for i in range(k, ok.shape[0] - k):
            for j in range(k, ok.shape[1] - k):
                if ok[i - k:i + k + 1, j - k:j + k + 1].all():
                    d = math.hypot(xs[j] - cx, zs[i] - cz)
                    if best is None or d > bd:
                        best, bd = (round(float(xs[j]), 1), round(float(zs[i]), 1)), d
    return best

if __name__ == '__main__' and len(sys.argv) > 2 and sys.argv[1] == 'park':
    mm = load_mod(sys.argv[2])
    s = park_spot(mm, int(sys.argv[3]) if len(sys.argv) > 3 else (mm.rooms[0].get('number') if mm.rooms else None))
    print('%s,%s' % s if s else '')
