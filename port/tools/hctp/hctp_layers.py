"""HCTP's texture layers, scrolling textures, additive glows, and the stage's moving lights -> 2011's own ways.

HCTP side [C code + data]: a sub mesh has up to four layers of 48 bytes at its start (their count: u16 at 0xC0):
f4 colour of the lights part, f4 colour of the ambient part (the 4th of both: the layer's alpha), u32 mapping, u32,
u32 texture, u32 scroll number. DrawStageModel (0x155180) draws the sub mesh once for each layer with the model's own
blend; mapping 3 takes the offset from the model file's scroll list (count at 0x38, list at 0x3C, + 8: f2 each), which
UpdateScroll (0x1507d0) adds up at every update, 50 a second. Mapping 1 / 2 is a reflection: not converted here.
A stage model flagged 'a' is drawn with GS ALPHA 0x48 = Cs x As + Cd. 'l(n)' gives the model light n of MOT GAME 7 as
its ambient, the room's three lights stay (DrawOneModel 0x2221a0, SetAmbient); 'm(n)' moves the model by motion n.
Both run 30 key frames a second.

2011 side [C code + data]:
* shader yUVScroll: offset = 0.01 x g_fScrollU / V x the model's clock, and the clock goes up by 1 at every update
  (sub_826E6ED0; 60 a second), so HCTP's step v is 100 x v x 50 / 60. A step so big that the texture jumps (over a
  quarter of its width) is kept step for step: the look is the pattern of the jumps.
* flag 'a' = source alpha / one, alpha test > 1 (0x821868E8, sub_8270D3A0). An additive texture is stored
  times its alpha, with full alpha.
* 'l(n)' = light set n of stage entry 30000; its fill (elements 0 / 1) lights a model with black lights evenly.
* 'm(n)' = motion n of stage entry 30001 (a YMKs bank read at the stage's load when it is there, sub_82183C10; bg03 has
  one of 352 bytes): a key is a count, f3 place x 100, f3 turn, f 1.0; one frame an update; event 82 01 00 on the last
  frame starts it again (bg00 128).
"""
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)

UPDATES = 60 / 50     # (2011's updates a second to HCTP's, PAL)
AGAIN = b'\x82\x01\x00'
SCROLL_PARAMS = ['g_fScrollU', 'g_fScrollV', 'g_fScrollU2', 'g_fScrollV2', 'g_fScrollU3', 'g_fScrollV3', 'g_fScrollU4',
                 'g_fScrollV4']
LIGHT_ELEMENTS = (0, 1, 10, 11, 12)


def on():
    """HCTP_LAYERS=0: as before 23 Dec (first layers only, nothing scrolls, glows weak and still)"""
    return os.environ.get('HCTP_LAYERS', '1') != '0'


def scrolls(d):
    """a YOBJ file's scroll list: [(u, v) added at an update, taken into -0.5 .. 0.5]"""
    n, o = struct.unpack_from('<2I', d, 0x38)
    if not n or not o or n > 64:
        return []
    return [tuple((x + 0.5) % 1.0 - 0.5 for x in struct.unpack_from('<2f', d, o + 8 + 8 * k)) for k in range(n)]


def layers(sub):
    """[dict(mat, map, tex, scroll number, alpha)] of a yobj sub mesh"""
    out = []
    for k in range(max(1, min(4, sub.get('layers', 1)))):
        f = struct.unpack_from('<8f4I', sub['mat'], 48 * k)
        out.append(dict(mat=sub['mat'][48 * k:48 * k + 48], map=f[8], tex=f[10], scroll=f[11], alpha=f[3]))
    return out


def expand(M, additive=False):
    """(model, its later layers or None): the sub meshes with their scroll steps, and every further layer HCTP draws
    over the first as a sub mesh of its own. additive: all layers in the one model (their order means nothing)"""
    import copy
    if not additive and not any(l['map'] == 3 or k for m in M.meshes for s in m['subs'] for k, l in enumerate(layers(s))):
        return M, None
    first, later = copy.copy(M), copy.copy(M)
    first.meshes, later.meshes = [], []
    for m in M.meshes:
        a, b = [], []
        for s in m['subs']:
            for k, l in enumerate(layers(s)):
                if l['map'] in (1, 2):
                    continue
                n = dict(s, tex=l['tex'], mat=l['mat'], alpha=l['alpha'])
                if l['map'] == 3 and l['scroll'] < len(M.scrolls):
                    n['scroll'] = M.scrolls[l['scroll']]
                (a if additive or k == 0 else b).append(n)
        if a:
            first.meshes.append(dict(m, subs=a))
        if b:
            later.meshes.append(dict(m, subs=b))
    return first, (later if later.meshes else None)


