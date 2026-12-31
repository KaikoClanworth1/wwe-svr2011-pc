"""HCTP room gimmick props -> JBOY prop models + placements + their solid collision.

Reads the room's placements (50100/10000) and GM.PAC GMMC_GOBJ tags (room 30 table)
and returns, for every placed gimmick object, the models it shows at rest
(param[0] and extra model params), placed at the record's position/ry, and the
collision blobs that are solid at rest.

placement -> 2011 (after svr08_stage's --rotate 180 --offset dx,dz):
  pos' = (-x + dx, y, -z + dz); locator ry' = -ry + pi (2011 turns objects the
  other way; a half turn adds pi).
"""
import math
import os
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # (its own folder: the embeddable Python doesn't add it)
import jboy  # noqa: E402
import svr08_stage as s8  # noqa: E402

import hctp2jboy  # noqa: E402
import yobj  # noqa: E402

GOBJ = os.path.join(os.environ.get('HCTP_UNPACKED', ''), 'gm', 'GMMC_GOBJ')

# class kind -> (model params, solid collision params at rest) by param index (param[0] = model)
# (indices into the tag's float list)
KINDS = {
    44: ([0, 4], []),         # CGmShutter: 1236 syattar, p3 1265 syattar2 (the closing one); collision is room geometry
    89: ([0], [2]),           # gmAttackObjAndWeapon: model, coll p1 (param 2)
    47: ([0], [1]),           # CGmWireNetting: ami, wall coll 2063
    51: ([0], [1]),           # CGmThrowObject: model, coll
    36: ([0], [8]),           # CGmShutObject: kizai_box, p8 its solid box (p1 is the floor zone in front, flat)
    37: ([0], []),            # CGmSwitch: panel (2056 = zone)
    39: ([0], []),            # CGmSwitchOnOffParticle: valve (2057 = zone)
    46: ([0], [1]),           # CGmComeOffObject: roof half, panel coll 2060
    # 49 CGmSwitchLight (button lamp): additive, never moves - in the stage (switch_lights, hctp_fake56.build)
    # CGmCrateAndWinch: crates, cart (p1 goo_shd, the shadow, left out: drawn by
    # 2011 as a solid grey plank); moving coll
    54: ([0, 1], [3]),
    # -- rooms 31-36 (solid collisions only: flat HMDs are zones, 2030 / 2095 small hit cubes);
    # moving ones (CGmMoveCar 73, GmCarMany 12, GmHeli 20) start outside the rooms: hctp_room moves them
    70: ([1, 2, 3, 4, 5, 6], [7]),   # CGmBrokenCar: body 1 / 2, tyre, door, bonnet, window; coll the body
    81: ([0, 3], [2, 6]),            # CVehicleForkLift: forklift, crate on the forks (shadows 1334/1336 out)
    97: ([0], [1]),                  # CGmThrowObjectHIdden: drum can
    71: ([0], [1]),                  # CGmThrowObjectRepeat: equipment box
    61: ([0, 1], []),                # GmLocker: the two doors
    68: ([2], [8]),                  # gmToilet: the door; its coll 2032 goes with it (DOOR_SOLID)
    69: ([0], []),                   # gmSandBag (hangs; shadow 1282 out)
    66: ([6, 9], []),                # gmShower: door, glass
    65: ([0], []),                   # gmTrngMch: running machine
    75: ([0, 1, 13, 14], [2, 3]),    # gmBrokenWall: whole, broken, falling piece, cracked (hctp_room hides 3); coll
                                     # 2074 (the two sides) + 2073 (the middle that breaks): HCTP adds both in
                                     # states 2-4 - with 2074 alone the middle was open (b8_room32_430_wall_runs)
    76: ([0, 1], [9]),               # gmTVClash: TV, stand
    77: ([0], []),                   # gmRackWithObj: shelf
    84: ([0], []),                   # gmAttackObjFade: shelf things
    85: ([0], []),                   # gmAttackObjWeapon: bat, chair, pipe stand
    62: ([4], [5]),                  # GmShowWindow: shop window
    60: ([0], []),                   # (room 33) neon sign
    25: ([0], [1]),                  # CGmRion: lion statue
    27: ([0], []),                   # (rooms 35/36) sand
    29: ([2, 3], [1]),               # CGmFountain: water, basin
    24: ([1, 3], [8]),               # CGmTower: top, base (2 / 4: their broken copies)
    88: ([], [1]),                   # CGmCollision (room 30's 221 / 222, starts off): the broken roof's climb-out
                                     # walls 2103 (0xDB) - hctp.txt off=1: the core takes them out at the room's
                                     # start and puts them in when a roof half comes off
    3: ([], []),                     # gmWeaponHitEvent (469 room 32, 544 rooms 33 / 34): a weapon of type p0 hitting
                                     # it plays particles p2 (p3): the fx rows; no model
    # no model: places hctp_room needs (zones in their params)
    72: ([], []),                    # CGmPowerSupply: the generator's hit plane
    98: ([], []),                    # gmHammerThrowAtk: whip into the trailer side
    86: ([], []),                    # CForkliftBoxSupply: the crate reload zone
    74: ([], []),                    # CGmMoveCar path points
    73: ([1, 2], []),                # CGmMoveCar: the two traffic cars (hctp_room drives them)
    96: ([], []),                    # GmFountainThrow: whip into the fountain (centre in params 1, 2)
    12: ([0], []),                   # GmCarMany (room 33): a taxi (hctp_room drives it to its anchor)
    13: ([], []),                    # its anchor (the lane's end)
    20: ([0, 9], []),                # GmHeli: body, propeller (its flight path is its own motion, act 10)
    # the first SmackDown vs. Raw's classes (svr1_room.py: its kinds + 100; meanings from their params and models)
    157: ([0], []),                  # a car's part: p0 model, p1 its motion, p2 1 = glass, p3 size
    156: ([], [2]),                  # a car's solid shape: p2 collision, p3 the car's first part
    151: ([0], [2]),                 # an object with its collision (amp, vending machine, shutter ...)
    128: ([0], [2]),                 # a drum / can with its collision
    154: ([0], []),                  # a loose object (meat)
    152: ([], []),                   # a grapple spot's zone: p2 its shape, p3 its code (hctp_room's SvR spots)
}


