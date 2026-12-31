"""The backstage of WWE '12, WWE '13 and WWE 2K14 (pac/bg/bg78.pac, bg80.pac) -> a SvR 2011 backstage one walks through.

    py tools/backstage_port.py list / convert --game wwe13 ...   (this file is its other-games half)

Those games keep their whole backstage in one stage file: a hall, a corridor, three locker rooms and a corner of the car park,
all in one place. Here each part is written out as a 3D file (OBJ, PNG pictures) with its walls (the game's own, from its
collision sets 996 and 998) and a rooms.txt, and the Room Maker's builder (svrmod room-build, svrfmt/room_build.h) makes the mod
from them. So the folder opens in the Room Maker too: <out>_project/rooms.txt.
What does not come over: what the other game's code moves there (cars, doors that swing), its fights' own places and cameras.
"""
import itertools
import math
import os
import re
import struct
import subprocess
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import svrfmt  # noqa: E402

GAMES = {'wwe12': "WWE '12", 'wwe13': "WWE '13", 'wwe2k14': 'WWE 2K14'}
FILES = {'bg78': 'Backstage', 'bg80': 'Backstage 2'}
PARTS = ('hall', 'corridor', 'lockers_a', 'lockers_b', 'lockers_c', 'parking')
NAMES = {'hall': 'Backstage Hall', 'corridor': 'Corridor', 'lockers_a': 'Locker Room A', 'lockers_b': 'Locker Room B',
         'lockers_c': 'Locker Room C', 'parking': 'Car Park'}
# what is drawn beside a part itself: seen through its open side
ALSO = {'hall': ('parking', 'corridor'), 'parking': ('hall',)}
# (left out: an open and a closed state of one door lie in one place)
LEFT_OUT = {'door_open'}
# WWE '12's corridor is the same one in the same place, but part of the hall's models and with no door between them: cut out here
CORRIDOR = (-1494.0, 503.0, -1836.0, -1504.0)   # x0, x1, z0, z1


def cut(meshes, box):
    """the meshes in two: their triangles outside the box, and the ones inside it"""
    sides = ([], [])
    for m in meshes:
        for side in (0, 1):
            tris = [t for t in m.tris if (box[0] - 15 < sum(m.verts[v][0] for v in t) / 3 < box[1] + 5 and
                                          box[2] - 15 < sum(m.verts[v][2] for v in t) / 3 < box[3] + 15) == bool(side)]
            if not tris:
                continue
            used = {v: q for q, v in enumerate(sorted({v for t in tris for v in t}))}
            c = Mesh()
            c.__dict__.update(m.__dict__)
            c.verts, c.shade, c.uvs = ([lst[v] for v in used] for lst in (m.verts, m.shade, m.uvs))
            c.tris = [tuple(used[v] for v in t) for t in tris]
            sides[side].append(c)
    return sides


class NotThis(Exception):
    pass


def _u(b, o):
    return struct.unpack_from('>I', b, o)[0]


def _name(b):
    return b.split(b'\0')[0].decode('latin-1')


def unpack(b):
    """a stage entry as it is unpacked: BPE, or 2K14's ZLIB"""
    if b[:4] == b'ZLIB':
        packed, size = struct.unpack_from('<II', b, 8)
        if packed == size:
            return b[16:16 + size]
        for bits in (15, -15):
            try:
                return zlib.decompressobj(bits).decompress(b[16:16 + packed])
            except zlib.error:
                pass
        raise NotThis('an entry of the stage can not be unpacked')
    return svrfmt.unbpe(b)


def stage(raw, svrmod):
    """the bytes of a bgNN.pac -> {entry id: bytes}"""
    import wwe13_entrance as WE
    d = WE.xdec(raw, svrmod)
    if d[:4] not in (b'EPAC', b'EPK8'):
        raise NotThis('not a stage file of these games')
    for typ, entries in svrfmt.epac_read(b'EPAC' + d[4:])[1]:
        for _, b in entries:
            b = unpack(b)
            if b[:4] == b'PACH':
                return dict(svrfmt.pach_read(b))
    raise NotThis('no stage in the file')


class Mesh:
    pass


