"""The HCTP backstage as one stage you walk through -> one SvR2011 backstage row mod.

    py build_world.py <HCTP unpacked folder> <2011 pac folder> <work folder> <mod folder> [rooms, e.g. 30,31,32]

The rooms (build_room.py's ROOMS; default 30-34 - backstage_port.py's hctpworld / hctpfountain) in one bg78
(world_stage.py), all in the same place - the parking room's, where one room alone sits (the match camera's
target stays inside the stock backstage: rooms side by side 1000 apart left it looking at nothing). Their props,
climb spots and motions
in one gimmick package (objects 1000-1139, each room's object acts from its own first key); hctp.txt with a
'room' line before each room's lines (its models, objects, object acts, floor, collision triangles and climb-spot
records: hctp_room.cpp keeps only the current room's), its 'door' lines (HCTP's 50000.txt move points and where
HCTP's gates send them, GATES; the exit acts are in the bank from 12900) and 'spawn' lines (its weapons, put down on the first
visit; the first room's are the manifest's weapons=).
"""
import math
import os

import numpy as np
import pickle
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, 'mot'))
import build_room as B  # noqa: E402

# (the whole backstage, about 625 stage meshes: a stage over the game's vertex window is placed elsewhere since
# 2.1.5, src/model_mem.cpp - before, ~400 meshes crashed the load)
WORLD_ROOMS = (30, 31, 32, 33, 34)
# (where the men start: the first room's places, build_room.STARTS)
OBJ_ACT = {31: 13000, 32: 13100, 33: 13200, 34: 13300, 35: 13400, 36: 13500}
# (stock CFRS rooms' object ids; hctp_room shows only the current room's. 2011 has 256 numbers here, 1000-1255 [C code])
FIRST_OBJ, LAST_OBJ = 1000, 1159
TEX_UPSCALE = int(os.environ.get('HCTP_WORLD_UPSCALE', '2'))                    # (props' textures: the stage, the package and their buffers share a ~17 MB window)
# HCTP's own gates (SLES_520.36: CGate4 / CMoveStage, tables g_stg_audi_list and bord_group_list; read by
# tools/hctp/re/gate/gate_tables.py): a move point (50000.txt 'm') leads to <stage>'s move point <entry>, the
# wrestler going through plays <exit act> first. 201 leads back to the arena (no room here). 209 opens with an
# unlock in HCTP (hide item 11): here it is open.
GATES = {201: (0, 200, 15919), 202: (32, 203, 15900), 203: (30, 202, 15907), 204: (31, 205, 15902),
         205: (30, 204, 15902), 206: (34, 207, 15919), 207: (31, 206, 15919), 208: (31, 206, 15919),
         209: (33, 210, 15909), 210: (34, 209, 15909)}
# (Fountain Square, 35, stands in for Outside the Arena, 34: HCTP sends 31's gate 206 to 35's 208 when the match
# started in stage 0x16 / 0x17 - CMoveStage)
GATES_FOUNTAIN = {206: (35, 208, 15919)}
# where the wrestlers stand coming in through a move point: wrestler i at the point + its rotation of
# (OFFX[i], 0, OFFZ[i] - 33) (CMoveStage's Rear: offx / offz); a gate takes a wrestler within 10 of the point
# on each axis (CGate4::Action) who presses the action button walking
OFFX = (-9.0, 9.0, -9.0, 9.0, -12.0, 12.0, 0.0, 14.0)
OFFZ = (8.0, 8.0, -8.0, -8.0, 0.0, 0.0, 0.0, -10.0)
ENTRY_BACK = 33.0
EXIT_ACT_BASE = 12900               # (HCTP's 15900-15919 in the world bank: 12900 + n)
# exit act -> (fade at, fade frames, black at), act frames: its op 18 (re_doors.md 5.1)
FADE = {12900: (68, 30, 98), 12907: (68, 30, 98), 12902: (68, 30, 98), 12919: (93, 30, 123), 12909: (103, 30, 133)}