# Parts HCTP's code moves on its own, with no track for them: each is a model of its own here (model -> its part's id
# in hctp.txt's m=, the node it hangs on), which the core places. 1317 the forklift: its forks (bone01) go up 18 with
# the crate on them (CVehicleForkLift::OperationVehicle 0x2fc300; re_effects.md 13).
PARTS = {1317: {91317: 'bone01'}}
PART_OF = {part: mid for mid, parts in PARTS.items() for part in parts}


def read_model(stage, mid):
    """a prop's model by its id, or one of its PARTS; a model with parts comes without them"""
    whole = PART_OF.get(mid, mid)
    M = yobj.read(open(os.path.join(stage, '50101', f'{whole:05d}.yobj'), 'rb').read())
    if whole not in PARTS:
        return M
    at = {n['name']: i for i, n in enumerate(M.nodes)}
    own = {part: at[node] for part, node in PARTS[whole].items()}
    for m in M.meshes:   # (no strip lies on two nodes)
        node = m['node']
        for sub in m['subs']:
            sub['strips'] = [s for s in sub['strips']
                             if (int(node[s[0][0] & 0xFFFF]) == own[mid] if mid in own
                                 else int(node[s[0][0] & 0xFFFF]) not in own.values())]
        m['subs'] = [sub for sub in m['subs'] if sub['strips']]
    M.meshes = [m for m in M.meshes if m['subs']]
    return M


# gmToilet's solid shape (param 8 = 2032, 7 x 7 x 20, on the floor) goes with the door, which turns about its bone01 (re_play_rules.md
# 17.28): here where it is with the door at rest, -168 degrees (build_room.TOILET_KEYS). The core moves it while the toilet is in use
DOOR_SOLID = {68: ('bone01', -168.0)}


