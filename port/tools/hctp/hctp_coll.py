"""An HCTP room's collision made to hold in SvR2011: walls a wrestler reaches from behind get a second face.

2011's stage collision (sub_821E5910, re_fighter_2011.md 4.5) pushes a body sphere out of a triangle only on its
front side (the record's local -y); a sphere that gets within half its radius behind a face is snapped to the front,
i.e. through the wall. HCTP's rooms have thin walls (partitions, panels, the cage, the breakable wall, single-plane
prop shapes) that a wrestler reaches from both sides. Such a face gets a double: turned round, set SLAB (3) behind
it, same attribute byte (behind()). A room face only its back side can be reached from is turned round (none in
rooms 30-36 as converted: listed when there are).

Which side can be reached, for a wall face (|front y| < 0.3, at least LOW (6) tall, not a step face - byte 2 = 1),
from 4 units in front of it and 4 behind, at its own height:
- a face that comes down to the ground (foot below y -8): the ground walk reaches the place (4, 8 or 12 out) - a
  1-unit grid over the room, from its most open cell, its 50000.txt points on the ground and EXTRA_SEEDS (room 30's
  cage), bounded by the room's own walls (not by props: a fence or a drum that falls opens the ground behind it);
  but a closed solid right behind the face (a pole, a box: most of 8 horizontal rays meet a face's back first) is no
  place, nor is a place behind a prop's face inside that prop's own box (a crate, a car's body: a box open on a
  side), nor one where the first face straight behind it (within 12) shows its back - a slab that already has a
  face each way (room 30's cage panels); a solid in front of a face counts as reachable (a prop that may fall or go);
- higher up: a floor under the place puts the face at a standing wrestler's body (floor y - 18 < foot, top < floor
  y - 2), and the place is not inside a closed solid.
Both sides -> double; a coplanar half of a doubled quad is doubled with it. Only the back (on the ground, room faces)
-> turn. Floors, ceilings, slopes, kerbs: never touched.

    py hctp_coll.py <HCTP stage folder> [room]       -> the room's faces doubled / turned, and why
"""
import os
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # (its own folder: the embeddable Python doesn't add it)
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import svr08_stage as s8  # noqa: E402

BACK = 4.0          # (the probe behind a face)
BODY = 18.0         # (a standing wrestler's height: a face lower than the floor - 18 .. above it touches him)
RAY = 40.0
RAYS = 8


def front(r):
    """the face's front normal (the side a body sphere is pushed to), world"""
    n = -np.asarray(r[:16]).reshape(4, 4)[:3, 1]
    return n / (np.linalg.norm(n) or 1.0)


SLAB = 3.0          # (a double sits this far behind the face it doubles: see behind())


def behind(r):
    """the double of a face: turned round and set SLAB behind it. In one plane the two faces' snap zones (half a
    radius behind each) overlap and the one the game happens to test first decides - from the back a step of half
    a radius crossed. SLAB apart, a sphere coming from either side meets the face turned to it first, a step has
    to be SLAB + half a radius long to cross from behind (1.5 radii from the front, as for any face), and the snap
    zones of the two still meet inside the slab: nobody is held between them."""
    n = front(r)
    return s8.hmd_move(turned(r), np.eye(3), -n * SLAB)


def turned(r):
    """the same triangle facing the other way (its local y turned round; corners and x range unchanged)"""
    q = np.array(r, dtype=np.float64).copy()
    M = q[:16].reshape(4, 4).copy()
    M[:3, 1] = -M[:3, 1]
    M[3, 1] = -M[3, 1]
    q[:16] = M.flatten()
    return q


def _floors(C, N):
    """floor triangles (front up: y down, so front y < -0.7): corners and per-triangle 2D helpers"""
    k = np.where(N[:, 1] < -0.7)[0]
    return k


def _floor_heights(px, pz, C, fl):
    """heights (y) of the floors under (px, pz)"""
    out = []
    for k in fl:
        a, b, c = C[k][:, [0, 2]]
        v0, v1, v2 = c - a, b - a, np.array([px, pz]) - a
        d00, d01, d11, d20, d21 = v0 @ v0, v0 @ v1, v1 @ v1, v2 @ v0, v2 @ v1
        den = d00 * d11 - d01 * d01
        if abs(den) < 1e-9:
            continue
        u = (d11 * d20 - d01 * d21) / den
        v = (d00 * d21 - d01 * d20) / den
        if u >= -1e-6 and v >= -1e-6 and u + v <= 1 + 1e-6:
            out.append(float(C[k][0, 1] + u * (C[k][2, 1] - C[k][0, 1]) + v * (C[k][1, 1] - C[k][0, 1])))
    return out


