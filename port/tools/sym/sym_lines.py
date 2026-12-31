"""What SYM's own room code (port/src/sym) needs beside the 'gim' lines: places, posts, drops, the train, Plaza B's vehicles, the
weapons gimmicks give (re/sym_code_design.md 3). Places are the room's in 2011 (x' = dx - x, z' = dz - z)."""
import math
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path[:0] = [HERE, TOOLS, os.path.join(TOOLS, 'hctp'), os.path.join(TOOLS, 'hctp', 'mot')]
import hctp_props  # noqa: E402
import numpy as np  # noqa: E402
import svr08_stage as s8  # noqa: E402
import sym_gimmicks as K  # noqa: E402
import sym_weapons  # noqa: E402
import yobj  # noqa: E402

TRAIN_ROOM, VEHICLE_ROOM = 123, 138
# CTrainGimmick: its 14 collision pieces (m_CheckColTbl 0x3ba210), in order; 201 = the watched track, 202 / 203: which is which below
TRAIN_BODY = (200,) + tuple(range(342, 355))
TRAIN_STOP = 110                       # (the gimmick whose place is where the train stands at the platform)
TRAIN_DOORS = {201: 2, 202: 6}         # model -> the part of act 20 it rests in (shut)
TRAIN_FLOOR = 348                      # the piece men stand on inside: real triangles, on the prop train_200
PANES = {1000: (207, 205, 10, 204), 1001: (206, 204, 8, 205)}   # mark: whole, broken, act 20's part at rest, collision 2nnn
LAMP = [(-0.7, -6.7, 15.3), (0.7, -6.7, 15.3), (-0.7, -5.7, 15.5), (0.7, -5.7, 15.5)]     # the bike's brake light, its own places [0x3a6af0]
PRINTS = 10                            # foot prints lying at once in a winter room (SYM: 10 a man; object 453, model 1190)
# Plaza B's vehicles (re_sym_rooms.md 38): weapon number -> (x, y, z); all turned 180 degrees
VEHICLES = {44: (-80.0, 0.0, -50.0), 103: (-20.0, 0.0, -50.0), 101: (-140.0, 0.0, -50.0)}
VEHICLE_NAME = {44: 'bike', 101: 'car_101', 103: 'car_103'}
# HicDrop 0x225180: rectDrop29_0 / _1; the Corridor's counters (tops at -20) by height alone, thrown away from SYM's origin
BOILER_DROPS = ((1.0, 59.5, -120.0, 28.0), (-59.5, -10.0, -120.0, -30.0))
COUNTER_Y = (-19.9, -19.5)


def wrap(a):
    return (a + math.pi) % (2 * math.pi) - math.pi


def marks(path):
    """[(number, place, turn)] of a 32-byte place table (10000.bin)"""
    b = open(path, 'rb').read()
    out = []
    for i in range(struct.unpack_from('<I', b)[0]):
        x, y, z, k, _, rx, ry, rz, _ = struct.unpack_from('<3f2h3fi', b, 16 + 32 * i)
        out.append((k & 0x7FFF, np.array([x, y, z]), (rx, ry, rz)))
    return out


def train_at(stage):
    return next(p for k, p, _ in marks(os.path.join(stage, '50100', '10000.bin')) if k == TRAIN_STOP)


def collision(stage):
    """lists of records (room space) that are no gimmick's: the floor of the train as it stands at the stop"""
    if not stage.endswith('%04d' % TRAIN_ROOM):
        return []
    return [[s8.hmd_move(r, s8.rot_matrix(0), train_at(stage)) for r in K.shape(stage, 2000 + TRAIN_FLOOR)]]


def box(stage, piece, at, dx, dz):
    """'cx cz hx hz y0 y1' of collision 2000 + piece standing at 'at' (no turn)"""
    P = np.array([s8.tri_corners(r) for r in K.shape(stage, 2000 + piece)]).reshape(-1, 3) + at
    P = P * [-1.0, 1.0, -1.0] + [dx, 0.0, dz]
    lo, hi = P.min(0), P.max(0)
    return '%.2f %.2f %.2f %.2f %.2f %.2f' % ((lo[0] + hi[0]) / 2, (lo[2] + hi[2]) / 2, (hi[0] - lo[0]) / 2, (hi[2] - lo[2]) / 2, lo[1], hi[1])