def flatten(M, tb, mid):
    """a prop whose sub meshes have a further layer drawn over the first (what is mirrored in a car's windows) -> each such
    sub mesh with one texture, both pictures in one, new in the texture bank tb. A layer that lies still is exact. One
    that runs (mapping 3) is taken at its mean along the way it runs, a mirrored one (1 / 2) at its mean: 2011's props have
    no texture that moves, and theirs are faint"""
    import copy
    from PIL import Image
    if not any(len(layers(s)) > 1 for m in M.meshes for s in m['subs']):
        return M
    out = copy.copy(M)
    out.textures, out.meshes = list(M.textures), []
    for m in M.meshes:
        subs = []
        for s in m['subs']:
            ls = layers(s)
            if len(ls) > 1:
                pic = tb[M.textures[ls[0]['tex']]].astype(float)
                for l in ls[1:]:
                    top = Image.fromarray(tb[M.textures[l['tex']]], 'RGBA').resize(pic.shape[1::-1], Image.BILINEAR)
                    top = np.asarray(top, float)
                    if l['map']:
                        u, v = M.scrolls[l['scroll']] if l['map'] == 3 and l['scroll'] < len(M.scrolls) else (1, 1)
                        a = top[..., 3:]
                        top = np.concatenate([top[..., :3] * a, a], 2)
                        top = np.broadcast_to(top.mean(tuple(k for k, x in ((1, u), (0, v)) if x), keepdims=True), pic.shape).copy()
                        top[..., :3] /= np.maximum(top[..., 3:], 1e-6)
                    a = top[..., 3:] / 255 * l['alpha']
                    pic[..., :3] = pic[..., :3] * (1 - a) + top[..., :3] * a
                    pic[..., 3:] = pic[..., 3:] + (255 - pic[..., 3:]) * a
                name = '%s_%d' % (M.textures[ls[0]['tex']][:7], mid)   # (a world puts two letters before it, 15 at most)
                pic = np.clip(np.round(pic), 0, 255).astype(np.uint8)
                if name in tb and not np.array_equal(tb[name], pic):
                    raise SystemExit('two layered textures named ' + name)
                tb[name] = pic
                if name not in out.textures:
                    out.textures.append(name)
                s = dict(s, tex=out.textures.index(name))
            subs.append(s)
        out.meshes.append(dict(m, subs=subs))
    return out


def step(v):
    """a texture's step an update of HCTP -> 2011's g_fScroll"""
    return 100.0 * v * (1.0 if abs(v) > 0.25 else 1 / UPDATES)


def fuse(pic, uv):
    """a texture that jumps by more than a quarter of itself at each update -> (what two updates in a row show together, the
    step it glides by). On a television of 2003 the two ran into one; a sharp picture showed them in turn, and room 30's metal
    plate flickered (the user, 28 Dec). HCTP's own pattern and pace: two steps of -0.44 are one of 0.12"""
    if not any(abs(v) > 0.25 for v in uv):
        return pic, uv
    a = pic.astype(float)
    for axis, v in ((1, uv[0]), (0, uv[1])):
        n = pic.shape[axis]
        at = v * n
        k, part = int(np.floor(at)), at - np.floor(at)
        a = np.roll(a, -k, axis) * (1 - part) + np.roll(a, -k - 1, axis) * part
    both = np.clip(np.round((pic + a) / 2), 0, 255).astype(pic.dtype)
    return both, tuple(((2 * v + 0.5) % 1.0 - 0.5) / 2 for v in uv)


def scroll_shader(s, uv):
    """jboy mesh `s` with 2011's scrolling shader (material as its own St_billboard, bg02 115; the light parts stay)"""
    keep = [(n, t, v) for n, t, v in s.params if n in ('g_f4MatAmbCol', 'g_f4MatDifCol', 'g_f4SpecularCol',
                                                     'g_fSpecularLev', 'g_iSpecularPow', 'g_fHDRAlpha')]
    tex = {n: v for n, t, v in s.params if n in ('texDiffuse', 'texSpecularMap')}
    val = dict(zip(SCROLL_PARAMS, (step(uv[0]), step(uv[1]))))
    s.shader = 'yUVScroll'
    s.params = (keep + [(n, 10, struct.pack('>f', val.get(n, 0.0))) for n in SCROLL_PARAMS]
                + [('g_fSL_Scale', 10, struct.pack('>f', 0.004))]
                + [(n, 15, tex.get(n, b'\xff' * 4)) for n in ('texDiffuse', 'texSpecularMap')]
                + [('texUVScroll%d' % k, 15, b'\xff' * 4) for k in (2, 3, 4)])
    return s


# ---------------------------------------------------------------- additive glows

