"""An HCTP room's props + climb spots + converted motions -> GMGB package (78R<n>, or the world's) for the row mod.
Room 30 by default; others by HCTP_ROOM / HCTP_DX / HCTP_DZ / HCTP_OUT (the mod folder)."""
import math
import os
import struct
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # (its own folder: the embeddable Python doesn't add it)
import svr08_stage as s8
import hctp_props, hctp_gimmick, hctp_fake56, hctp2jboy, hctp_light, yobj

ROOM = int(os.environ.get('HCTP_ROOM', '30'))
if not os.environ.get('HCTP_UNPACKED') or not os.environ.get('SVR11_PAC'):
    raise SystemExit('set HCTP_UNPACKED (the unpacked HCTP disc) and SVR11_PAC (the SvR 2011 pac folder)')
UNPACKED = os.environ['HCTP_UNPACKED']
STAGE = os.path.join(UNPACKED, 'bg', 'stg_00%02d' % ROOM)
OUT = os.environ.get('HCTP_OUT', 'mod_row')
PAC11 = os.environ['SVR11_PAC']
BG78 = os.path.join(PAC11, 'bg', 'bg78.pac')
GM = os.path.join(PAC11, 'gm.pac')
BANK = os.environ.get('HCTP_BANK', 'out/mot/bank_h3.bin')
DX, DZ = float(os.environ.get('HCTP_DX', '180')), float(os.environ.get('HCTP_DZ', '-440'))
# (one room of the world stage, build_world.py: its object acts' first key, its first GMPD record, its first
# triangle in HMD 1004, a prefix for its texture names; HCTP_SPEC_OUT: the gimmick parts to a file, not built)
OBJ_ACT = int(os.environ.get('HCTP_OBJ_ACT', '12700'))
REC_BASE = int(os.environ.get('HCTP_REC_BASE', '100'))
TRI_BASE = int(os.environ.get('HCTP_TRI_BASE', '0'))
SPEC_OUT = os.environ.get('HCTP_SPEC_OUT')
TEX_PREFIX = os.environ.get('HCTP_TEX_PREFIX', '')
CLIMB_KEYS = {0xFB: 12541, 0xFD: 12542, 0xF4: 12503, 0xDF: 12503}
# props' rest poses (HCTP: idle acts, or the first frame of their fall / open act)
REST = {1243: 12532, 1234: 12523, 1264: 12531, 1232: 12558, 1252: 12556, 1236: 12555, 1233: 12559}
STILL = {1262, 1235}
RUN_KEYS = {0xFB: 12504, 0xFD: 12544, 0xF4: 12503, 0xDF: 12503}


def to2011(p):
    return np.array([-p[0] + DX, p[1], -p[2] + DZ])


def climb_spots(hmd_bytes):
    """T22 walk-into-wall spots, one per climbable face (pairs of triangles in one plane)."""
    n = struct.unpack_from('<I', hmd_bytes, 4)[0]
    faces = {}
    for k in range(n):
        attr = struct.unpack_from('<I', hmd_bytes, 8 + 96 * k + 92)[0] & 0xFF
        if attr not in CLIMB_KEYS:
            continue
        r = np.array(struct.unpack_from('<24f', hmd_bytes, 8 + 96 * k))
        C = np.array(s8.tri_corners(r))
        nrm = np.cross(C[1] - C[0], C[2] - C[0])
        nrm /= np.linalg.norm(nrm)
        key = (attr, tuple(np.round(nrm, 2)), round(float(np.dot(nrm, C[0])), 1))
        faces.setdefault(key, []).append(C)
    out = []
    for (attr, nrm, _), tris in faces.items():
        P = np.concatenate(tris)
        c = (P.min(0) + P.max(0)) / 2
        w = P.max(0) - P.min(0)
        bottom = P[:, 1].max()                       # y down: the face's foot
        pos = to2011((c[0], bottom, c[2]))
        f = np.array([-nrm[0], -nrm[2]])            # the normal turned by the half turn: (-nx, -nz)
        ry = math.atan2(f[0], f[1]) + math.pi     # (2011 faces the spot's ry + pi: a climb plays toward the wall)
        ry = (ry + math.pi) % (2 * math.pi) - math.pi
        out.append(dict(type=22, words=[0, max(9.0, float(max(w[0], w[2])) / 2 + 2), CLIMB_KEYS[attr], 0],
                        pos=tuple(float(v) for v in pos), ry=ry, attr=attr))
        out.append(dict(type=21, words=[0, out[-1]['words'][1], RUN_KEYS[attr], 2, 99, 0, 0, 0],
                        pos=out[-1]['pos'], ry=ry, attr=attr))
    return out


_, _, _, _, e78 = s8.stage(BG78)
tmpl = hctp2jboy.template({i: s8.unpack(b) for i, b in e78})
LIGHTS = hctp_light.lights_of(STAGE) if hctp_light.on() and 30 <= ROOM <= 36 else None
if LIGHTS:
    hctp_light.matte_template(tmpl)
plist = hctp_props.props(STAGE, ROOM)
# Models 2011 has to draw blended: HCTP's painted shadows and the helicopter's rotor (kind: (param, mode); 0 see-through,
# 1 added). hctp.txt names them, blend=<model>:<mode>, and the core draws those records that way; a core that does not
# know the word draws them as solid grey slabs. HCTP_BLEND=0 leaves them out, for a game before 2.3.0.
BLEND_ON = os.environ.get('HCTP_BLEND') != '0' and 30 <= ROOM <= 36
BLENDED = {54: ((2, 0),),          # the crate cart's shadow 1263
           73: ((7, 0),),          # the passing car's 1333
           81: ((1, 0), (7, 0)),   # the forklift's 1334, its crate's 1336
           69: ((2, 0),),          # the sandbag's 1282
           20: ((9, 1), (11, 1))}  # GmHeli::DrawPropeller 0x23eba0 adds them: the rotor 1108 (its second layer, a
#                                    texture that runs round; the first is empty) and the red tail lamp 1110, which blinks
MIRRORED = (12, 73, 51)   # (the taxis, the passing cars, the pipe 319: a faint picture mirrored in their windows, their steel)
ROTOR, HELI_GLASS = 1108, 1109   # (1109, its windows and lamps, is added in the same place always: one model with the rotor)
if BLEND_ON:
    import hctp_layers
    for pr in plist:
        prm = hctp_props.gobj_tags(ROOM - 29)[pr['id']][1]
        pr['blend'] = [(int(prm[k]), mode) for k, mode in BLENDED.get(pr['kind'], ()) if k < len(prm) and prm[k] >= 1000]
        own = [m for m, _ in pr['blend']]
        pr['models'] = [m for m in pr['models'] if m not in own] + own   # (last, as the core wants them)
        STILL |= set(own)
