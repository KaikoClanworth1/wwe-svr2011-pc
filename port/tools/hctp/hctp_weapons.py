"""HCTP's own backstage weapons as weapon mods (src/weapon_mods.h), made from the player's discs.

HCTP keeps weapon n as model 1000 + 10 n of each room that has it (re_gimmicks.md 5). Each becomes a pack like
bgEtc.pac's STG/WPON ones: the pack of a stock 2011 weapon of the same kind (like=: it gives the grip, the swing, the
damage and the hit spheres) with HCTP's model and textures in it. Written once beside the rooms, as the music is:

    <Mods/Backstage>/_hctp_weapons/<folder>/weapon.pac + manifest.txt

and named by folder where a room uses it (manifest weapons= / load_weapons=, hctp.txt weapon / spawn lines); the game
gives each its id (160-255) at the start. Disc data: never committed, never in a release.

The kinds are HCTP's own (M.PAC WPON_PROP, field 2): 0 cans, 2 long things (bat, pipe, hammer), 3 chair and lids,
11 table and locker door, 15 steps, box and TV, 13 the extinguisher; 4 the cart and 9 the motorbike are ridden in HCTP,
which 2011 has nothing for: they stand as 2011's trolley does and can't be lifted.

A grip must be one whose motions a backstage match loads (m.pac MOT/WEPB: 2 3 4 5 14 30 33 37 44 45 46 61 62 63): with
any other the pick-up never ends and the man stands frozen (the motorbike as 47, the trolley's) - or, since the grip
fallback, plays the steel chair's. The door is held as the chair (the table's 11 isn't loaded). The box and the TV were
held as the trash can until 23 Dec; now they are 2011's steps top (type 15) with HCTP's own class-15 motions, which the
room's bank brings (hctp_weapon_motions.py; needs the core's search rule, the build after 41).
"""
import io
import os
import re
import struct
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, '..'), HERE]
import arena_tool  # noqa: E402
import hctp2jboy  # noqa: E402
import hctp_light  # noqa: E402
import hctp_unpack  # noqa: E402
import jboy  # noqa: E402
import svrfmt  # noqa: E402
import yobj  # noqa: E402

SHARED = '_hctp_weapons'
# HCTP weapon: (folder, shown name, like= 2011 weapon, the room its model is read from)
# (the same model in every room that has it; textures too, but for a shade no one sees)
WEAPONS = {
    3: ('hctp_lionhead', 'LION HEAD', 63, 36),
    4: ('hctp_chair', 'BLUE CHAIR', 4, 32),
    7: ('hctp_bat', 'BASEBALL BAT', 102, 32),
    8: ('hctp_lid', 'TRASH CAN LID', 4, 30),
    9: ('hctp_can', 'TRASH CAN', 63, 30),
    10: ('hctp_cart', 'SHOPPING CART', 91, 34),
    12: ('hctp_display', 'DISPLAY DUMMY', 102, 33),
    13: ('hctp_extinguisher', 'FIRE EXTINGUISHER', 65, 34),
    35: ('hctp_motorbike', 'MOTORBIKE', 91, 31),
    52: ('hctp_hubcap', 'HUBCAP', 4, 33),
    53: ('hctp_tv', 'TELEVISION', 33, 32),
    55: ('hctp_lockerdoor', 'LOCKER DOOR', 4, 32),
    56: ('hctp_box', 'CARDBOARD BOX', 33, 30),
    57: ('hctp_barrel', 'BARREL', 63, 30),
    102: ('hctp_hammer', 'SLEDGEHAMMER', 102, 34),
    148: ('hctp_pipe', 'LEAD PIPE', 102, 30),
}
FOLDER = {n: w[0] for n, w in WEAPONS.items()}
# (what the manifest says over like=. 66, a speaker: grip 34, one of the three - 12, 34, 99 - the game never lets a man
# pick up, sub_8218E990; the trolley's own weight of 3 doesn't stop him. The box and the TV: never broken, as the steps)
MANIFEST = {10: {'like': 66, 'sounds': 91}, 35: {'like': 66, 'sounds': 91}}
# HCTP weapon -> the 2011 type of its own motion set (hctp_weapon_motions.SETS; re_weapons.md 4.2). Once that set is
# in the rooms' banks (hctp_weapon_motions.BUILT) the weapon is played with HCTP's own motions, which place it in the
# hand themselves: its model then keeps HCTP's own frame, and its manifest says what HCTP's code does with it:
#   break_hits=0  no backstage weapon of HCTP breaks (re_play_rules 13.7)
#   damage=       HCTP's 12 a body part -> 2.0, 6 (lid, can 9, box, locker door) -> 1.0, 24 (hammer) -> 4.0: guesses
#                 until a played hit is measured (re_play_rules 13.4)
#   grip=         the type itself, where like='s is another (the core's key, build 46 on): locker door 5, tyre 16
# Until then it is the like= weapon in everything, as before.
SET_OF = {53: 15, 56: 15, 4: 3, 8: 3, 52: 16, 3: 33, 9: 33, 57: 33, 7: 2, 12: 2, 102: 2, 148: 2, 55: 5, 13: 37}
DAMAGE = {8: 1.0, 9: 1.0, 55: 1.0, 56: 1.0, 102: 4.0}
GRIP = {55: 5, 52: 16}