def doors_of(stage):
    """HCTP 50000.txt move points {id, 0, (x, y, z), (rx, ry, rz), act, m} -> [(id, (x, y, z), ry degrees)]"""
    out = []
    for line in open(os.path.join(stage, '50000.txt'), 'rb').read().decode('shift_jis', 'replace').splitlines():
        m = re.match(r'\s*\{\s*(\d+)\s*,\s*\d+\s*,\s*\(([^)]*)\)\s*,\s*\(([^)]*)\)\s*,[^,]*,\s*@?m\s*\}', line.split('//')[0])
        if m:
            out.append((int(m.group(1)), tuple(float(v) for v in m.group(2).split(',')),
                        float(m.group(3).split(',')[1])))
    return out


def gate_line(did, to, p, ry, dx, dz):
    """a hctp.txt 'door' line: id, the move point it leads to, its place (the trigger), its exit act and the way
    out (yaw), then where wrestlers coming in through it stand (8 'x,z' spots: HCTP's offsets turned by the
    point's y rotation) and the way in. The world has HCTP's x and z turned round (x' = -x + dx, z' = -z + dz)."""
    a = math.radians(ry)
    spots = []
    for ox, oz in zip(OFFX, OFFZ):
        vz = oz - ENTRY_BACK
        spots.append((-(p[0] + ox * math.cos(a) + vz * math.sin(a)) + dx,
                      -(p[2] - ox * math.sin(a) + vz * math.cos(a)) + dz))
    x, y, z = -p[0] + dx, p[1], -p[2] + dz
    # (the way out is the gate's own rotation: HCTP puts the leaver on the gate point turned to it, re_doors.md 1. Until
    # 23 Dec it was taken from the spots' middle, which lies 1.75 to a side: 2.9 degrees off.
    # A wrestler at yaw a faces (-sin a, -cos a), measured: leaving he faces from the spots to the door, coming in
    # from the door into the room - before 2.2.x's measure the two were written the other way round)
    way_out = a
    way_in = way_out + math.pi
    act = EXIT_ACT_BASE + GATES[did][2] - 15900
    # (then the door scene's fields, re_doors.md 5.1: the leaf prop and its key, the fade from the exit act's op 18 -
    # its start, its length, the frame the screen is black; act frames. Older games read up to the way in)
    leaf = ('door%d %d' % (did, B.DOOR_LEAF[did][1])) if did in B.DOOR_LEAF else '- 0'
    fade = FADE.get(act, (68, 30, 98))
    wrap = lambda v: (v + math.pi) % (2 * math.pi) - math.pi
    return 'door %d %d %.2f %.2f %.2f %d %.4f %s %.4f %s %d %d %d' % (
        did, to, x, y, z, act, wrap(way_out), ';'.join('%.2f,%.2f' % s for s in spots), wrap(way_in), leaf, *fade)


# The door shot (re_doors.md 5.1): per exit act, lines of (from act frame, eye, target or '@0' = the leaver, fov), eye
# and target in gate axes - z the way out, x its right (right = up x out, up = -y) [G which side], y up negative.
# 12909 (the run up the street): follows him to frame 60, then holds on where he is then (HELD_AT).
DOORCAM = {12900: [(0, (-16, -20, -40), (0, -12, 0), 50)], 12907: [(0, (-16, -20, -40), (0, -12, 0), 50)],
           12902: [(0, (14, -20, -40), (0, -12, 0), 55)], 12919: [(0, (18, -18, -8), '@0', 55)],
           12909: [(0, (-12, -16, -22), '@0', 50), (60, (-12, -16, -22), 'held', 50)]}
CAM_MARGIN = 3.0   # (an eye behind a wall is pulled in to this much in front of it)
# One fixed shot per gate (doorcam job, hctp-doorcam.md: world eye, target, fov for doorscene.cpp's formula, kGameFov
# 50; checked offline against the room's faces and props, so no pull-in) - rooms sit at the same place in hctpworld
# and hctpfountain. These replace the per-act recipe above for these gates. 23 Dec: only for a game that does not know the
# 'doorpath' lines - HCTP's own moving door cameras, read from the disc by door_shots.py.
DOORCAM_GATE = {202: ((101.51, -46.00, -464.19), (108.51, -40.56, -531.36), 56),
                203: ((69.89, -10.00, -366.99), (73.11, -10.66, -416.96), 75),
                204: ((261.52, -60.00, -479.08), (253.20, -40.09, -543.43), 60),
                205: ((108.45, -14.00, -367.02), (215.68, -11.82, -418.19), 32),   # (clear of the car, b10)
                206: ((165.73, -14.00, -400.78), (56.12, -7.84, -348.44), 43),    # (clear of the blue drums, b10)
                207: ((43.14, -15.60, -354.35), (52.62, -9.09, -473.74), 46),
                208: ((240.76, -14.00, -377.65), (231.35, -7.29, -258.28), 47),
                209: ((61.00, -17.60, -372.00), (14.14, -12.09, -427.96), 56),
                210: ((74.50, -16.00, -400.00), (14.61, -9.73, -342.62), 55)}

