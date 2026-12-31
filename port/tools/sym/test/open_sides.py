"""How far can a man get INTO what is drawn? Every prop and every piece of the room's own model, against what is solid: triangles, `solid` balls,
SYM's round posts (`sympost`), the code's own box round Plaza B's vehicles (vehicles.cpp) and its two circles in a shopping cart nobody pushes (rides.cpp PushFromCart).
No game; reads finished mods, SYM's and HCTP's.

    py open_sides.py <mods folder> <mod>[:<room>] .. [--turned] [--all] [--csv <file>]

A man here: a circle of 3 round his place (as the code parts him from a ball, and from walls). He walks everywhere the floor lets him (steps up to 3.2)
from the room's gates, starts and weapons. "in" = how deep that circle gets into the drawn thing at 2.5 to 12 above his floor (over the foot, to the hip):
3 = his middle stands on its edge, more = inside. Sides are the prop's own, before its yaw: back -z, front +z, left -x, right +x. "floor" = the free way for his
middle from that side straight out (a man needs 6 between two solid things: less is a place to get stuck in, 0 = nobody gets there).
Walls count from both sides here, in the game from their front only: a wall that lets a man through from behind is NOT found (hctp_coll.py's subject).
--turned: the `solid` balls of a prop as the converter should have written them (root bone, 25 Dec), for a set made before.
"""
import quiet  # noqa: F401  (ends here while hctp-baseline measures)
import collections
import math
import os
import re
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, '..', '..', 'hctp'), os.path.join(HERE, '..', '..', 'hctp', 'test'), os.path.join(HERE, '..', '..')):
    sys.path.insert(0, os.path.abspath(p))
import jboy  # noqa: E402
import roomdata as R  # noqa: E402

BODY, RISE, LOW, HIGH, S = 3.0, 3.2, 2.5, 12.0, 1.0


def clip(P, axis, at, below):
    """the part of a polygon with P[axis] < at (below) or > at"""
    out = []
    for a, b in zip(P, np.roll(P, -1, 0)):
        ia, ib = (a[axis] <= at) == below, (b[axis] <= at) == below
        if ia:
            out.append(a)
        if ia != ib:
            out.append(a + (b - a) * (at - a[axis]) / (b[axis] - a[axis]))
    return np.array(out)


def faces(J, by=None):
    """a model's triangles, as they are drawn; by: a dict that gets them by texture name instead"""
    if by is not None:
        for s in J.meshes:
            i = next((struct.unpack('>i', v[:4])[0] for n, t, v in s.params if n == 'texDiffuse'), -1)
            by.setdefault(J.textures[i] if 0 <= i < len(J.textures) else '-', []).append(faces(type('J', (), dict(meshes=[s]))))
        return {k: np.concatenate(v) for k, v in by.items()}
    out = []
    for s in J.meshes:
        V = np.array([v[:3] for v in s.verts], float)
        for prim, idx in s.strips:
            i = np.asarray(idx)
            out.append(V[np.stack([i[:-2], i[1:-1], i[2:]], 1)] if len(i) > 2 else np.zeros((0, 3, 3)))
    T = np.concatenate(out) if out else np.zeros((0, 3, 3))
    return T[np.abs(np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0])).sum(1) > 1e-9]


def turn(P, ry):
    c, s = math.cos(ry), math.sin(ry)
    Q = P.copy()
    Q[..., 0], Q[..., 2] = P[..., 0] * c + P[..., 2] * s, P[..., 2] * c - P[..., 0] * s
    return Q


