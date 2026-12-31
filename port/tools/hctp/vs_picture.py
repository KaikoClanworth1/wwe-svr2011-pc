"""The match set-up screen's background ("A VS. B") for an HCTP backstage row: vs/bstage_BG07.dds in the mod.

2011 shows every backstage match on the picture of its own parking lot (menu/MatchHD.pac M66I, bstage_BG07). This
renders the converted room the match starts in, from the mod's own arena.pac and gimmick.pac, into that picture's
place: the same 1024 x 512 DXT5, the same glowing pillars at both sides and the same fade to black at the bottom.
2011's seven backstage pictures (M60I .. M66I) all have those pillars pixel for pixel, so they are taken from the
player's own file: what the seven have in common from each side inwards.

    py vs_picture.py <mod folder> <2011 pac folder> <room> [out.png]     (writes <mod folder>/vs/bstage_BG07.dds)
"""
import io
import math
import os
import re
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, '..'), HERE, os.path.join(HERE, 'mot')]

NAME = 'bstage_BG07.dds'
W, H = 1024, 512
SS = 2                      # rendered at this many times the size
ASPECT = 16 / 9             # the screen the picture fills
NEAR = 2.0
# room -> (eye x y z, looked-at x y z, vertical field of view in degrees); the mod's own places, y up is negative
CAMERAS = {
    30: ((262, -58, -405), (160, -24, -490), 54),
    31: ((50, -45, -365), (178, -20, -470), 60),
    32: ((184, -42, -335), (80, -20, -408), 58),
    33: ((12, -40, -345), (128, -36, -450), 60),
    34: ((80, -40, -340), (200, -34, -450), 60),
    35: ((330, -42, -290), (210, -36, -400), 60),
    36: ((330, -42, -269), (210, -36, -379), 60),
}
BRIGHT, MOST = 0.62, 0.18   # the men and the text stand in front of it: dimmed, and no brighter than this on average


def textures(bundle):
    from PIL import Image
    import arena_tool
    out = {}
    for n, dds in arena_tool.tex_bundle(bundle):
        try:
            out[n.rsplit('.', 1)[0]] = np.asarray(Image.open(io.BytesIO(dds)).convert('RGBA'), np.float32) / 255
        except Exception:  # noqa: BLE001
            pass
    return out


def triangles(j, place=None):
    """a JBOY model -> [(texture name, positions n x 3 x 3, uv n x 3 x 2, colour n x 3 x 4)]"""
    out = []
    for s in j.meshes:
        slot = [struct.unpack('>i', v[:4])[0] for n, t, v in s.params if n == 'texDiffuse']
        name = j.textures[slot[0]] if slot and 0 <= slot[0] < len(j.textures) else None
        P = np.array([v[:3] for v in s.verts], np.float64)
        if not len(P):
            continue
        if place is not None:
            P = place(P)
        argb = np.array([v[6] for v in s.verts], np.uint32)
        C = np.stack([(argb >> k & 255) / 255 for k in (16, 8, 0, 24)], 1)
        U = np.array([uv[:2] for uv in s.uvs], np.float64)
        T = []
        for prim, idx in s.strips:
            T += [idx[k:k + 3] for k in range(len(idx) - 2) if len(set(idx[k:k + 3])) == 3]
        if T:
            T = np.array(T)
            out.append((name, P[T], U[T], C[T]))
    return out


def rest_pose(j, bank, key):
    """a prop's model as its rest motion holds it (the doors shut: the bare models are ajar, the broken wall's in bits).
    The vertices are stored where the bare model has them: out of each bone's bare place, into its posed one"""
    import hmot
    import objpose
    import ymks

    def decode(p):   # (2011's object pose: 0x75 is HCTP's 0x7a, the others the same - mot/verify_props.py)
        b, i = bytearray(p), 0
        while i < len(b) - 1:
            if b[i] == 0x75:
                b[i] = 0x7A
            i += len(hmot.encode_obj({'subs': [hmot.decode_obj(bytes(b[i:]))['subs'][0]], 'trail': b''}))
        return hmot.decode_obj(bytes(b))
    e = bank.find(key, 0, 0)
    held = objpose.states(e['data'], decode) if e else []
    if not held:
        return
    _, rot, tr, root = [h for h in held if h[0] == held[0][0]][-1]
    nodes = [dict(n, r=(n['r'][1], n['r'][2], struct.unpack('>f', struct.pack('>I', n['u40']))[0])) for n in j.nodes]
    bare = objpose.fk_obj(nodes, {}, {}, (0, 0, 0))
    move = [b @ np.linalg.inv(a) for a, b in zip(bare, objpose.fk_obj(nodes, rot, tr, root))]
    for s in j.meshes:
        for k, v in enumerate(s.verts):
            P, q, full = np.array([*v[:3], 1.0]), np.zeros(4), 0.0
            for block in s.weights:
                bones, w = block[k]
                n = s.palette[bones[0]] if bones[0] < len(s.palette) else 0   # (node n - 1, 0 is none)
                if n and w > 0:
                    q, full = q + move[n - 1] @ P * w, full + w
            if full:
                s.verts[k] = (*(q[:3] / full), *v[3:])


