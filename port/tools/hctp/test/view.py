"""view.py - offline pictures of a built room: its converted models, props and collision, from fixed places.

    py view.py <item or mod folder> [--room <n>] [--out <folder>] [--size 960x540] [--views top,collision,c0,c1,c2,c3,eye]
               [--eye x,y,z,tx,ty,tz]   (a place of your own: camera and target, 2011 units, y down)

Views: top = textured, straight down over the fight box, without what reaches above --cut (60: the ceilings); collision = straight down: floors by height (grey),
walls red, prop boxes orange (hctp.txt box=), climb spots blue (T22), doors green, weapon spots yellow, the fight
box white; c0..c3 = from each corner of the fight box, 45 up, looking at its centre - the stand-in for the game's
camera; eye = --eye. Worlds: --room picks the room (default the first). Writes <out>/<item>[_<room>]_<view>.png
(default out: E:/SvR2011 Work/hctp/view). A plain numpy rasteriser: textures nearest, alpha cut at 128, vertex
colours, one light; no blending, no 2011 shading - compare shapes, places and turns, not looks. Never commit them.
"""
import argparse
import io
import math
import os
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import roomdata as R  # noqa: E402
import jboy  # noqa: E402
import arena_tool as at  # noqa: E402


def dds_tex(bundle):
    tex = {}
    for n, dds in at.tex_bundle(bundle):
        try:
            tex[n.rsplit('.', 1)[0].lower()] = np.array(Image.open(io.BytesIO(dds)).convert('RGBA'))
        except Exception:
            pass
    return tex


def gimmick_models(moddir, man):
    import svr08_gimmick as G
    import svrfmt as f
    (h, g, t), _, pk = G.find(os.path.join(moddir, 'gimmick.pac'), b'GMGB', man.get('gimmick', '78H3').encode())
    sub = {i: G.unpack(b) for i, b in f.pach_read(dict(f.pach_read(pk))[0])}
    tex, objs = {}, {}
    for i, b in f.pach_read(sub[4]):
        u = G.unpack(b)
        if i == 0:
            tex.update(dds_tex(u))
        elif u[:4] == b'JBOY':
            objs[i] = jboy.read(u)
    return objs, tex


def tris_of(j, xform=None):
    """JBOY -> list of (P 3x3 world, UV 3x2, RGBA 3x4, texture name)"""
    out = []
    for s in j.meshes:
        slot = [struct.unpack('>i', v[:4])[0] for n, t, v in s.params if n == 'texDiffuse']
        slot = slot[0] if slot else -1
        tname = j.textures[slot].rsplit('.', 1)[0].lower() if 0 <= slot < len(j.textures) else None
        P = np.array([v[:3] for v in s.verts], np.float64)
        if xform:
            P = xform(P)
        UV = np.array([s.uvs[k] if k < len(s.uvs) else (0, 0) for k in range(len(s.verts))], np.float64)[:, :2]
        C = np.array([[((c >> 16) & 255), ((c >> 8) & 255), (c & 255), (c >> 24)] for c in (v[6] for v in s.verts)],
                     np.float64) / 128.0
        for prim, idx in s.strips:
            idx = [k & 0xFFFF for k in idx]
            for jj in range(2, len(idx)):
                a, b, c = idx[jj - 2], idx[jj - 1], idx[jj]
                if a == b or b == c or a == c or max(a, b, c) >= len(P):
                    continue
                out.append((P[[a, b, c]], UV[[a, b, c]], C[[a, b, c]], tname))
    return out


def place(x, y, z, ry):
    c, s_ = math.cos(ry), math.sin(ry)

    def xf(P):
        Q = np.empty_like(P)
        Q[:, 0] = P[:, 0] * c + P[:, 2] * s_ + x  # (2011's turn; before 22 Dec it went the other way round)
        Q[:, 2] = -P[:, 0] * s_ + P[:, 2] * c + z
        Q[:, 1] = P[:, 1] + y
        return Q
    return xf