def props(stage, room, unpacked, keys):
    """[(name, model file, texture bank files, moving, SYM place, turn about y, key at rest, drawn at rest, extra models built in)]"""
    out = []
    if room == TRAIN_ROOM:
        at = train_at(stage)
        f = lambda m: os.path.join(stage, '50101', '%05d.yobj' % (1000 + m))  # noqa: E731
        for m in (200, 201, 202, 203, 208, 209):
            rest = keys.get((20, 0, TRAIN_DOORS[m]), 0) if m in TRAIN_DOORS else 0
            out.append(('train_%d' % m, f(m), [], bool(rest), at, 0.0, rest, m < 208, []))
        for n, (k, p) in enumerate(panes(stage)):
            whole, broken, part, _ = PANES[k]
            # (SYM draws every pane 5 further out than its mark: MyAction 0x2935b0)
            q = at + p + [5.0, 0.0, 0.0]
            out.append(('train_w%d' % n, f(whole), [], True, q, 0.0, keys.get((20, 0, part), 0), True, []))
            out.append(('train_w%d_m%d' % (n, broken), f(broken), [], True, q, 0.0, keys.get((20, 0, part), 0), False, []))
    if room in (134, 136):      # (flat marks: 2011's particles always face the camera. The code lays them and takes the oldest again)
        p = os.path.join(stage, '50101', '01190.yobj')
        out += [('print_%d' % n, p, [], False, np.zeros(3), 0.0, 0, False, []) for n in range(PRINTS)]
    if room == VEHICLE_ROOM:
        for w, p in VEHICLES.items():
            d = os.path.join(unpacked, 'sobj', '%03d' % w)
            glass = os.path.join(d, '00005.yobj' if w == 44 else '00004.yobj')
            if w == 44:         # (its brake light and the trail of it: CTailLampZan 0x37d770. The code places them as the bike)
                out += [('lamp_%d' % k, None, [], False, np.array(p), math.pi, 0, False, []) for k in range(8)]
            out.append(('veh_%d' % w, os.path.join(d, '00000.yobj'), [os.path.join(d, '00010.bin')], False, np.array(p), math.pi, 0, True, [glass]))
            out.append(('shade_%d' % w, None, [], False, np.array(p), math.pi, 0, True, []))     # (its shadow, sym_shadow.py: the code moves it along)
    return out


def lamp(k):
    """panel k of the brake light, seen from both sides, unlit -> (yobj.Model, its texture bank). SYM adds red at 1/2, then 7/16 to 1/16;
    its prop line's 'blend=<k>:1' has the core add it (hctp/objects.cpp BlendProps, as HCTP's own bike's); an older core shows it
    see-through"""
    M, name = yobj.Model(), 'lamp_%d' % k
    pic = np.zeros((8, 8, 4), np.uint8)
    pic[...] = (255, 0, 0, max(17, round(255 * (0.5 if k == 0 else (8 - k) / 16))))     # (16 or less counts as a hole)
    M.name, M.textures, M.scrolls, M.world = name, [name], [], [np.eye(4)]
    M.nodes = [dict(name='root', t=(0.0, 0.0, 0.0), r=(0.0, 0.0, 0.0), parent=-1, sphere=(0.0, -6.2, 15.4, 1.0))]
    strip = [(i, (float(i & 1), float(i >> 1), 1.0), (1.0, 1.0, 1.0, 1.0)) for i in range(4)]
    M.meshes = [dict(pos=np.array(LAMP), nrm=np.tile([0.0, 0.0, 1.0], (4, 1)), node=np.zeros(4, np.int32),
                     subs=[dict(tex=0, strips=[strip], layers=1, mat=bytes(0xC0))])]
    return M, {name: pic}


def panes(stage):
    return [(k, p) for k, p, _ in marks(os.path.join(stage, '50101', '03000', '10000.bin')) if k in PANES]


def model_box(files, at, ry, dx, dz):
    P = np.concatenate([m['pos'] for q in files for m in yobj.read(open(q, 'rb').read()).meshes])
    P = (P @ np.array(hctp_props.rot_y(ry)) + at) * [-1.0, 1.0, -1.0] + [dx, 0.0, dz]
    lo, hi = P.min(0), P.max(0)
    return ' box=%.1f,%.1f,%.1f,%.1f,%.1f,%.1f' % (lo[0], hi[0], lo[1], hi[1], lo[2], hi[2])