class Room:
    def __init__(self, folder, room, turned=False):
        self.m = m = R.load_mod(folder)
        text = open(os.path.join(folder, 'hctp.txt'), encoding='utf-8', errors='replace').read().split('\n')
        at, mine = None, []
        for ln in text:                                    # (a world: the lines behind its 'room <n>')
            w = ln.split()
            if w[:1] == ['room']:
                at = int(w[1])
            elif at in (None, room) or room is None:
                mine.append(w)
        self.lines = [w for w in mine if w]
        mask = R.room_tris(m, room if len(m.rooms) > 1 else None) & np.asarray(m.valid)
        for w in self.lines:                               # (what stands there only after it broke is not solid yet)
            if w[0] == 'prop' and 'off=1' in w:
                for i in re.findall(r'\d+', next((x for x in w if x.startswith('tris=')), '')):
                    if int(i) < len(mask):
                        mask[int(i)] = False
        T, N = m.tris[mask], m.normals[mask]
        up = np.abs(N[:, 1]) >= 0.5
        self.floors, self.walls = T[up], T[~up]
        objs, placed = self.objects(folder)
        self.balls, self.props = [], []
        for w in self.lines:
            if w[0] != 'prop' or w[3].endswith('off') or not any(x.startswith('recs=') for x in w):
                continue
            pos = [float(x) for x in w[5:8]]
            if pos[1] > 500:
                continue
            for r in re.findall(r'\d+', next(x for x in w if x.startswith('recs='))):
                o = placed.get(int(r))
                if o and o['model'] in objs:
                    self.props.append((w[1], w[3], np.array(o['pos']), o['ry'], faces(objs[o['model']])))
        for w in self.lines:
            if w[0] == 'solid':
                p = next((q for q in self.lines if q[0] == 'prop' and q[1] == w[1]), None)
                v = np.array([float(x) for x in w[2:]]).reshape(-1, 4)
                if turned and p:
                    # (undo the yaw, turn by the root bone's 90 degrees, yaw again; only for the three pieces of room 132)
                    a = float(p[8])
                    v[:, :3] = turn(np.stack([v[:, 0], v[:, 1], v[:, 2]], 1), -a)
                    v[:, :3] = np.stack([v[:, 0], -np.abs(v[:, 2]), 0 * v[:, 2]], 1)
                    v[:, :3] = turn(v[:, :3], a)
                for x, y, z, r in v:
                    self.balls.append((float(p[5]) + x, float(p[6]) + y, float(p[7]) + z, r, w[1]))
        # (what only the code makes solid; missed till the evening of 25 Dec: the snow heaps of 134 and 136 looked open)
        self.posts = [(float(w[1]), float(w[2]), float(w[3])) for w in self.lines if w[0] == 'sympost']
        self.boxes = []
        for w in self.lines:
            if w[0] == 'prop' and w[1].startswith('veh_'):
                b = [float(x) for x in next(x for x in w if x.startswith('box='))[4:].split(',')]
                self.boxes.append((b[0], b[1], b[4], b[5], float(w[6])))
            elif w[0] == 'prop' and w[3] == 'pushcart':
                x, y, z, a = map(float, w[5:9])            # (7 from his place to a circle's middle, 3 before and behind the cart's)
                self.balls += [(x + s * math.sin(a), y - 4, z + s * math.cos(a), 4.0, w[1]) for s in (3, -3)]
        self.stage = [('%d %s' % (i, k), T) for i in m.models for k, T in faces(jboy.read(m.entries[i]), {}).items()]

    @staticmethod
    def objects(folder):
        import svr08_gimmick as G
        import svrfmt as f
        (h, g, t), _, pk = G.find(os.path.join(folder, 'gimmick.pac'), b'GMGB', R.manifest(folder).get('gimmick', '78H3').encode())
        sub = {i: G.unpack(b) for i, b in f.pach_read(dict(f.pach_read(pk))[0])}
        objs = {}
        for i, b in f.pach_read(sub[4]):
            u = G.unpack(b)
            if u[:4] == b'JBOY':
                objs[i] = jboy.read(u)
        W = struct.unpack(f'<{len(sub[2]) // 4}I', sub[2])
        recs = {rid: (typ, W[off:off + n]) for rid, typ, n, off in G.records(sub[0])}
        L = G.unpack(dict(f.pach_read(sub[3]))[10000])
        out = {}
        for k in range(struct.unpack_from('<I', L, 0)[0]):
            x, y, z, idx, rx, ry, rz, _ = struct.unpack_from('<3fI3fI', L, 16 + 32 * k)
            rid = idx & 0xFFFF if idx < 65536 else idx >> 17
            typ, words = recs.get(idx, recs.get(rid, (None, None)))
            if typ == 23 and words:
                out[rid] = out[idx] = dict(model=int(G.fval(words[0])), pos=(x, y, z), ry=ry)
        return objs, out

    # ---- where a man's middle can be
    def grid(self):
        A = np.concatenate([self.floors, self.walls])
        self.x0, self.z0 = np.floor(A[..., 0].min()) - 2, np.floor(A[..., 2].min()) - 2
        self.n = (int(A[..., 0].max() - self.x0) + 4, int(A[..., 2].max() - self.z0) + 4)
        self.level = collections.defaultdict(list)         # (cell -> floor heights)
        for t in self.floors:
            self.fill(t, lambda i, k, h: self.level[i, k].append(round(float(h), 1)))
        for c, v in self.level.items():
            v = sorted(set(v))
            self.level[c] = [h for q, h in enumerate(v) if not q or h - v[q - 1] > 0.5]
        if not (self.floors[..., 1] > 1).any():            # (no triangle under him: 2011's own ground at 0; not where the room goes below it)
            for i in range(self.n[0]):
                for k in range(self.n[1]):
                    if not self.level[i, k]:
                        self.level[i, k].append(0.0)
        self._wall = {}

    def fill(self, t, put):
        """put(i, k, height) for the cells whose middle lies in triangle t, seen from above"""
        (x0, y0, z0), (x1, y1, z1), (x2, y2, z2) = t
        d = (z1 - z2) * (x0 - x2) + (x2 - x1) * (z0 - z2)
        if abs(d) < 1e-9:
            return
        i0, i1 = (int(math.ceil((f(x0, x1, x2) - self.x0) / S - e)) for f, e in ((min, 0), (max, 1)))
        k0, k1 = (int(math.ceil((f(z0, z1, z2) - self.z0) / S - e)) for f, e in ((min, 0), (max, 1)))
        if i1 < i0 or k1 < k0:
            return
        X, Z = np.meshgrid(np.arange(i0, i1 + 1), np.arange(k0, k1 + 1), indexing='ij')
        x, z = X * S + self.x0, Z * S + self.z0
        a = ((z1 - z2) * (x - x2) + (x2 - x1) * (z - z2)) / d
        b = ((z2 - z0) * (x - x2) + (x0 - x2) * (z - z2)) / d
        ok = (a >= -1e-6) & (b >= -1e-6) & (a + b <= 1 + 1e-6)
        for i, k, h in zip(X[ok], Z[ok], (a * y0 + b * y1 + (1 - a - b) * y2)[ok]):
            put(int(i), int(k), h)

    def shut(self, h):
        """cells a man on a floor of this height can't have his middle in"""
        h = round(h)
        if h not in self._wall:
            G = np.zeros(self.n, bool)
            for t in self.walls[(self.walls[..., 1].min(1) <= h - 3.5) & (self.walls[..., 1].max(1) >= h - 14)]:
                P = clip(clip(t, 1, h - 3.5, True), 1, h - 14, False) if len(clip(t, 1, h - 3.5, True)) else []
                for j in range(len(P)):
                    self.near(G, P[j][[0, 2]], P[j - 1][[0, 2]], BODY - 0.05)
            for x, y, z, r, _ in self.balls:
                if y - r < h and y + r > h - 14:
                    self.near(G, np.array([x, z]), np.array([x, z]), r + BODY)
            for x, z, r in self.posts:                     # (at every height: Posts() has no test for it)
                self.near(G, np.array([x, z]), np.array([x, z]), r + BODY)
            for x0, x1, z0, z1, y in self.boxes:
                if y - 14 < h and y > h - 14:
                    i, k = np.arange(self.n[0])[:, None] * S + self.x0, np.arange(self.n[1])[None, :] * S + self.z0
                    G |= np.hypot(np.maximum(np.maximum(x0 - i, i - x1), 0), np.maximum(np.maximum(z0 - k, k - z1), 0)) < BODY
            self._wall[h] = G
        return self._wall[h]

    def near(self, G, a, b, r):
        lo, hi = np.minimum(a, b) - r, np.maximum(a, b) + r
        i0, k0 = max(0, int((lo[0] - self.x0) / S)), max(0, int((lo[1] - self.z0) / S))
        i1, k1 = min(self.n[0], int((hi[0] - self.x0) / S) + 2), min(self.n[1], int((hi[1] - self.z0) / S) + 2)
        if i1 <= i0 or k1 <= k0:
            return
        x = np.arange(i0, i1)[:, None] * S + self.x0 - a[0]
        z = np.arange(k0, k1)[None, :] * S + self.z0 - a[1]
        d = b - a
        L = float(d @ d)
        q = np.clip((x * d[0] + z * d[1]) / L, 0, 1) if L > 1e-9 else np.zeros((i1 - i0, k1 - k0))
        G[i0:i1, k0:k1] |= (x - q * d[0]) ** 2 + (z - q * d[1]) ** 2 < r * r

    def reach(self, seeds):
        seen, todo = set(), []
        for x, y, z in seeds:
            i, k = int(round((x - self.x0) / S)), int(round((z - self.z0) / S))
            got = False                                    # (only the nearest free place: 4 off may be inside a pillar)
            for a, b in sorted(((a, b) for a in range(-4, 5) for b in range(-4, 5)), key=lambda q: q[0] ** 2 + q[1] ** 2):
                for h in () if got else self.level.get((i + a, k + b), ()):
                    c = (i + a, k + b, h)
                    if abs(h - y) < 4 and c not in seen and 0 <= c[0] < self.n[0] and 0 <= c[1] < self.n[1] and not self.shut(h)[c[0], c[1]]:
                        seen.add(c)
                        todo.append(c)
                        got = True
        while todo:
            i, k, h = todo.pop()
            for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                for g in self.level.get((i + a, k + b), ()):
                    c = (i + a, k + b, g)
                    if c not in seen and abs(g - h) <= RISE and 0 <= c[0] < self.n[0] and 0 <= c[1] < self.n[1] and not self.shut(g)[c[0], c[1]]:
                        seen.add(c)
                        todo.append(c)
        return seen

    def seeds(self):
        out = []
        for k in ('start', 'starts', 'weapons', 'spawn'):
            for q in re.split(r'[;|]', self.m.manifest.get(k, '')):
                v = [float(x) for x in re.findall(r'(?<![\w.])-?\d+(?:\.\d+)?', q)]
                if len(v) >= (2 if k[:5] == 'start' else 3):
                    out.append((v[0], v[3] if len(v) > 3 else 0.0, v[1]) if k[:5] == 'start' else v[:3])      # (a start: x, z, yaw[, y])
        for w in self.lines:
            if w[0] == 'spawn':                            # (no places round doors: behind a door he is outside the room)
                out.append([float(x) for x in w[2:5]])
        return out