def _seg_hit(a, b, C):
    """first t in (0, 1] where segment a->b meets a triangle of C (n x 3 x 3), or None"""
    best = None
    d = b - a
    for tri in C:
        e1, e2 = tri[1] - tri[0], tri[2] - tri[0]
        p = np.cross(d, e2)
        det = e1 @ p
        if abs(det) < 1e-9:
            continue
        s_ = a - tri[0]
        u = (s_ @ p) / det
        if u < 0 or u > 1:
            continue
        q = np.cross(s_, e1)
        v = (d @ q) / det
        if v < 0 or u + v > 1:
            continue
        t = (e2 @ q) / det
        if 1e-4 < t <= 1 and (best is None or t < best):
            best = t
    return best


def doorcam_lines(did, x, y, z, way_out, act, C, held_dist):
    """the door's 'doorcam' lines: the recipe turned into world units, each eye pulled in front of the room's walls"""
    f = np.array([-math.sin(way_out), 0.0, -math.cos(way_out)])
    r = np.array([-f[2], 0.0, f[0]])
    g = np.array([x, y, z])
    if did in DOORCAM_GATE:
        (ex, ey, ez), (tx, ty, tz), fov = DOORCAM_GATE[did]
        return ['doorcam %d 0 %.2f %.2f %.2f %.2f %.2f %.2f %d' % (did, ex, ey, ez, tx, ty, tz, fov)]
    out = []
    for frm, eye, tgt, fov in DOORCAM.get(act, []):
        E = g + r * eye[0] + np.array([0, eye[1], 0]) + f * eye[2]
        if tgt == '@0':
            T, tw = g + np.array([0, -12.0, 0]), '@0'
        elif tgt == 'held':
            T = g + f * held_dist + np.array([0, -12.0, 0])
            tw = '%.2f %.2f %.2f' % tuple(T)
        else:
            T = g + r * tgt[0] + np.array([0, tgt[1], 0]) + f * tgt[2]
            tw = '%.2f %.2f %.2f' % tuple(T)
        # (from 8 out of the target: the doorway's own frame sits round the target)
        L = np.linalg.norm(E - T)
        S = T + (E - T) * min(0.5, 8.0 / L)
        t = _seg_hit(S, E, C)
        if t is not None:
            hit = np.linalg.norm(S - T) + t * np.linalg.norm(E - S)
            E = T + (E - T) * max(0.25, (hit - CAM_MARGIN) / L)
        out.append('doorcam %d %d %.2f %.2f %.2f %s %d' % (did, frm, E[0], E[1], E[2], tw, fov))
    return out


def held_distance(unpacked, act=15909, frame=60):
    """how far the leaver has come along the way out at that act frame (HCTP root, 0.01 units)"""
    try:
        sys.path.insert(0, os.path.join(HERE, 'mot'))
        import hmot
        _, ents = hmot.read_bank(open(os.path.join(unpacked, 'm', 'MOT_GAME', '00004.bin'), 'rb').read())
        e = next(e for e in ents if e['id'] == act and e['y'] == 0 and e['x'] == 0)
        fr = hmot.sample(e['data'], e['frames'])
        r0, r1 = fr[0][0], fr[min(frame, len(fr) - 1)][0]
        return math.hypot(r1[0] - r0[0], r1[2] - r0[2]) * 0.01
    except Exception:  # noqa: BLE001
        return 60.0


