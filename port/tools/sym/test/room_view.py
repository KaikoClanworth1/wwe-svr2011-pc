"""A SYM room drawn offline from the disc's stage models, from any eye: no game needed. Faces as SYM draws them: a sub mesh's
first layer has bit 2 at +0x24 when only its front is drawn (CSkinModel::Draw 0x120D90).
    py room_view.py <SYM unpacked> <room> <out.png> <ex,ey,ez> <tx,ty,tz> [fov high, degrees] [w] [old]
Places in our world's numbers. w: with the models only move cameras show. old: the converter's rule before 24 Dec (by texture)."""
import math
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, '..'), os.path.join(HERE, '..', '..', 'hctp')):
    sys.path.insert(0, os.path.abspath(p))
import hctp_fake56 as F  # noqa: E402
import sym_stage  # noqa: E402
import sym_tables as T  # noqa: E402
import yobj  # noqa: E402


class Room:
    def __init__(self, unpacked, room, old=False):
        st = os.path.join(unpacked, 'bg', 'stg_%04d' % room)
        self.tb = {k: v for k, v in sym_stage.texbank(st).items() if v is not None}
        kinds = {n: F.alpha_kind(i, n) for n, i in self.tb.items()}
        self.fl, motion = T.model_flags(st)
        dx, dz = T.offset(st)
        tri, uv, tex, own, one, self.names = [], [], [], [], [], []
        for i in sorted(self.fl):
            p = os.path.join(st, '%05d.yobj' % i)
            fl = self.fl[i]
            if i >= 100 or not os.path.exists(p) or 'e' in fl or 'a' in fl:
                continue
            M = yobj.read(open(p, 'rb').read(), True)
            for Mi in [M] + [F.copy_of(M, k) for k in 'ry' if k in fl]:
                for m in Mi.meshes:
                    P = np.array(m['pos'], float)[:, :3]
                    P = np.stack([dx - P[:, 0], P[:, 1], dz - P[:, 2]], 1)
                    for s in m['subs']:
                        t = M.textures[s['tex']] if s['tex'] < len(M.textures) else ''
                        if t not in self.names:
                            self.names.append(t)
                        side = kinds.get(t) not in ('cut', 'blend') if old else bool(struct.unpack_from('<I', s['mat'], 0x24)[0] & 2)
                        for strip in s['strips']:
                            for a in yobj.strip_tris(len(strip)):
                                v = [strip[k] for k in a]
                                tri.append(P[[q[0] & 0xFFFF for q in v]])
                                uv.append([(q[1][0] / (q[1][2] or 1), q[1][1] / (q[1][2] or 1)) for q in v])
                                tex.append(self.names.index(t)), own.append(i), one.append(side)
        self.tri, self.uv, self.tex, self.own, self.one = (np.array(q) for q in (tri, uv, tex, own, one))
        self.w = np.array(['w' in self.fl[i] for i in self.own])
        self.n = np.cross(self.tri[:, 1] - self.tri[:, 0], self.tri[:, 2] - self.tri[:, 0])

    def look(self, eye, way, up=(0, -1, 0), high=17.0, size=(256, 144), w=False):
        """-> (picture, distance, model of each point; the first thing that isn't a hole, soft textures mixed)"""
        eye, way = np.array(eye, float), np.array(way, float) / np.linalg.norm(way)
        r = np.cross(way, up); r /= np.linalg.norm(r)
        u = np.cross(r, way)
        W, H = size
        th = math.tan(math.radians(high) / 2)
        keep = (~self.w | w) & (~self.one | (np.einsum('ij,ij->i', self.tri[:, 0] - eye, self.n) > 0))
        q = self.tri[keep] - eye
        V = np.stack([q @ r, q @ u, q @ way], -1)
        uv, tex, own = self.uv[keep], self.tex[keep], self.own[keep]
        hits = [[] for _ in range(W * H)]
        gx, gy = np.meshgrid((np.arange(W) + .5) / W * 2 - 1, 1 - (np.arange(H) + .5) / H * 2)
        ray = np.stack([gx * th * W / H, gy * th, np.ones_like(gx)], -1)
        for k in range(len(V)):
            a = V[k]
            if (a[:, 2] < 1).all():
                continue
            if (a[:, 2] >= 1).all():
                X, Y = a[:, 0] / a[:, 2] / (th * W / H), a[:, 1] / a[:, 2] / th
                x0, x1 = int(max(0, (X.min() + 1) / 2 * W)), int(min(W, (X.max() + 1) / 2 * W + 1))
                y0, y1 = int(max(0, (1 - Y.max()) / 2 * H)), int(min(H, (1 - Y.min()) / 2 * H + 1))
            else:
                x0, x1, y0, y1 = 0, W, 0, H
            if x0 >= x1 or y0 >= y1:
                continue
            d = ray[y0:y1, x0:x1].reshape(-1, 3)
            e1, e2 = a[1] - a[0], a[2] - a[0]
            h = np.cross(d, e2)
            det = h @ e1
            with np.errstate(all='ignore'):
                f = 1 / det
                b = f * (h @ -a[0])
                c0 = np.cross(-a[0], e1)
                c = f * (d @ c0)
                z = f * (e2 @ c0)
            ok = np.flatnonzero((np.abs(det) > 1e-9) & (b >= 0) & (c >= 0) & (b + c <= 1) & (z > 1))
            if not len(ok):
                continue
            t = uv[k][0] + np.outer(b[ok], uv[k][1] - uv[k][0]) + np.outer(c[ok], uv[k][2] - uv[k][0])
            img = self.tb.get(self.names[tex[k]])
            if img is None:
                col = np.tile([128, 128, 128, 255], (len(ok), 1))
            else:
                col = img[(t[:, 1] * img.shape[0]).astype(int) % img.shape[0], (t[:, 0] * img.shape[1]).astype(int) % img.shape[1]]
            for o, cc in zip(ok, col):
                if cc[3] > 32:
                    y, x = divmod(int(o), x1 - x0)
                    hits[(y0 + y) * W + x0 + x].append((z[o], int(own[k]), cc))
        pic, dist, who = np.zeros((H * W, 3)), np.full(H * W, np.inf), np.full(H * W, -1)
        for i, hs in enumerate(hits):
            left = 1.0
            for z, o, c in sorted(hs, key=lambda v: v[0]):
                if who[i] < 0:
                    dist[i], who[i] = z, o
                a = min(1.0, c[3] / 200.0)
                pic[i] += left * a * c[:3]
                left *= 1 - a
                if left < .05:
                    break
        return pic.reshape(H, W, 3).clip(0, 255).astype(np.uint8), dist.reshape(H, W), who.reshape(H, W)


if __name__ == '__main__':
    from PIL import Image
    a = [x for x in sys.argv[1:] if x not in ('w', 'old')]
    e, t = (np.array([float(v) for v in x.split(',')]) for x in a[3:5])
    R = Room(a[0], int(a[1]), 'old' in sys.argv)
    Image.fromarray(R.look(e, t - e, high=float(a[5]) if len(a) > 5 else 17.0, size=(480, 270), w='w' in sys.argv)[0]).save(a[2])