# With its set off (hctp_weapon_motions.BUILT without type 15, HCTP_WEAPON_SETS) the TV and the box are the trash can:
# 2011 loads no motions of the steps' type backstage (like=33 would fall to the steel chair's, away from the hand).
# Sounds stay the steps'; HCTP's damage stays. This is mods_b36's form, and hctp-effects' mods_b49u.
OFF = {53: {'like': 63, 'sounds': 33}, 56: {'like': 63, 'sounds': 33}}


def like_of(num):
    return WEAPONS[num][2] if own(num) or num not in OFF else OFF[num]['like']


def own(num):
    """is HCTP weapon num played with HCTP's own motions (its set is in the rooms' banks)?"""
    import hctp_weapon_motions
    return SET_OF.get(num) in hctp_weapon_motions.BUILT
# (the light, baked into the vertex colours as the props' is: 2011 draws both under light set 100, which our rooms make a
# flat 2 - unlit they come out white. HCTP CWeapon::Draw 0x20BE10: these three take the room's light, 0xAB and 0x7F3 too;
# the others the men's, CLight::GetGameLight)
ROOM_LIT = (35, 53, 55)
# The joint fix for the black weapons on the floor (docs/sym_modding/80_effects.md, "Black weapons on the floor"; SYM's
# Main with Main's word, 25 Dec): the core writes the men's light of the room a weapon lies in into the weapon's own
# copy of light set 100 (hctp/light.cpp). Then the model carries NO painted light and no gloss (level 0: neither source
# game has one); each mesh has its material's two colours instead, the lights' weight in g_f4MatDifCol and the ambient's in
# g_f4MatAmbCol (2011's plain shader: ambient x MatAmb + lights x MatDif - the sum hctp_light.bake painted in). The three
# ROOM_LIT weapons keep their painted room light (HCTP lights them by the room, and the code leaves them alone, by folder
# name); they lose only the gloss. Either half alone is worse (too white, or lit twice), and the models count in the rooms' online value:
# On since 26 Dec (Main's ruling: if the painted light doesn't fit in the pictures). Measured in m8 on the can on the floor, brightness against its
# texture, and reckoned from HCTP's lights (no picture of the original): end face in room 34 painted 0.70, by code 0.33, HCTP 0.32; in room 30 0.66,
# 0.58, HCTP 0.62; the side fits either way. A painted weapon looks the same in every room. A build before m5 shows these weapons too white.
LIT_BY_CODE = True
# Every level of a weapon's textures down to 1 x 1, as 2011's own have (_levels). The game sets up 3 levels whatever
# the file has, so with one level a weapon went near black from afar or at a flat angle (seen in m4, room 34: lid, can's
# end, hammer's handle; right with the levels - proof_1225). The texture entries are outside the rooms' online value.
MIP_CHAIN = os.environ.get('HCTP_WEAPON_MIPS', '1') != '0'   # (HCTP_WEAPON_MIPS=0: one level, as sets up to mods_b50)
# The painted light of a weapon lit by the men's light: HCTP gives those lights in the camera's space (CLight::Update
# 0x1C4A80, re_weapons.md 4.1v), so what it shows is the light on the faces turned to the camera, not the mean all round
# that the bake took: in rooms 30-32 x 1.22 on the can's side, 33 / 35 / 36 x 1.59, 34 x 1.01. On: hctp_light.seen.
# Without effect while LIT_BY_CODE is on (nothing is painted then); mods_b51 and mods_b52 were made with it.
SEEN_LIGHT = os.environ.get('HCTP_WEAPON_SEEN', '') == '1'
SHINE = 48          # (2011's weapons keep their shine in the texture's alpha: a chair's is 97, a trolley's 85)
# (HCTP holds the extinguisher along x, base at +x, hose at +z; 2011 stands it: base down, +y, nozzle at -z)
STAND = np.array([[0.0, 1.0, 0.0], [1.0, 0.0, 0.0], [0.0, 0.0, -1.0]])
CUT = 0x114         # (render flags of its see-through parts, the broken table's splinters: alpha test, both sides)
# (mesh +0x8C, what the texture's alpha is: 3 = shine, the mesh solid; 0 / 1 = how solid it is - every stock weapon)
ALPHA_SHINE, ALPHA_OPACITY = 3, 1
TEMPLATE = 91       # (a plain yDefault mesh: the trolley's)


