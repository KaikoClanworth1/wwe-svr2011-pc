"""overlay.py - draws collision triangles (as the converted mod holds them) over a fixed-view shot (SVR2011_TEST_HCTP_VIEW).

    py overlay.py <shot png> <mod item or folder> --view ex,ey,ez,tx,ty,tz [--fov 45] [--mirror] [--props 202_1,...]
                  [--room-tris] [--turn <deg>] [--out png] [--width 1440]

Projection: a plain look-at camera from the eye toward the target, world up = -Y, vertical field of view --fov
(degrees; the game's zoom 1 - calibrate it on the room's own walls with --room-tris), aspect from the picture.
--mirror flips the screen x (if the room's lines fit only mirrored). Props are drawn yellow at the data's turn and,
with --turn, cyan as the same triangles turned that many degrees more about the prop's place (the "opposite" candidate);
the room's other triangles grey. Prints each prop's projected box corners (pixels in the full picture).
"""
import argparse
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import roomdata as R  # noqa: E402


def camera(view, fov, W, H, mirror):
    e = np.array(view[:3], float); t = np.array(view[3:], float)
    f = t - e; f /= np.linalg.norm(f)
    up = np.array([0.0, -1.0, 0.0])
    if abs(f @ up) > 0.999:
        up = np.array([0.0, 0.0, -1.0])
    r = np.cross(f, up); r /= np.linalg.norm(r)
    u = np.cross(r, f)
    th = math.tan(math.radians(fov) / 2)
    asp = W / H

    def proj(P):
        P = np.atleast_2d(P) - e
        d = P @ f
        x = (P @ r) / (d * th * asp)
        y = (P @ u) / (d * th)
        if mirror:
            x = -x
        return np.stack([(x + 1) / 2 * W, (1 - y) / 2 * H], 1), d > 0.5
    return proj


def turn(T, c, deg):
    a = math.radians(deg)
    ca, sa = math.cos(a), math.sin(a)
    T = T.copy()
    x, z = T[..., 0] - c[0], T[..., 2] - c[2]
    T[..., 0] = c[0] + x * ca + z * sa
    T[..., 2] = c[2] - x * sa + z * ca
    return T


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('shot'); ap.add_argument('mod')
    ap.add_argument('--view', required=True)
    ap.add_argument('--fov', type=float, default=45.0)
    ap.add_argument('--mirror', action='store_true')
    ap.add_argument('--props', default='')
    ap.add_argument('--room-tris', action='store_true')
    ap.add_argument('--turn', type=float)
    ap.add_argument('--out')
    ap.add_argument('--width', type=int, default=1440)
    ap.add_argument('--poly', action='append', default=[],
                    help='label=x,z;x,z;... at --poly-y (repeat; colours in order: green, magenta, orange, white)')
    ap.add_argument('--poly-y', type=float, default=0.0)
    a = ap.parse_args()
    view = [float(v) for v in a.view.split(',')]
    m = R.load_mod(a.mod)
    im = Image.open(a.shot).convert('RGB')
    W, H = im.size
    proj = camera(view, a.fov, W, H, a.mirror)
    d = ImageDraw.Draw(im)
    lw = max(2, W // 900)

    def draw(T, col):
        for tri in T:
            p, ok = proj(tri)
            if not ok.all():
                continue
            pts = [tuple(q) for q in p]
            d.line(pts + [pts[0]], fill=col, width=lw)

    names = [n for n in a.props.split(',') if n]
    props = [p for r in m.rooms for p in r['props'] if p['name'] in names]
    own = set(i for p in props for i in p['tris'])
    if a.room_tris:
        idx = [i for i in np.nonzero(m.valid)[0] if i not in own]
        draw(m.tris[idx], (150, 150, 150))
    for p in props:
        T = m.tris[p['tris']]
        draw(T, (255, 230, 0))
        v = T.reshape(-1, 3)
        lo, hi = v.min(0), v.max(0)
        box = np.array([[x, y, z] for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])])
        px, ok = proj(box)
        print(f"{p['name']} {p['kind']} turn {math.degrees(p['ry']):.0f}: box x {lo[0]:.1f}..{hi[0]:.1f} z {lo[2]:.1f}..{hi[2]:.1f}"
              f" -> pixels x {px[:, 0].min():.0f}..{px[:, 0].max():.0f} y {px[:, 1].min():.0f}..{px[:, 1].max():.0f}")
        if a.turn is not None:
            draw(turn(T, p['pos'], a.turn), (0, 220, 255))
    cols = [(0, 255, 0), (255, 0, 255), (255, 140, 0), (255, 255, 255)]
    for k, spec in enumerate(a.poly):
        lab, pts = spec.split('=', 1)
        P = np.array([[float(v.split(',')[0]), a.poly_y, float(v.split(',')[1])] for v in pts.split(';')])
        px, ok = proj(P)
        if ok.all():
            q = [tuple(v) for v in px]
            d.line(q + [q[0]], fill=cols[k % 4], width=lw * 2)
            d.text((q[0][0] + 6, q[0][1] + 6), lab, fill=cols[k % 4])
            print(f"{lab}: " + ' '.join(f'({x:.0f},{y:.0f})' for x, y in px))
    im = im.resize((a.width, int(a.width * H / W)))
    out = a.out or os.path.splitext(a.shot)[0] + '_overlay.png'
    im.save(out)
    print(out)


if __name__ == '__main__':
    main()