models = {}
tb = hctp_fake56.texbank(STAGE)
import os
os.makedirs('out/props', exist_ok=True)
import jboy
# The first SvR's car parts (its code, GCAA / GCAO classes). Each part's rest act by tag; a car with no rest act that
# still moves gets the first frame of its act (svr1_room.py: 12790, 12791). The rest never play a key: drawn as the
# meshes are, without their nodes' transforms (with them the doors and bonnets hang open).
SVR1_REST = {617: 13, 618: 14, 619: 15, 624: 22, 625: 23, 626: 24, 611: 31, 612: 32, 613: 33, 614: 37, 615: 38, 616: 39,
             605: 90, 606: 90, 607: 90, 603: 91, 604: 91} if ROOM == 26 else {
    501: 92, 508: 27, 518: 26, 527: 93, 532: 94, 533: 94} if ROOM == 25 else {}
for pr in plist:
    if pr['kind'] == 157 and pr['id'] not in SVR1_REST:
        STILL |= set(pr['models'])
for pr in plist:
    for mid in pr['models']:
        if mid in models:
            continue
        M = hctp_props.read_model(STAGE, mid)
        if BLEND_ON and mid == ROTOR:
            M = hctp_layers.expand(M)[1] or M
            # (and what runs over the body's windows, 1114's second layer)
            for G_ in (hctp_props.read_model(STAGE, HELI_GLASS), hctp_layers.expand(hctp_props.read_model(STAGE, pr['models'][0]))[1]):
                for m in G_.meshes:
                    m['subs'] = [dict(s, tex=s['tex'] + len(M.textures)) for s in m['subs']]
                M.textures, M.meshes = list(M.textures) + list(G_.textures), list(M.meshes) + list(G_.meshes)
        elif BLEND_ON and pr['kind'] in MIRRORED:
            M = hctp_layers.flatten(M, tb, mid)
        # (a model that never plays a key is drawn with its nodes' own
        # transforms: those that don't move get none - 1262 the cart body,
        # 1235 the button panel)
        if BLEND_ON and pr['kind'] == 69 and mid != pr['models'][0]:   # (the sandbag's shadow lies on the floor; the bag hangs)
            for m in M.meshes:
                m['pos'] = m['pos'].copy()
                m['pos'][:, 1] -= pr['pos'][1]
        M = hctp_light.bake(M, LIGHTS, pr['ry'])   # (lit as it stands: at its first place's turn)
        J = hctp2jboy.convert(M, tmpl, keep_nodes=mid not in STILL, double_sided=True)
        if mid not in STILL and len(J.nodes) > 1:   # (2011 drives a prop's nodes by their place in the list)
            hctp2jboy.bones_in_order(J, wheels=ROOM in (25, 26))
        if ROOM in (25, 26):
            hctp2jboy.no_node0(J)
        else:
            hctp2jboy.drop_model_node(J)   # (its track: bone k = node k + 1 in HCTP)
            hctp2jboy.palette_from_1(J)
        path = f'out/props/{mid}.jboy'
        open(path, 'wb').write(jboy.write(J))
        models[mid] = (path, J.textures)
# the gates' door leaves (build_room.DOOR_LEAF): their models, with their hinge nodes, at the gate's move point
import re
import build_room
doors = []
for line in open(os.path.join(STAGE, '50000.txt'), 'rb').read().decode('shift_jis', 'replace').splitlines():
    m_ = re.match(r'\s*\{\s*(\d+)\s*,\s*\d+\s*,\s*\(([^)]*)\)\s*,\s*\(([^)]*)\)\s*,[^,]*,\s*@?m\s*\}', line.split('//')[0])
    if not m_ or int(m_.group(1)) not in build_room.DOOR_LEAF:
        continue
    gid = int(m_.group(1))
    mid, open_key, rest_key = build_room.DOOR_LEAF[gid]
    f_ = os.path.join(STAGE, '%05d.yobj' % mid)
    if not os.path.exists(f_):
        continue
    M = yobj.read(open(f_, 'rb').read())
    M = hctp_light.bake(M, LIGHTS, math.radians(float(m_.group(3).split(',')[1])))
    J = hctp2jboy.convert(M, tmpl, keep_nodes=True, double_sided=True)
    if len(J.nodes) > 1:
        hctp2jboy.bones_in_order(J, wheels=False)
        hctp2jboy.drop_model_node(J)
    hctp2jboy.palette_from_1(J)
    path = f'out/props/{mid}.jboy'
    open(path, 'wb').write(jboy.write(J))
    models[mid] = (path, J.textures)
    p_ = tuple(float(v) for v in m_.group(2).split(','))
    pos_, a_ = hctp_props.to_2011(p_, math.radians(float(m_.group(3).split(',')[1])), DX, DZ)
    # (drawn at -a, as HCTP turns it - gate 202 at a stood 90 deg off its frame, e13_hctp30_walk: the same sign as
    # the cars' and the crate's; at +-pi the two are one)
    doors.append(dict(gate=gid, model=mid, pos=pos_, ry=-a_, open=open_key, rest=rest_key))
    print(f'door leaf {mid} for gate {gid} at ({pos_[0]:.1f}, {pos_[1]:.1f}, {pos_[2]:.1f}) ry {a_:.2f}')
