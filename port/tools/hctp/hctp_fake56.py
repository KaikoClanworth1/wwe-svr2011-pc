"""HCTP backstage room -> a stand-in "bg56" EPAC that svr08_stage.py builds into bg78.

    python hctp_fake56.py <HCTP stage dir> <2011 bg78.pac> <out fake.pac> [--tone t] [--report]

The fake holds STG/0056 PACH with: room models as JBOY at parking ids (0-18,
skipping 6/7/11/16 which the game hides at times), 200 = DDS texture bundle
(with mips), 996 = HCTP 00999 collision, 50001 = flags (HCTP letters; k -> s).
Blend-alpha submeshes of the opaque room models go to one extra model (flag s).
"""
import io
import struct
import os
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # (its own folder: the embeddable Python doesn't add it)
import svrfmt as f  # noqa: E402
import jboy  # noqa: E402
import arena_tool as at  # noqa: E402
import svr08_stage as s8  # noqa: E402

import hctp2jboy  # noqa: E402
import hctp_layers  # noqa: E402
import hctp_light  # noqa: E402
import yobj  # noqa: E402

# HCTP room model -> (fake id, flags)
ROOM_30 = {
    1: (0, 'n p'), 2: (1, 'n w'), 3: (2, 'n w'), 4: (3, 'n'), 11: (4, 'n w'),
    13: (8, 'n'), 16: (9, 'n'), 12: (10, 'n'), 18: (10, 'n'),   # (12 = the cage, drawn with the railings: not on 5)
    30: (12, 'n s'), 31: (13, 'n s'),
    40: (14, 'n a z'), 42: (17, 'n w'),
}
if hctp_layers.on():
    ROOM_30[41] = (14, 'n a z')   # (hansha: a glint on the floor that jumps about at every update; a white streak while its
    #                                texture's alpha was not multiplied in)
if os.environ.get('HCTP_DROP_W'):   # (a world: never drawn in play; 42 comes back as the piece behind the gates, BEHIND)
    ROOM_30 = {i: v for i, v in ROOM_30.items() if 'w' not in v[1].split()}
# (never 2, 5 or 18: entering a backstage room, 2011 gives just these three the 'w' flag whatever 50001 says -
# sub_82531F30: sub_8252FED8(2 / 5 / 18, 1) -, so only its move cameras show them. The see-through layer was on 18 until
# 23 Dec: room 30's cage wire, room 35's trees and balusters were never drawn. re_effects.md 7.4b)
ALPHA_ID = 19
# parking model ids free for room models (the game hides 6, 7, 11 and 16 at times; 19 = the alpha parts)
# (2 left free too, since 17 Dec: room 35's base block, mesh 14-17 of the group on id 2, drew black from the
# lions' side; on id 3 / with the groups moved off 0-3 it drew - b8_v35_black_sheet.png. The game hides parts of
# parking model 2 by the camera, as it hides 6 / 7 / 11 / 16; 24-mesh groups on the same id stayed black)
# (never 5: 2011 hides what sits there whatever its flags say - room 30's fixed cage walls and top were missing
# [C pictures lt2_after_v1 / _v2, boxes.py: only the cage's props drawn], as the first SvR's lot lost its walls)
FREE_IDS = (0, 1, 3, 4, 8, 9, 10, 12, 13, 14, 15, 17)
# What stands behind a room's gates (re_behind_gates.md): the 'w' models HCTP's own door cameras show. In a world they
# are one model of their own, 'n w' - 2011 leaves it out in play, the core shows it in the door scene (hctp.txt 'behind')
# (rooms 30, 31, 32 and 35: with every other 'w' model, front walls and ceilings too - their fixed cameras (areacam.cpp) look at
# them, as HCTP's door cameras do. Left out: 32/22 and 32/40, a shadow and a light layer, 31/41 and 31/42, light layers:
# one solid model can't carry them)
BEHIND = {30: (2, 3, 11, 42), 31: (2, 3, 4, 12, 23, 43), 32: (1, 2, 10, 41), 33: (19, 20, 26), 34: (40, 41),
          35: (31, 32, 33, 34)}
BEHIND_ID = 15


def behind_of(room):
    return BEHIND.get(room, ()) if os.environ.get('HCTP_DROP_W') else ()
MAX_MESHES = int(os.environ.get('HCTP_MAX_MESHES', '64'))   # (test aid: smaller groups; 2011's own stage models have at most 12)