def not_shown(mod, room):
    """the records the core keeps out of sight as a match starts in the room (src/hctp/room_data.cpp, end of the room's
    set-up; a world's other rooms stand in the same place; a lone room has no room line)"""
    out, here = set(), None
    for l in open(os.path.join(mod, 'hctp.txt')):
        if l.startswith('room '):
            here = int(l.split()[1])
        m = re.match(r'prop \S+ \S+ (\S+) .*? recs=([\d,]+)', l)
        if not m:
            continue
        kind, recs = m.group(1), [int(v) for v in m.group(2).split(',') if v]
        if here not in (None, room) or kind in ('window', 'traffic', 'movecar'):
            out |= set(recs)
        elif kind == 'brokenwall':
            out |= set(recs[1:])
        elif kind in ('shutter', 'car'):
            out |= set(recs[1:2])
    return out


def scene(mod, room):
    """({texture name: rgba}, [triangle sets]) of the stage and of every prop where it stands at the start"""
    import jboy
    import svr08_gimmick as G
    import svr08_stage as s8
    import svrfmt as f
    import ymks
    d = {i: b for i, b in s8.stage(os.path.join(mod, 'arena.pac'))[4]}
    tex = textures(s8.unpack(d[400]))
    sets = []
    first = 0   # (a world: the room's own 20 models, from its room line)
    for l in open(os.path.join(mod, 'hctp.txt')):
        w = l.split()
        if w[:1] == ['room'] and int(w[1]) == room:
            first = int(w[2])
    for i in range(20):
        if i in (2, 5, 18) or first + i not in d:   # (drawn by move cameras only)
            continue
        b = s8.unpack(d[first + i])
        if b[:4] == b'JBOY':
            sets += triangles(jboy.read(b))
    entry = next(l.strip()[8:] for l in open(os.path.join(mod, 'manifest.txt')) if l.startswith('gimmick='))
    _, _, pk = G.find(os.path.join(mod, 'gimmick.pac'), b'GMGB', entry.encode())
    sub = {i: b for i, b in f.pach_read(dict(f.pach_read(pk))[0])}
    words = G.unpack(sub[2])
    words = struct.unpack('<%dI' % (len(words) // 4), words[:len(words) // 4 * 4])
    recs = {rid: (typ, words[off:off + n]) for rid, typ, n, off in G.records(G.unpack(sub[0]))}
    objs = {}
    for i, b in f.pach_read(G.unpack(sub[4])):
        u = G.unpack(b)
        if i == 0:
            tex.update({k: v for k, v in textures(u).items() if k not in tex})
        elif u[:4] == b'JBOY':
            objs[i] = u
    L = G.unpack(dict(f.pach_read(G.unpack(sub[3])))[10000])
    away = not_shown(mod, room)
    bank = ymks.read_bank(G.unpack(sub[5]))
    for k in range(struct.unpack_from('<I', L, 0)[0]):
        x, y, z, idx, rx, ry, rz, _ = struct.unpack_from('<3fI3fI', L, 16 + 32 * k)
        typ, w = recs.get(idx) or recs.get(idx >> 17) or (0, ())
        mid = int(G.fval(w[0])) if typ == 23 else None
        if mid in objs and idx not in away:
            c, s = math.cos(ry), math.sin(ry)
            R = np.array([[c, 0, -s], [0, 1, 0], [s, 0, c]])   # (row vectors; re_effects.md 7.4)
            j = jboy.read(objs[mid])
            if len(w) > 5 and G.fval(w[5]) > 0:   # (word 5: the motion it plays at once)
                rest_pose(j, bank, int(G.fval(w[5])))
            sets += triangles(j, lambda P: P @ R + (x, y, z))
    return tex, sets


def clip_near(V):
    """a polygon of (x, y, depth, attributes ...) rows, the part beyond NEAR"""
    out = []
    for a, b in zip(V, np.roll(V, -1, 0)):
        if a[2] >= NEAR:
            out.append(a)
        if (a[2] >= NEAR) != (b[2] >= NEAR):
            out.append(a + (b - a) * ((NEAR - a[2]) / (b[2] - a[2])))
    return np.array(out)


def smaller(t):
    """a texture and its halves"""
    out = [t]
    while min(t.shape[:2]) > 1:
        t = t[:t.shape[0] // 2 * 2, :t.shape[1] // 2 * 2]
        t = (t[::2, ::2] + t[1::2, ::2] + t[::2, 1::2] + t[1::2, 1::2]) / 4
        out.append(t)
    return out


def sample(t, u, v):
    h, w = t.shape[:2]
    x, y = u * w - 0.5, v * h - 0.5
    x0, y0 = np.floor(x), np.floor(y)
    fx, fy = (x - x0)[:, None].astype(np.float32), (y - y0)[:, None].astype(np.float32)
    x0, y0 = x0.astype(np.int64) % w, y0.astype(np.int64) % h
    x1, y1 = (x0 + 1) % w, (y0 + 1) % h
    return (t[y0, x0] * (1 - fx) + t[y0, x1] * fx) * (1 - fy) + (t[y1, x0] * (1 - fx) + t[y1, x1] * fx) * fy


def render(tex, sets, eye, at, fov, w, h):
    """-> h x w x 3 (0..1); a texture's soft texels are blended, far to near"""
    eye, at = np.array(eye, float), np.array(at, float)
    fwd = (at - eye) / np.linalg.norm(at - eye)
    right = np.cross(fwd, (0, -1, 0))
    right /= np.linalg.norm(right)
    down = np.cross(fwd, right)
    M = np.stack([right, down, fwd], 1)
    fy = h / 2 / math.tan(math.radians(fov) / 2)
    fx = fy * (w / h) / ASPECT
    img = np.zeros((h, w, 3), np.float32)
    zb = np.zeros((h, w), np.float32)   # (1 / depth)
    mips, later = {}, []

    def draw(name, V, blend):
        px, py, iz = V[:, 0] / V[:, 2] * fx + w / 2, V[:, 1] / V[:, 2] * fy + h / 2, 1 / V[:, 2]
        A = V[:, 3:] * iz[:, None]
        for k in range(1, len(V) - 1):
            i = [0, k, k + 1]
            X, Y = px[i], py[i]
            area = (X[1] - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (Y[1] - Y[0])
            if abs(area) < 1e-6:
                continue
            x0, x1 = max(0, math.ceil(X.min() - .5)), min(w - 1, math.floor(X.max() - .5))
            y0, y1 = max(0, math.ceil(Y.min() - .5)), min(h - 1, math.floor(Y.max() - .5))
            if x0 > x1 or y0 > y1:
                continue
            gx, gy = np.arange(x0, x1 + 1) + .5, (np.arange(y0, y1 + 1) + .5)[:, None]
            b1 = ((gx - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (gy - Y[0])) / area
            b2 = ((X[1] - X[0]) * (gy - Y[0]) - (gx - X[0]) * (Y[1] - Y[0])) / area
            b0 = 1 - b1 - b2
            q = b0 * iz[i[0]] + b1 * iz[i[1]] + b2 * iz[i[2]]
            box = zb[y0:y1 + 1, x0:x1 + 1]
            m = (b0 >= 0) & (b1 >= 0) & (b2 >= 0) & (q > box * (1.0005 if not blend else 1))
            if not m.any():
                continue
            a = (b0[m][:, None] * A[i[0]] + b1[m][:, None] * A[i[1]] + b2[m][:, None] * A[i[2]]) / q[m][:, None]
            col = np.clip(a[:, 2:5], 0, 1) * 2
            alpha = np.clip(a[:, 5], 0, 1)
            if name in tex:
                chain = mips.get(name)
                if chain is None:
                    chain = mips[name] = smaller(tex[name])
                uv = V[i, 3:5]
                e1, e2 = uv[1] - uv[0], uv[2] - uv[0]
                texels = abs(e1[0] * e2[1] - e1[1] * e2[0]) * chain[0].shape[0] * chain[0].shape[1]
                lod = min(len(chain) - 1, max(0, int(round(math.log2(max(1e-9, texels / abs(area))) / 2))))
                t = sample(chain[lod], a[:, 0], a[:, 1])
                col, alpha = col * t[:, :3], alpha * t[:, 3]
            col = np.clip(col, 0, 1)
            yy, xx = np.nonzero(m)
            yy, xx = yy + y0, xx + x0
            if blend and str(name).endswith('_add'):   # (a glow: its light on top of what is there)
                img[yy, xx] = np.minimum(1, img[yy, xx] + col * alpha[:, None])
                continue
            if blend:
                img[yy, xx] += (col - img[yy, xx]) * alpha[:, None]
                s = alpha > 0.5
            else:
                img[yy, xx] = col
                s = slice(None)
            zb[yy[s], xx[s]] = q[m][s]

    soft = {n: bool((t[..., 3] < 0.98).any()) for n, t in tex.items()}
    for name, P, U, C in sets:
        V = np.concatenate([(P - eye) @ M, U, C], 2)
        lim = np.array([w / 2 / fx, h / 2 / fy])
        z = V[..., 2]
        seen = (z > NEAR).any(1)
        for ax in (0, 1):
            seen &= ~((V[..., ax] > z * lim[ax]).all(1) | (V[..., ax] < -z * lim[ax]).all(1))
        see_through = str(name).endswith('_add') or soft.get(name, False) or C[..., 3].min() < 0.98
        for t in V[seen]:
            t = clip_near(t)
            if len(t) < 3:
                continue
            if see_through:
                later.append((-t[:, 2].mean(), name, t))
            else:
                draw(name, t, False)
    for _, name, t in sorted(later, key=lambda e: e[0]):
        draw(name, t, True)
    return img


def frame_of(pac11):
    """2011's pillars: (the parking lot's picture, its width taken from the left, from the right, per line), 0..1"""
    from PIL import Image
    import vs_port
    _, m = vs_port.entries(open(vs_port.matchhd11(pac11), 'rb').read())
    pics = []
    for n in range(60, 67):
        dds = next(d for name, d in vs_port.pictures(m['M%02dI' % n]) if name.lower().startswith('bstage_bg'))
        pics.append(np.asarray(Image.open(io.BytesIO(dds)).convert('RGB'), np.float32))
    P = np.stack(pics)
    if P.shape[1:3] != (H, W):
        raise ValueError('2011 backstage pictures of another size')
    differ = np.ptp(P, 0).max(2) > 24
    end = H - 52                          # (below it the seven fade out each in its own way)

    def side(D):
        width = np.array([next((x for x in range(W // 4) if D[y, x:x + 3].all()), -1) for y in range(end)], float)
        for y in np.nonzero(width < 0)[0]:
            width[y] = width[y - 1]
        k, c = np.polyfit(np.arange(end - 40, end), width[-40:], 1)
        return np.concatenate([width, k * np.arange(end, H) + c])
    left, right = side(differ), side(differ[:, ::-1])
    if not (30 < left.min() and left.max() < 130 and 30 < right.min() and right.max() < 130):
        raise ValueError('no common pillars in the 2011 backstage pictures')
    return P[6] / 255, left, right


def picture(mod, pac11, room):
    """-> the finished picture (PIL, 1024 x 512)"""
    from PIL import Image
    eye, at, fov = CAMERAS[room]
    img = render(*scene(mod, room), eye, at, fov, W * SS, H * SS)
    img = img.reshape(H, SS, W, SS, 3).mean((1, 3)) * BRIGHT
    img *= min(1, MOST / max(1e-6, img.mean()))
    img *= np.clip((H - 1 - np.arange(H)) / 45, 0, 1)[:, None, None]
    pic, left, right = frame_of(pac11)
    x = np.arange(W)
    keep = np.maximum(np.clip(left[:, None] - x, 0, 1), np.clip(right[:, None] - x[::-1], 0, 1))[..., None]
    out = pic * keep + img * (1 - keep)
    return Image.fromarray((np.clip(out, 0, 1) * 255 + .5).astype(np.uint8)).convert('RGBA')


def write(mod, pac11, room, to=None):
    """vs/bstage_BG07.dds of a mod with its arena.pac, gimmick.pac, hctp.txt and manifest.txt (to: into another folder)"""
    import svr08_char
    im = picture(mod, pac11, room)
    to = to or mod
    os.makedirs(os.path.join(to, 'vs'), exist_ok=True)
    out = os.path.join(to, 'vs', NAME)
    with open(out, 'wb') as fh:
        fh.write(svr08_char.dds_encode(im, 'DXT5'))
    return im


def add(mod, pac11, room, log, to=None):
    """write(); a mod without the picture still plays (2011's own is shown), so a failure is only told"""
    try:
        write(mod, pac11, room, to)
    except Exception as e:  # noqa: BLE001
        log('warning: no picture for the match set-up screen: %s: %s' % (type(e).__name__, e))


if __name__ == '__main__':
    a = sys.argv[1:]
    im = write(a[0], a[1], int(a[2]))
    if len(a) > 3:
        im.save(a[3])