def door_place(stage, mid, name, turn):
    """how far a shape at the model's origin goes when the model turns (degrees) about this node"""
    M = yobj.read(open(os.path.join(stage, '50101', f'{mid:05d}.yobj'), 'rb').read())
    h = M.world[[n['name'] for n in M.nodes].index(name)][3, :3] * (1.0, 0.0, 1.0)
    return h - h @ rot_y(math.radians(turn))


# CGmBrokenCar (310 / 318): once crushed its solid shape is another one, param 14 (2098 / 2102) in place of param 7 (0x2ec068).
# It is a record of its own behind the room's other props: kind 88, so off at the room's start, with the car's id, place and
# attribute byte (of: the car's place in the list) - the core swaps the two at the crush
SECOND_SOLID = {70: 14}


def gobj_tags(s):
    hdr = open(os.path.join(GOBJ, f'{10 + s:05d}.bin'), 'rb').read()
    ntag, nfl = struct.unpack_from('<II', hdr, 4)
    tb = open(os.path.join(GOBJ, f'{20 + s:05d}.bin'), 'rb').read()
    fl = np.frombuffer(open(os.path.join(GOBJ, f'{30 + s:05d}.bin'), 'rb').read(), '<f4')
    out = {}
    for i in range(ntag):
        tid, kind, n, first = struct.unpack_from('<4h', tb, 8 * i)
        out[tid] = (kind, [float(x) for x in fl[first:first + n]])
    return out


def placements(stage):
    d = open(os.path.join(stage, '50100', '10000.bin'), 'rb').read()
    n = struct.unpack_from('<I', d, 0)[0]
    out = []
    for i in range(n):
        x, y, z = struct.unpack_from('<3f', d, 0x10 + 0x20 * i)
        t = struct.unpack_from('<h', d, 0x10 + 0x20 * i + 12)[0] & 0x7FFF
        ry = struct.unpack_from('<f', d, 0x10 + 0x20 * i + 20)[0]
        out.append((i, t, (x, y, z), ry))
    return out


def props(stage, room=30):
    """-> list of dict(id, kind, model, pos, ry, colls[ids])"""
    tags = gobj_tags(room - 29)
    out = []
    for i, t, pos, ry in placements(stage):
        if not (100 <= t < 1000) or t not in tags:
            continue
        kind, p = tags[t]
        if kind not in KINDS:
            continue
        mi, ci = KINDS[kind]
        models = [int(p[k]) for k in mi if k < len(p) and p[k] >= 1000]
        models += [part for m in models for part in PARTS.get(m, ())]
        if kind > 100:  # (the first SvR's empty model 1011: places with no model)
            models = [m for m in models if yobj.read(open(os.path.join(stage, '50101', f'{m:05d}.yobj'), 'rb').read()).meshes]
        if kind == 29 and fountain_water_on():   # (the water is a stage layer then: fountain_waters)
            models = [m for m in models if m != int(p[2])]
        if kind == 12:   # (GmCarMany: one of the kinds p2..p3 is drawn for each run - GmCarData 540-543, p1 its model. A
            #                record each, all at the lane's start: the core shows the drawn kind's, builds up to 41 all of them)
            models = [int(tags[k][1][1]) for k in range(int(p[2]), int(p[3]) + 1) if tags.get(k, (0,))[0] == 14] or models
        colls = [int(p[k]) for k in ci if k < len(p) and 2000 <= p[k] < 3000]
        if kind > 100:  # (2000 is a hit box there, not solid: lights at the room's centre name it)
            colls = [c for c in colls if c != 2000]
        out.append(dict(rec=i, id=t, kind=kind, models=models, pos=pos, ry=ry, colls=colls))
        if kind in DOOR_SOLID:
            out[-1]['coll_at'] = door_place(stage, models[0], *DOOR_SOLID[kind])
    for k, pr in enumerate(list(out)):
        if pr['kind'] in SECOND_SOLID:
            c = int(tags[pr['id']][1][SECOND_SOLID[pr['kind']]])
            out.append(dict(rec=pr['rec'], id=pr['id'], kind=88, models=[], pos=pr['pos'], ry=pr['ry'], colls=[c], of=k))
    return out