def read_model(r):
    """a JBOY of WWE '12 - 2K14 (svrfmt/wwe13.cpp Jboy13Read) -> name, [Mesh] in centimetres"""
    n, mp, ntex = _u(r, 0x18), 8 + _u(r, 0x1C), _u(r, 0x24)
    tp, op = 8 + _u(r, 0x2C), 8 + _u(r, 0x30)
    tex = [_name(r[tp + 16 * k:tp + 16 * k + 16]) for k in range(ntex)]
    new = n and _u(r, mp + 0x78) < 0x10000 and r[mp + 0x7C:mp + 0x7D] == b'y'
    size, x = (0xB8, 4) if new else (0xB4, 0)
    out = []
    for k in range(n):
        o = mp + size * k
        m = Mesh()
        vc, strips = _u(r, o), _u(r, o + 4)
        va, uv = 8 + _u(r, 8 + _u(r, o + 0x68)), 8 + _u(r, o + 0x70)
        m.verts = [struct.unpack_from('>6f', r, va + 28 * q) for q in range(vc)]
        m.shade = [struct.unpack_from('>4B', r, va + 28 * q + 24) for q in range(vc)]   # a r g b
        m.uvs = [struct.unpack_from('>2f', r, uv + 8 * q) for q in range(vc)]
        m.picture, m.colour = '', (1.0, 1.0, 1.0)
        shine, own = 0.0, False
        params, pp = _u(r, o + 0x90 + x), 8 + _u(r, o + 0x94 + x)
        for q in range(params):
            po = 8 + _u(r, pp + 4 * q)
            key = _name(r[po:po + 16])
            if key in ('sampDiffusePrm', 'texDiffuse'):
                slot = struct.unpack_from('>i', r, po + 20)[0]
                m.picture = tex[slot] if 0 <= slot < ntex else ''
            elif key == 'g_f4MatAmbCol':
                m.colour = struct.unpack_from('>3f', r, po + 20)
            elif key == 'g_fSpecularLev':
                shine = struct.unpack_from('>f', r, po + 20)[0]
            elif key == 'sampSpecularPrm':
                own = True
        # (a picture's alpha is how much it shines where the material shines - couches, chairs, pipes -, else what is seen through it:
        # painted shadows, signs, lines on the floor; the hall's wet floor does both and is named for it)
        m.shiny = (shine != 0 or own) and 'alfa' not in _name(r[op:op + 16]).lower()
        m.tris = []
        ip = 8 + _u(r, o + 0x98 + x)
        for q in range(strips):
            count, at = _u(r, ip + 12 * q + 4), 8 + _u(r, ip + 12 * q + 8)
            ix = struct.unpack_from('>%dH' % count, r, at)
            for z in range(count - 2):
                a, b, c = ix[z:z + 3]
                if a != b and b != c and a != c:
                    m.tris.append((a, b, c) if z % 2 == 0 else (a, c, b))
        out.append(m)
    return _name(r[op:op + 16]), out


def read_pictures(r):
    """a texture set -> {name in small letters: DDS}"""
    n, out = struct.unpack_from('<I', r, 0)[0], {}
    for k in range(n):
        e = r[16 + 32 * k:48 + 32 * k]
        size, at = struct.unpack_from('<II', e, 20)
        out[_name(e[:16]).lower()] = r[at:at + size]
    return out


def read_walls(r):
    """a collision set (HMD: a turned triangle a record) -> [((x, y, z) x 3)] in centimetres"""
    out = []
    for q in range(struct.unpack_from('<I', r, 4)[0]):
        v = struct.unpack_from('<24f', r, 8 + 96 * q)
        tri = []
        for e in range(3):
            at = (v[16 + 2 * e] - v[12], -v[13], v[17 + 2 * e] - v[14])
            tri.append(tuple(sum(at[a] * v[4 * j + a] for a in range(3)) for j in range(3)))
        out.append(tuple(tri))
    return out


def part_of(name, mid, boxes):
    """which part a model belongs to: by its name, a shadow on a wall (no name of its own) by where it lies"""
    n = name.lower()
    if n.startswith('locker_'):
        return 'lockers_' + n[7]
    if n.startswith('parking'):
        return 'parking'
    if n.endswith('_s'):
        return 'corridor'
    if 'shad' in n or n.startswith('floor_alfa'):
        for p, (x0, x1, z0, z1) in boxes.items():
            if x0 - 60 <= mid[0] <= x1 + 60 and z0 - 60 <= mid[1] <= z1 + 60:
                return p
    return 'hall'