def scene(m, room):
    """all triangles of the room: stage models + its props at rest"""
    tex = dds_tex(m.entries[400]) if 400 in m.entries else {}
    tris = []
    if len(m.rooms) > 1:
        rr = next(r for r in m.rooms if r['number'] == room)
        ids = range(rr['model'][0], rr['model'][1] + 1)
    else:
        ids = range(20)
    for i in ids:
        u = m.entries.get(i, b'')
        if u[:4] == b'JBOY':
            tris += tris_of(jboy.read(u))
    objs, otex = gimmick_models(m.dir, m.manifest)
    tex.update(otex)
    recs = {o['rec']: o for o in R.gimmick_objects(m.dir, m.manifest)}
    rooms = [r for r in m.rooms if len(m.rooms) == 1 or r['number'] == room]
    for r in rooms:
        for p in r['props']:
            for rec in p['recs']:
                o = recs.get(rec)
                if o and o['model'] in objs:
                    tris += tris_of(objs[o['model']], place(*o['pos'], o['ry']))
    return tris, tex, recs


def look_at(eye, target):
    eye, target = np.array(eye, float), np.array(target, float)
    f = target - eye
    f /= np.linalg.norm(f)
    up = np.array([0, -1.0, 0])  # (y down)
    r = np.cross(f, up)
    if np.linalg.norm(r) < 1e-6:
        r = np.array([1.0, 0, 0])
    r /= np.linalg.norm(r)
    u = np.cross(r, f)
    return eye, r, u, f