def room_table(stage):
    """Any room: {fake id: ([HCTP room model ids], flags)} from its 50001 flag list - event-only
    models ('e') left out, models with the same flags merged into one (the parking slot has 15
    free ids), unlisted room models (< 100) as 'n'."""
    import os
    import re
    fl = {}
    name = '50001.bin' if os.path.exists(os.path.join(stage, '50001.bin')) else '50001.txt'
    raw = open(os.path.join(stage, name), 'rb').read().decode('shift_jis', 'replace')
    for line in raw.splitlines():
        line = line.split(';')[0].split('//')[0].strip()
        m = re.match(r'(\d+)\s*(.*)', line)
        if m:
            fl[int(m.group(1))] = ' '.join(m.group(2).split()) or 'n'
    ids = sorted(int(n[:5]) for n in os.listdir(stage) if n.endswith('.yobj') and int(n[:5]) < 100)
    groups = {}
    for i in ids:
        f_ = fl.get(i, 'n')
        if 'e' in f_.split() or str(i) in os.environ.get('HCTP_SKIP_MODELS', '').split(','):  # (test aid: skip ids)
            continue
        # ('w': shown only by HCTP's move cameras, never in play - HCTP_DROP_W leaves them out: the world
        # stage's mesh count)
        if 'w' in f_.split() and os.environ.get('HCTP_DROP_W'):
            continue
        # (additive layers with a light or a motion - room 33's light pools 45-47 and flashes 48, room 35's basin
        # water 30 - are converted since hctp_layers.py; HCTP_LAYERS=0 leaves them out as before)
        if 'a' in f_.split() and ('l(' in f_ or 'm(' in f_) and not hctp_layers.on():
            continue
        # (test aid HCTP_OWN_GROUP=<HCTP model ids>: each in a group of its own, its first mesh 0)
        own = str(i) in os.environ.get('HCTP_OWN_GROUP', '').split(',')
        # (room 35's tower: HCTP draws it see-through while a man is behind it - CTouTranslucence 0x22c990, re_effects.md
        # 13 -, so it is a model of its own; in room 36 it is a plain one)
        own = own or (i == 40 and os.path.basename(os.path.normpath(stage)).endswith('0035'))
        groups.setdefault(f_ + ('\0%d' % i if own else ''), []).append(i)
    if len(groups) > len(FREE_IDS):
        raise SystemExit(f'{len(groups)} model groups, {len(FREE_IDS)} free ids')
    # (HCTP_SKIP_IDS: more fake ids not to use)
    skip = {int(v) for v in os.environ.get('HCTP_SKIP_IDS', '').split(',') if v}
    free = [i for i in FREE_IDS if i not in skip and not (i == BEHIND_ID and behind_of(int(os.path.basename(os.path.normpath(stage))[-2:])))]
    if len(groups) > len(free):
        raise SystemExit(f'{len(groups)} model groups, {len(free)} free ids')
    return {fid: (hids, f_.split('\0')[0]) for fid, (f_, hids) in zip(free, sorted(groups.items(), key=lambda g: g[1][0]))}


def lamp_model(stage):
    """the parking id of room 30's button lamps (build() puts them there; hctp.txt's 'lamp' line names it)"""
    used = {i for i, _ in ROOM_30.values()} | ({BEHIND_ID} if behind_of(30) else set())
    return next(i for i in FREE_IDS if i not in used)


def merge_jboy(parts, name):
    """JBOY models -> one (meshes appended, texture slots remapped onto one list)."""
    merged = None
    for J in parts:
        if merged is None:
            merged = J
            continue
        for s in J.meshes:
            k = [i for i, (n, t, v) in enumerate(s.params) if n == 'texDiffuse'][0]
            slot = struct.unpack('>i', s.params[k][2][:4])[0]
            tn = J.textures[slot]
            if tn not in merged.textures:
                merged.textures.append(tn)
            n, t, v = s.params[k]
            s.params[k] = (n, t, struct.pack('>i', merged.textures.index(tn)) + v[4:])
            merged.meshes.append(s)
    merged.name = name
    merged.nodes[0]['name'] = name
    merged.nodes[0]['sphere'] = hctp2jboy.sphere_of([v[:3] for s in merged.meshes for v in s.verts])
    return merged


def two_level_cut(img):
    """A texture whose alpha has only a few values, mostly two levels with the
    top one opaque (kanami2 152/255, sunoko2 54/255): drawn with the PS2 alpha
    test, which drops the lower level -> the cut between the levels, else None."""
    u, c = np.unique(img[..., 3], return_counts=True)
    if len(u) > 6 or u[-1] != 255:
        return None
    lv = [int(v) for v, n in zip(u, c) if n >= 0.01 * c.sum()]
    if len(lv) != 2 or lv[0] == 0:
        return None
    return (lv[0] + 255) // 2


# Wire and slats drawn as cut-outs (alpha tested, solid, writing depth) though their edges are soft: many panels in one
# blended mesh hide each other by their order. Texture -> the alpha that counts as solid. HCTP blends them and lets only
# alpha > 64 write depth (TEST 0x5120D); kanami1 at 96 covers 0.34 of its panel - as kanami2, the cut-out wire of the
# same cage, 0.35 (HCTP's blend: 0.31 on average).
WIRE = {'kanami1': 96, 'sunoko1': 128, 'hone1': 128}


def wire_alpha(img, thr):
    """its alpha stretched so that thr becomes 128, where the cut-outs are cut"""
    out = img.copy()
    out[..., 3] = np.interp(img[..., 3], (0, thr, 255), (0, 128, 255)).round().astype(np.uint8)
    return out


def alpha_kind(img, name=None):
    a = img[..., 3]
    if name in WIRE:
        return 'cut'
    if two_level_cut(img):
        return 'cut'
    # (kanami2, the cage poles' strip: alpha 152 over most of it - a soft dark edge, not opaque)
    if (a < 128).mean() < 0.002 and (a < 250).mean() < 0.1:
        return 'opaque'
    mid = ((a > 16) & (a < 240)).mean()
    return 'cut' if mid < 0.03 else 'blend'


def bleed(img, steps=8):
    """Transparent texels take their visible neighbours' colour (wrapped), so
    filtering doesn't pull the black they store into cut-out edges."""
    rgb = img[..., :3].astype(np.float32)
    known = img[..., 3] >= 128
    if known.all() or not known.any():
        return img
    for _ in range(steps):
        acc = np.zeros_like(rgb)
        cnt = np.zeros(known.shape, np.float32)
        for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0), (1, 1), (1, -1), (-1, 1), (-1, -1)):
            k = np.roll(known, (dy, dx), (0, 1))
            acc += np.roll(rgb, (dy, dx), (0, 1)) * k[..., None]
            cnt += k
        grow = ~known & (cnt > 0)
        rgb[grow] = acc[grow] / cnt[grow][:, None]
        known = known | grow
        if known.all():
            break
    out = img.copy()
    out[..., :3] = np.clip(rgb + 0.5, 0, 255).astype(np.uint8)
    return out