def bounds(models):
    vs = [v for m in models for v in m.verts]
    return (min(v[0] for v in vs), max(v[0] for v in vs), min(v[2] for v in vs), max(v[2] for v in vs))


def pieces(m):
    """a mesh's loose pieces -> their boxes ((x0, x1), (y0, y1), (z0, z1))"""
    up, seen = list(range(len(m.verts))), {}

    def top(a):
        while up[a] != a:
            up[a] = up[up[a]]
            a = up[a]
        return a
    for q, v in enumerate(m.verts):
        k = tuple(round(c) for c in v[:3])
        up[top(q)] = top(seen.setdefault(k, q))
    for a, b, c in m.tris:
        up[top(a)] = top(b)
        up[top(b)] = top(c)
    group = {}
    for a, b, c in m.tris:
        group.setdefault(top(a), set()).update((a, b, c))
    return [tuple((min(m.verts[q][c] for q in g), max(m.verts[q][c] for q in g)) for c in range(3)) for g in group.values()]


def upright(x0, z0, x1, z1):
    a, b, c, d = (x0, 0, z0), (x1, 0, z1), (x1, -400, z1), (x0, -400, z0)
    return [(a, b, c), (a, c, d)]


def box_walls(x0, x1, z0, z1):
    return upright(x0, z0, x1, z0) + upright(x1, z0, x1, z1) + upright(x1, z1, x0, z1) + upright(x0, z1, x0, z0)


def furniture(models, room):
    """what stands in a room the game has no walls for: a box round every loose piece that a man would walk into"""
    out = []
    x0, x1, z0, z1 = room
    for m in models:
        for (a0, a1), (y0, y1), (c0, c1) in pieces(m):
            if y1 < -60 or y0 > -40 or max(a1 - a0, c1 - c0) < 30:   # (over everybody's knees, flat on the floor, small)
                continue
            if (a1 - a0) * (c1 - c0) > 0.3 * (x1 - x0) * (z1 - z0):   # (the room itself)
                continue
            b = (max(a0, x0), min(a1, x1), max(c0, z0), min(c1, z1))
            if b[1] - b[0] < 8 or b[3] - b[2] < 8:
                continue
            if any(o[0] <= b[0] and o[1] >= b[1] and o[2] <= b[2] and o[3] >= b[3] for o in out):
                continue
            out = [o for o in out if not (b[0] <= o[0] and b[1] >= o[1] and b[2] <= o[2] and b[3] >= o[3])] + [b]
    return [t for b in out for t in box_walls(*b)]


def safe(s):
    return re.sub(r'[^A-Za-z0-9_-]', '_', s) or 'x'


def write_obj(path, meshes, pictures, folder, mid, made, shiny=()):
    """the drawn part: metres, y up (as svrfmt/model_objects.cpp ExportObjectObj), its middle at 0, one piece a picture"""
    from PIL import Image
    import io
    x, z = mid
    by = {}
    for m in meshes:
        by.setdefault(m.picture.lower(), []).append(m)
    base = os.path.splitext(os.path.basename(path))[0]
    with open(path, 'w', newline='\n') as f, open(os.path.splitext(path)[0] + '.mtl', 'w', newline='\n') as t:
        f.write('mtllib %s.mtl\n' % base)
        at = 1
        for pic, ms in sorted(by.items()):
            name = safe(pic)
            t.write('newmtl %s\nKd 1 1 1\n' % name)
            if pic in pictures:
                if pic not in made:
                    im = Image.open(io.BytesIO(pictures[pic]))
                    im.load()
                    im = im.convert('RGBA')
                    if pic in shiny or im.getextrema()[3][0] > 250:
                        im = im.convert('RGB')
                    im.save(os.path.join(folder, name + '.png'))
                    made.add(pic)
                t.write('map_Kd %s.png\n' % name)
            first = True
            room = 0
            for m in ms:
                if first or room + len(m.verts) > 60000:
                    f.write('o %s_%d\nusemtl %s\n' % (name, at, name))
                    first, room = False, 0
                room += len(m.verts)
                for v, s in zip(m.verts, m.shade):
                    c = [min(1.0, s[1 + k] / 255.0 * m.colour[k] * SHINE) for k in range(3)]
                    f.write('v %.4f %.4f %.4f %.3f %.3f %.3f\n' % ((v[0] - x) / 100, -v[1] / 100, -(v[2] - z) / 100, *c))
                for u, w in m.uvs:
                    f.write('vt %.5f %.5f\n' % (u, 1 - w))
                for v in m.verts:
                    f.write('vn %.4f %.4f %.4f\n' % (v[3], -v[4], -v[5]))
                for a, b, c in m.tris:
                    f.write('f %d/%d/%d %d/%d/%d %d/%d/%d\n' % ((at + a,) * 3 + (at + c,) * 3 + (at + b,) * 3))
                at += len(m.verts)