def _unpack(b):
    for _ in range(3):
        if b[:3] == b'BPE':
            b = svrfmt.unbpe(b)
    return b


def stock_packs(pac11):
    """2011's weapon packs {id: PACH entries} (bgEtc.pac STG/WPON)"""
    _, groups, _ = svrfmt.epac_read(open(os.path.join(pac11, 'bg', 'bgEtc.pac'), 'rb').read())
    out = {}
    for t, en in groups:
        for n, b in en:
            if t == b'STG ' and n == b'WPON':
                for k, x in svrfmt.pach_read(_unpack(b)):
                    if k < 1000:
                        out[k] = x
    return out


def room_files(disc, room):
    """a room's top-level files, from the disc {id: bytes}"""
    raw = hctp_unpack.entry(disc, 'PAC/BG.PAC', 'STG', '%04d' % room)
    return {i: hctp_unpack.unbpe(b) for i, b in hctp_unpack.pac(raw)}


def _bank(files):
    """the room's textures (200: its bank)"""
    return yobj.texbank(files[200])


def _is_cut(img):
    return (img[..., 3] < 128).mean() > 0.02


def _dds(img):
    """cut-outs keep their holes; the rest carry the shine in alpha"""
    a = img.copy()
    cut = _is_cut(a)
    a[..., 3] = np.where(a[..., 3] >= 128, 255, 0) if cut else SHINE
    b = io.BytesIO()
    h, w = a.shape[:2]
    k = 1
    while max(w, h) * k < 128:
        k *= 2
    im = Image.fromarray(a, 'RGBA').resize((w * k, h * k), Image.NEAREST if cut else Image.BICUBIC)
    im.save(b, 'DDS', pixel_format='DXT5')
    out = bytearray(b.getvalue())
    struct.pack_into('<I', out, 8, struct.unpack_from('<I', out, 8)[0] | 0x20000)
    struct.pack_into('<I', out, 28, 1)
    struct.pack_into('<I', out, 108, struct.unpack_from('<I', out, 108)[0] | 0x400008)
    if MIP_CHAIN:
        levels = _levels(np.array(im), cut)
        struct.pack_into('<I', out, 8, 0xA1007)                # (the header as 2011's own weapon textures have it:
        struct.pack_into('<I', out, 20, im.size[0] * im.size[1])   # the first level's bytes, DXT5)
        struct.pack_into('<I', out, 28, len(levels) + 1)
        struct.pack_into('<I', out, 108, 0x401008)
        out += b''.join(levels)
    return bytes(out)


from hctp_fake56 import BAYER, SPREAD   # noqa: E402 - (one way of spreading for rooms and weapons)