def upscale(img, k):
    """k x larger, smooth (Lanczos) with the texture's tiling wrapped round, so
    the PS2 texels and the DXT 4x4 blocks don't show as squares when magnified."""
    h, w = img.shape[:2]
    if k <= 1:
        return Image.fromarray(img, 'RGBA')
    big = Image.fromarray(np.tile(img, (3, 3, 1)), 'RGBA').resize((3 * w * k, 3 * h * k), Image.LANCZOS)
    return big.crop((w * k, h * k, 2 * w * k, 2 * h * k))


# (HCTP_TEX_UPSCALE: at most this upscale, see-through textures half of it - the world stage uses 2: its
# textures, its props' and their GPU buffers share one memory window)
UPSCALE = int(os.environ.get('HCTP_TEX_UPSCALE', '4'))


# The smaller levels of see-through textures too (smaller()). HCTP_ROOM_MIPS=0: one level, as every set up to mods_b50 has.
# The game sets up 3 levels for a texture with both sides 32 or more, however many the file has (m4's texture log), so from
# afar it read two that were never filled
MIPS = os.environ.get('HCTP_ROOM_MIPS', '1') != '0'


BAYER = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16.0
SPREAD = 12.0       # (of 255)


def near(rgb, have):
    """the points that have no colour of their own take their neighbours'"""
    rgb, have = rgb.copy(), have.copy()
    while have.any() and not have.all():
        p, m = np.pad(rgb * have[..., None], ((1, 1), (1, 1), (0, 0))), np.pad(have.astype(float), 1)
        s_ = sum(p[1 + y:p.shape[0] - 1 + y, 1 + x:p.shape[1] - 1 + x] for y in (-1, 0, 1) for x in (-1, 0, 1))
        n = sum(m[1 + y:m.shape[0] - 1 + y, 1 + x:m.shape[1] - 1 + x] for y in (-1, 0, 1) for x in (-1, 0, 1))
        new = ~have & (n > 0)
        rgb[new] = s_[new] / n[new][:, None]
        have |= new
    return rgb