def drawn(room, T, h):
    """which cells the drawn triangles cover between LOW and HIGH over a floor of height h"""
    G = np.zeros(room.n, bool)
    T = T[(T[..., 1].min(1) < h - LOW) & (T[..., 1].max(1) > h - HIGH)]
    for t in T:
        P = clip(t, 1, h - LOW, True)
        P = clip(P, 1, h - HIGH, False) if len(P) else P
        for j in range(len(P)):
            room.near(G, P[j][[0, 2]], P[j - 1][[0, 2]], 0.6)
        for j in range(1, len(P) - 1):
            room.fill((P[0], P[j], P[j + 1]), lambda i, k, _: G.__setitem__((i, k), True) if 0 <= i < room.n[0] and 0 <= k < room.n[1] else None)
    return G


def into(room, G, cells):
    """[(how deep the circle of BODY gets into G, cell)] deepest first"""
    on = np.argwhere(G)
    if not len(on):
        return []
    lo, hi = on.min(0) - 4, on.max(0) + 4
    W = np.pad(G, 5)[lo[0] + 5:hi[0] + 6, lo[1] + 5:hi[1] + 6] if (lo >= -5).all() else G
    free = np.argwhere(~W) + lo
    out = []
    for c in cells:
        p = np.array(c[:2])
        if (p < lo).any() or (p > hi).any():
            continue
        if G[c[0], c[1]]:
            out.append((BODY + math.sqrt(((free - p) ** 2).sum(1).min()) * S - 0.5, c))
        else:
            d = math.sqrt(((on - p) ** 2).sum(1).min()) * S
            if d < BODY:
                out.append((BODY - d, c))
    return sorted(out, reverse=True)