def _ray_first(o, d, C, N, walls):
    """the first wall face a horizontal ray from o meets within RAY: (distance, its front normal) or None"""
    best = None
    for k in walls:
        a, b, c = C[k]
        e1, e2 = b - a, c - a
        p = np.cross(d, e2)
        det = e1 @ p
        if abs(det) < 1e-9:
            continue
        s = o - a
        u = (s @ p) / det
        if u < 0 or u > 1:
            continue
        q = np.cross(s, e1)
        v = (d @ q) / det
        if v < 0 or u + v > 1:
            continue
        t = (e2 @ q) / det
        if 0.01 < t < RAY and (best is None or t < best[0]):
            best = (t, N[k])
    return best


def _inside(o, C, N, walls):
    """o is inside a closed solid: most horizontal rays from it meet the back of a face first"""
    n_in = 0
    for j in range(RAYS):
        d = np.array([np.sin(2 * np.pi * j / RAYS), 0.0, np.cos(2 * np.pi * j / RAYS)])
        hit = _ray_first(o, d, C, N, walls)
        if hit and hit[1] @ d > 0:     # (its front faces away from the probe: the probe is behind it)
            n_in += 1
    return n_in > RAYS // 2


GRID = 1.0          # (the ground grid's step)
WALL_BAND = 0.75    # (cells this close to a wall's foot are the wall)
LOW = 6.0           # (a face lower than this is a kerb: walked over, never doubled, no barrier on the grid)


def ground_reach(C, N, seeds, barriers=None):
    """-> (x0, z0, reached[z, x]): the ground (y 0 and floors within 6 of it) a wrestler walks to from the seeds,
    walls that come down to the ground and stand at least LOW tall in the way"""
    x0, x1 = C[:, :, 0].min() - 12, C[:, :, 0].max() + 12
    z0, z1 = C[:, :, 2].min() - 12, C[:, :, 2].max() + 12
    nx, nz = int((x1 - x0) / GRID) + 1, int((z1 - z0) / GRID) + 1
    X, Z = np.meshgrid(x0 + GRID * np.arange(nx), z0 + GRID * np.arange(nz))
    free = np.ones((nz, nx), bool)
    for k in (range(len(C)) if barriers is None else barriers):
        c = C[k]
        if abs(N[k][1]) >= 0.3 or c[:, 1].max() < -8 or c[:, 1].max() - c[:, 1].min() < LOW:
            continue
        for a, b in ((0, 1), (1, 2), (2, 0)):
            n = max(1, int(np.hypot(*(c[b] - c[a])[[0, 2]]) / 0.5))
            for t in np.linspace(0, 1, n + 1):
                q = c[a] + (c[b] - c[a]) * t
                i0, i1 = int((q[2] - z0 - WALL_BAND) / GRID), int((q[2] - z0 + WALL_BAND) / GRID) + 1
                j0, j1 = int((q[0] - x0 - WALL_BAND) / GRID), int((q[0] - x0 + WALL_BAND) / GRID) + 1
                free[max(0, i0):i1 + 1, max(0, j0):j1 + 1] &= np.hypot(
                    X[max(0, i0):i1 + 1, max(0, j0):j1 + 1] - q[0], Z[max(0, i0):i1 + 1, max(0, j0):j1 + 1] - q[2]) > WALL_BAND
    # (the ground stops 1 short of the collision's extent: a doorway does not lead round the room's outside)
    free &= (X > x0 + 13) & (X < x1 - 13) & (Z > z0 + 13) & (Z < z1 - 13)
    seen = np.zeros_like(free)
    stack = []
    # (and the most open ground cell: the room's own floor - a gate point can sit in the doorway, outside)
    dist = np.where(free, -1, 0)
    q = list(zip(*np.nonzero(~free)))
    q += [(i, j) for i in range(nz) for j in (0, nx - 1) if free[i, j]] + [(i, j) for j in range(nx) for i in (0, nz - 1) if free[i, j]]
    for i, j in q:
        dist[i, j] = 0
    h = 0
    while h < len(q):
        i, j = q[h]
        h += 1
        for a, b in ((i + 1, j), (i - 1, j), (i, j + 1), (i, j - 1)):
            if 0 <= a < nz and 0 <= b < nx and dist[a, b] < 0:
                dist[a, b] = dist[i, j] + 1
                q.append((a, b))
    i, j = np.unravel_index(int(np.argmax(dist)), dist.shape)
    seeds = [(x0 + GRID * j, z0 + GRID * i)] + list(seeds)
    for sx, sz in seeds:
        i, j = int(round((sz - z0) / GRID)), int(round((sx - x0) / GRID))
        if 0 <= i < nz and 0 <= j < nx and free[i, j] and not seen[i, j]:
            seen[i, j] = True
            stack.append((i, j))
    while stack:
        i, j = stack.pop()
        for di, dj in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            a, b = i + di, j + dj
            if 0 <= a < nz and 0 <= b < nx and free[a, b] and not seen[a, b]:
                seen[a, b] = True
                stack.append((a, b))
    return x0, z0, seen