# Rooms 35 / 36, the fountains' water (CGmFountain param 2 = 1225 hunsui_mizu): HCTP draws it in the alpha pass,
# additive (GS ALPHA 0x48 = Cs x As + Cd) with an alpha test > 0x20 (TEST 0x5120D), and never moves it
# (re_effects.md 7.3). 2011 props have no additive draw - its stages do (bg00's model 66 ar_sak_a, 'a k r', no light
# motion) - so the water leaves the fountain prop and goes into the room stage as an 'a k' layer
# (hctp_fake56.fountain_water_model; b3_water_sheet.png: a see-through sheet falling from the bowl's rim, as HCTP's).
# The prop keeps its bowl 1226 and its collision. HCTP_FOUNTAIN_STAGE=0 keeps the water a prop.
def fountain_water_on():
    return os.environ.get('HCTP_FOUNTAIN_STAGE', '1') == '1'


def fountain_waters(stage, room, which=2):
    """-> [(model id, HCTP pos, ry)] of the room's CGmFountain placements: their water (which=2) or their bowl (3)"""
    tags = gobj_tags(room - 29)
    out = []
    for i, t, pos, ry in placements(stage):
        if 100 <= t < 1000 and t in tags and tags[t][0] == 29 and len(tags[t][1]) > which and tags[t][1][which] >= 1000:
            out.append((int(tags[t][1][which]), pos, ry))
    return out


def switch_lights(stage, room):
    """room 30's button lamps (CGmSwitchLight): [(model id, light motion while idle, while the button's cycle runs,
    HCTP pos, ry)]. MOT GAME 7: 3000 green, up and down in 80 key frames, 3001 red, steady [C code 0x2ca480, 0x2ca690]"""
    tags = gobj_tags(room - 29)
    return [(int(tags[t][1][0]), int(tags[t][1][3]), int(tags[t][1][2]), pos, ry)
            for i, t, pos, ry in placements(stage) if t in tags and tags[t][0] == 49]


def rot_y(ry):
    c, s = math.cos(ry), math.sin(ry)
    return np.array([[c, 0, -s], [0, 1, 0], [s, 0, c]])   # row vectors: w = l @ R + p


PROP_ATTR0 = 0xA0   # prop i's wall triangles get low byte 0xA0 + i (the touched-attribute byte names the prop)


# HCTP's wall attributes that start an act (re_hctp_rules.md 3.2 / 3.3: climbs, the fountain, the water, the roof's
# climb-out): kept on a prop's faces when the room carries them (climb_attr(): hctp.txt 'climbattr 1')
CLIMB_ATTRS = {0xFE, 0xFB, 0xFD, 0xDD, 0xDC, 0xFC, 0xF6, 0xF7, 0xF4, 0xF2, 0xF3, 0xF0, 0xF1, 0xEE, 0xED, 0xF5, 0xE6, 0xE7,
               0xE8, 0xE0, 0xE5, 0xD9, 0xE4, 0xE3, 0xE2, 0xDF, 0xDE, 0xDB}


def climb_attr():
    """the room's collision keeps HCTP's attribute bytes: climbs from the touched wall, no T22 spots (HCTP_CLIMB_ATTR=0: the spots, for a
    game before 2.3.0)"""
    return os.environ.get('HCTP_CLIMB_ATTR') != '0'


def tag_attr(r, i):
    """r: HMD record (24 floats). Wall triangles of prop i get low byte 0xA0+i (top byte cleared);
    floors (low byte 0, e.g. the roof's 0x200) and climb faces (0xDF) keep theirs - with climb_attr() every
    HCTP climb / trigger byte (CLIMB_ATTRS)."""
    w = struct.unpack('<I', struct.pack('<f', r[23]))[0]
    low = w & 0xFF
    if low in (0x00, 0xDF, 0xDB) or (climb_attr() and low in CLIMB_ATTRS):
        return r
    nw = (w & 0x00FF00) | (PROP_ATTR0 + i)
    r = r.copy()
    r[23] = struct.unpack('<f', struct.pack('<I', nw))[0]
    return r