def final_index(k):
    """HMD 1004 triangle k -> its index after stage_wrap's dummies (no index may end in 0xFF)."""
    return k + k // 255


def build(unpacked, pac11, work, mod, rooms=WORLD_ROOMS, name='HCTP Backstage', mod_id=None, progress=lambda p, t: None):
    import area_cams
    import door_shots
    import hctp_fake56
    import hctp_light
    import world_stage
    out = os.path.join(work, 'out')
    mot = os.path.join(out, 'mot')
    os.makedirs(mot, exist_ok=True)
    os.makedirs(mod, exist_ok=True)
    bg78 = os.path.join(pac11, 'bg', 'bg78.pac')
    places = []
    held = held_distance(unpacked)
    for k, room in enumerate(rooms):
        dx, dz, crop, _ = B.ROOMS[room]
        places.append((dx, dz, crop))
        fake = os.path.join(out, 'wfake56_%d_u%d.pac' % (room, TEX_UPSCALE))
        if not os.path.exists(fake):
            progress(5 + 20 * k // len(rooms), 'room %d models' % room)
            B.py([os.path.join(HERE, 'hctp_fake56.py'), os.path.join(unpacked, 'bg', 'stg_00%d' % room), bg78, fake,
                  '--report', '--climb-df'], env={'HCTP_UNPACKED': unpacked, 'HCTP_TEX_UPSCALE': str(TEX_UPSCALE), 'HCTP_DROP_W': '1'},
                 out=os.path.join(out, 'wfake56_%d_u%d.log' % (room, TEX_UPSCALE)))
    progress(30, 'stage')
    st = world_stage.build(bg78, os.path.join(mod, 'arena.pac'),
                           [(os.path.join(out, 'wfake56_%d_u%d.pac' % (r, TEX_UPSCALE)), (p[0], p[1]), p[2]) for r, p in zip(rooms, places)],
                           lit=hctp_light.on() and hctp_light.lights_of(os.path.join(unpacked, 'bg', 'stg_0030')) is not None)
    open(os.path.join(out, 'world_stage.log'), 'w').write('\n'.join(st['log']) + '\n')
    # the motion bank: room 30's (bank_h3) + every HCTP backstage act, then each room's object acts
    progress(45, 'motions')
    B.room_bank(31, unpacked, pac11, mot)            # (bank_wx.bin on the way)
    bank = os.path.join(mot, 'bank_wx.bin')
    conv = os.path.join(HERE, 'mot', 'hctp2ymks.py')
    for room in rooms:
        objs = os.path.join(unpacked, 'bg', 'stg_00%d' % room, '50102.bin')
        if room == 30 or not os.path.exists(objs):
            continue
        nb = os.path.join(mot, 'world_%d.bin' % room)
        B.py([conv, objs, B.acts(objs, OBJ_ACT[room], lambda n: True), '--objects', '--into', bank, '--out', nb])
        bank = nb
    # each room's props (one GMPD record range, one triangle range each), then one package
    spec, spots, tex, text, weapons, drops = [], [], {}, [], [], set()
    room_lines = []                    # (text index, room line without its climb-spot records, spot count)
    for k, room in enumerate(rooms):
        progress(55 + 30 * k // len(rooms), 'room %d props' % room)
        dx, dz, _ = places[k]
        rw = os.path.join(work, 'w%d' % room)
        rmod = os.path.join(rw, 'mod')
        os.makedirs(rmod, exist_ok=True)
        part = os.path.join(rw, 'spec.pkl')
        B.py([os.path.join(HERE, 'build_props.py')], cwd=rw,
             env={'HCTP_BANK': bank, 'HCTP_ROOM': str(room), 'HCTP_DX': str(dx), 'HCTP_DZ': str(dz), 'HCTP_OUT': rmod,
                  'HCTP_UNPACKED': unpacked, 'SVR11_PAC': pac11, 'HCTP_OBJ_ACT': str(OBJ_ACT.get(room, 12700)),
                  'HCTP_REC_BASE': str(100 + len(spec)), 'HCTP_TRI_BASE': str(st['starts'][k]),
                  'HCTP_SPEC_OUT': part, 'HCTP_TEX_PREFIX': 'p%d' % k, 'HCTP_TEX_UPSCALE': str(TEX_UPSCALE), 'HCTP_DROP_W': '1'},
             out=os.path.join(out, 'world_props_%d.log' % room))
        got = pickle.load(open(part, 'rb'))
        o0 = FIRST_OBJ + len(spec)
        spec += got['spec']
        spots += got['spots']
        tex.update(got['tex'])
        x0, x1, z0, z1 = st['areas'][k]
        if z0 < -B.Z_LIMIT or z1 > B.Z_LIMIT:
            B.log('warning: room %d collision reaches z %.0f .. %.0f: past |z| %g the game finds no wall (build_room.ROOMS)'
                  % (room, z0, z1, B.Z_LIMIT))
        lo, hi = 20 * k, 20 * k + 19
        t0, t1 = st['starts'][k], (st['starts'][k + 1] if k + 1 < len(rooms) else st['triangles'])
        room_lines.append((len(text), 'room %d %d %d %d %d %d %.1f %.1f %.1f %.1f %d %d' % (
            room, lo, hi, o0, FIRST_OBJ + len(spec) - 1, OBJ_ACT.get(room, 12700), x0, x1, z0, z1,
            final_index(t0), final_index(t1 - 1)), len(got['spots'])))
        text.append(None)
        if room in hctp_fake56.BEHIND:   # (the pieces behind its gates: shown in the door scene only)
            text.append('behind %d' % (lo + hctp_fake56.BEHIND_ID))
        text += area_cams.lines(os.path.join(unpacked, 'bg', 'stg_00%d' % room), dx, dz)   # (its fixed cameras: areacam.cpp)
        # (the room's own collision in world units, for the door shots' eyes)
        import svr08_stage as s8
        _, _, _, _, e56 = s8.stage(os.path.join(out, 'wfake56_%d_u%d.pac' % (room, TEX_UPSCALE)))
        C_room = np.array([s8.tri_corners(s8.hmd_move(r_, s8.rot_matrix(180), np.array([dx, 0.0, dz])))
                           for r_ in s8.hmd_read(s8.unpack(dict(e56)[996]))])
        gates = dict(GATES)
        if 35 in rooms and 34 not in rooms:
            gates.update(GATES_FOUNTAIN)
        for did, p, ry in doors_of(os.path.join(unpacked, 'bg', 'stg_00%d' % room)):
            if did not in gates or gates[did][0] not in rooms:
                continue                       # (leads to a room left out - or, 201, to the arena)
            text.append(gate_line(did, gates[did][1], p, ry, dx, dz))
            w_ = text[-1].split()
            text += doorcam_lines(did, float(w_[3]), float(w_[4]), float(w_[5]), float(w_[7]), int(w_[6]), C_room,
                                  held)
            text += door_shots.lines(unpacked, did, [float(v) for v in w_[3:6]], float(w_[7]), int(w_[6]), int(w_[-1]))
        text += [l for l in open(os.path.join(rmod, 'hctp.txt')).read().splitlines() if l.strip()]
        if os.path.isdir(os.path.join(rmod, 'sounds')):   # (the room's own sounds, hctp_sound.py)
            os.makedirs(os.path.join(mod, 'sounds'), exist_ok=True)
            for fn in os.listdir(os.path.join(rmod, 'sounds')):
                shutil.copy(os.path.join(rmod, 'sounds', fn), os.path.join(mod, 'sounds', fn))
        w = open(os.path.join(rmod, 'weapons.txt')).read().strip()
        if w and w != 'none':
            if k == 0:
                weapons.append(w)
            # (the first room's too: a match can start in another room, world_rows.py. The core drops those of the room it starts in)
            text += ['spawn %s %s %s %s %.4f' % (*v.split(',')[:4], math.radians(float(v.split(',')[4]))) for v in w.split(';')]
        # (a 'spawn' too: a weapon put down on the first visit is loaded only when it is on the list)
        drops |= {l.split()[2] for l in text if l and l.startswith('weapon ')} | {l.split()[1] for l in text if l and l.startswith('spawn ')}
    # the title mark, one for all rooms (hctp_mark.py)
    import hctp2jboy
    import hctp_light
    import hctp_mark
    import svr08_stage as s8
    tmpl = hctp2jboy.template({i: s8.unpack(b) for i, b in s8.stage(os.path.join(pac11, 'bg', 'bg78.pac'))[4]})
    if hctp_light.on():
        hctp_light.matte_template(tmpl)
    mark_line = hctp_mark.add(unpacked, tmpl, spec, tex, work, 100 + len(spec))
    # the round shadows under weapons, one pool for all rooms
    import hctp_wshadow
    pool_line = hctp_wshadow.add(os.path.join(unpacked, 'bg', 'stg_00%d' % rooms[0]), tmpl, spec, tex, work, 100 + len(spec))
    # climb-spot records follow the props' in the package, room by room
    first = 100 + len(spec)
    for at, line, n in room_lines:
        text[at] = '%s %d %d' % (line, first, first + n - 1)
        first += n
    if mark_line:
        text.insert(0, mark_line)
    if pool_line:   # (the same records in every room: they go to the weapons of the room the match is in)
        text = [x for l in text for x in ([l, pool_line] if l.startswith('room ') else [l])]
    progress(88, 'package')
    import hctp_gimmick
    # (its own GMGB entry: 78WB the backstage, 78WF the fountain one - not a room's, 78R0 ..)
    entry = '78WF' if 35 in rooms else '78WB'
    import hctp_fx   # (the merged effect pack: every room's fx lines name its ids)
    effects = hctp_fx.build_pack(os.path.join(pac11, 'gm.pac'), hctp_fx.hctp_textures(
        [os.path.join(unpacked, 'bg', 'stg_00%d' % r) for r in range(30, 37)]), unpacked, text)
    hctp_gimmick.build(os.path.join(pac11, 'gm.pac'), os.path.join(mod, 'gimmick.pac'), entry=entry, props=spec,
                       textures=tex, records=spots, bank=B.weapon_keys(B.hit_acts(B.ride_keys(B.door_keys(open(bank, 'rb').read()), unpacked), unpacked), unpacked, pac11), keep_models=False,
                       effects=effects,
                       first_obj=FIRST_OBJ, last_obj=LAST_OBJ)
    open(os.path.join(mod, 'hctp.txt'), 'w').write('\n'.join(text) + '\n')
    x0, x1, z0, z1 = st['areas'][0]
    mod_id = mod_id or re.sub(r'[^A-Za-z0-9_]', '_', os.path.basename(os.path.normpath(mod))) or 'hctp_world'
    lines = ['type=backstage', 'id=%s' % mod_id, 'name=%s' % name, 'author=HCTP port', 'version=1.0', 'area=0',
             'needs=%s' % B.NEEDS, 'row=%s' % name, 'gimmick=%s' % entry,
             'box=%.1f,%.1f,%.1f,%.1f' % ((x0 + x1) / 2, (z0 + z1) / 2, (x1 - x0) / 2, (z1 - z0) / 2),
             'camera_height=45', 'hctp=%d' % rooms[0], 'weapons=%s' % (';'.join(weapons) or 'none')]
    if rooms[0] in B.STARTS:
        lines.append('start=%s' % B.STARTS[rooms[0]])
    if drops:
        lines.append('load_weapons=%s' % ','.join(sorted(drops)))
    open(os.path.join(mod, 'manifest.txt'), 'w', newline='').write('\r\n'.join(lines) + '\r\n')
    import bank_check   # (every act, effect and sound the core or hctp.txt names: fails on any HCTP has)
    bank_check.gate(mod, unpacked)
    import vs_picture   # (the match set-up screen's background: the room the match starts in)
    vs_picture.add(mod, pac11, rooms[0], B.log)
    progress(100, 'done')
    return {'rooms': list(rooms), 'id': mod_id, 'objects': len(spec), 'files': {n: os.path.getsize(os.path.join(mod, n))
                                                                  for n in os.listdir(mod)}}


if __name__ == '__main__':
    a = sys.argv[1:]
    import json
    rooms = tuple(int(r) for r in a[4].split(',')) if len(a) > 4 else WORLD_ROOMS
    print(json.dumps(build(a[0], a[1], a[2], a[3], rooms, progress=lambda p, t: B.log('progress', p, t)), indent=1))