# the motorbike and the shopping cart lying in the room (50000 'w' spots 35 / 10): props the core drives, each at its
# rest act (build_room.RIDES)
RIDE = {35: ('bike', 1350), 10: ('pushcart', 1100)}
rides = []
for line in open(os.path.join(STAGE, '50000.txt'), 'rb').read().decode('shift_jis', 'replace').splitlines():
    m_ = re.match(r'\s*\{\s*(\d+)\s*,\s*\d+\s*,\s*\(([^)]*)\)\s*,\s*\(([^)]*)\)\s*,[^,]*,\s*@?w\s*\}', line.split('//')[0])
    if not m_ or not 30 <= ROOM <= 36 or int(m_.group(1)) not in RIDE:
        continue
    wid = int(m_.group(1))
    kind_, mid = RIDE[wid]
    yaw = math.radians(float(m_.group(3).split(',')[1]))
    M = yobj.read(open(os.path.join(STAGE, '%05d.yobj' % mid), 'rb').read())
    # (HCTP lights the bike with the room's light, the cart with the men's: hctp_weapons.ROOM_LIT)
    M = hctp_light.bake(M, hctp_light.lights_of(STAGE, 4 if wid == 35 else 0) if LIGHTS else None, soft=True)
    J = hctp2jboy.convert(M, tmpl, keep_nodes=True, double_sided=True)
    hctp2jboy.bones_in_order(J, wheels=False)
    hctp2jboy.drop_model_node(J)
    hctp2jboy.parents_first(J)   # (its tracks find their bones by name: they stay as they are)
    hctp2jboy.palette_from_1(J)
    path = f'out/props/{mid}.jboy'
    open(path, 'wb').write(jboy.write(J))
    models[mid] = (path, J.textures)
    pos_, a_ = hctp_props.to_2011(tuple(float(v) for v in m_.group(2).split(',')), yaw, DX, DZ)
    rides.append(dict(id=wid, kind=kind_, model=mid, pos=pos_, ry=-a_, rest=build_room.RIDE_REST[kind_], more=[], tail=[]))
    if kind_ == 'bike':   # (where its exhaust is, bone03, in the bike's own frame)
        W = {n['name']: w[3, :3] for n, w in zip(M.nodes, M.world)}
        # (then the back wheel's foot, bone06, 0.4 over the ground: its marks, effect row 43)
        rides[-1]['tail'] = [round(float(v), 2) for v in W['bone03']] + [0, -0.4, round(float(W['bone06'][2]), 2)]
        if BLEND_ON:      # (hctp_audit N11: its shadow, and the brake light 0.5 behind bone07 - a trail of seven)
            for extra_, n_ in ((1337, 1), (1338, 7)):
                E = yobj.read(open(os.path.join(STAGE, '50101', '%05d.yobj' % extra_), 'rb').read())
                if extra_ == 1338:
                    for m in E.meshes:
                        m['pos'] = m['pos'].copy()
                        m['pos'][:, :3] += W['bone07'] + np.array([0.0, 0.0, 0.5])
                J = hctp2jboy.convert(E, tmpl, keep_nodes=False, double_sided=True)
                hctp2jboy.drop_model_node(J)
                hctp2jboy.palette_from_1(J)
                path = f'out/props/{extra_}.jboy'
                open(path, 'wb').write(jboy.write(J))
                models[extra_] = (path, J.textures)
                rides[-1]['more'] += [extra_] * n_
# Models of their own that HCTP draws beside its objects, placed by the core and parked far below the room till then (a core
# that does not know the kinds leaves them there):
#   helimark    GmHeli::DrawPropeller: 1111 the green mark on the road where the man on the ladder is, 1112 the red one
#               on his opponent, 1116 the dust under the helicopter when it is low; and its body once more (the same file, with
#               its ladder's nodes): in the last part of its flight HCTP draws the body only so, added at 0.3 (re_effects.md)
#   taxilights  GmCarRun::DrawLight 0x1a6cc0: the light cones of each lane's taxi, added, half a turn to the taxi's yaw
#               (turned here). Of the four (1104 + the taxi's kind) 1105 and 1107 are 1104 but for a unit: 1106 is the van's
PARKED = 5000.0
extras = []
if BLEND_ON:
    tg_ = hctp_props.gobj_tags(ROOM - 29)
    for pr in plist:
        prm = tg_[pr['id']][1]
        if pr['kind'] == 20:
            extras.append((pr['id'], 'helimark', [(int(prm[12]), 0), (int(prm[13]), 1), (int(prm[14]), 1), (pr['models'][0], 1)]))
        elif pr['kind'] == 12:
            extras.append((pr['id'], 'taxilights', [(m, 1) for m in sorted({1106 if m == 1102 else 1104 for m in pr['models']})]))
    for mid, kind_ in {m: k for _, k, ms in extras for m, _ in ms if m not in models}.items():
        M = hctp_props.read_model(STAGE, mid)
        if kind_ == 'taxilights':
            for m in M.meshes:
                m['pos'], m['nrm'] = m['pos'].copy(), m['nrm'].copy()
                for a_ in (m['pos'], m['nrm']):
                    a_[:, [0, 2]] *= -1
        J = hctp2jboy.convert(hctp_light.bake(M, LIGHTS), tmpl, keep_nodes=False, double_sided=True)
        hctp2jboy.drop_model_node(J)
        hctp2jboy.palette_from_1(J)
        path = f'out/props/{mid}.jboy'
        open(path, 'wb').write(jboy.write(J))
        models[mid] = (path, J.textures)
# steam jets (HCTP particles 32 / 34: model 1237 zyouki puffs, hit volume along local +z):
# a few zyouki quads per jet, moved along it by hctp_room while the valve has it on
STEAM = {32: (210, 2058), 34: (215, 2068)}   # particle -> (valve, hit volume)
PUFFS = 5
steam_lines, puffs = [], []
if ROOM == 30:
    M = yobj.read(open(f'{STAGE}/50101/01237.yobj', 'rb').read())
    J = hctp2jboy.convert(M, tmpl, keep_nodes=False, double_sided=True)
    if os.environ.get('HCTP_PUFF_TEX'):   # (debug: the puff with another texture)
        J.textures = [os.environ['HCTP_PUFF_TEX']]
    open('out/props/1237.jboy', 'wb').write(jboy.write(J))
    models[1237] = ('out/props/1237.jboy', J.textures)
for _, t, ppos, pry in hctp_props.placements(STAGE):
    if ROOM != 30 or t not in STEAM:
        continue
    valve, coll = STEAM[t]
    R = [np.array(r) for r in s8.hmd_read(open(f'{STAGE}/50101/{coll:05d}.hmd', 'rb').read())]
    C = np.array([c for r in R for c in s8.tri_corners(r)])
    o = to2011(ppos)
    d = (-math.sin(pry), -math.cos(pry))           # local +z, mirrored into 2011
    steam_lines.append(f"steam {t} {valve} {o[0]:.2f} {o[1]:.2f} {o[2]:.2f} {d[0]:.4f} {d[1]:.4f} "
                       f"{C[:, 2].max():.1f} {C[:, 0].max():.1f} {C[:, 1].max():.1f}")
    for k in range(PUFFS):
        puffs.append((t, k, o))
tex = {}
for mid, (path, tl) in models.items():
    for t in tl:
        if t not in tex:
            tex[t] = hctp_fake56.dds(tb[t], hctp_fake56.alpha_kind(tb[t], t))