# Room 36's two corner basins (CGmFountain 705 / 706). HCTP never makes their solid shape 2017 and has no basin walls there, so
# nobody climbs in (re_play_rules.md 17.28); ours are solid because the user wants them so. So a plain room wall (0xFF, what HCTP's
# own room walls carry) and not the basin's rim (0xE3). Room 35 keeps the rim: there HCTP climbs in.
PLAIN_BASINS, RIM, ROOM_WALL = 36, 0xE3, 0xFF


def plain_wall(r):
    w = struct.unpack('<I', struct.pack('<f', r[23]))[0]
    if w & 0xFF != RIM:
        return r
    r = r.copy()
    r[23] = struct.unpack('<f', struct.pack('<I', w & ~0xFF | ROOM_WALL))[0]
    return r


def world_collision_lists(stage, plist):
    """per prop: its collision records at rest, HCTP world space, tagged."""
    out = []
    for i, pr in enumerate(plist):
        R = rot_y(pr['ry'])
        at = np.array(pr['pos']) + np.asarray(pr.get('coll_at', (0.0, 0.0, 0.0))) @ np.array(R)
        recs = []
        for c in pr['colls']:
            f = os.path.join(stage, '50101', f'{c:05d}.hmd')
            if not os.path.exists(f):
                continue
            for r in s8.hmd_read(open(f, 'rb').read()):
                recs.append(tag_attr(s8.hmd_move(r, R, at), pr.get('of', i)))
        out.append(recs)
    return out


def world_collision(stage, plist):
    return [r for lst in world_collision_lists(stage, plist) for r in lst]


def collision(stage, plist, report=None):
    """-> (room records, per-prop record lists): HCTP world space, the props tagged, and (HCTP rooms 30-36, unless
    HCTP_COLL_FIX=0) every wall a wrestler reaches from behind doubled (hctp_coll.py: the room's doubles after its
    own records, a prop's after its own). fake56's stage collision and build_props' triangle indices both come from
    here."""
    room_recs = s8.hmd_read(open(os.path.join(stage, '00999.hmd'), 'rb').read())
    lists = world_collision_lists(stage, plist)
    room = int(os.path.basename(os.path.normpath(stage))[-2:])
    if 30 <= room <= 36 and os.environ.get('HCTP_COLL_FIX') != '0':
        import hctp_coll
        rest, seeds = room_recs, hctp_coll.seeds_of(stage)
        # (a prop's second shape is never there with its first: the room is looked at without it, and it without the first)
        room_recs, first, rep = hctp_coll.fix(rest, [[] if 'of' in pr else lst for pr, lst in zip(plist, lists)], seeds)
        if any('of' in pr for pr in plist):
            gone = {pr['of'] for pr in plist if 'of' in pr}
            _, second, _ = hctp_coll.fix(rest, [[] if i in gone else lst for i, lst in enumerate(lists)], seeds)
            first = [second[i] if 'of' in pr else lst for i, (pr, lst) in enumerate(zip(plist, first))]
        lists = first
        if report is not None:
            report += rep
    if room == PLAIN_BASINS:
        lists = [[plain_wall(r) for r in lst] if pr['kind'] == 29 else lst for pr, lst in zip(plist, lists)]
    return room_recs, lists


def to_2011(pos, ry, dx, dz, rotate=180):
    x, y, z = pos
    if rotate == 180:
        x, z = -x, -z
        a = -ry + math.pi
    else:
        a = -ry
    a = (a + math.pi) % (2 * math.pi) - math.pi
    return (x + dx, y, z + dz), a


def build_models(stage, plist, tmpl, outdir, tone=1.0):
    """converts each used prop model (nodes baked, local space) to JBOY files.
    -> {model id: (path, textures)}"""
    os.makedirs(outdir, exist_ok=True)
    done = {}
    for pr in plist:
        for mid in pr['models']:
            if mid in done:
                continue
            M = yobj.read(open(os.path.join(stage, '50101', f'{mid:05d}.yobj'), 'rb').read())
            J = hctp2jboy.convert(M, tmpl, tone=tone, double_sided=True)
            path = os.path.join(outdir, f'{mid}.jboy')
            open(path, 'wb').write(jboy.write(J))
            done[mid] = (path, J.textures)
    return done