def glow_texture(img):
    """RGBA texture -> (its colour x alpha made as bright as it goes, full alpha; the factor it was made brighter by;
    the mean colour of what shows)"""
    a = img[..., 3:4].astype(float) / 255
    p = img[..., :3] * a
    g = 255 / max(1.0, p.max())
    out = np.full_like(img, 255)
    out[..., :3] = np.clip(np.round(p * g), 0, 255)
    return out, g, (p.reshape(-1, 3).sum(0) / max(1e-6, a.sum() * 255)).clip(1 / 255, 1)


def glow(M, tb, kinds):
    """an additive model (lit, one layer a sub mesh) for 2011: textures <name>_add in the texture bank, the vertex
    colour times the alphas. HCTP cuts texture x colour x 2 off at full before the alpha: the colour stops there too"""
    import copy
    out = copy.copy(M)
    out.textures = list(M.textures)
    out.meshes = []
    for m in M.meshes:
        subs = []
        for s in m['subs']:
            t = M.textures[s['tex']] if s['tex'] < len(M.textures) else None
            img = tb.get(t)
            if img is None or not img[..., 3].any():   # (toumei: nothing to see)
                continue
            new = (t[:11] + '_add')
            pic, g, mean = glow_texture(img)
            if any(s.get('scroll', (0, 0))):
                pic, step_ = fuse(pic, s['scroll'])
                s = dict(s, scroll=step_)
            if new in tb and not np.array_equal(tb[new], pic):
                raise SystemExit('two glow textures named ' + new)
            tb[new], kinds[new] = pic, 'glow'
            if new not in out.textures:
                out.textures.append(new)
            k = [0.5 / c for c in mean]
            strips = [[(vi, st, tuple(min(c[j], k[j]) * c[3] * s.get('alpha', 1.0) / g for j in range(3)) + (1.0,))
                       for vi, st, c in p] for p in s['strips']]
            subs.append(dict(s, tex=out.textures.index(new), strips=strips, alpha=1.0))
        if subs:
            out.meshes.append(dict(m, subs=subs))
    return out


def split_light(M, suns, tb, *keys):
    """An additive model under a light motion -> (its steady part, its moving part, [the moving part's light, 0 to 1, for each
    of keys]). HCTP: colour = min(k, steady lights + motion x v) in one pass, k = where texture x colour x 2 is full (glow). A
    2011 model takes the motion's set or the steady lights, not both, and cuts nothing off: so the curve of the vertex that
    changes most goes into the set, and each vertex gets the steady colour and the share of it that come nearest to its own
    curve. keys: light motions (frames x 3); all but the first are what the game changes the set to"""
    import copy
    import hctp_light
    n = np.concatenate([np.asarray(v, float) for v in keys])
    still = hctp_light.bake(M, (suns, np.zeros(3)))
    move = hctp_light.bake(M, ([(np.zeros(3), np.zeros(3))], np.ones(3)))
    curves = []
    for m0, m1 in zip(still.meshes, move.meshes):
        for s0, s1 in zip(m0['subs'], m1['subs']):
            t = M.textures[s0['tex']] if s0['tex'] < len(M.textures) else None
            img = tb.get(t)
            k = 0.5 / glow_texture(img)[2] if img is not None and img[..., 3].any() else np.ones(3)
            a, b = (np.array([c[:3] for st in s['strips'] for _, _, c in st]) for s in (s0, s1))
            curves.append(np.minimum(a[None] + n[:, None] * b[None], k))   # (frames, vertices, 3)
    al = np.concatenate(curves, 1)
    low, span = al.min(0), np.ptp(al, 0)
    ref = span.argmax(0)
    u = np.stack([(al[:, r, j] - low[r, j]) / max(span[r, j], 1e-9) for j, r in enumerate(ref)], 1)
    du = u - u.mean(0)
    share = (du[:, None] * (al - al.mean(0))).sum(0) / np.maximum((du ** 2).sum(0), 1e-9)
    base = np.clip(al.mean(0) - share * u.mean(0), 0, None)
    out = []
    for part, col in ((still, base), (move, share)):
        at, P = 0, copy.copy(part)
        P.meshes = []
        for m in part.meshes:
            subs = []
            for s in m['subs']:
                strips = []
                for st in s['strips']:
                    strips.append([(vi, q, tuple(float(x) for x in col[at + i]) + (c[3],)) for i, (vi, q, c) in enumerate(st)])
                    at += len(st)
                subs.append(dict(s, strips=strips))
            P.meshes.append(dict(m, subs=subs))
        out.append(P)
    cut = np.cumsum([len(v) for v in keys])[:-1]
    return out[0], out[1], np.split(u, cut)


# ---------------------------------------------------------------- the stage's keys (MOT GAME 7)