# the steam puff: 2011 props draw with an alpha cut-off, which drops all of
# the soft zyouki smoke (alpha < 128 almost everywhere) - its alpha becomes
# an ordered dither (a texel is solid as often as it was opaque), white-ish
if 'zyouki' in tb:
    z = tb['zyouki'].astype(np.float32)
    h0, w0 = z.shape[:2]
    big = np.array(Image.fromarray(tb['zyouki'], 'RGBA').resize((w0 * 4, h0 * 4), Image.BILINEAR)).astype(np.float32)
    bayer = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]], np.float32) / 16.0
    thr = np.tile(bayer, (big.shape[0] // 4, big.shape[1] // 4))
    a = np.clip(big[..., 3] / 255.0 * 1.8, 0, 1)
    big[..., 3] = np.where(a > thr, 255, 0)
    big[..., :3] = np.clip(big[..., :3] * 0.5 + 128, 0, 255)
    tex['zyouki'] = hctp_fake56.dds(big.astype(np.uint8), 'cut')
spec = []
for pr in plist:
    pos, a = hctp_props.to_2011(pr['pos'], pr['ry'], DX, DZ)
    for mid in pr['models']:
        idle = REST.get(mid, 0)
        if ROOM != 30:   # rooms 31-36: a model's rest act from its tag (kind: (model param, act param))
            prm = hctp_props.gobj_tags(ROOM - 29)[pr['id']][1]
            ix = {71: (0, 8), 81: (3, 4)}.get(pr['kind'])
            if ix and int(prm[ix[0]]) == mid and prm[ix[1]] > 0:
                idle = OBJ_ACT + int(prm[ix[1]])
            if mid == build_room.TOILET_DOOR and pr['kind'] == 68:
                idle = build_room.TOILET_REST
            if pr['id'] in SVR1_REST:
                idle = OBJ_ACT + SVR1_REST[pr['id']]
        # (drawn at -a, as the doors: HCTP's turn and then the room's half turn, the way its collision goes over. At a
        # the stack 202 stood 120 degrees off its own collision, the lions 90, the crate, the cars and the forklift 180;
        # at 0 / 180 the two are one. re_effects.md 7.4)
        ry = -a
        pr['mry'] = ry
        spec.append(dict(model=models[mid][0], pos=pos, ry=ry, note=f"{pr['id']} m{mid}", idle=idle))
        pr.setdefault('idles', []).append(idle)
for d_ in doors:   # (after the props: their records follow the props' in hctp.txt)
    spec.append(dict(model=models[d_['model']][0], pos=d_['pos'], ry=d_['ry'], note=f"door {d_['gate']}", idle=d_['rest']))
for d_ in rides:   # (after the doors)
    spec.append(dict(model=models[d_['model']][0], pos=d_['pos'], ry=d_['ry'], note=f"{d_['kind']} {d_['id']}", idle=d_['rest']))
    for mid in d_['more']:
        spec.append(dict(model=models[mid][0], pos=d_['pos'], ry=d_['ry'], note=f"{d_['kind']} {d_['id']} m{mid}", idle=0))
for id_, kind_, ms_ in extras:   # (after the rides)
    c_ = hctp_props.to_2011((0.0, PARKED, 0.0), 0.0, DX, DZ)[0]
    spec += [dict(model=models[m][0], pos=c_, ry=0.0, note=f'{kind_} {id_} m{m}', idle=0) for m, _ in ms_]
# climb spots from the room collision with props (HCTP coordinates, original attributes)
hmd = open(STAGE + r'\00999.hmd', 'rb').read()
extra = hctp_props.world_collision(STAGE, plist)
hmd = s8.hmd_write(s8.hmd_read(hmd) + extra)
# (T22 / T21 spots from the faces as HCTP has them: the doubles of hctp_coll add none. With climb_attr() none at all:
# the core climbs from the touched wall)
spots = [] if hctp_props.climb_attr() else climb_spots(hmd)
for s in spots:
    print(f"T{s['type']} attr {s['attr']:#x} key {s['words'][2]} r {s['words'][1]:.1f} at "
          f"({s['pos'][0]:.1f}, {s['pos'][1]:.1f}, {s['pos'][2]:.1f}) ry {s['ry']:.2f}")
bank = open(BANK, 'rb').read()
if doors:
    bank = build_room.door_keys(bank)
if rides:
    bank = build_room.ride_keys(bank, os.path.join(STAGE, '..', '..'))
bank = build_room.weapon_keys(build_room.hit_acts(bank, UNPACKED), UNPACKED, PAC11)
# (the puffs first: objects past the first 20 weren't drawn)
spec = [dict(model=models[1237][0], pos=tuple(float(v) for v in o), ry=0.0, note=f'steam {t} puff {k}')
        for t, k, o in puffs] + spec
os.makedirs(OUT, exist_ok=True)
mark_line = None
if not SPEC_OUT and 30 <= ROOM <= 36:   # (a world has one for all its rooms: build_world.py)
    import hctp_mark
    mark_line = hctp_mark.add(UNPACKED, tmpl, spec, tex, 'out/props', REC_BASE + len(spec))
if SPEC_OUT:
    import pickle
    if TEX_PREFIX:   # (rooms reuse texture names: each room's get its prefix)
        ren = {t: (TEX_PREFIX + t)[:15] for t in tex}
        if len(set(ren.values())) != len(ren):
            raise SystemExit('texture names clash after the prefix')
        for path in {p['model'] for p in spec}:
            J = jboy.read(open(path, 'rb').read())
            J.textures = [ren.get(t, t) for t in J.textures]
            open(path, 'wb').write(jboy.write(J))
        tex = {ren[t]: d for t, d in tex.items()}
    for p in spec:
        p['model'] = os.path.abspath(p['model'])
    pickle.dump(dict(spec=spec, spots=spots, tex=tex), open(SPEC_OUT, 'wb'))
else:
    effects = None
    if 30 <= ROOM <= 36:   # (the room's merged effect pack, hctp_fx.py: 78PK's + HCTP's looks, from the player's files)
        import hctp_fx
        effects = hctp_fx.build_pack(GM, hctp_fx.hctp_textures(
            [os.path.join(UNPACKED, 'bg', 'stg_00%d' % r) for r in range(30, 37)]), UNPACKED, hctp_fx.fx_lines(STAGE, ROOM, DX, DZ))
    hctp_gimmick.build(GM, f'{OUT}/gimmick.pac', entry=os.environ.get('HCTP_ENTRY', '78R%d' % (ROOM - 30)), props=spec, textures=tex, report=True,
                       records=spots, bank=bank, keep_models=False, effects=effects)


# ------------------------------------------------------------ hctp.txt (hctp_room.cpp's room data)
# One line per item, space separated, 2011 world coordinates (y down), yaw in radians:
#   prop <name> <hctp id> <kind> <attr byte> <x> <y> <z> <ry> recs=<record ids,...> tris=<HMD 1004 indices,...>
#   weapon <hctp id> <model> <x> <y> <z>         (where a stack's weapon appears)
#   key <key> <frames>                           (converted motions hctp_room plays)
KIND = {89: 'stack', 51: 'throw', 47: 'wall', 46: 'roof', 37: 'switch', 39: 'valve', 44: 'shutter',
        54: 'cart', 49: 'lamp', 36: 'crate',
        # rooms 31-36 (re_rooms31_36.md)
        70: 'car', 72: 'power', 73: 'movecar', 74: 'path', 98: 'hammer', 81: 'forklift', 86: 'boxsupply',
        97: 'drums', 71: 'repeat', 61: 'locker', 68: 'toilet', 69: 'sandbag', 66: 'shower', 65: 'treadmill',
        75: 'brokenwall', 76: 'tv', 77: 'rack', 84: 'fade', 85: 'rackweapon', 62: 'window', 60: 'neon',
        25: 'lion', 27: 'sand', 29: 'fountain', 24: 'tower', 96: 'fountainthrow', 12: 'traffic', 13: 'anchor',
        20: 'heli', 88: 'collision', 3: 'weaponhit',
        # the first SmackDown vs. Raw's (its kinds + 100)
        157: 'svrpart', 156: 'svrcar', 152: 'svrzone', 151: 'svrobj', 128: 'svrobj', 154: 'svrobj'}
# HCTP's weapons are its own models, as weapon mods named by folder (hctp_weapons.py); the first SvR's rooms keep the
# nearest 2011 ones
if 30 <= ROOM <= 36:
    from hctp_weapons import FOLDER as WEAPON
else:
    WEAPON = {3: 63, 9: 63, 8: 63, 13: 65, 4: 4, 7: 88, 102: 88, 148: 88, 150: 88, 56: 17, 57: 63, 52: 17}


def weapon_yaw(ry):
    """HCTP's turn (degrees) -> 2011's (radians), as every prop's model: ry + 180 (re_effects.md 7.4)"""
    return math.remainder(math.radians(ry + 180.0), 2 * math.pi)


def became(obj, act, node, dx=0.0, dz=0.0):
    """where HCTP makes the weapon an object turns into: the place (room space, on the floor) of this node of its model
    when the act has ended"""
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'mot'))
    import hmot, objpose
    M_ = yobj.read(open(f'{STAGE}/50101/{int(obj[1]):05d}.yobj', 'rb').read())
    _, ents_ = hmot.read_bank(open(os.path.join(STAGE, '50102.bin'), 'rb').read())
    e_ = next(e for e in ents_ if e['id'] == int(act) and e.get('y', 0) == 0)
    _, rot, tr, root = objpose.states(e_['data'])[-1]
    o_ = objpose.fk_obj(M_.nodes, rot, tr, root)[node][:3, 3]
    q_ = np.array(o_) @ np.array(hctp_props.rot_y(obj[0]['ry'])) + np.array(obj[0]['pos'])
    return (float(q_[0]) + dx, 0.0, float(q_[2]) + dz)