# their stages are lit by the vertex colours and the material's colour alone (0x55 x 1.7 = 0.57 for a floor in plain light): that
# is made the full light of a room here, which the builder and the Room Maker's Brightness then dim
SHINE = 1.6


def write_walls(path, tris, mid):
    x, z = mid
    with open(path, 'w', newline='\n') as f:
        f.write('o walls\n')
        for n, t in enumerate(tris):
            for v in t:
                f.write('v %.4f %.4f %.4f\n' % ((v[0] - x) / 100, -v[1] / 100, -(v[2] - z) / 100))
            # (drawn from both sides: which side of a wall a man stands on is the game's to find)
            f.write('f %d %d %d\n' % (3 * n + 1, 3 * n + 3, 3 * n + 2))


SPOTS = ((-9, 20), (9, 20), (-9, 36), (9, 36), (-20, 28), (20, 28), (0, 28), (0, 44))   # (the room builder's: eight who come in)


def from_above(tris, mid, width, depth):
    """what a man can bump into, as lines from above in 10 cm from the room's middle -> (the model's own, with the four outer walls):
    the room builder's AddUpright and FromAbove"""
    own = []
    for t in tris:
        c = [((v[0] - mid[0]) / 10, v[1] / 10, (v[2] - mid[1]) / 10) for v in t]
        u, w = [c[1][i] - c[0][i] for i in range(3)], [c[2][i] - c[0][i] for i in range(3)]
        n = (u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0])
        size = (n[0] ** 2 + n[1] ** 2 + n[2] ** 2) ** 0.5
        ys = [v[1] for v in c]
        if size < 4 or abs(n[1]) > 0.7 * size or min(ys) > -5 or max(ys) < -18:
            continue
        a, b = max(((c[i], c[j]) for i, j in ((0, 1), (1, 2), (2, 0))), key=lambda q: (q[0][0] - q[1][0]) ** 2 + (q[0][2] - q[1][2]) ** 2)
        own.append((a[0], a[2], b[0], b[2]))
    hw, hd = width * 5, depth * 5
    return own, own + [(-hw, -hd, hw, -hd), (-hw, hd, hw, hd), (-hw, -hd, -hw, hd), (hw, -hd, hw, hd)]


def first_hit(lines, x, z, dx, dz):
    first = 1.0
    for ax, az, bx, bz in lines:
        ex, ez = bx - ax, bz - az
        det = dx * ez - dz * ex
        if abs(det) < 1e-6:
            continue
        t, u = ((ax - x) * ez - (az - z) * ex) / det, ((ax - x) * dz - (az - z) * dx) / det
        if 0 <= t < first and -0.001 <= u <= 1.001:
            first = t
    return first


def door_place(own, wall, along, width, depth):
    """where the room builder puts a door's mark (its `place`) -> x, z, the way into the room, how far short of the outer wall it is"""
    # (the stage's own axes here, half a turn from the Room Maker's: its back wall is at the greater z)
    ox, oz = {'left': (-1, 0), 'right': (1, 0), 'back': (0, 1), 'front': (0, -1)}[wall]
    a = along * 10 * (1 if wall in ('back', 'left') else -1)
    x, z, far = (0, a, width * 5) if ox else (a, 0, depth * 5)
    reach = max(first_hit(own, x, z, ox * far, oz * far) * far - 8, 0)
    return x + ox * reach, z + oz * reach, -ox, -oz, far - 8 - reach