class Keys:
    def __init__(self, stage):
        sys.path.insert(0, os.path.join(HERE, 'mot'))
        import hbank
        p = os.path.join(os.path.dirname(os.path.dirname(os.path.normpath(stage))), 'm', 'MOT_GAME', '00007.bin')
        self.data = None
        if os.path.exists(p):
            _, ents, self.data = hbank.read(open(p, 'rb').read())
            self.by = {(e[0] >> 16) & 0x3FFF: e for e in ents if not e[0] & 0xFFFF}
            self.frames = hbank.frames

    def read(self, n):
        """[(frame, record without its event)], frames of the loop"""
        if self.data is None or n not in self.by:
            raise SystemExit('no stage key %d (MOT GAME 7)' % n)
        e, out = self.by[n], []
        total = e[2]
        for t, r in self.frames(self.data, e[1]):
            if t >= total:
                break
            if r and r[0] & 0x80:
                if r[1] == 1:       # (event 1 0: from the start again)
                    total = t
                    break
                r = r[1 + (r[0] & 0x7F):]
            if len(r) >= 13:
                out.append((t, r))
        return out, max(total, 1)

    @staticmethod
    def reached(k):
        """the frame each key's value is reached at: a key says where to go from its frame on, and its first byte + 1 is
        how many frames that takes (CMotionLight::Action 0x200140, ObjColor 0x200cb0). The first key is there at once"""
        return [0 if i == 0 else t + r[0] + 1 for i, (t, r) in enumerate(k)]

    def light(self, n):
        """(colour at each frame of a loop) of a light key"""
        k, total = self.read(n)
        return self._line(self.reached(k), [struct.unpack_from('<3H', r, 7) for _, r in k], total) / 4096

    def places(self, n):
        """(place, turn at each frame of a loop) of a model motion"""
        k, total = self.read(n)
        t = self.reached(k)
        return (self._line(t, [struct.unpack_from('<3h', r, 1) for _, r in k], total) / 100,
                self._line(t, [struct.unpack_from('<3h', r, 7) for _, r in k], total) * 2 * np.pi / 65536)

    @staticmethod
    def _line(t, v, total):
        v = np.array(v, float)
        return np.stack([np.interp(np.arange(total), t, v[:, j]) for j in range(3)], 1)


def twice(v):
    """30 frames a second -> 60, a loop"""
    v = np.asarray(v, float)
    out = np.empty((2 * len(v), v.shape[1]))
    out[0::2] = v
    out[1::2] = (v + np.roll(v, -1, 0)) / 2
    return out


def _track(records):
    """one record a frame, the last one with the event that starts the track again"""
    import ymks
    recs = [(k, (AGAIN if k == len(records) - 1 else b'') + r) for k, r in enumerate(records)]
    return ymks.build_stream(ymks.make_stream(recs, len(recs)))


def add_lights(bank, sets):
    """stage entry 30000 with sets {number: colour at each update (2011's scale: 1 = as painted)}: an even fill,
    the lights black. Places and turns as set 100's"""
    import ymks
    B = ymks.read_bank(bank)
    for n, col in sets.items():
        if any(e['id'] == n for e in B.entries):
            raise SystemExit('light set %d is there already' % n)
        for y in LIGHT_ELEMENTS:
            stock = next(r for _, r in ymks.parse_stream(B.find(100, 0, y)['data']).records() if len(r) == 25)
            recs = [b'\0' + stock[1:19] + struct.pack('<3H', *[int(min(65535, round(c * 4096))) if y <= 1 else 0 for c in v])
                    for v in col]
            ymks.insert_motion(B, n, 0, y, _track(recs), len(recs))
    return ymks.write_bank(B)


def motion_bank(head, motions):
    """stage entry 30001 from {number: [(place, turn) at each update]}; head: a YMKs bank's first 0x110 bytes"""
    import ymks
    B = ymks.Bank(bytes(head[:0x110]), [])
    for n, keys in motions.items():
        recs = [b'\0' + struct.pack('<7f', *[c * 100 for c in p], *r, 1.0) for p, r in keys]
        ymks.insert_motion(B, n, 0, 0, _track(recs), len(recs))
    return ymks.write_bank(B)


# ---------------------------------------------------------------- a fake stage's extra entry (hctp_fake56 -> world_stage)
EXTRA = 60777


def pack_extra(lights, motions):
    import json
    return json.dumps(dict(lights={str(n): np.round(v, 5).tolist() for n, v in lights.items()},
                           motions={str(n): [np.round(p, 4).tolist(), np.round(r, 5).tolist()]
                                    for n, (p, r) in motions.items()})).encode()


def unpack_extra(b):
    import json
    d = json.loads(b.decode())
    return ({int(n): np.array(v) for n, v in d['lights'].items()},
            {int(n): (np.array(p), np.array(r)) for n, (p, r) in d['motions'].items()})