tags = hctp_props.gobj_tags(ROOM - 29)


def final_index_map(n):
    """HMD record k -> index after stage_wrap's dummies (no index may end in 0xFF)."""
    out, m = 0, []
    for k in range(n):
        while (out & 0xFF) == 0xFF:
            out += 1
        m.append(out)
        out += 1
    return m


room_recs, lists = hctp_props.collision(STAGE, plist)   # (as fake56 builds the stage's: room, its doubles, props)
n0 = len(room_recs)
fmap = final_index_map(TRI_BASE + n0 + sum(len(x) for x in lists))[TRI_BASE:]
lines, at, rid = [], n0, REC_BASE + len(puffs)
weapon_lines = []
for i, pr in enumerate(plist):
    kind = KIND.get(pr['kind'], f"k{pr['kind']}")
    recs = list(range(rid, rid + len(pr['models'])))
    rid += len(pr['models'])
    tris = [fmap[k] for k in range(at, at + len(lists[i]))]
    at += len(lists[i])
    pos, a = hctp_props.to_2011(pr['pos'], pr['ry'], DX, DZ)
    box = ''
    if lists[i] and 'coll_at' not in pr:   # the collision's 2011 footprint: x0,x1,y0,y1,z0,z1 (not the toilet door's: its hit place is h2032=)
        P = np.array([to2011(c) for r in lists[i] for c in s8.tri_corners(np.array(r))])
        lo, hi = P.min(0), P.max(0)
        box = f" box={lo[0]:.1f},{hi[0]:.1f},{lo[1]:.1f},{hi[1]:.1f},{lo[2]:.1f},{hi[2]:.1f}"
    if kind in ('switch', 'valve'):  # the press zone (CGmSwitch p0 / valve p0: an HMD shape, not solid)
        zf = f"{STAGE}/50101/{int(tags[pr['id']][1][1]):05d}.hmd"
        if os.path.exists(zf):
            R = hctp_props.rot_y(pr['ry'])
            P = np.array([to2011(c) for r in s8.hmd_read(open(zf, 'rb').read())
                          for c in s8.tri_corners(np.array(s8.hmd_move(r, R, np.array(pr['pos']))))])
            lo, hi = P.min(0), P.max(0)
            box += f" zone={lo[0]:.1f},{hi[0]:.1f},{lo[1]:.1f},{hi[1]:.1f},{lo[2]:.1f},{hi[2]:.1f}"
    # rooms 31-36: the tag's params (p=), the record models in order (m=) and every HMD shape the params
    # name as its 2011 box (h<id>=x0,x1,y0,y1,z0,z1: zones and alternate collisions)
    extra = ''
    if ROOM != 30 and 'of' not in pr:   # (a second shape has its own box only: the params are the first's)
        prm = tags[pr['id']][1]
        extra = f" p={','.join('%g' % v for v in prm)} m={','.join(map(str, pr['models']))}"
        R = hctp_props.rot_y(pr['ry'])
        for v in prm:
            hf = f"{STAGE}/50101/{int(v):05d}.hmd"
            if 2000 <= v < 3000 and v == int(v) and os.path.exists(hf):
                P = np.array([to2011(c) for r in s8.hmd_read(open(hf, 'rb').read())
                              for c in s8.tri_corners(np.array(s8.hmd_move(r, R, np.array(pr['pos']))))])
                lo, hi = P.min(0), P.max(0)
                extra += f" h{int(v)}={lo[0]:.1f},{hi[0]:.1f},{lo[1]:.1f},{hi[1]:.1f},{lo[2]:.1f},{hi[2]:.1f}"
    if pr.get('blend'):
        extra += (f" m={','.join(map(str, pr['models']))}" if ROOM == 30 else '') + ' blend=' + ','.join('%d:%d' % b for b in pr['blend'])
    if kind == 'rackweapon':   # gmAttackObjWeapon: the shelf item becomes weapon p5 (offsets p9..p11, turn p12)
        prm = tags[pr['id']][1]
        if int(prm[5]) in WEAPON:
            p2, _ = hctp_props.to_2011((pr['pos'][0] + prm[9], pr['pos'][1] + prm[10], pr['pos'][2] + prm[11]), 0.0, DX, DZ)
            weapon_lines.append(f"weapon {pr['id']} {WEAPON[int(prm[5])]} {p2[0]:.2f} 0.00 {p2[2]:.2f} {weapon_yaw(prm[12]):.4f}")  # (on the floor)
    # (what HCTP's own code makes of an object, SLES_520.36: hid, weapon, place)
    made = []
    if ROOM == 32 and kind == 'locker':    # GmLockerAction: door B when act p8 has ended, its node 4, 21 aside
        made = [(55, became((pr, tags[pr['id']][1][1]), tags[pr['id']][1][9], 4, -21.0, 0.24), 0.0)]
    if ROOM == 32 and kind == 'tv':        # gmTvClashAct: the TV when act p1 has ended, its node 2, a quarter turned
        made = [(int(tags[pr['id']][1][5]), became((pr, tags[pr['id']][1][0]), tags[pr['id']][1][2], 2), 90.0)]
    if ROOM == 33 and kind == 'window':    # GmShowWindow::EventStart: the cart or the dummy (even odds), 10 up
        made = [(n_, (pr['pos'][0], pr['pos'][1] - 10.0, pr['pos'][2]), 0.0) for n_ in (10, 12)]
    # (no lion's head, weapon 3: CGmRion::MyAction makes it once its broken flag +0xA0 is set, and nothing sets it)
    for n_, p_, ry_ in made:
        p2, _ = hctp_props.to_2011(p_, 0.0, DX, DZ)
        weapon_lines.append(f"weapon {pr['id']} {WEAPON[n_]} {p2[0]:.2f} {p2[1]:.2f} {p2[2]:.2f} {weapon_yaw(ry_):.4f}")
    if kind == 'fountainthrow':   # GmFountainThrow: the basin centre (params 1, 2), radius sqrt(600)
        prm = tags[pr['id']][1]
        c = to2011((prm[1], 0.0, prm[2]))
        box += f" zone={c[0] - 24.5:.1f},{c[0] + 24.5:.1f},0,0,{c[2] - 24.5:.1f},{c[2] + 24.5:.1f}"
    if kind == 'hammer':   # gmHammerThrowAtk: its trigger box, params x 1..2 and z 5..6 (room space)
        prm = tags[pr['id']][1]
        P = np.array([to2011((xx, 0.0, zz)) for xx in prm[1:3] for zz in prm[5:7]])
        lo, hi = P.min(0), P.max(0)
        box += f" zone={lo[0]:.1f},{hi[0]:.1f},0,0,{lo[2]:.1f},{hi[2]:.1f}"
    if kind == 'collision':   # (CGmCollision: starts off in HCTP - the core takes its triangles out at the start)
        extra += ' off=1'
    # (still=<recs>: its records that no rest key places - 2011 never builds such an object's node matrices until a key
    # plays or the core moves it (room_data.cpp's cart): a one-node lion drew as a long streak, a two-node one not at all.
    # The core puts each at its place and turn at the room's start, MoveRec(rec, x, y, z, 0, ry, 0))
    still = [r for r, idle in zip(recs, pr.get('idles', [])) if not idle]
    if still:
        extra += f" still={','.join(map(str, still))}"
    # (mry: the turn its records are placed with when it differs from ry - re_effects.md 7.4; a MoveRec of
    # the prop's records takes it, ry stays the prop's own for the fighters' facings)
    if 'mry' in pr and abs(math.remainder(pr['mry'] - a, 2 * math.pi)) > 1e-4:
        extra += f" mry={pr['mry']:.4f}"
    lines.append(f"prop {pr['id']}_{i} {pr['id']} {kind} {0xA0 + pr.get('of', i)} {pos[0]:.2f} {pos[1]:.2f} {pos[2]:.2f} {a:.4f} "
                 f"recs={','.join(map(str, recs))} tris={','.join(map(str, tris))}{box}{extra}")
    t = tags[pr['id']][1]
    if kind == 'stack':            # gmAttackObjAndWeapon: p4 (param 5) = the GmWeaponPosRot tag
        ws = tags.get(int(t[5]))
        if ws:
            w = ws[1]              # [0, weapon, act, 0, 0, x, y, z, ...]; upper-level y is stored +30
            wy = -abs(w[6])
            p2, _ = hctp_props.to_2011((w[5], wy, w[7]), 0.0, DX, DZ)
            lines.append(f"weapon {pr['id']} {WEAPON[int(w[1])]} {p2[0]:.2f} {p2[1]:.2f} {p2[2]:.2f} {weapon_yaw(w[9]):.4f}")
    if kind == 'throw' and len(t) > 9 and t[9] > 0:   # CGmThrowObject p8 (param 9) = weapon after p10 frames
        lines.append(f"weapon {pr['id']} {WEAPON[int(t[9])]} {pos[0]:.2f} {pos[1]:.2f} {pos[2]:.2f} {weapon_yaw(0):.4f}")