def door_fits(lines, place, width, depth, more=0.0):
    """whether eight find room in front of a door there (the room builder's own test; `more`: that much further from everything)"""
    px, pz, ix, iz, _ = place
    hw, hd, at = width * 5, depth * 5, []

    def fits(x, z):
        if abs(x) > hw - 9 or abs(z) > hd - 9 or any((o[0] - x) ** 2 + (o[1] - z) ** 2 < (10 + more) ** 2 for o in at):
            return False
        for ax, az, bx, bz in lines:
            dx, dz = bx - ax, bz - az
            d = dx * dx + dz * dz
            k = max(0.0, min(1.0, ((x - ax) * dx + (z - az) * dz) / d)) if d else 0.0
            if (x - ax - k * dx) ** 2 + (z - az - k * dz) ** 2 < (7 + more) ** 2:
                return False
        return first_hit(lines, px, pz, x - px, z - pz) >= 1

    def spot(across, into):
        return px - iz * across + ix * into, pz + ix * across + iz * into
    for q in SPOTS:
        best = spot(*q)
        if not fits(*best):
            near = sorted(((across - q[0]) ** 2 + (into - q[1]) ** 2, across, into) for across in range(-60, 61, 3) for into in range(14, 91, 3))
            best = next((spot(a, i) for _, a, i in near if fits(*spot(a, i))), None)
            if best is None:
                return False
        at.append(best)
    return True


def door_spot(above, wall, along, width, depth, open_end=False):
    """the place nearest to `along` (within a metre) where a door has room for eight -> it, or None"""
    own, lines = above
    least = 0 if open_end else door_place(own, wall, along, width, depth)[4]
    for n in range(11):
        for s in ((1, -1) if n else (1,)):
            at = round(along + s * n * 0.1, 2)
            place = door_place(own, wall, at, width, depth)
            # (not a place that only just works)
            if place[4] <= least + 5 and all(door_fits(lines, door_place(own, wall, at + q, width, depth), width, depth, more)
                                             for q in (0, -0.03, 0.03) for more in (0.02, -0.02, 0.3)):
                return at
    return None


def things(tris, room):
    """the walls of what stands free in a room: groups that hold together -> [(x0, x1, z0, z1, their triangles)], the smallest first"""
    group = []
    for t in tris:
        corners, mine = {tuple(round(c) for c in v) for v in t}, [t]
        for g in [g for g in group if g[0] & corners]:
            corners |= g[0]
            mine += g[1]
            group.remove(g)
        group.append((corners, mine))
    out = []
    for corners, mine in group:
        b = (min(c[0] for c in corners), max(c[0] for c in corners), min(c[2] for c in corners), max(c[2] for c in corners))
        if b[1] - b[0] < 0.6 * (room[1] - room[0]) and b[3] - b[2] < 0.6 * (room[3] - room[2]):
            out.append(b + (mine,))
    return sorted(out, key=lambda b: (b[1] - b[0]) * (b[3] - b[2]))


def without(meshes, box):
    """the meshes without what stands in `box` (x0, x1, z0, z1): their loose pieces that lie in it, below the lamps"""
    out = []
    for m in meshes:
        up, seen = list(range(len(m.verts))), {}

        def top(a):
            while up[a] != a:
                up[a] = up[up[a]]
                a = up[a]
            return a
        for q, v in enumerate(m.verts):
            up[top(q)] = top(seen.setdefault(tuple(round(c) for c in v[:3]), q))
        for a, b, c in m.tris:
            up[top(a)] = top(b)
            up[top(b)] = top(c)
        size = {}
        for t in m.tris:
            for q in t:
                v, b = m.verts[q], size.setdefault(top(q), [1e9, -1e9, 1e9, -1e9, -1e9])
                b[:] = min(b[0], v[0]), max(b[1], v[0]), min(b[2], v[2]), max(b[3], v[2]), max(b[4], v[1])
        gone = {g for g, b in size.items() if b[0] > box[0] - 15 and b[1] < box[1] + 15 and b[2] > box[2] - 15 and b[3] < box[3] + 15 and b[4] > -200}
        tris = [t for t in m.tris if top(t[0]) not in gone]
        if len(tris) == len(m.tris):
            out.append(m)
        elif tris:
            used = {v: q for q, v in enumerate(sorted({v for t in tris for v in t}))}
            c = Mesh()
            c.__dict__.update(m.__dict__)
            c.verts, c.shade, c.uvs = ([lst[v] for v in used] for lst in (m.verts, m.shade, m.uvs))
            c.tris = [tuple(used[v] for v in t) for t in tris]
            out.append(c)
    return out