def _levels(a, cut):
    """the smaller levels of RGBA picture a (its sides powers of two) down to 1 x 1, each as DXT5 blocks. 2011's own
    weapon textures have them all; with one level alone a weapon turned dark from afar and at a flat angle (sym-effects,
    exe_m4 pictures; the cause of that look isn't known). A solid picture: colour shrunk, alpha kept (the shine). A
    cut-out: alpha stays 0 / 255 with about the same share solid on every level - an averaged alpha would let thin parts
    vanish - and the colour comes from solid texels only"""
    h, w = a.shape[:2]
    f = a.astype(np.float64)
    solid = f[..., 3:4] / 255.0 if cut else np.ones((h, w, 1))
    share = float(solid.mean())
    cover = solid
    out = []
    while max(w, h) > 1:
        w2, h2 = max(1, w // 2), max(1, h // 2)
        box = lambda x: x.reshape(h2, h // h2, w2, w // w2, -1).mean((1, 3))   # noqa: E731
        cov = box(solid)
        rgb = np.where(cov > 0, box(f[..., :3] * solid) / np.maximum(cov, 1e-9), box(f[..., :3]))
        if cut:
            # (the n most covered texels - covered as in the first level, not in the cut level before. About equal ones
            #  are spread evenly, else a regular pattern is whole at its top and gone below: hctp_fake56.smaller)
            cover = box(cover)
            n = int(round(share * cov.size))
            rank = cover[..., 0] + SPREAD / 255.0 * np.tile(BAYER, (h2 // 4 + 1, w2 // 4 + 1))[:h2, :w2]
            top = np.zeros(rank.size, bool)
            top[np.argsort(-rank.ravel(), kind='stable')[:n]] = True
            solid = (top.reshape(cover.shape) & (cover > 0)).astype(np.float64)
            alpha = solid * 255.0
        else:
            solid, alpha = np.ones((h2, w2, 1)), box(f[..., 3:4])
        f = np.concatenate([rgb, alpha], 2)
        w, h = w2, h2
        lv = np.clip(np.round(f), 0, 255).astype(np.uint8)
        lv = np.pad(lv, ((0, max(0, 4 - h)), (0, max(0, 4 - w)), (0, 0)), mode='edge')   # (a level is whole 4 x 4 blocks)
        b = io.BytesIO()
        Image.fromarray(lv, 'RGBA').save(b, 'DDS', pixel_format='DXT5')
        out.append(b.getvalue()[128:])
    return out


def _span(J):
    P = np.array([v[:3] for s in J.meshes for v in s.verts])
    return P.min(0), P.max(0)


def _fit(P, lo, hi, like, num=None):
    """HCTP's place in the hand -> the like= weapon's: both hold a weapon along x, y down. The hammer and the door lie
    exactly as 2011's; a long one keeps its grip end (+x) where the hammer's is, a can its bottom, what stands or lies
    flat its middle."""
    if own(num):
        return np.zeros(3)
    a, b = P.min(0), P.max(0)
    mid = (lo + hi) / 2 - (a + b) / 2
    if like == 102:
        return np.array([hi[0] - b[0], mid[1], mid[2]])
    if like == 63:                 # (y: what isn't round lies on the ground where the can does)
        return np.array([hi[0] - b[0], hi[1] - b[1], mid[2]])
    if like == 65:
        return np.array([0.0, hi[1] - b[1], 0.0])
    if like == 91:                 # (standing: its wheels on the ground)
        return np.array([mid[0], hi[1] - b[1], mid[2]])
    return mid


def light_bank(disc):
    """the bank with the rooms' lights (M.PAC MOT GAME 7)"""
    return hctp_unpack.unbpe(dict(hctp_unpack.pac(hctp_unpack.entry(disc, 'PAC/M.PAC', 'MOT', 'GAME')))[7])


def model(num, files, packs, lights, bend=None):
    """-> (JBOY model, {texture: DDS}) of HCTP weapon num; lights: light_bank()
    bend: None: one part, all of it on the root. A node name (BEND; build() gives it): the vertices HCTP hangs on the weapon's bone01 - the part that turns or shifts as it is
    bent, re_play_rules 13.7 - hang on a node of that name at HCTP's bone01's place, a child of the root. A name the
    like= weapon's nodes have moves that node there; another is added behind them. Vertices, order and look at rest
    are the same as without."""
    like = like_of(num)
    Q = dict(svrfmt.pach_read(_unpack(packs[like])))
    stock = jboy.read(_unpack(Q[0]))
    M = yobj.read(files[1000 + 10 * num])
    by_code = LIT_BY_CODE and num not in ROOM_LIT
    if not by_code:
        M = hctp_light.bake(M, hctp_light.lights_in(lights, WEAPONS[num][3], 4 if num in ROOM_LIT else 0),
                            soft='seen' if SEEN_LIGHT and num not in ROOM_LIT else True)
    R = STAND if like == 65 and not own(num) else np.eye(3)
    P = np.concatenate([m['pos'] for m in M.meshes]) @ R
    t = _fit(P, *_span(stock), like, num)
    tmpl = jboy.read(_unpack(dict(svrfmt.pach_read(_unpack(packs[TEMPLATE])))[0]))
    J = hctp2jboy.convert(M, tmpl, double_sided=True, xform=(R, t), keep_mat=by_code, keep_nodes=bend is not None)
    J.hctp_frame = (R, t)       # (HCTP's own space -> the model's as built: v @ R + t; spheres_line)
    # (the like= weapon's nodes: the game looks its marks up there; every part hangs on its root)
    J.name = stock.name
    J.nodes = [dict(n) for n in stock.nodes]
    if bend is not None:
        hb = [n['name'] for n in M.nodes].index('bone01')
        at = next((k for k, n in enumerate(J.nodes) if n['name'] == bend), len(J.nodes))
        if at == 0:
            raise ValueError('bend: the root is no second bone')
        if at == len(J.nodes):
            J.nodes.append(dict(J.nodes[-1]))
        place = M.world[hb][3, :3] @ R + t
        J.nodes[at].update(name=bend, t=tuple(float(v) for v in place), r=(0.0, 0.0, 0.0), u40=0, u44=0, parent=0,
                           u48=(0, 0, 0, 0))
        J.hctp_bend = (at, tuple(float(v) for v in place))
    P = np.array([v[:3] for s in J.meshes for v in s.verts])
    J.nodes[0]['sphere'] = hctp2jboy.sphere_of(P)
    J.hctp_under = float(P[:, 1].max())     # (the model's underside as built, y down; rest_line)
    bank = _bank(files)
    # (a texture no one else has: the game looks a weapon's textures up by name)
    names = {t_: ('w%d_%s' % (num, t_))[:15] for t_ in J.textures}
    tex = {names[t_]: _dds(bank[t_]) for t_ in J.textures}
    for s in J.meshes:
        if LIT_BY_CODE:
            s.params = [(n, ty, bytes(4) if n == 'g_fSpecularLev' else v) for n, ty, v in s.params]
        if by_code:
            col = {'g_f4MatDifCol': s.mat_key[:3], 'g_f4MatAmbCol': s.mat_key[3:]}
            s.params = [(n, ty, struct.pack('>3f', *col[n]) + v[12:] if n in col else v) for n, ty, v in s.params]
        if bend is None:
            s.palette = [1]
            s.weights = [[((0, 0, 0, 0), 1.0)] * len(s.verts)]
        else:       # (2011's palette entry p is node p - 1: the root, and the bent part's node)
            on = [b[0] < len(s.palette) and s.palette[b[0]] == hb for b, _ in s.weights[0]]
            s.palette = [1, at + 1]
            s.weights = [[((int(o), 0, 0, 0), 1.0) for o in on]]
        slot = [struct.unpack('>i', v[:4])[0] for n, _, v in s.params if n == 'texDiffuse'][0]
        cut = slot >= 0 and _is_cut(bank[J.textures[slot]])
        flags = CUT if cut else struct.unpack_from('>I', s.raw, 0x88)[0]
        s.raw = s.raw[:0x88] + struct.pack('>II', flags, ALPHA_OPACITY if cut else ALPHA_SHINE) + s.raw[0x90:]
    J.textures = [names[t_] for t_ in J.textures]
    return J, tex


def pack(num, files, packs, lights, frame=None, under=None, bend=None):
    """frame: a dict that gets num's (R, t), HCTP's own space -> the model's as built; under: one that gets the
    model's underside as built (y down); bend: see model()"""
    J, tex = model(num, files, packs, lights, bend)
    if frame is not None:
        frame[num] = J.hctp_frame
    if under is not None:
        under[num] = J.hctp_under
    out = []
    bundle = arena_tool.tex_bundle_write([(n + '.dds', d) for n, d in tex.items()])
    for i, b in svrfmt.pach_read(_unpack(packs[like_of(num)])):
        if i == 0:
            b = jboy.write(J)
        elif i in (10, 40, 41):    # (40 / 41: the chair's other looks)
            b = bundle
        elif i != 200:
            continue
        out.append((i, b))
    return svrfmt.pach_write(out)


def used(mod):
    """the HCTP weapons a built room names"""
    by = {f: n for n, f in FOLDER.items()}
    text = ''.join(open(os.path.join(mod, n)).read() for n in ('manifest.txt', 'hctp.txt'))
    words = set(text.replace(',', ' ').replace(';', ' ').replace('=', ' ').split())
    return sorted(by[w] for w in words & set(by))


def manifest(num):
    _, name, like, _ = WEAPONS[num]
    keys = {'type': 'weapon', 'name': name, 'like': like_of(num), 'pool': 'backstage', **MANIFEST.get(num, {})}
    if num in SET_OF:   # a carried weapon: none breaks in HCTP, with or without its own motions
        keys['break_hits'] = 0
    if own(num):
        keys['damage'] = DAMAGE.get(num, 2.0)
        if num in GRIP:
            keys['grip'] = GRIP[num]
    elif num in OFF:
        keys['damage'] = DAMAGE.get(num, 2.0)
        keys['sounds'] = OFF[num]['sounds']
    if num in BEND:
        keys['bend'] = BEND_BY[num]
    if LIT_BY_CODE and num not in ROOM_LIT:   # (the model has no painted light: the game gives it the men's light of
        keys['light'] = 'code'                #  the room - hctp/light.cpp, the build after m4. Without the line: white)
    return ''.join('%s=%s\r\n' % kv for kv in keys.items())


def spheres_line(num, rows, frame):
    """'weapon_spheres <folder> x y z r ...': HCTP's hit spheres of weapon num (M.PAC WPON/PROP, hctp_weapon_acts.prop),
    in the space of the model as built (-y up), for the core's test of a thrown weapon against a man. '' without any."""
    R, t = frame
    sp = [s for model_, _, _, _, ss, _ in rows if model_ == 10 * num for s in ss]
    out = []
    for x, y, z, r in sp:
        c = np.array([x, y, z]) @ R + t
        out += ['%.2f' % (v + 0.0) for v in (*np.round(c, 2), r)]
    return 'weapon_spheres %s %s' % (FOLDER[num], ' '.join(out)) if out else ''


# The weapons that lie on the floor at rest, against HCTP: there the balls hold a lying weapon up (re_weapons.md 4.1x),
# and the locker door, which has the folding table's balls, lies 1.82 over the floor. OURS, the user's wish (their
# yes, 26 Dec): the door alone is laid flat; every other weapon keeps HCTP's height. The game reads the line from
# 8321a8fa on (act 15000 only); older builds ignore it.
REST = (55,)
# HCTP bends these as they hit (re_play_rules 13.7: lid turns, pipe turns, the can's end shifts; 9 hits at most):
# the part HCTP hangs on the weapon's bone01 hangs on a node of this name, added behind the like= weapon's nodes
# (model(), bend=). The core's choice, 29 Dec: bone04 on all three; the game's side turns or shifts that node.
BEND = {8: 'bone04', 9: 'bone04', 148: 'bone04'}
# the manifest's bend= of each (the core's key, 52ee1403, for m34; older builds leave it unread): 'turn <axis>
# <degrees a hit>' or 'move <axis> <distance a hit>' of the model's LAST node, which bone04 is. HCTP's own numbers
# in HCTP's own space, which a weapon with its set keeps. The turn's sense is that of HCTP's files (re_weapons.md 4.1x2).
BEND_BY = {8: 'turn z 5', 148: 'turn y 5', 9: 'move y 0.1'}


def rest_line(num, under):
    """'weapon_rest <folder> <y>': the underside of weapon num's model in its own space as built (y down), measured on
    the model. The core lays the resting weapon (act 15000) so that this height meets the floor, in place of the
    balls' answer; a set without the line plays by the balls. It decides where the weapon is: in the online value
    (not in match_file.LOOKS). '' for a weapon that keeps HCTP's height"""
    return 'weapon_rest %s %.2f' % (FOLDER[num], round(under, 2) + 0.0) if num in REST else ''


def place_lines(path, new):
    """puts the weapon_spheres, weapon_rest and weapon_shadow lines into hctp.txt where the game reads them: it keeps them by room (room_data.cpp, into
    the room whose part of the file is being read; weaponuse.cpp asks the room the man is in), and a weapon can be
    carried through a door. So: all of them right behind every 'room ..' line of a world, at the end for a lone room.
    A line of the same weapon that is there already is replaced, wherever it stands"""
    mine = {tuple(l.split()[:2]) for l in new}
    text = open(path, newline='').read()
    end = '\r\n' if '\r\n' in text else '\n'
    out, rooms = [], 0
    for l in text.splitlines():
        w = l.split()
        if tuple(w[:2]) in mine:
            continue
        out.append(l)
        if w and w[0] == 'room':
            out += new
            rooms += 1
    if not rooms:
        out += new
    open(path, 'w', newline='').write(''.join(l + end for l in out))


MADE_WITH = 'made_with.txt'


def made_with():
    """the switches the weapon folders beside this file were made with, for whoever copies them (SYM's converter): two
    of them change weapon.pac alone, which no manifest shows. Not read by the game, not in any online value"""
    import hctp_weapon_motions
    keys = {'sets': ','.join(str(t) for t in hctp_weapon_motions.BUILT), 'mips': int(MIP_CHAIN),
            'seen_light': int(SEEN_LIGHT), 'lit_by_code': int(LIT_BY_CODE)}
    return ''.join('%s=%s\r\n' % kv for kv in keys.items())


def build(disc, mod, shared, pac11, log=print):
    """writes the weapons the mod names into shared (those not there yet), and their hit spheres into the mod's
    hctp.txt: one line a weapon in every room of it (place_lines); with a pool of round shadows their sizes too (hctp_wshadow.py)"""
    need = [n for n in used(mod)]
    packs, lights, rooms, frame, under = None, None, {}, {}, {}
    for n in need:
        folder, name, like, room = WEAPONS[n]
        d = os.path.join(shared, folder)
        packs, lights = packs or stock_packs(pac11), lights or light_bank(disc)
        if room not in rooms:
            rooms[room] = room_files(disc, room)
        b = pack(n, rooms[room], packs, lights, frame, under, BEND.get(n))
        os.makedirs(d, exist_ok=True)
        open(os.path.join(d, 'weapon.pac'), 'wb').write(b)
        open(os.path.join(d, 'manifest.txt'), 'w', newline='').write(manifest(n))
        log('weapon %d -> %s (like %d, %d KB)' % (n, folder, like_of(n), len(b) // 1024))
    if need:
        os.makedirs(shared, exist_ok=True)
        open(os.path.join(shared, MADE_WITH), 'w', newline='').write(made_with())
        import hctp_weapon_acts
        rows = hctp_weapon_acts.prop(disc)
        path = os.path.join(mod, 'hctp.txt')
        new = [spheres_line(n, rows, frame[n]) for n in need] + [rest_line(n, under[n]) for n in need]
        if re.search(r'(?m)^prop weaponshadow_', open(path).read()):
            import hctp_wshadow
            table = hctp_wshadow.rows(disc)
            new += [hctp_wshadow.line(n, table, frame[n], FOLDER[n]) for n in need]
        place_lines(path, [l for l in new if l])
    return need