def counters(stage):
    """the Corridor's counter tops (floor triangles at -20), as groups that touch: [(x0, x1, z0, z1)]"""
    T = np.array([s8.tri_corners(r) for r in s8.hmd_read(open(os.path.join(stage, '00999.hmd'), 'rb').read())])
    out = []
    for t in T[(np.abs(T[:, :, 1] + 20.0) < 0.05).all(1)]:
        b = [t[:, 0].min(), t[:, 0].max(), t[:, 2].min(), t[:, 2].max()]
        for o in [o for o in out if b[0] <= o[1] and o[0] <= b[1] and b[2] <= o[3] and o[2] <= b[3]]:
            out.remove(o)
            b = [min(b[0], o[0]), max(b[1], o[1]), min(b[2], o[2]), max(b[3], o[3])]
        out.append(b)
    return out


def lines(stage, room, dx, dz):
    out = []

    def spot(name, p, ry, man):
        # (a man's yaw in 2011 is SYM's + 180 degrees, an object's turn is hctp_props.to_2011's)
        out.append('symspot %s %.2f %.2f %.2f %.4f' % (name, dx - p[0], p[1], dz - p[2], wrap(ry + math.pi if man else math.pi - ry)))

    def fall(x0, x1, z0, z1, y0, y1, cx, cz):
        out.append('symfall %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f' % (dx - x1, dx - x0, dz - z1, dz - z0, y0, y1, dx - cx, dz - cz))

    for g in K.placed(stage):
        if g['type'] in (47, 60):
            w = sym_weapons.FOLDER.get(int(g['rec']['p'][0]))
            if w and w.isdigit():
                raise SystemExit('object %d leaves weapon %s: the core makes only a mod\'s weapon from an object' % (g['id'], w))
            if w:
                (x, y, z), a = hctp_props.to_2011(g['pos'], g['rot'][1], dx, dz)
                out.append('weapon %d %s %.2f %.2f %.2f %.4f' % (g['id'], w, x, y, z, a))
    p = os.path.join(stage, '50006.bin')
    if os.path.exists(p):
        for s in open(p, encoding='latin-1'):
            v = s.split('//')[0].split()
            if len(v) >= 4:
                x, _, z, r = map(float, v[:4])
                out.append('sympost %.2f %.2f %.2f' % (dx - x, dz - z, r))
    if room == 129:
        spot('ladder_up', (54.0, 0.0, -60.0), -math.pi / 2, True)
        spot('ladder_down', (65.0, -32.6, -60.0), -math.pi / 2, True)
        for x0, x1, z0, z1 in BOILER_DROPS:
            fall(x0, x1, z0, z1, -90.0, -32.0, 0.0, 0.0)
    if room == 120:
        for x0, x1, z0, z1 in counters(stage):      # (he is dropped as he sinks past the edge: a man's reach round the top)
            fall(x0 - 8, x1 + 8, z0 - 8, z1 + 8, *COUNTER_Y, 2 * (x0 + x1), 2 * (z0 + z1))
    if room == VEHICLE_ROOM:
        for w, p in VEHICLES.items():
            spot(VEHICLE_NAME[w], p, math.pi, False)
    if room == TRAIN_ROOM:
        at = train_at(stage)
        spot('train', at, 0.0, False)
        for n, c in enumerate(TRAIN_BODY):
            out.append('trainbox %d %s' % (n, box(stage, c if c != 200 else 200, at, dx, dz)))
        for k, q, _ in marks(os.path.join(stage, '50101', '03000', '10000.bin')):
            if k == 1002:
                out.append('trainarea door ' + box(stage, 206, at + q, dx, dz))
        out.append('trainarea inside ' + box(stage, 203, at, dx, dz))
        out.append('trainarea watch ' + box(stage, 202, at, dx, dz))
        for n, (k, q) in enumerate(panes(stage)):
            out.append('trainwin %d %d train_w%d %s' % (n, k, n, box(stage, PANES[k][3], at + q, dx, dz)))
    return out