def _reached(g, x, z):
    x0, z0, seen = g
    i, j = int(round((z - z0) / GRID)), int(round((x - x0) / GRID))
    return 0 <= i < seen.shape[0] and 0 <= j < seen.shape[1] and bool(seen[i, j])


def classify(recs, seeds, n_room=None, owner=None):
    """-> {face index: ('double' | 'turn', reason)}. A wall face (|front y| < 0.3, at least LOW tall, not a step face)
    is looked at from 4 units in front and 4 behind, at its own height: on the ground (a face that comes down to
    it) the place counts when the ground walk from the seeds reaches it; higher up when a floor there puts the face
    at a standing wrestler's body (and the place is not inside a closed solid: at most half of 8 rays from it hit the
    back of a face first). Both sides -> double; only the back -> turn round (it faced into the solid)."""
    C = np.array([s8.tri_corners(np.asarray(r)) for r in recs])
    N = np.array([front(r) for r in recs])
    fl = _floors(C, N)
    walls = [k for k in range(len(recs)) if abs(N[k][1]) < 0.7]
    seeds = [q for q in seeds if not _inside(np.array([q[0], -5.0, q[1]]), C, N, walls)]   # (a spot under a solid)
    # (the room's own walls bound the walk; props don't - a fence or a drum that falls opens the ground behind it,
    # and a prop's closed box is told by the solid test below)
    g = ground_reach(C, N, seeds, range(n_room) if n_room is not None else None)
    # (a prop's own box: a place inside it, behind one of its faces, is the prop - a crate, a car's body - even when
    # the box is open on a side and the ray test misses it)
    boxes = {}
    if owner is not None:
        for k, o in enumerate(owner):
            if o >= 0:
                lo, hi = C[k].min(0), C[k].max(0)
                b = boxes.get(o)
                boxes[o] = (np.minimum(b[0], lo), np.maximum(b[1], hi)) if b else (lo, hi)
    out = {}
    for k in walls:
        n = N[k]
        box = boxes.get(owner[k]) if owner is not None and owner[k] >= 0 else None
        top, bottom = C[k][:, 1].min(), C[k][:, 1].max()
        if abs(n[1]) >= 0.3 or bottom - top < LOW or (attr(recs[k]) >> 16) & 0xFF == 1:
            continue
        h = np.array([n[0], 0.0, n[2]])
        h /= np.linalg.norm(h) or 1.0
        c = C[k].mean(0)

        def inside(o):
            return _inside(o, C, N, walls)

        def side(s):
            p = c + s * h * BACK
            if s < 0 and box is not None and box[0][0] + 0.5 < p[0] < box[1][0] - 0.5 and \
                    box[0][2] + 0.5 < p[2] < box[1][2] - 0.5:
                return 'solid'
            if s < 0:   # (the first face straight behind it shows its back: a slab, already a face each way)
                hit = _ray_first(c - h * 0.05, -h, C, N, walls)
                if hit and hit[0] < 3 * BACK and hit[1] @ (-h) > 0:
                    return 'solid'
            if bottom > -8:
                if inside(np.array([p[0], float(np.clip((top + bottom) / 2, -15.0, -3.0)), p[2]])):
                    return 'solid'    # (a solid right behind it: a pole, a box)
                if any(_reached(g, *(c + s * h * b)[[0, 2]]) for b in (BACK, 2 * BACK, 3 * BACK)):
                    return 'ground'
            ys = [y for y in _floor_heights(p[0], p[2], C, fl) if y - BODY < bottom and top < y - 2.0 and y < -6]
            if not ys:
                return None
            y = min(ys, key=lambda v: abs(v - bottom))
            return None if inside(np.array([p[0], min(y - 5.0, (top + bottom) / 2), p[2]])) else 'floor y %.1f' % y
        f, b = side(1.0), side(-1.0)
        if b in (None, 'solid'):
            continue
        if f == 'solid':          # (a prop in front of it, which may fall or go: both ways)
            out[k] = ('double', 'front: a solid (may go), back: %s' % b)
        elif f:
            out[k] = ('double', 'front: %s, back: %s' % (f, b))
        elif b == 'ground' and (n_room is None or k < n_room):
            # (only the room's own faces on the ground: a prop's box stays as authored, and a face over an upper
            # floor facing the drop may be HCTP's push off the ledge)
            out[k] = ('turn', 'back: %s, front: nothing' % b)
    # the other half of a doubled quad (same plane, a shared edge) is doubled too: its own probes can land in a prop
    keyc = [{tuple(np.round(q, 1)) for q in C[k]} for k in range(len(recs))]
    for k in list(out):
        if out[k][0] != 'double':
            continue
        for j in walls:
            if j not in out and len(keyc[k] & keyc[j]) >= 2 and N[k] @ N[j] > 0.999 and \
                    abs((C[j][0] - C[k][0]) @ N[k]) < 0.05:
                out[j] = ('double', 'the other half of %d' % k)
    return out