import svr08_gimmick as G
T, ents, _ = G.bank_parse(bank)
frames = {}
for e in ents:
    if 12500 <= e[2] < 14000:
        frames[e[2]] = max(frames.get(e[2], 0), e[4])
# The helicopter's flight (GmHeli: room act 10 on its body - its root keys are its path, 0.01 units, room
# space): heli <hctp frame> <x> <y> <z> <yaw> lines, 2011 space
if any(pr['kind'] == 20 for pr in plist):
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'mot'))
    import hmot, objpose, fk
    _, hents = hmot.read_bank(open(os.path.join(STAGE, '50102.bin'), 'rb').read())
    he = next(e for e in hents if e['id'] == 10 and e.get('y', 0) == 0)
    for fr, rot, tr, root in objpose.states(he['data']):
        q = to2011(tuple(v * 0.01 for v in root))
        ry = rot.get(0, (0, 0, 0))[1] * fk.ANG
        weapon_lines.append(f"heli {fr} {q[0]:.2f} {q[1]:.2f} {q[2]:.2f} {(-ry + math.pi):.4f}")
# Times Square's climbable poles (GmTimesPole: data rows of kind 40, params 1-3 = the pole top)
for tid, (kd, prm) in sorted(tags.items()):
    if kd == 40 and len(prm) >= 4:
        q = to2011((prm[1], prm[2], prm[3]))
        weapon_lines.append(f"pole {tid} {q[0]:.2f} {q[1]:.2f} {q[2]:.2f}")