SIDES = {'back': (0, -1), 'front': (0, 1), 'left': (-1, 0), 'right': (1, 0)}


def look(folder, number, turned=False):
    r = Room(folder, number, turned)
    r.grid()
    cells = r.reach(r.seeds())
    by = collections.defaultdict(list)
    for c in cells:
        by[round(c[2])].append(c)
    free = {(c[0], c[1]) for c in cells}
    rows = []
    for name, kind, pos, ry, T in r.props:
        W = turn(T, ry) + pos
        if not len(W):
            continue
        local = T[(W[..., 1].min(1) < pos[1] + 1)]
        local = T
        lo, hi = local.reshape(-1, 3).min(0), local.reshape(-1, 3).max(0)
        best = {}
        for h, cs in by.items():
            if W[..., 1].min() > h - LOW or W[..., 1].max() < h - HIGH:
                continue
            for d, c in into(r, drawn(r, W, h), cs):
                q = turn(np.array([c[0] * S + r.x0 - pos[0], 0, c[1] * S + r.z0 - pos[2]]), -ry)
                far = {'back': lo[2] - q[2], 'front': q[2] - hi[2], 'left': lo[0] - q[0], 'right': q[0] - hi[0]}
                s = max(far, key=far.get)
                if d > best.get(s, (0,))[0]:
                    best[s] = (d, c)
        balls = sum(b[4] == name for b in r.balls)
        w = next(w for w in r.lines if w[0] == 'prop' and w[1] == name)
        tris = len(re.findall(r'\d+', next((x for x in w if x.startswith('tris=')), '')))
        way = {}
        for s, (dx, dz) in SIDES.items():
            mid = np.array([(lo[0] + hi[0]) / 2 if not dx else (lo[0] if dx < 0 else hi[0]), 0, (lo[2] + hi[2]) / 2 if not dz else (lo[2] if dz < 0 else hi[2])])
            a, u = turn(mid, ry) + pos, turn(np.array([dx, 0.0, dz]), ry)
            run, best_run = 0, 0
            for q in np.arange(0, 25, 0.5):
                c = (int(round((a[0] + u[0] * q - r.x0) / S)), int(round((a[2] + u[2] * q - r.z0) / S)))
                if c in free:
                    run += 0.5
                elif run:
                    break
            way[s] = run
        rows.append(dict(name=name, kind=kind, pos=pos, size=hi - lo, best=best, way=way, by='%d balls' % balls if balls else '%d tris' % tris if tris else 'a box' if any(x.startswith('box=') for x in w) else 'NOTHING'))
    # the room's own model: places where he stands in something drawn
    spots = []
    for i, T in r.stage:
        if re.search('_add|shad|kage', i):                 # (a glow, a shadow: nothing one walks into)
            continue
        for h, cs in by.items():
            for d, c in into(r, drawn(r, T, h), cs):
                if d >= 2:
                    spots.append((d, i, c[0] * S + r.x0, h, c[1] * S + r.z0))
    spots.sort(reverse=True)
    heaps = []
    for s in spots:
        near = next((g for g in heaps if any(math.hypot(s[2] - q[2], s[4] - q[4]) < 4 for q in g)), None)
        if near:
            near.append(s)
        else:
            heaps.append([s])
    return r, len(cells), rows, heaps