def project(entries, folder, title, author, mod_id):
    """the stage as a Room Maker project in `folder` -> rooms.txt's path"""
    models, pictures = {}, {}
    for k, b in sorted(entries.items()):
        if k >= 400 and k not in (400, 401, 996, 998):
            continue
        r = unpack(b)
        if k < 400 and r[:4] == b'JBOY':
            name, ms = read_model(r)
            ms = [m for m in ms if m.tris]
            if ms and name.lower() not in LEFT_OUT:
                models[k] = (name, ms)
        elif k in (400, 401):
            pictures.update(read_pictures(r))
    boxes = {}
    for name, ms in models.values():
        n = name.lower()
        if n.startswith('locker_') and n.endswith('_floor'):
            boxes['lockers_' + n[7]] = bounds(ms)
        elif n == 'floor_s':
            boxes['corridor'] = bounds(ms)
    old = 'corridor' not in boxes and len(boxes) == 3
    if old:
        boxes['corridor'] = CORRIDOR
    if set(boxes) != {'corridor', 'lockers_a', 'lockers_b', 'lockers_c'} or 996 not in entries or 998 not in entries:
        raise NotThis('this backstage is laid out in another way than the ones this tool knows')
    parts = {p: [] for p in PARTS}
    for name, ms in models.values():
        b = bounds(ms)
        parts[part_of(name, ((b[0] + b[1]) / 2, (b[2] + b[3]) / 2), boxes)] += ms
    inner, outer = read_walls(unpack(entries[996])), read_walls(unpack(entries[998]))
    if old:
        parts['hall'], parts['corridor'] = cut(parts['hall'], CORRIDOR)
        x0, x1, z0, z1 = CORRIDOR
        # (the hall's closed line ends at the corridor's mouth, as the newer games' does)
        inner = [t for t in inner if not (sum(v[0] for v in t) / 3 < x1 and z0 < sum(v[2] for v in t) / 3 < z1)]
        inner += [t for t in box_walls(x1, x1 + 1, z0, z1) if all(v[0] == x1 for v in t)]
    split = 2640.0   # (where the hall opens into the car park)
    whole = [v for t in inner for v in t]
    area = {   # x0, x1, z0, z1: what a man can reach
        'hall': (min(v[0] for v in whole), split, min(v[2] for v in whole if v[0] < split - 100), max(v[2] for v in whole)),
        'parking': (split, max(v[0] for v in whole), min(v[2] for v in whole if v[0] > split), max(v[2] for v in whole if v[0] > split + 100)),
        **boxes}
    walls = {}
    for p, (x0, x1, z0, z1) in area.items():
        if p in ('hall', 'parking'):
            # (both sets: 996 closes the hall's side doors, 998 has what stands in it)
            walls[p] = [t for t in inner + outer if x0 - 5 <= sum(v[0] for v in t) / 3 <= x1 + 5 and
                        (p == 'parking' or not any(b[0] + 20 < sum(v[0] for v in t) / 3 < b[1] - 20 and b[2] + 5 < sum(v[2] for v in t) / 3 < b[3] - 5
                                                   for b in boxes.values()))]
        else:
            own = [t for t in outer if all(x0 - 10 <= v[0] <= x1 + 10 and z0 - 10 <= v[2] <= z1 + 10 for v in t)]
            walls[p] = box_walls(x0, x1, z0, z1) + (own if len(own) > 16 else furniture(parts[p], area[p]) if p != 'corridor' else [])
    os.makedirs(folder, exist_ok=True)
    mid, size = {}, {}
    text = '[world]\nid=%s\nname=%s\nauthor=%s\nversion=1.0\nrow=%s\n' % (mod_id, title, author, title)
    for p in PARTS:
        x0, x1, z0, z1 = area[p]
        mid[p] = ((x0 + x1) / 2, (z0 + z1) / 2)
        size[p] = (max(8.0, min(60.0, (x1 - x0) / 100)), max(8.0, min(32.0, (z1 - z0) / 100)))
    # (a locker room is 5 m wide and the game keeps a man 70 cm from everything: where eight can't come in, the smallest thing that
    # makes room for them is left out, drawn and solid)
    taken = []
    for p, wall, at in (('lockers_a', 'right', -(136 - mid['lockers_a'][1])), ('lockers_b', 'front', 305 + mid['lockers_b'][0]),
                        ('lockers_c', 'back', -714 - mid['lockers_c'][0])):
        def spot(tris):
            return door_spot(from_above(tris, mid[p], *size[p]), wall, at / 100, *size[p])
        # (the game's own line round what can be reached first; where that is too tight for eight, what really stands in the room)
        for tris in (walls[p], box_walls(*boxes[p]) + furniture(parts[p], area[p])):
            loose = things(tris[8:], boxes[p])   # (the first 8: the room's own four walls)
            for few in [()] + [(b,) for b in loose] + list(itertools.combinations(loose, 2)):
                gone = {id(t) for b in few for t in b[4]}
                left = [t for t in tris if id(t) not in gone]
                if spot(left) is not None:
                    break
            else:
                continue
            walls[p] = left
            for b in few:
                parts[p] = without(parts[p], b)
                taken.append('%s: a thing of %.1f x %.1f m that stood where people come in' % (NAMES[p], (b[1] - b[0]) / 100, (b[3] - b[2]) / 100))
            break
    shiny = {m.picture.lower() for _, ms in models.values() for m in ms if m.shiny}   # (their alpha is shine, wherever they are used)
    # the start: the place nearest to the hall's middle where the room builder's 2, 3, 4 and 6 men all stand free, 10 cm to spare
    hx, hz = mid['hall']
    x0, x1, z0, z1 = area['hall']
    lines = from_above(walls['hall'], mid['hall'], *size['hall'])[1]
    ring = [(-12, 0), (12, 0)] + [(18 * math.sin(q * 2 * math.pi / 3), 18 * math.cos(q * 2 * math.pi / 3)) for q in range(3)]
    ring += [(a, b) for a in (-16, 16) for b in (-14, 14)] + [(a, b * 19) for a in (-18, 18) for b in (-1, 0, 1)]

    def free(x, z):
        for ax, az, bx, bz in lines:
            dx, dz = bx - ax, bz - az
            d = dx * dx + dz * dz
            for q in [(0, 0)] + ring:
                a, b = x + q[0] - ax, z + q[1] - az
                t = max(0.0, min(1.0, (a * dx + b * dz) / d)) if d else 0.0
                if (a - t * dx) ** 2 + (b - t * dz) ** 2 < 64:
                    return False
        return all(first_hit(lines, x, z, *q) >= 1 for q in ring)   # (and nobody behind a wall)
    wide, deep = int((x1 - x0) / 80), int((z1 - z0) / 80)
    places = sorted(((dx * dx + dz * dz, dx, dz) for dx in range(-wide, wide + 1) for dz in range(-deep, deep + 1)))
    best = next(((0, dx * 40, dz * 40) for _, dx, dz in places
                 if inside(inner, hx + dx * 40 + 0.5, hz + dz * 40, x1) and free(dx * 4, dz * 4)), (0, 0, 0))
    text += 'start=%.2f,%.2f\n' % (best[1] / 100, best[2] / 100)
    for p in PARTS:
        meshes = parts[p] + [m for q in ALSO.get(p, ()) for m in parts[q]]
        own = os.path.join(folder, p)   # (a folder each: the Room Maker takes along all the pictures beside a model)
        os.makedirs(own, exist_ok=True)
        write_obj(os.path.join(own, p + '.obj'), meshes, pictures, own, mid[p], set(), shiny)
        write_walls(os.path.join(own, p + '_walls.obj'), walls[p], mid[p])
        text += '\n[room]\nname=%s\nwidth=%.2f\ndepth=%.2f\nheight=%g\nmodel=%s/%s.obj\nsolid=%s/%s_walls.obj\n' % (
            NAMES[p], size[p][0], size[p][1], 7 if p in ('hall', 'parking') else 3, p, p, p, p)
    # the doors: where theirs are drawn (the models Door02 and Door_s, the same in all three games)
    k = {p: PARTS.index(p) + 1 for p in PARTS}
    above = {p: from_above(walls[p], mid[p], *size[p]) for p in PARTS}

    def door(a, wa, xa, za, b, wb, xb, zb):
        def end(p, wall, x, z):
            along = {'back': (x - mid[p][0]), 'front': -(x - mid[p][0]), 'right': -(z - mid[p][1]), 'left': (z - mid[p][1])}[wall] / 100
            # (the nearest place to theirs where the room builder's way to the wall is the same and eight people fit: in WWE '13 a
            # slanted wall stands between the hall's middle and the car park's opening)
            better = door_spot(above[p], wall, along, *size[p], open_end=(p, wall) == ('hall', 'right'))
            along = along if better is None else better
            return '%d,%s,%.2f' % (k[p], wall, along)
        return '\n[door]\nfrom=%s\nto=%s\ndraw=0\n' % (end(a, wa, xa, za), end(b, wb, xb, zb))
    lz = (boxes['corridor'][2] + boxes['corridor'][3]) / 2
    text += door('hall', 'left', 0, lz, 'corridor', 'right', 0, lz)
    text += door('hall', 'left', 0, 136, 'lockers_a', 'right', 0, 136)
    text += door('corridor', 'back', -305, 0, 'lockers_b', 'front', -305, 0)
    text += door('corridor', 'front', -714, 0, 'lockers_c', 'back', -714, 0)
    text += door('hall', 'right', 0, -2440, 'parking', 'left', 0, -2440)
    path = os.path.join(folder, 'rooms.txt')
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)
    project.taken = taken
    return path


