"""The shadows of Plaza B's vehicles (138: motorbike 44, cars 101 and 103): a flat dark picture each, which goes along with its vehicle.

SYM [read in the program, not seen on a PS2]: a weapon has a shadow if its folder has a shadow model (CWeapon::DrawShadow 0x175f90). Of all that
stands in the backstage rooms only these three do, in BG.PAC SOBJ: the cars entry 8, a flat-cast model (0x17662c: straight down onto the floor, 0.5
over height 0 at least, what is under it keeps 112 / 128, each point once), the bike entry 9, a shadow volume (0x1762b0, straight down too). The
volume leaves alpha 0x40 in the picture, and the last step keeps 1 - alpha / 128 of the floor: half [likely: with what it can write there, the
only other result is black]. No other weapon has either: nothing is drawn under those.

Here: the model's outline seen from above goes into a picture's alpha, so parts that overlap darken the floor once, as in SYM. One square carries it.

    python sym_shadow.py <unpacked> [<folder for the pictures>]      shows sizes; writes shade_<n>.png"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.dirname(HERE), os.path.join(os.path.dirname(HERE), 'hctp')]
import numpy as np  # noqa: E402
from PIL import Image, ImageDraw  # noqa: E402

import yobj  # noqa: E402

ENTRY = {44: 9, 101: 8, 103: 8}
DARK = {44: 1 - 64 / 128, 101: 1 - 112 / 128, 103: 1 - 112 / 128}
UP = 0.5            # (how far over the floor it lies; y points down)
SIDE, FINE = 128, 4   # (points of the picture, and how much finer it is drawn before it is made smaller: soft steps at the edge)


def outline(unpacked, weapon):
    """the shadow model's triangles from above, [n, 3, (x, z)], in the vehicle's own space"""
    M, out = yobj.read(open(os.path.join(unpacked, 'sobj', '%03d' % weapon, '%05d.yobj' % ENTRY[weapon]), 'rb').read()), []
    for m in M.meshes:
        P = np.array(m['pos'])[:, [0, 2]]
        for s in m['subs']:
            for strip in s['strips']:
                i = [v[0] for v in strip]
                out += [P[i[k:k + 3]] for k in range(len(i) - 2) if len(set(i[k:k + 3])) == 3]
    return np.array(out)


def model(unpacked, weapon):
    """-> (yobj.Model, its texture bank), as sym_lines.lamp: unlit, to be drawn see-through ('blend=<n>:0')"""
    T, name = outline(unpacked, weapon), 'shade_%d' % weapon
    lo, hi = T.reshape(-1, 2).min(0), T.reshape(-1, 2).max(0)
    edge = (hi - lo) * 0.04          # (free points round it, or the picture's edge would show as a line)
    lo, hi = lo - edge, hi + edge
    n = SIDE * FINE
    im = Image.new('L', (n, n), 0)
    draw = ImageDraw.Draw(im)
    for t in (T - lo) / (hi - lo) * n:
        draw.polygon([tuple(p) for p in t], fill=255)
    a = np.asarray(im, float).reshape(SIDE, FINE, SIDE, FINE).mean((1, 3)) / 255
    pic = np.zeros((SIDE, SIDE, 4), np.uint8)
    pic[..., 3] = np.round(a * DARK[weapon] * 255)
    M = yobj.Model()
    M.name, M.textures, M.scrolls, M.world = name, [name], [], [np.eye(4)]
    mid, r = (lo + hi) / 2, float(np.linalg.norm(hi - lo) / 2)
    M.nodes = [dict(name='root', t=(0.0, 0.0, 0.0), r=(0.0, 0.0, 0.0), parent=-1, sphere=(mid[0], -UP, mid[1], r))]
    corner = [(0, 0), (1, 0), (0, 1), (1, 1)]
    pos = np.array([[(lo, hi)[u][0], -UP, (lo, hi)[v][1]] for u, v in corner])
    strip = [(i, (float(u), float(v), 1.0), (1.0, 1.0, 1.0, 1.0)) for i, (u, v) in enumerate(corner)]
    M.meshes = [dict(pos=pos, nrm=np.tile([0.0, 1.0, 0.0], (4, 1)), node=np.zeros(4, np.int32),
                     subs=[dict(tex=0, strips=[strip], layers=1, mat=bytes(0xC0))])]
    return M, {name: pic}


if __name__ == '__main__':
    for w in ENTRY:
        M, bank = model(sys.argv[1], w)
        p, pic = M.meshes[0]['pos'], bank['shade_%d' % w][..., 3]
        print('%d: x %.1f to %.1f, z %.1f to %.1f, %.0f%% of it dark, alpha %d at most' % (
            w, p[:, 0].min(), p[:, 0].max(), p[:, 2].min(), p[:, 2].max(), 100 * (pic > pic.max() / 2).mean(), pic.max()))
        if len(sys.argv) > 2:
            Image.fromarray((pic * 7).astype(np.uint8)).save(os.path.join(sys.argv[2], 'shade_%d.png' % w))