def smaller(im, kind):
    """the smaller levels of an RGBA picture, down to 4 x 4 as the solid textures have them. 'cut': alpha stays 0 / 255 with
    the same share solid on each level (averaged, a fence's wires fall below the cut-off and it vanishes), of about equal
    points those spread evenly (SPREAD: else a fence is whole at its top and gone below); 'blend': colour and
    alpha averaged, the colour by how solid each point is; 'add': both averaged as they are, black adds nothing"""
    f = np.asarray(im, np.float64)
    h, w = f.shape[:2]
    share = f[..., 3].mean() / 255.0
    out = []
    cover = f[..., 3:]                      # (how solid, averaged from the first level on: not from the cut levels)
    while w > 4 or h > 4:
        w2, h2 = max(1, w // 2), max(1, h // 2)
        box = lambda x: x.reshape(h2, h // h2, w2, w // w2, -1).mean((1, 3))   # noqa: E731
        c, a = f[..., :3], f[..., 3:]
        cov = box(a)
        rgb = box(c) if kind == 'add' else np.where(cov > 0, box(c * a) / np.maximum(cov, 1e-9), box(c))
        if kind == 'cut':
            cover = box(cover)
            rank = cover[..., 0] + SPREAD * np.tile(BAYER, (h2 // 4 + 1, w2 // 4 + 1))[:h2, :w2]
            solid = np.zeros(rank.size)
            solid[np.argsort(-rank.ravel(), kind='stable')[:int(round(share * rank.size))]] = 255.0
            cov = solid.reshape(cov.shape) * (cover > 0)
            rgb = np.where(box(a) > 0, rgb, near(rgb, box(a)[..., 0] > 0))
        f = np.concatenate([rgb, cov], 2)
        w, h = w2, h2
        out.append(Image.fromarray(np.clip(np.round(f), 0, 255).astype(np.uint8), 'RGBA'))
    return out


def dds_file(levels, fmt):
    out = None
    for lv in levels:
        b = io.BytesIO()
        lv.save(b, 'DDS', pixel_format=fmt)
        v = b.getvalue()
        out = bytearray(v) if out is None else out + v[128:]
    struct.pack_into('<I', out, 8, struct.unpack_from('<I', out, 8)[0] | 0x20000)
    struct.pack_into('<I', out, 28, len(levels))
    struct.pack_into('<I', out, 108, struct.unpack_from('<I', out, 108)[0] | 0x400008)
    return bytes(out)


def dds(img, alpha):
    h0, w0 = img.shape[:2]
    k = 1
    while k < (min(UPSCALE, 4) if alpha == 'opaque' else max(1, UPSCALE // 2)) and max(w0, h0) * k * 2 <= (512 if alpha == 'opaque' else 256):
        k *= 2
    src = img
    if alpha == 'glow':   # (hctp_layers.glow: no alpha, black adds nothing)
        alpha = 'opaque'
    if alpha == 'add':   # (an additive layer's texture: no bleed - its black, see-nothing texels stay black)
        a_ = np.array(upscale(img, k))
        a_[a_[..., 3] <= WATER_CUT, :3] = 0   # (again after the smooth upscale, which blends colour back in)
        im = Image.fromarray(a_, 'RGBA')
        return dds_file([im] + (smaller(im, 'add') if MIPS else []), 'DXT5')
    if alpha == 'cut' and two_level_cut(img):  # (the lower level is a hole: no colour of its own)
        src = img.copy()
        src[..., 3] = np.where(img[..., 3] >= two_level_cut(img), 255, 0)
    im = upscale(bleed(src) if alpha != 'opaque' else src, k)
    if alpha == 'cut':             # keep cut-outs crisp: alpha back to 0 / 255
        thr = two_level_cut(img) or 128
        r, g, b, a = im.split()
        im = Image.merge('RGBA', (r, g, b, a.point(lambda v: 255 if v >= thr else 0)))
    w, h = im.size
    if alpha != 'opaque':
        return dds_file([im] + (smaller(im, alpha) if MIPS else []), 'DXT5')
    levels = [im]
    while w > 4 or h > 4:
        w, h = max(1, w // 2), max(1, h // 2)
        levels.append(levels[-1].resize((w, h), Image.BOX))
    return dds_file(levels, 'DXT1')


class TexBank(dict):
    """A room's texture bank; a name the bank lacks (room 32's doa_nob2: HCTP leaves it unset)
    gets its nearest sibling (same name without the trailing digits), else a grey texel."""

    def __missing__(self, name):
        base = name.rstrip('0123456789')
        for k in sorted(self):
            if k.startswith(base):
                print(f'texture {name}: not in the bank, using {k}')
                self[name] = self[k]
                return self[k]
        print(f'texture {name}: not in the bank, grey')
        self[name] = np.full((4, 4, 4), 128, np.uint8)
        return self[name]


def copy_of(M, kind):
    """A room model's second copy: 'r' mirrored in the YZ plane (x -> -x, each strip's winding
    turned by a leading repeat of its first vertex), 'y' turned 180 about Y."""
    import copy
    C = copy.copy(M)
    C.meshes = []
    flip = np.array([-1.0, 1.0, 1.0]) if kind == 'r' else np.array([-1.0, 1.0, -1.0])
    for m in M.meshes:
        n = dict(m, pos=m['pos'][:, :3] * flip if m['pos'].shape[1] == 3 else
                 np.concatenate([m['pos'][:, :3] * flip, m['pos'][:, 3:]], 1),
                 nrm=m['nrm'][:, :3] * flip if m['nrm'].shape[1] == 3 else
                 np.concatenate([m['nrm'][:, :3] * flip, m['nrm'][:, 3:]], 1))
        if kind == 'r':
            n['subs'] = [dict(s, strips=[[st[0]] + list(st) for st in s['strips'] if len(st)]) for s in m['subs']]
        C.meshes.append(n)
    return C


def texbank(stage):
    t = yobj.texbank(open(stage + '/00200.bin', 'rb').read())
    if os.path.exists(stage + '/prop_textures.bin'):  # (the first SvR's: its gimmick pack has its own, svr1_room.py)
        t.update(yobj.texbank(open(stage + '/prop_textures.bin', 'rb').read()))
    return TexBank((n, wire_alpha(img, WIRE[n]) if n in WIRE else img) for n, img in t.items() if img is not None)


def split_alpha(M, kinds):
    """-> (opaque model, alpha-only model) as yobj models sharing data."""
    import copy
    op, al = copy.copy(M), copy.copy(M)
    op.meshes, al.meshes = [], []
    for m in M.meshes:
        so = [s for s in m['subs'] if kinds.get(M.textures[s['tex']]) != 'blend']
        sa = [s for s in m['subs'] if kinds.get(M.textures[s['tex']]) == 'blend']
        if so:
            op.meshes.append(dict(m, subs=so))
        if sa:
            al.meshes.append(dict(m, subs=sa))
    return op, al


# (the fountains' water as a stage layer, hctp_props.fountain_waters: HCTP's alpha test drops texels of alpha <= 0x20
# (TEST 0x5120D, PS2 alpha 0x80 = 1.0, so 0x20 is 64 of 255 here); additive with no test, they are made black so they
# add nothing. Material as 2011's own additive stage model bg00 66 ar_sak_a: yDefault, +88 = 6, these parameters)
WATER_CUT = 64
# but its shine, 0.5 there: the shine is added whatever the texture says, so an upright glow came out as a solid white
# square (room 30's button lamps, build 45); HCTP has none
AR_SAK_A = {'g_f4MatAmbCol': b'\x3f\x80\x00\x00' * 4, 'g_f4MatDifCol': b'\x3f\x80\x00\x00' * 4,
            'g_f4SpecularCol': b'\x3f\x80\x00\x00' * 4, 'g_fSpecularLev': b'\x00' * 4,
            'g_iSpecularPow': b'\x00\x00\x00\x05', 'g_fHDRAlpha': b'\x3f\x80\x00\x00', 'g_bUseGlow': b'\x00\x00\x00\x00'}


def additive_jboy(M, tmpl, tone):
    """hctp_layers.glow's model -> JBOY for an 'a' stage model, seen from both sides as the PS2 drew it"""
    J = hctp2jboy.convert(M, tmpl, tone=tone, double_sided=True)
    for s in J.meshes:
        s.params = [(n_, t_, AR_SAK_A.get(n_, v_)) for n_, t_, v_ in s.params]
    return J


def behind_model(stage, ids, tb, kinds, tmpl, tone, lights):
    """the pieces behind a room's gates as one model. All of it stays in this model (the see-through layer 19 is always
    drawn): a soft texture gets a copy <name>_bh, solid - what shows through is HCTP's black - or, with holes, cut out"""
    import copy
    parts = []
    for i in ids:
        M = yobj.read(open(f'{stage}/{i:05d}.yobj', 'rb').read())
        M = copy.copy(M)
        M.textures = list(M.textures)
        for k, t in enumerate(M.textures):
            if kinds.get(t) != 'blend':
                continue
            new, img = t[:12] + '_bh', tb[t].copy()
            a = img[..., 3:4].astype(float) / 255
            if a.min() > 0.1:
                img[..., :3] = np.round(img[..., :3] * a)
                img[..., 3] = 255
                kinds[new] = 'opaque'
            else:
                kinds[new] = 'cut'
            if new in tb and not np.array_equal(tb[new], img):
                raise SystemExit('two textures named ' + new)
            tb[new], M.textures[k] = img, new
        parts.append(hctp2jboy.convert(hctp_light.bake(M, lights), tmpl, tone=tone, double_sided=True))
    return merge_jboy(parts, 'hctp_behind')


def placed(M, pos, ry):
    """a gimmick's model at its place in the room, HCTP world space"""
    import copy
    import hctp_props
    R = hctp_props.rot_y(ry)
    W = copy.copy(M)
    W.meshes = [dict(m, pos=m['pos'][:, :3] @ R + np.array(pos), nrm=m['nrm'][:, :3] @ R) for m in M.meshes]
    return W


def bowl_water(stage, room, lights):
    """the thin water HCTP draws over the fountains' bowl 1226 (its second texture layer, 0.15 strong, scrolling): a prop
    can't show so weak a layer, the stage's see-through model can - the bowl never moves"""
    import hctp_props
    out = []
    for mid, pos, ry in hctp_props.fountain_waters(stage, room, 3):
        more = hctp_layers.expand(yobj.read(open(f'{stage}/50101/{mid:05d}.yobj', 'rb').read()))[1]
        if more is not None:
            out.append(hctp_light.bake(placed(more, pos, ry), lights))
    return out


SURFACE, SURFACE_MODEL = 9, 1213   # (ParticleData row 9, CGmFountainSurfaceOfWater, and the model it names)


def pool_water(stage, lights):
    """room 36: the water in the two big basins. It is no stage model there (room 35 has model 30) but comes with the
    water surface, particle row 9: model 1213, two weak layers of water_a, each with its own scroll. HCTP's second part,
    the wave net over it: pool_mirror, and its rings hctp_fx.RIPPLE"""
    import hctp_props
    out = []
    for _, t, pos, ry in hctp_props.placements(stage):
        if t == SURFACE:
            M = yobj.read(open(f'{stage}/50101/{SURFACE_MODEL:05d}.yobj', 'rb').read())
            out += [hctp_light.bake(placed(p, pos, ry), lights) for p in hctp_layers.expand(M) if p is not None]
    return out


NET, NET_COLOUR, NET_INSIDE = 3000, (0.8, 0.9, 1.0, 0.8), 0.6   # (0x41b1c0 the material, 0x468678 a point's strength)
MIRROR_EYE = 25.0


def pool_mirror(stage):
    """room 36: the wave net at rest over each basin's water (CWater::Update 0x29cbe0): the picture suimen, added, as it is
    mirrored in a level surface - u, v = (1 - d / (1 + d.y)) / 2, d the way from the eye to the point. HCTP works that out
    for the camera at every update; ours is as seen from the room's middle, MIRROR_EYE up, and stays so"""
    import copy
    import hctp_props
    out = []
    for _, t, pos, ry in hctp_props.placements(stage):
        if t != SURFACE:
            continue
        d = open(f'{stage}/50101/{NET:05d}.bin', 'rb').read()
        x0, z0, sx, sz = (struct.unpack_from('<f', d, 8 + o)[0] for o in (0x30, 0x38, 0x40, 0x44))
        nx, nz = struct.unpack_from('<2I', d, 8 + 0x54)
        bits = np.unpackbits(np.frombuffer(d, np.uint8, (nx * nz + 7) // 8, 8 + struct.unpack_from('<I', d, 8 + 0x74)[0]),
                             bitorder='little')[:nx * nz]
        P = np.array([(x0 + sx * i, 0.0, z0 + sz * k) for k in range(nz) for i in range(nx)])
        W = P @ hctp_props.rot_y(ry) + np.array(pos)
        mid = np.array([p for _, t_, p, _ in hctp_props.placements(stage) if t_ == SURFACE]).mean(0)
        v = W - (mid - [0, MIRROR_EYE, 0])
        v /= np.linalg.norm(v, axis=1)[:, None]
        uv = (1 - v[:, [0, 2]] / (1 + v[:, 1:2])) / 2
        W[:, 1] -= 0.1   # (over the water, which 2011 draws in another pass)

        def point(n):
            return (n, (float(uv[n, 0]), float(uv[n, 1]), 1.0),
                    tuple(c / 2 for c in NET_COLOUR[:3]) + (NET_COLOUR[3] * NET_INSIDE * float(bits[n]),))
        strips = [[point(n) for n in (a, a + nx, a + 1, a + nx + 1)] for k in range(nz - 1) for i in range(nx - 1)
                  for a in (k * nx + i,) if bits[[a, a + 1, a + nx, a + nx + 1]].any()]
        M = yobj.read(open(f'{stage}/50101/{SURFACE_MODEL:05d}.yobj', 'rb').read())
        M = copy.copy(M)
        M.textures = ['suimen']
        M.meshes = [dict(M.meshes[0], pos=W, nrm=np.tile([0.0, -1.0, 0.0], (len(W), 1)),
                         subs=[dict(M.meshes[0]['subs'][0], tex=0, strips=strips, alpha=1.0, layers=1)])]
        out.append(M)
    return out


def fountain_water_model(stage, room, tb, kinds, tmpl, tone, lights=None):
    """the room's fountain water (HCTP 1225 at each fountain's place and turn, HCTP world space) as one JBOY, its
    texture copies renamed <name>_add with the cut texels black - or None"""
    import copy
    import hctp_props
    parts = []
    for mid, pos, ry in hctp_props.fountain_waters(stage, room):
        M = yobj.read(open(f'{stage}/50101/{mid:05d}.yobj', 'rb').read())
        R = hctp_props.rot_y(ry)   # (row vectors, as the props' collision: w = l @ R + p)
        W = copy.copy(M)
        W.meshes = []
        for m in M.meshes:
            p, n = m['pos'], m['nrm']
            p2 = p[:, :3] @ R + np.array(pos)
            n2 = n[:, :3] @ R
            W.meshes.append(dict(m, pos=np.concatenate([p2, p[:, 3:]], 1) if p.shape[1] > 3 else p2,
                                 nrm=np.concatenate([n2, n[:, 3:]], 1) if n.shape[1] > 3 else n2))
        if hctp_layers.on():   # (all four layers, each with its own scroll and strength, nothing cut: a texel under
            #                    HCTP's alpha test only leaves the depth alone)
            W = hctp_light.bake(hctp_layers.expand(W, True)[0], lights)
            parts.append(additive_jboy(hctp_layers.glow(W, tb, kinds), tmpl, tone))
            continue
        W = hctp_light.bake(W, lights)
        W.textures = [t + '_add' for t in M.textures]
        for t in M.textures:
            if t + '_add' not in tb:
                img = tb[t].copy()
                img[img[..., 3] <= WATER_CUT, :3] = 0
                tb[t + '_add'] = img
                kinds[t + '_add'] = 'add'
        parts.append(hctp2jboy.convert(W, tmpl, tone=tone, double_sided=True, alpha=1.0))
    if hctp_layers.on():
        parts += [additive_jboy(hctp_layers.glow(M, tb, kinds), tmpl, tone) for M in pool_mirror(stage)]
    if not parts:
        return None
    J = merge_jboy(parts, 'hctp_water')
    if hctp_layers.on():
        return J
    for s in J.meshes:
        s.shader, s.u88 = 'yDefault', 6
        s.raw = bytearray(s.raw)
        struct.pack_into('>I', s.raw, 0x88, 6)   # (jboy.write takes +88 from the raw descriptor)
        s.params = [(n_, t_, AR_SAK_A.get(n_, v_)) for n_, t_, v_ in s.params]
    return J


def build(stage, p78, out, tone=1.0, report=False, with_props=True, climb_remap=None):
    _, _, _, _, e78 = s8.stage(p78)
    d78 = {i: s8.unpack(b) for i, b in e78}
    tmpl = hctp2jboy.template(d78)
    lights = hctp_light.lights_of(stage) if hctp_light.on() else None
    if lights:
        hctp_light.matte_template(tmpl)
    tb = texbank(stage)
    kinds = {n: alpha_kind(img, n) for n, img in tb.items() if img is not None}

    def moving_light(M, fl, *ns):
        """additive model M under light motion ns[0] (the others: what the game changes it to): the sets go to 2011's bank, what
        never changes to a still copy, as additive layers sum. -> the moving part, lit (hctp_layers.split_light)"""
        still, move, sets = hctp_layers.split_light(M, lights[0], tb, *(keys.light(n) for n in ns))
        for n, v in zip(ns, sets):
            v = hctp_layers.twice(v) * hctp_light.GAIN
            if n in set_lights and not np.allclose(set_lights[n], v, atol=1e-3):
                raise SystemExit(f'light motion {n} moves two models that need different sets')
            set_lights[n] = v
        if max(max(c[:3]) for m in still.meshes for s in m['subs'] for p in s['strips'] for _, _, c in p) > 0.02:
            steady.append((' '.join(k for k in fl.split() if k in 'nakzwp'),
                           additive_jboy(hctp_layers.glow(still, tb, kinds), tmpl, tone)))
        return move

    def see_through(t):   # (cut-outs - fences, grilles, foliage: both sides; solid walls stay culled, so a
        return kinds.get(t) in ('cut', 'blend')   # camera outside a room still sees in)
    models = {}
    flags = {}
    alpha_parts = []
    room_no = int(os.path.basename(os.path.normpath(stage))[-2:])
    layered = hctp_layers.on()
    keys = hctp_layers.Keys(stage) if layered else None
    steady = []
    set_lights, set_motions = {}, {}   # (what 2011's light set / motion banks need: hctp_layers.EXTRA)
    import re
    if os.path.basename(os.path.normpath(stage)).endswith('0030'):
        table = {}
        for hid, (fid, fl) in ROOM_30.items():
            table.setdefault(fid, ([], fl))[0].append(hid)
    else:
        table = room_table(stage)
    for fid, (hids, fl) in table.items():
        parts = []
        for hid in hids:
            M = yobj.read(open(f'{stage}/{hid:05d}.yobj', 'rb').read())
            # HCTP draws an 'r' model a second time mirrored in the YZ plane and a 'y' one turned
            # 180 about Y (rooms 35 / 36: one half of the fountain square); 2011 has no such
            # flags, so the copies are baked in
            for Mi in [M] + [copy_of(M, k) for k in ('r', 'y') if k in fl.split()]:
                lit, more = lights, None
                if layered:
                    Mi, more = hctp_layers.expand(Mi, 'a' in fl.split())
                    key = re.search(r'l\((\d+)\)', fl)
                    if key and lights:   # (the key is the model's ambient; the three lights stay)
                        amb = keys.light(int(key[1]))
                        lit = (lights[0], amb[0])
                        if np.ptp(amb, 0).max() > 0:
                            if 'a' not in fl.split():
                                raise SystemExit(f'model {hid}: a light motion on a solid model')
                            if more is not None:
                                raise SystemExit(f'model {hid}: a light motion over two layers')
                            Mi, lit = moving_light(Mi, fl, int(key[1])), None   # (lit already)
                Mi = hctp_light.bake(Mi, lit)   # (HCTP's room lights, in the vertex colours)
                if more is not None:   # (drawn over the first layer, a little of it: with the see-through parts)
                    alpha_parts.append(hctp_light.bake(more, lit))
                if layered and 'a' in fl.split():
                    G = hctp_layers.glow(Mi, tb, kinds)
                    if G.meshes:   # (31/41 has no faces in HCTP's file)
                        parts.append(additive_jboy(G, tmpl, tone))
                    continue
                if 's' in fl.split() or 'a' in fl.split():
                    op, al = Mi, None
                else:
                    op, al = split_alpha(Mi, kinds)
                # (additive layers - 'a', drawn plain translucent - at a quarter: street-light pools and
                # Times Square's traffic-light glows covered the street in solid colour)
                J = (hctp2jboy.convert(op, tmpl, tone=tone, double_sided=see_through,
                                       alpha=0.25 if 'a' in fl.split() else 1.0, both_below=float(os.environ.get('HCTP_BOTH_BELOW', '30'))) if op.meshes else None)
                if J:
                    parts.append(J)
                if al is not None and al.meshes:
                    alpha_parts.append(al)
        if parts:
            models[fid] = merge_jboy(parts, parts[0].name) if len(parts) > 1 else parts[0]
            # (only the letters 2011 knows: r / y are baked, l(..) / m(..) name HCTP motions. An additive
            # layer ('a': street-light cones and pools) is drawn by 2011 in its light motion's colour - flat
            # green over Times Square's street, without one or with stock l(101) alike: plain translucent
            # ('s') instead, a soft haze - so it was until hctp_layers.py; with it they are additive, their
            # texture's alpha multiplied in, and keep l(..) / m(..))
            fl_ = [('s' if k == 'a' and not layered else k) for k in fl.split()
                   if k in os.environ.get('HCTP_FLAGS_KEEP', 'nsakzwp')]
            if layered:
                fl_ += ['l(%d)' % n for n in set_lights if 'l(%d)' % n in fl.split()]
                for n in re.findall(r'm\((\d+)\)', fl):
                    set_motions[int(n)] = tuple(hctp_layers.twice(v) for v in keys.places(int(n)))
                    fl_.append(f'm({n})')
            flags[fid] = ' '.join(dict.fromkeys(fl_)) or 'n'
    behind = behind_of(room_no)
    if behind:
        models[BEHIND_ID], flags[BEHIND_ID] = behind_model(stage, behind, tb, kinds, tmpl, tone, lights), 'n w'
    if layered and lights and room_no == 30:   # (the button lamps)
        import hctp_props
        parts = []
        for mid, idle, pressed, pos, ry in hctp_props.switch_lights(stage, room_no):
            W = placed(yobj.read(open(f'{stage}/50101/{mid:05d}.yobj', 'rb').read()), pos, ry)
            parts.append(additive_jboy(hctp_layers.glow(moving_light(W, 'a n z', idle, pressed), tb, kinds), tmpl, tone))
        if parts:
            fid = lamp_model(stage)
            if fid in models:
                raise SystemExit(f'the lamps\' id {fid} is taken')
            models[fid], flags[fid] = merge_jboy(parts, 'hctp_lamps'), f'a n z l({idle})'
    for fl, J in steady:
        fid = next((i for i in models if set(flags[i].split()) == set(fl.split())), None)
        if fid is None:
            fid = next(i for i in FREE_IDS if i not in models)
            models[fid], flags[fid] = J, fl
        else:
            models[fid] = merge_jboy([models[fid], J], models[fid].name)
    room = room_no
    if room in (35, 36):
        import hctp_props
        if hctp_props.fountain_water_on():
            W = fountain_water_model(stage, room, tb, kinds, tmpl, tone, lights)
            if W is not None:
                fid = [i for i in FREE_IDS if i not in models][0]
                models[fid], flags[fid] = W, 'a k'   # (as ar_sak_a's 'a k r' - r baked: both basins are placed)
            alpha_parts += bowl_water(stage, room, lights) + pool_water(stage, lights) if layered else []
    # a model of more than MAX_MESHES meshes (room 34's ground: 99) is split over free ids
    # (room 34 crashed at load with it whole; 71 load fine)
    while any(len(m_.meshes) > MAX_MESHES for m_ in models.values()):   # (a split-off rest may be big too)
        fid = next(i for i in sorted(models) if len(models[i].meshes) > MAX_MESHES)
        while len(models[fid].meshes) > MAX_MESHES:
            free = [i for i in FREE_IDS if i not in models]
            if not free:
                raise SystemExit('no free id to split a big model')
            import copy
            J = models[fid]
            rest = copy.copy(J)
            rest.meshes = J.meshes[MAX_MESHES:]
            J.meshes = J.meshes[:MAX_MESHES]
            for part in (J, rest):
                part.nodes = [dict(n) for n in part.nodes]
                part.nodes[0]['sphere'] = hctp2jboy.sphere_of([v[:3] for s in part.meshes for v in s.verts])
            models[free[0]], flags[free[0]] = rest, flags[fid]
    if alpha_parts:
        import copy
        A = copy.copy(alpha_parts[0])
        A.meshes = [m for p in alpha_parts for m in p.meshes]
        # textures are per source model: convert each and merge meshes
        merged = None
        for p in alpha_parts:
            J = hctp2jboy.convert(p, tmpl, tone=tone, double_sided=True)
            if merged is None:
                merged = J
                merged.name = 'hctp_alpha'
                continue
            for s in J.meshes:
                k = [i for i, (n, t, v) in enumerate(s.params) if n == 'texDiffuse'][0]
                slot = struct.unpack('>i', s.params[k][2][:4])[0]
                tn = J.textures[slot]
                if tn not in merged.textures:
                    merged.textures.append(tn)
                n, t, v = s.params[k]
                s.params[k] = (n, t, struct.pack('>i', merged.textures.index(tn)) + v[4:])
                merged.meshes.append(s)
        merged.nodes[0]['name'] = 'hctp_alpha'
        merged.nodes[0]['sphere'] = hctp2jboy.sphere_of([v[:3] for s in merged.meshes for v in s.verts])
        models[ALPHA_ID] = merged
        flags[ALPHA_ID] = 'n s'
    used = sorted({t for m in models.values() for t in m.textures})
    bundle = at.tex_bundle_write([(t + '.dds', dds(tb[t], kinds.get(t) or alpha_kind(tb[t], t))) for t in used])
    hmd = open(stage + '/00999.hmd', 'rb').read()
    if with_props:
        import hctp_props
        rep = []
        room_recs, lists = hctp_props.collision(stage, hctp_props.props(stage, int(os.path.basename(os.path.normpath(stage))[-2:])), rep)
        extra = [r for lst in lists for r in lst]
        hmd = s8.hmd_write(room_recs + extra)
        if report:
            print(f'collision: 00999 ({len(room_recs)} with its doubles) + {len(extra)} prop triangles at rest')
            nd = sum(1 for l in rep if l.startswith('double'))
            print(f'collision: {nd} faces doubled, {len(rep) - nd} turned')
            print('\n'.join('  ' + l for l in rep))
        if hctp_props.climb_attr():
            climb_remap = None     # (HCTP's bytes stay: hctp.txt 'climbattr 1')
    if climb_remap:
        hb = bytearray(hmd)
        n = struct.unpack_from('<I', hb, 4)[0]
        changed = 0
        for k in range(n):
            o = 8 + 96 * k + 92
            w = struct.unpack_from('<I', hb, o)[0]
            if (w & 0xFF) in climb_remap:
                struct.pack_into('<I', hb, o, (w & ~0xFF) | climb_remap[w & 0xFF])
                changed += 1
        hmd = bytes(hb)
        if report:
            print(f'collision: {changed} climb faces remapped {climb_remap}')
    # (p: shadows fall on it, as on 2011's own floors. Every solid model, walls too: a room's steps and plates are in the same ones. HCTP's data has the letter in
    # room 30 alone. Seen in the game, room 34 on 25 Dec: a soft shadow under each man, no cost to be seen)
    flags = {i: 'n p' if fl.split() == ['n'] else fl for i, fl in flags.items()}
    flag_text = ('\r\n'.join(f'{i} {flags[i]}' for i in sorted(flags)) + '\r\n').encode()
    flag_text += b'//' + b'-' * 120 + b'\r\n'  # (a short list doesn't BPE-compress)
    entries = [(i, f.bpe_pack(jboy.write(m))) for i, m in sorted(models.items())]
    if set_lights or set_motions:
        entries += [(hctp_layers.EXTRA, f.bpe_pack(hctp_layers.pack_extra(set_lights, set_motions)))]
    entries += [(200, f.bpe_pack(bundle)), (996, f.bpe_pack(hmd)), (50001, f.bpe_pack(flag_text))]
    h78 = open(p78, 'rb').read()[:0x800]
    data = f.epac_write(h78, [(b'STG ', [(b'0056', f.pach_write(entries))])])
    open(out, 'wb').write(data)
    if report:
        for i, m in sorted(models.items()):
            print(f'{i:3d} {m.name:14s} meshes {len(m.meshes):3d} verts {sum(len(s.verts) for s in m.meshes):6d} '
                  f'textures {len(m.textures):3d}  flags {flags[i]}')
        print(f'textures {len(used)}, bundle {len(bundle)} bytes; fake {len(data)} bytes')
    return models


if __name__ == '__main__':
    a = sys.argv[1:]
    tone = float(a[a.index('--tone') + 1]) if '--tone' in a else 1.0
    pos = [x for x in a if not x.startswith('--') and x != (str(tone) if '--tone' in a else None)]
    cr = {0xFB: 0xFE, 0xFD: 0xFE, 0xF4: 0xFE, 0xDF: 0xFE} if '--climb-fe' in a else None
    if '--climb-df' in a:
        cr = {0xFB: 0xDF, 0xFD: 0xDF, 0xF4: 0xDF}
    build(pos[0], pos[1], pos[2], tone=tone, report='--report' in a, climb_remap=cr)