def inside(tris, x, z, far):
    """whether a place is within the closed line of walls: an odd number of them between it and the outside"""
    n = set()
    for t in tris:
        a, b = max(((t[i], t[j]) for i, j in ((0, 1), (1, 2), (2, 0))), key=lambda p: (p[0][0] - p[1][0]) ** 2 + (p[0][2] - p[1][2]) ** 2)
        if (a[0] > x) != (b[0] > x):
            cz = a[2] + (b[2] - a[2]) * (x - a[0]) / (b[0] - a[0])
            if cz < z:
                n.add(round(cz))
    return len(n) % 2 == 1 and x < far


def items(disc):
    """the rows of `list`"""
    out = []
    for key, name in FILES.items():
        if disc.exists('pac/bg/%s.pac' % key):
            out.append({'key': key, 'name': name, 'status': 'ready', 'size': disc.size('pac/bg/%s.pac' % key),
                        'about': 'BETA - the hall, the corridor, three locker rooms and a corner of the car park in one: walk to a door and press A '
                                 '(for about 5 seconds after you arrive no door answers). Played once: WWE \'13\'s second backstage, '
                                 'through seven doors; the others not yet',
                        'beta': True})
    return out


def convert(disc, game, item, out, pac, name, mod_id, progress):
    """-> the report. The project stays beside the mod's own files (rooms/): it opens in the Room Maker."""
    import wwe13_entrance as WE
    if item not in FILES or not disc.exists('pac/bg/%s.pac' % item):
        raise NotThis('no %s on this disc' % item)
    svrmod = WE.find_svrmod(None)
    progress(3, 'reading the disc')
    entries = stage(disc.read('pac/bg/%s.pac' % item), svrmod)
    title = name or '%s (%s)' % (FILES[item], GAMES[game])
    mod_id = mod_id or re.sub(r'[^A-Za-z0-9_]', '_', os.path.basename(out.rstrip('/\\')))
    folder = os.path.join(os.path.dirname(os.path.abspath(out)), os.path.basename(out.rstrip('/\\')) + '_project')
    progress(15, 'taking the rooms apart')
    rooms = project(entries, folder, title, GAMES[game], mod_id)
    progress(50, 'building the rooms')
    flags = 0x00000040 | 0x08000000 if os.name == 'nt' else 0   # (idle priority, no window)
    r = subprocess.run([svrmod, 'room-build', rooms, pac, out], capture_output=True, text=True, encoding='utf-8', errors='replace', creationflags=flags)
    said = [l for l in r.stdout.splitlines() if l.strip()]
    if r.returncode or not os.path.isfile(os.path.join(out, 'manifest.txt')):
        raise RuntimeError('; '.join(l[7:] for l in said if l.startswith('error: ')) or (r.stderr or 'the room builder stopped').strip()[:300])
    progress(100, 'done')
    return {'ok': True, 'out': out, 'opens': 'backstage', 'name': title, 'id': mod_id, 'project': rooms, 'files': sorted(os.listdir(out)),
            'warnings': [l[9:] for l in said if l.startswith('warning: ')], 'dropped': ["what the other game's code moves: its cars and swinging doors"] + project.taken,
            'notes': [l for l in said if not l.startswith(('warning: ', 'error: '))] + ['the rooms open in the Room Maker: %s' % rooms]}