# the tyre a blown-up taxi leaves (GmCarRun's kinds, objects 540-543: weapon 52, on the road, y 0): one line under 540 - the
# core takes the weapon, y and turn from it and works out x and z from the wreck
if ROOM == 33:
    weapon_lines.append(f'weapon 540 {WEAPON[52]} 0 0 0 0')
# door leaves: prop door<gate> <model> door 0 x y z ry recs=<rec> tris= (no collision: HCTP's doors have none)
for d_ in doors:
    lines.append(f"prop door{d_['gate']} {d_['model']} door 0 {d_['pos'][0]:.2f} {d_['pos'][1]:.2f} {d_['pos'][2]:.2f} "
                 f"{d_['ry']:.4f} recs={rid} tris=")
    rid += 1
# the motorbike and the cart; the bike's p: HCTP's table 300 - top speed, gain, roll loss, brake (units an update), turn
# (degrees an update at speed 2), then where its exhaust and its wheel's marks are (x, y, z in its own frame)
ride_p = {'bike': hctp_props.gobj_tags(2)[300][1][1:6], 'pushcart': []} if rides else {}
for n_, d_ in enumerate(rides):
    lines.append(f"prop {d_['kind']}{d_['id']}_{n_} {d_['id']} {d_['kind']} 0 {d_['pos'][0]:.2f} {d_['pos'][1]:.2f} "
                 f"{d_['pos'][2]:.2f} {d_['ry']:.4f} recs={','.join(str(rid + k) for k in range(1 + len(d_['more'])))} tris= "
                 f"p={','.join('%g' % v for v in ride_p[d_['kind']] + d_['tail'])} m={','.join(map(str, [d_['model']] + d_['more']))}"
                 + (' blend=1337:0,1338:1' if d_['more'] else ''))
    rid += 1 + len(d_['more'])
for id_, kind_, ms_ in extras:
    c_ = hctp_props.to_2011((0.0, PARKED, 0.0), 0.0, DX, DZ)[0]
    recs = ','.join(str(rid + k) for k in range(len(ms_)))
    lines.append(f"prop {kind_}{id_} {id_ + 1000} {kind_} 0 {c_[0]:.2f} {c_[1]:.2f} {c_[2]:.2f} 0.0000 recs={recs} tris= p={id_} "
                 f"m={','.join(str(m) for m, _ in ms_)} blend={','.join('%d:%d' % b for b in ms_)} still={recs}")
    rid += len(ms_)
if BLEND_ON and LIGHTS and ROOM == 30:   # (the button lamps: a stage model, its light set at rest and while the button's cycle runs)
    import hctp_layers
    lamps_ = hctp_props.switch_lights(STAGE, ROOM) if hctp_layers.on() else []
    if lamps_:
        lines.append('lamp 208 %d %d %d' % (hctp_fake56.lamp_model(STAGE), lamps_[0][1], lamps_[0][2]))
lines += weapon_lines
if hctp_props.climb_attr():
    lines.append('climbattr 1')
# room 35's tower: see-through while a man's body point is behind it (HCTP CTouTranslucence 0x22c990: x -22..22, z 35..140,
# alpha 28 / 128). stagefade <its stage model, counted from the room's first> <x0> <x1> <z0> <z1> <alpha>
if ROOM == 35:
    import hctp_fake56
    tower_ = [k for k, (ids, _) in hctp_fake56.room_table(STAGE).items() if ids == [40]][0]
    (x0_, _, z0_), _ = hctp_props.to_2011((-22.0, 0.0, 35.0), 0.0, DX, DZ)
    (x1_, _, z1_), _ = hctp_props.to_2011((22.0, 0.0, 140.0), 0.0, DX, DZ)
    lines.append('stagefade %d %.1f %.1f %.1f %.1f %.4f' % (tower_, min(x0_, x1_), max(x0_, x1_), min(z0_, z1_), max(z0_, z1_), 28 / 128))
# the match camera's distance limits per room (hctp-rules: re_camera.md; the core's 'cam' line - other keys keep
# the core's defaults so they can be tuned on the line)
# (min 100 and k 2.5: svr-fighter's choice after hctp-baseline's camera walks, 18 Dec)
CAM_DIST = {30: (100, 300), 31: (100, 300), 32: (100, 260), 33: (100, 450), 34: (100, 450), 35: (100, 450), 36: (100, 450)}
if ROOM in CAM_DIST:
    # (zero: where the room's own 0, 0 lies, the match camera's heading goes by it - fitcam.cpp)
    lines.append('cam %d dist=%d,%d k=2.5 fit=1 zero=%.2f,%.2f' % ((ROOM,) + CAM_DIST[ROOM] + tuple(to2011((0.0, 0.0, 0.0))[::2])))
if 30 <= ROOM <= 36 and not SPEC_OUT:   # (the room's fixed cameras; a world puts them after its room lines: build_world.py)
    import area_cams
    lines += area_cams.lines(STAGE, DX, DZ)
lines += steam_lines
# HCTP's emitters as 2011 effects (fx <row> <slot> <id> <x> <y> <z> <yaw> <always>, hctp_fx.py) and the room's own
# sounds from the player's HCTP disc where 2011 has none (sound <SE> <wav>, hctp_sound.py; the WAVs in OUT/sounds)
if 30 <= ROOM <= 36:
    import hctp_fx
    import hctp_sound
    lines += hctp_fx.fx_lines(STAGE, ROOM, DX, DZ)
    hd_ = os.path.join(UNPACKED, 'snd', 'B%d_0.bin' % (300 + ROOM))
    if hctp_sound.OWN.get(ROOM) and os.path.exists(hd_):
        lines += hctp_sound.export(open(hd_, 'rb').read(), open(hd_[:-5] + '1.bin', 'rb').read(), hctp_sound.OWN[ROOM], OUT)
for k, (t, j, o) in enumerate(puffs):  # (the first records, in spec order)
    lines.append(f"prop steam{t}_{j} {t} puff 0 {o[0]:.2f} {o[1]:.2f} {o[2]:.2f} 0 recs={REC_BASE + k} tris=")
lines += [f"key {k} {v}" for k, v in sorted(frames.items())]
import hctp_whip   # noqa: E402
lines += hctp_whip.lines(UNPACKED, ROOM, DX, DZ)
import hctp_comareas   # noqa: E402
lines += hctp_comareas.lines(UNPACKED, ROOM, DX, DZ)
if mark_line:
    lines.insert(0, mark_line)
open(f'{OUT}/hctp.txt', 'w').write('\n'.join(lines) + '\n')
print(f'hctp.txt: {len(lines)} lines')