def main(argv):
    turned, every = '--turned' in argv, '--all' in argv
    csv = argv[argv.index('--csv') + 1] if '--csv' in argv else None
    a = [x for i, x in enumerate(argv) if not x.startswith('--') and (not i or argv[i - 1] != '--csv')]
    out = []
    for at in a[1:]:
        mod, _, n = at.partition(':')
        r, cells, rows, heaps = look(os.path.join(a[0], mod), int(n) if n else None, turned)
        print('== %s: %d cells he can stand in, %d props, %d solid balls' % (at, cells, len(rows), len(r.balls)), flush=True)
        for w in sorted(rows, key=lambda w: -max([v[0] for v in w['best'].values()] + [0])):
            deep = max([v[0] for v in w['best'].values()] + [0])
            if deep < 1 and not every:
                continue
            print('  %-14s %-7s at %4.0f %4.0f size %3.0f x %3.0f x %3.0f %-9s in: %s | floor: %s' % (
                w['name'], w['kind'], w['pos'][0], w['pos'][2], w['size'][0], w['size'][2], w['size'][1], w['by'],
                ' '.join('%s %.1f' % (s, w['best'][s][0]) for s in SIDES if s in w['best']), ' '.join('%s %.0f' % kv for kv in w['way'].items())))
            for s, v in w['best'].items():
                out.append((at, w['name'], w['kind'], s, '%.1f' % v[0], '%.0f' % w['way'][s], w['by']))
        for g in heaps[:12 if not every else None]:
            d, i, x, h, z = g[0]
            print('  the room itself, model %s: in %.1f at %.0f %.0f %.0f, %d cells' % (i, d, x, h, z, len(g)))
            out.append((at, 'stage ' + i, 'room', '%.0f %.0f' % (x, z), '%.1f' % d, '%d cells' % len(g), ''))
    if csv:
        open(csv, 'w', encoding='utf-8').write('\n'.join(','.join(map(str, o)) for o in out))


if __name__ == '__main__':
    main(sys.argv[1:])
