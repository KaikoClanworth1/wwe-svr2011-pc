"""What SYM's gate cameras see in SYM's own stage models: py shots_void.py <SYM unpacked> [room ...]
Per gate and camera, over the frames before the fade: how much of a 16:9 picture hits no model, with the models play shows
and with the 'w' ones (drawn for move cameras only) too; which 'w' models fill the gap; frames with a model before the man."""
import collections
import math
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
import shots_check  # noqa: E402
import sym_gates  # noqa: E402
import sym_shots as S  # noqa: E402
import sym_tables as T  # noqa: E402
import yobj  # noqa: E402


def triangles(stage):
    fl, _ = T.model_flags(stage)
    tri, own = [], []
    for i in sorted(fl):
        p = os.path.join(stage, '%05d.yobj' % i)
        if i >= 100 or not os.path.exists(p):
            continue
        for s in yobj.read(open(p, 'rb').read(), True).meshes:
            pos = np.array(s['pos'], float)[:, :3]
            for sub in s['subs']:
                for strip in sub['strips']:
                    for t in yobj.strip_tris(len(strip)):
                        tri.append(pos[[strip[k][0] for k in t]]), own.append(i)
    return np.array(tri), np.array(own), fl


def hit(eye, rays, tri, own, keep):
    """-> (distance, model) of each ray's first triangle among keep; inf / -1 none"""
    t, o = tri[keep], own[keep]
    a, e1, e2 = t[:, 0], t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]
    s = eye - a
    q = np.cross(s, e1)
    k2 = np.einsum('ij,ij->i', e2, q)
    best, who = np.full(len(rays), np.inf), np.full(len(rays), -1)
    for i, d in enumerate(rays):
        h = np.cross(d, e2)
        det = np.einsum('ij,ij->i', e1, h)
        with np.errstate(divide='ignore', invalid='ignore'):
            f = 1 / det
            u, v, w = f * np.einsum('ij,ij->i', s, h), f * (q @ d), f * k2
        w = np.where((np.abs(det) > 1e-9) & (u >= 0) & (v >= 0) & (u + v <= 1) & (w > 1), w, np.inf)
        j = int(np.argmin(w))
        if w[j] < np.inf:
            best[i], who[i] = w[j], o[j]
    return best, who


if __name__ == '__main__':
    U = sys.argv[1]
    fade = sym_gates.fades(open(os.path.join(U, 'm', 'TAG.bin'), 'rb').read())
    tab = sym_gates.table(U)
    rooms = [int(r) for r in sys.argv[2:]] or [120, 122, 123, 124, 125, 126, 127, 128, 129, 132, 133]
    for room in rooms:
        stage = os.path.join(U, 'bg', 'stg_%04d' % room)
        tri, own, fl = triangles(stage)
        w = np.array(['w' in fl[i] for i in own])
        see = np.array([not (fl[i] & {'e'}) for i in own])
        for o in T.objects(stage):
            if o['id'] not in tab or 'm' not in o['flags'] or tab[o['id']][0] == 0:
                continue
            act, turn, gate = tab[o['id']][2], math.radians(o['rot'][1]), np.array(o['pos'])
            f, down = np.array([math.sin(turn), 0, math.cos(turn)]), np.array([0, 1.0, 0])
            s = np.array([f[2], 0, -f[0]])
            B = np.stack([s, down, f])
            man = shots_check.path(U, act)
            for cam, (zoom, pts) in enumerate(S.tracks(U, act)):
                n = min(len(pts), fade.get(act, 10**6))
                hv = math.tan(math.atan(S.HALF_LINES / (S.SCALE * zoom)))
                gap, gap_w, fill, cover = [], [], collections.Counter(), 0
                frames = np.linspace(0, n - 1, 5).astype(int)
                for fr in frames:
                    e, way, up = pts[fr]
                    r = np.cross(way, up); r /= np.linalg.norm(r)
                    t = np.cross(r, way)
                    g = [(way + r * x * hv * 16 / 9 + t * y * hv) @ B for y in np.linspace(-.9, .9, 7) for x in np.linspace(-.9, .9, 11)]
                    m = man(fr) + (0, -6, 0) - e
                    rays = np.array(g + [m @ B])
                    eye = gate + e @ B
                    d0, _ = hit(eye, rays, tri, own, see & ~w)
                    d1, who = hit(eye, rays, tri, own, see)
                    gap.append(np.isinf(d0[:-1]).mean()), gap_w.append(np.isinf(d1[:-1]).mean())
                    fill.update(int(i) for i in who[:-1][np.isinf(d0[:-1]) & (who[:-1] >= 0)])
                    cover += d0[-1] < .95
                print('%d gate %d act %d camera %d: empty %3.0f%% (worst %3.0f%%), with w %3.0f%% (worst %3.0f%%)  w used %s  man covered %d of 5' % (
                    room, o['id'], act, cam, 100 * np.mean(gap), 100 * max(gap), 100 * np.mean(gap_w), 100 * max(gap_w),
                    [i for i, _ in fill.most_common(6)], cover), flush=True)