# ------------------------------------------------------------ weapons.txt (the manifest's weapons= line)
# The weapons lying in the room at the bell: HCTP's 50000.txt 'w' spots {id, 0, (x, y, z), (rx, ry, rz), 0, w}
# and its GmWeaponPosRot placements (kind 95: p1 weapon, p5..p7 position, upper-level y stored +30), as
# 2011 weapons; 'none' when nothing maps (else 2011's parking weapons would lie in the room).
import re
spots = []
for line in open(os.path.join(STAGE, '50000.txt'), 'rb').read().decode('shift_jis', 'replace').splitlines():
    m = re.match(r'\s*\{\s*(\d+)\s*,\s*\d+\s*,\s*\(([^)]*)\)\s*,\s*\(([^)]*)\)\s*,[^,]*,\s*@?w\s*\}', line.split('//')[0])
    if m:
        p = [float(v) for v in m.group(2).split(',')]
        r = [float(v) for v in m.group(3).split(',')]
        spots.append((int(m.group(1)), p, r[1]))
    elif re.match(r'\s*\{\s*\d+\s*,\s*\d+\s*,\s*\([^)]*\)\s*,\s*\([^)]*\)\s*,[^,]*,[^}]*\}', line.split('//')[0]):
        spots.append((None, None, None))   # (a row that is no weapon - a door, a fixed thing: it takes a weapon slot too)
for _, t, ppos, pry in hctp_props.placements(STAGE):
    tg = tags.get(t)
    if tg and tg[0] == 95:
        w = tg[1]
        spots.append((int(w[1]), [w[5], -abs(w[6]), w[7]], math.degrees(pry)))
if ROOM == 33:   # (GmHeli::HeliAction 0x23f0a0 keeps two tyres lying here, each made again whenever its weapon slot is
    # empty: slot 7 at 0x23f0d0 with SE 0x9f, slot 6 at 0x23f124 without; one height for both, yaw 0 [C, svr-fighter])
    spots.append((52, [-51.0, 0.0, 70.0], 0.0))
    spots.append((52, [-50.0, 0.0, 160.0], 0.0))
# (a spot inside a solid prop - its collision's footprint hull, not its box - can't be reached in HCTP either: room
# 36's weapon 3 lies at the tower's centre. Left out; b12_pickup_hctp36)


def _hull(P):
    P = sorted(set(map(tuple, P)))
    if len(P) < 3:
        return P
    def half(pts):
        h = []
        for q in pts:
            while len(h) >= 2 and (h[-1][0] - h[-2][0]) * (q[1] - h[-2][1]) - (h[-1][1] - h[-2][1]) * (q[0] - h[-2][0]) <= 0:
                h.pop()
            h.append(q)
        return h
    lo, up = half(P), half(P[::-1])
    return lo[:-1] + up[:-1]


def _inside(h, x, z):
    if len(h) < 3:
        return False
    return all((h[(k + 1) % len(h)][0] - h[k][0]) * (z - h[k][1]) - (h[(k + 1) % len(h)][1] - h[k][1]) * (x - h[k][0]) > 0
               for k in range(len(h)))


hulls = []
for i_, pr_ in enumerate(plist):
    if lists[i_] and KIND.get(pr_['kind']) not in ('collision',):
        hulls.append((pr_['id'], _hull([(round(c[0], 2), round(c[2], 2)) for r in lists[i_]
                                        for c in (to2011(c_) for c_ in s8.tri_corners(np.array(r)))])))
import hctp_coll
_rr = s8.hmd_read(open(STAGE + r'\00999.hmd', 'rb').read())
_fc = np.array([s8.tri_corners(np.asarray(r)) for r in _rr])
_fk = hctp_coll._floors(_fc, np.array([hctp_coll.front(r) for r in _rr]))


def lie(p):
    """the floor a room weapon comes to rest on: HCTP starts it in act 15000 with gravity on (CWeapon::ExAction 0x20e240,
    CCharGravity), down to the first floor under it, y 0 where the room has none (room 30's lid: -31 over a floor at -30.3)"""
    under = [y for y in hctp_coll._floor_heights(p[0], p[2], _fc, _fk) if y >= p[1] - 1.0]
    return [p[0], min(under + [0.0]), p[2]]


wl, slots = [], []
for wid, p, ry in spots:
    slots.append('p')   # (its place in HCTP's weapon array is taken, whatever becomes of it here)
    if wid is None:
        continue
    if wid in RIDE and rides:   # (a prop: above)
        continue
    if wid not in WEAPON:
        print(f'weapon {wid} at {p}: no 2011 weapon, left out')
        continue
    q, _ = hctp_props.to_2011(tuple(p), 0.0, DX, DZ)
    inside = [pid for pid, h in hulls if _inside(h, q[0], q[2])]
    if inside:
        print(f'weapon {wid} at {p}: inside prop {inside[0]} (unreachable in HCTP too), left out')
        continue
    y_ = lie(p)[1]
    if abs(y_ - p[1]) > 0.05:
        print(f'weapon {wid} at {p}: down to the floor at {y_:.2f}')
        q = (q[0], q[1] + y_ - p[1], q[2])
    wl.append(f'{WEAPON[wid]},{q[0]:.1f},{q[1]:.1f},{q[2]:.1f},{math.degrees(weapon_yaw(ry)) % 360:.0f}')
    slots[-1] = 'w'
open(f'{OUT}/weapons.txt', 'w').write(';'.join(wl) if wl else 'none')
# HCTP's slot of each start weapon (its index in g_pWeapon; a thrown weapon hurts the body part its slot picks,
# re_play_rules 13.10: 0 head, 1-2 body, 3-8 arms, 9-14 legs, 15 up none). EVERY row of 50000.txt takes the first free
# slot in file order, the doors and fixed things too (0x22d490), then the placed weapons (kind 95) in placement order;
# a weapon made later takes the first free slot (MakeWeaponGame / GetWeaponAki) [hctp-rules, a3290ff4]. One hctp.txt line, only
# where the slots aren't simply 0, 1, 2 .. in the order of weapons= / the room's spawn lines:
#   weapon_slots <one word a slot, from slot 0>   w = the next start weapon of the list, p = taken for good by
#   something that is no weapon here (the cart, the motorbike, a weapon left out), - = free
# Room 33: the helicopter's two tyres are slots 6 and 7 (HeliAction, above). (HCTP has the one at z 160 in slot 6 and
# the one at z 70 in 7, the other way round than the list here: both slots pick the arms, so nothing differs in play.)
if ROOM == 33 and slots[-2:] == ['w', 'w']:
    slots[-2:-2] = ['-'] * (6 - (len(slots) - 2))
if any(s != 'w' for s in slots):
    open(f'{OUT}/hctp.txt', 'a').write('weapon_slots ' + ' '.join(slots) + '\n')
    print('weapon slots: ' + ' '.join(slots))
print(f'weapons: {len(wl)} of {len(spots)}')