# ground a wrestler reaches that no wall walk leads to (HCTP coordinates): room 30's mini cage, entered by falling
# through its roof or being shut in (re_hctp_rules.md 1.5: x 20..70, z 20..60 is "inside")
EXTRA_SEEDS = {30: [(45.0, 40.0)]}


def seeds_of(stage, plist=()):
    """places a wrestler stands in the room: its 50000.txt points (weapons, gates) on the ground and EXTRA_SEEDS -
    HCTP coordinates"""
    import re
    out = list(EXTRA_SEEDS.get(int(os.path.basename(os.path.normpath(stage))[-2:]), []))
    for line in open(os.path.join(stage, '50000.txt'), 'rb').read().decode('shift_jis', 'replace').splitlines():
        m = re.match(r'\s*\{\s*\d+\s*,\s*\d+\s*,\s*\(([^)]*)\)', line.split('//')[0])
        if m:
            p = [float(v) for v in m.group(1).split(',')]
            if abs(p[1]) < 6:
                out.append((p[0], p[2]))
    return out


def fix(room_recs, lists, seeds):
    """-> (room records with turned faces turned and the doubles after them, prop lists with their doubles at their
    end, report lines)"""
    recs = list(room_recs) + [r for lst in lists for r in lst]
    if not seeds:
        C = np.array([s8.tri_corners(np.asarray(r)) for r in recs])
        seeds = [((C[:, :, 0].min() + C[:, :, 0].max()) / 2, (C[:, :, 2].min() + C[:, :, 2].max()) / 2)]
    owner = [-1] * len(room_recs) + [i for i, lst in enumerate(lists) for _ in lst]
    cl = classify(recs, seeds, len(room_recs), owner)
    new_room = [turned(r) if cl.get(k, ('',))[0] == 'turn' else r for k, r in enumerate(room_recs)]
    new_room += [behind(room_recs[k]) for k in sorted(cl) if k < len(room_recs) and cl[k][0] == 'double']
    new_lists = []
    at = len(room_recs)
    for i, lst in enumerate(lists):
        cur = [turned(r) if cl.get(at + j, ('',))[0] == 'turn' else r for j, r in enumerate(lst)]
        cur += [behind(lst[j]) for j in range(len(lst)) if cl.get(at + j, ('',))[0] == 'double']
        new_lists.append(cur)
        at += len(lst)
    rep = []
    for k in sorted(cl):
        cc = s8.tri_corners(np.asarray(recs[k]))
        rep.append('%s %s %d attr %#08x at (%.1f, %.1f, %.1f): %s' % (
            cl[k][0], 'room' if owner[k] < 0 else 'prop %d' % owner[k], k, attr(recs[k]),
            np.mean([q[0] for q in cc]), np.mean([q[1] for q in cc]), np.mean([q[2] for q in cc]), cl[k][1]))
    return new_room, new_lists, rep


def attr(r):
    return struct.unpack('<I', struct.pack('<f', float(r[23])))[0]


if __name__ == '__main__':
    import hctp_props
    stage = sys.argv[1]
    room = int(sys.argv[2]) if len(sys.argv) > 2 else int(os.path.basename(os.path.normpath(stage))[-2:])
    room_recs = s8.hmd_read(open(os.path.join(stage, '00999.hmd'), 'rb').read())
    plist = hctp_props.props(stage, room)
    lists = hctp_props.world_collision_lists(stage, plist)
    nr, nl, rep = fix(room_recs, lists, seeds_of(stage))
    nd = sum(1 for l in rep if l.startswith('double'))
    print(f'room {room}: {len(room_recs) + sum(map(len, lists))} faces ({len(room_recs)} room), {nd} doubled, '
          f'{len(rep) - nd} turned')
    print('\n'.join('  ' + l for l in rep))