def render(tris, tex, cam, W, H, ortho=None):
    """cam = (eye, right, up, fwd); ortho = half height in units (None: perspective 60 deg)"""
    eye, r, u, f = cam
    img = np.full((H, W, 3), 40, np.uint8)
    img[:H // 2] = (70, 80, 95)
    zb = np.full((H, W), np.inf)
    foc = (H / 2) / math.tan(math.radians(30))
    light = -np.array([0.3, -1.0, 0.5])
    light /= np.linalg.norm(light)
    for P, UV, C, tname in tris:
        d = P - eye
        cx, cy, cz = d @ r, d @ u, d @ f
        if ortho:
            k = (H / 2) / ortho
            sx, sy = W / 2 + cx * k, H / 2 - cy * k
            if cz.min() < 0.1:
                continue
        else:
            if cz.min() < 1.0:
                continue
            sx, sy = W / 2 + cx * foc / cz, H / 2 - cy * foc / cz
        x0, x1 = max(int(sx.min()), 0), min(int(sx.max()) + 1, W - 1)
        y0, y1 = max(int(sy.min()), 0), min(int(sy.max()) + 1, H - 1)
        if x0 > x1 or y0 > y1 or (x1 - x0) * (y1 - y0) > W * H:
            continue
        den = (sy[1] - sy[2]) * (sx[0] - sx[2]) + (sx[2] - sx[1]) * (sy[0] - sy[2])
        if abs(den) < 1e-9:
            continue
        X, Y = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        w0 = ((sy[1] - sy[2]) * (X - sx[2]) + (sx[2] - sx[1]) * (Y - sy[2])) / den
        w1 = ((sy[2] - sy[0]) * (X - sx[2]) + (sx[0] - sx[2]) * (Y - sy[2])) / den
        w2 = 1 - w0 - w1
        inside = (w0 >= 0) & (w1 >= 0) & (w2 >= 0)
        if not inside.any():
            continue
        if ortho:
            z = w0 * cz[0] + w1 * cz[1] + w2 * cz[2]
            pw = (w0, w1, w2)
        else:  # perspective-correct
            iz = w0 / cz[0] + w1 / cz[1] + w2 / cz[2]
            z = 1 / np.where(iz == 0, 1e-9, iz)
            pw = (w0 / cz[0] * z, w1 / cz[1] * z, w2 / cz[2] * z)
        sub = zb[y0:y1 + 1, x0:x1 + 1]
        ok = inside & (z < sub)
        if not ok.any():
            continue
        n = np.cross(P[1] - P[0], P[2] - P[0])
        nl = np.linalg.norm(n)
        shade = 0.55 + 0.45 * abs(float(n @ light) / nl) if nl else 1.0
        col = pw[0][..., None] * C[0] + pw[1][..., None] * C[1] + pw[2][..., None] * C[2]
        t = tex.get(tname) if tname else None
        if t is not None:
            uu = pw[0] * UV[0, 0] + pw[1] * UV[1, 0] + pw[2] * UV[2, 0]
            vv = pw[0] * UV[0, 1] + pw[1] * UV[1, 1] + pw[2] * UV[2, 1]
            th, tw = t.shape[:2]
            tx = (np.floor(uu * tw).astype(np.int64)) % tw
            ty = (np.floor(vv * th).astype(np.int64)) % th
            texel = t[ty, tx].astype(np.float64)
            ok &= texel[..., 3] >= 64
            rgb = texel[..., :3] * np.clip(col[..., :3], 0, 2)
        else:
            rgb = np.clip(col[..., :3], 0, 2) * 128 + 60
        rgb = np.clip(rgb * shade, 0, 255)
        sub[ok] = z[ok]
        img[y0:y1 + 1, x0:x1 + 1][ok] = rgb[ok].astype(np.uint8)
    return img


def collision_view(m, room, recs, W, H, out):
    rooms = [r for r in m.rooms if len(m.rooms) == 1 or r['number'] == room]
    mask = R.room_tris(m, room if len(m.rooms) > 1 else None)
    C, N = m.tris[mask], m.normals[mask]
    if len(m.rooms) > 1:
        rr = rooms[0]
        x0, x1, z0, z1 = rr['x'][0], rr['x'][1], rr['z'][0], rr['z'][1]
    else:
        x0, x1, z0, z1 = m.box
    pad = 15
    x0, x1, z0, z1 = x0 - pad, x1 + pad, z0 - pad, z1 + pad
    k = min(W / (x1 - x0), H / (z1 - z0))
    img = Image.new('RGB', (W, H), (20, 20, 20))
    d = ImageDraw.Draw(img)

    def pt(x, z):
        # (seen from above, +x to the left as the game's camera on +z looks: x mirrored so the picture matches the
        # game's view from the room's front)
        return ((x1 - x) * k, (z - z0) * k)

    floors = [(c, n) for c, n in zip(C, N) if abs(n[1]) >= 0.5]
    walls = [(c, n) for c, n in zip(C, N) if abs(n[1]) < 0.5]
    ys = [c[:, 1].mean() for c, _ in floors] or [0]
    lo, hi = min(ys), max(ys)
    for c, _ in sorted(floors, key=lambda cn: -cn[0][:, 1].mean()):  # (lowest first: y down)
        g = int(70 + 120 * ((hi - c[:, 1].mean()) / (hi - lo) if hi > lo else 0))
        d.polygon([pt(p[0], p[2]) for p in c], fill=(g, g, g), outline=(g + 20, g + 20, g + 20))
    for c, _ in walls:
        d.polygon([pt(p[0], p[2]) for p in c], outline=(230, 40, 40))
    bx = m.box if len(m.rooms) == 1 else (rooms[0]['x'][0], rooms[0]['x'][1], rooms[0]['z'][0], rooms[0]['z'][1])
    d.rectangle([pt(bx[1], bx[2]), pt(bx[0], bx[3])], outline=(255, 255, 255))
    for r in rooms:
        for p in r['props']:
            if p.get('box'):
                a, b, _, _, e, f_ = p['box']
                d.rectangle([pt(b, e), pt(a, f_)], outline=(255, 150, 0))
                d.text(pt(b, e), p['name'], fill=(255, 190, 60))
            elif p.get('zone'):
                a, b, _, _, e, f_ = p['zone']
                d.rectangle([pt(b, e), pt(a, f_)], outline=(180, 90, 255))
                d.text(pt(b, e), p['name'], fill=(200, 140, 255))
        for w in r['weapons']:
            x, y = pt(w['pos'][0], w['pos'][2])
            d.ellipse([x - 4, y - 4, x + 4, y + 4], fill=(255, 230, 0))
        for dr in r['doors']:
            x, y = pt(dr['pos'][0], dr['pos'][2])
            d.rectangle([x - 6, y - 6, x + 6, y + 6], outline=(40, 255, 80), width=2)
            d.text((x + 8, y - 6), 'door %d->%d' % (dr['id'], dr['to']), fill=(80, 255, 120))
    tr_ = [o for o in recs.values() if o['type'] == 22]
    for o in tr_:
        x, y = pt(o['pos'][0], o['pos'][2])
        if x0 - 50 < o['pos'][0] < x1 + 50:
            d.ellipse([x - 3, y - 3, x + 3, y + 3], fill=(60, 120, 255))
            d.line([x, y, x - 10 * math.sin(o['ry']) * 1, y + 10 * math.cos(o['ry'])], fill=(60, 120, 255))
    # grid every 50
    for gx in range(int(x0 // 50) * 50, int(x1) + 1, 50):
        d.text(pt(gx, z0 + 2), 'x%d' % gx, fill=(120, 120, 120))
    for gz in range(int(z0 // 50) * 50, int(z1) + 1, 50):
        d.text(pt(x1 - 2, gz), 'z%d' % gz, fill=(120, 120, 120))
    d.text((4, H - 14), '%s room %s: floors grey (lighter = higher), walls red, props orange, zones purple, '
           'climb spots blue, doors green, weapons yellow; x grows to the LEFT' % (m.item, room), fill=(200, 200, 200))
    img.save(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('mod')
    ap.add_argument('--room', type=int)
    ap.add_argument('--out', default='E:/SvR2011 Work/hctp/view')
    ap.add_argument('--size', default='960x540')
    ap.add_argument('--views', default='top,collision,c0,c1,c2,c3')
    ap.add_argument('--eye')
    ap.add_argument('--cut', type=float, default=60.0, help='top view: leave out triangles reaching higher than this (ceilings)')
    a = ap.parse_args()
    W, H = (int(v) for v in a.size.split('x'))
    m = R.load_mod(a.mod)
    room = a.room or (m.rooms[0]['number'] if m.rooms and m.rooms[0].get('number') is not None else None)
    os.makedirs(a.out, exist_ok=True)
    base = os.path.join(a.out, m.item + ('_%d' % room if len(m.rooms) > 1 else ''))
    views = a.views.split(',')
    if a.eye:
        views.append('eye')
    tris, tex, recs = scene(m, room) if set(views) - {'collision'} else ([], {}, {})
    if not recs:
        recs = {o['rec']: o for o in R.gimmick_objects(m.dir, m.manifest)}
    if len(m.rooms) > 1:
        rr = next(r for r in m.rooms if r['number'] == room)
        bx = (rr['x'][0], rr['x'][1], rr['z'][0], rr['z'][1])
    else:
        bx = m.box
    cx, cz = (bx[0] + bx[1]) / 2, (bx[2] + bx[3]) / 2
    for v in views:
        out = '%s_%s.png' % (base, v)
        if v == 'collision':
            collision_view(m, room, recs, W, H, out)
        elif v == 'top':
            span = max(bx[1] - bx[0], (bx[3] - bx[2]) * W / H) / 2 + 10
            cam = look_at((cx, -400, cz + 0.01), (cx, 0, cz))
            low = [t for t in tris if t[0][:, 1].min() > -a.cut]   # (y down: no ceilings)
            Image.fromarray(render(low, tex, cam, W, H, ortho=span * H / W)).save(out)
        elif v.startswith('c') and v[1:].isdigit():
            k = int(v[1:])
            ex = (bx[0], bx[1], bx[1], bx[0])[k % 4]
            ez = (bx[3], bx[3], bx[2], bx[2])[k % 4]
            # (a little inside the corner, 45 up)
            ex, ez = ex + (cx - ex) * 0.08, ez + (cz - ez) * 0.08
            cam = look_at((ex, -45, ez), (cx, -5, cz))
            Image.fromarray(render(tris, tex, cam, W, H)).save(out)
        elif v == 'eye' and a.eye:
            e = [float(x) for x in a.eye.split(',')]
            cam = look_at(e[:3], e[3:6])
            Image.fromarray(render(tris, tex, cam, W, H)).save(out)
        print(out)


if __name__ == '__main__':
    main()
