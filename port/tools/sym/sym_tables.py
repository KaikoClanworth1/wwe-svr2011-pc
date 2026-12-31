"""Tables of SYM (SmackDown! Shut Your Mouth) the room tools need: our own numbers and names here, SYM's read from the
player's program (sym_unpack.py finds them by what they hold: <unpacked>/program/<name>.bin). A room's number in the port is stage + 100."""
import math
import os
import re
import struct

import numpy as np

# room -> row name. The 14 areas of SYM's own menu (arenaName_option); 135 is The World's models again.
NAMES = {120: 'Corridor', 122: 'Plaza', 123: 'Station', 124: 'Times Square', 125: 'The World', 126: 'Parking',
         127: 'Stock Room', 128: 'Outside Corridor', 129: 'Boiler Room', 132: 'VIP Room', 133: 'Locker Room',
         134: 'Winter Plaza', 136: 'Winter Times Square', 138: 'Plaza B'}
ORDER = (133, 120, 132, 128, 122, 124, 127, 129, 126, 125, 123, 138, 134, 136)   # (PLAN.md 6)
CENTRE = (125.0, -410.0)   # the parking fight box of 2011: every room's collision is centred there
Z_LIMIT = 588.0            # 2011 finds walls only within |z| < 600 (hctp_modding/10_rooms.md 2.5); x has no such limit
ASIDE = {138: 400.0}       # Plaza B's road is 660 long and would reach into the ring's place on a trip (backstage access tells room from ring by z -157): the room
#                            stands beside the arena, past x 380 (kAccessRoomSide; Main and hctp-doors, 28 Dec). mods_12 and older have it at +0

# first key of each room's object acts (PLAN.md 9: 100 a room; keys are per mod, a world gives them out in its rooms' order)
OBJ_ACT = (12700, 13000, 13100, 13200, 13300, 13400, 13500, 13600, 13700, 13800)
# 2011's own motions among the numbers of ours, 12500 to 13999: MOT/BM03 and MOTP/GAME, in every match (m.pac, mpsp.pac; hctp-doors, 30 Dec). An object of ours
# with one of them plays the game's: 13100 carries a fade of the whole screen to 128, 8, 59 (symall, 29 Dec). build_room.bank_of stops on them.
GAME_ACTS = frozenset((*range(13100, 13104), *range(13110, 13113), 13117, 13118, *range(13130, 13133), 13135))
PEOPLE = range(108, 115)   # (animated bystanders: M.PAC APP motion 10700 + 10 n, and a second one + 1)

# folder: (row name, package name, rooms; the match starts in the first) - PLAN.md 11
WORLDS = {
    'symworld': ('SYM Backstage', 'SYWB', (120, 133, 132, 128, 127, 129, 126, 122, 123)),
    'symcity': ('SYM New York', 'SYWC', (122, 123, 124, 125, 126, 120)),
    'symwinter': ('SYM Winter', 'SYWW', (134, 123, 136, 125, 126, 120)),
}

# The eleven rooms of the way backstage from the ring (Main, 29 Dec). Made only when it is named (build_world.py ... symall): in no list of rows, no pack and
# no other set. Its rooms are symworld's nine in their order, with their numbers, and two more; its manifest says access_only=1. Three times a world's room:
# - objects: 2011's list has 400 and looks at that itself (sub_824B0D40), a package has numbers 1000 to 1255 [C asm]; the replays keep 256;
# - arena.pac: the game's limit for an arena WITH the rooms in it is 20.97 MB (access_stage.cpp kFileMax), and ours is a part of that;
# - first keys: rooms without motions of their own share one hundred (own_acts).
TRIP_WORLDS = {
    'symall': ('SYM Backstage (from the ring)', 'SYWA', WORLDS['symworld'][2] + (124, 125)),
}
TRIP_OBJECTS, TRIP_MODELS, TRIP_FILE_MAX = 200, 220, 20970000


def own_acts(rooms, has_keys):
    """the first key of each room's object acts: one hundred each, as long as there are enough; else the rooms without a motion of their own share the last"""
    if len(rooms) <= len(OBJ_ACT):
        return OBJ_ACT[:len(rooms)]
    # (13700 in the place of 13100, which has the game's own motions. Up to ten rooms keep their numbers: there 13100 falls to a room without motions)
    free, last, out = iter([13700 if a == 13100 else a for a in OBJ_ACT[:-2]]), OBJ_ACT[-1], []
    for r in rooms:
        out.append(next(free, None) if has_keys(r) else last)
    if None in out:
        raise SystemExit('more rooms with motions of their own than first keys (sym_tables.OBJ_ACT)')
    return tuple(out)


# the rows of the release in the order of SYM's menu: (starting room, the world whose files the row shares; None = the room's own files) - sym_rows.py
ROWS = ((133, 'symworld'), (129, 'symworld'), (120, 'symworld'), (128, 'symworld'), (126, 'symworld'), (122, 'symcity'), (138, None), (123, 'symcity'),
        (127, 'symworld'), (124, 'symcity'), (132, 'symworld'), (125, 'symcity'), (134, 'symwinter'), (136, 'symwinter'))


def gimmick_entry(room):
    return 'SY%02d' % (room - 100)


class Elf:
    def __init__(self, unpacked):
        e = self.e = open(os.path.join(unpacked, 'SLES_512.83'), 'rb').read()
        shoff, = struct.unpack_from('<I', e, 0x20)
        phoff, = struct.unpack_from('<I', e, 0x1C)
        phn, _, shn, _ = struct.unpack_from('<4H', e, 0x2C)
        secs = [struct.unpack_from('<10I', e, shoff + 40 * i) for i in range(shn)]
        self.segs = [struct.unpack_from('<8I', e, phoff + 32 * i) for i in range(phn)]
        self.syms = {}
        for s in secs:
            if s[1] != 2:
                continue
            names = secs[s[6]][4]
            for i in range(s[5] // 16):
                n, val, size, _, _, _ = struct.unpack_from('<IIIBBH', e, s[4] + 16 * i)
                name = e[names + n:e.index(b'\0', names + n)].decode('latin-1')
                if name:
                    self.syms[name] = (val, size)

    def at(self, addr, n):
        for t, off, va, _, fs, _, _, _ in self.segs:
            if t == 1 and va <= addr < va + fs:
                return self.e[off + addr - va:off + addr - va + n]
        raise ValueError('%#x not in the file' % addr)

    def table(self, name):
        a, n = self.syms[name]
        return self.at(a, n)


def table(unpacked, name):
    p = os.path.join(unpacked, 'program', name + '.bin')
    if not os.path.exists(p):
        raise SystemExit('%s is not there: unpack the disc again (sym_unpack.py)' % p)
    return open(p, 'rb').read()


_elf = {}


def elf(unpacked):
    if unpacked not in _elf:
        _elf[unpacked] = Elf(unpacked)
    return _elf[unpacked]


def centre(unpacked, room):
    """start_pos_tbl_stage: where the men start round (room space)"""
    return struct.unpack_from('<3f', table(unpacked, 'start_pos_tbl_stage'), 16 * (room - 100))


ROT_ROOMS = (120, 122, 123, 124, 126, 134, 136, 138)    # IsRotCamera 0x1727c0; besides, every room with a 50004 point


TWO_MEN = (138,)     # rooms SYM refuses with three or more men (re/re_sym_world.md 3.3)


def cam_line(unpacked, room, dx, dz):
    """hctp.txt's camera line. pivot=x,y,z: a room SYM shows with its turning camera (CCamGame20: the eye outside the men,
    looking in at this point; 50004, or the room's zero point); without it the heading is fixed as in HCTP (CCamGame3).
    zero=x,z: the room's zero point in our places (the fixed heading turns by the men's x from there)"""
    line = 'cam %d dist=100,450 k=2.5' % room
    v = re.findall(r'-?\d+(?:\.\d+)?', text(os.path.join(unpacked, 'bg', 'stg_%04d' % room), 50004))[:3]
    p = [float(x) for x in v] if len(v) == 3 else [0.0, 0.0, 0.0]
    if room in ROT_ROOMS or any(p):
        line += ' pivot=%.1f,%.1f,%.1f' % (dx - p[0], p[1], dz - p[2])
    line += ' zero=%.1f,%.1f' % (dx, dz)
    if room == 126:
        line += ' slow=1'       # (settles slower at its start: sym-camera, 50_camera.md; an older game does not know the word)
    return line


def starts(unpacked, room):
    """[(x, y, z, SYM yaw)] for 2, 3, 4 and 6 men (15 places): SetGameStartPos 0x17d660 = the stage's centre + the row
    for that many teams of start_pos_tbl_arena (rows of 8 teams x 3 men x s16 {x, y, z in tenths, yaw / 4096}); 6 men: the
    row of 8 (SYM's own rows for 5 to 7 put everyone past the fourth on the centre)"""
    t = table(unpacked, 'start_pos_tbl_arena')
    c = centre(unpacked, room)
    out = []
    for row, men in ((1, 2), (2, 3), (3, 4), (7, 6)):
        for k in range(men):
            x, y, z, a = struct.unpack_from('<4h', t, 192 * row + 24 * k)
            out.append((c[0] + x / 10, c[1] + y / 10, c[2] + z / 10, a * 2 * math.pi / 4096))
    return out


def gates(unpacked):
    """[(stage, door object, act)] of tblGateStg / tblGateAct, by gate number"""
    s, a = table(unpacked, 'tblGateStg'), table(unpacked, 'tblGateAct')
    return [(s[2 * i], s[2 * i + 1], struct.unpack_from('<H', a, 2 * i)[0]) for i in range(len(s) // 2)]


def text(stage, n):
    for x in ('txt', 'bin'):
        p = os.path.join(stage, '%05d.%s' % (n, x))
        if os.path.exists(p):
            return open(p, 'rb').read().decode('cp932', 'replace')
    return ''


def objects(stage):
    """50000 as MakeStgObj 0x14cbe0 reads it: {type, sub, (x, y, z), (rx, ry, rz degrees), act, letters} until the first
    ';' in the file. Object n's model is entry 1000 + 10 n. Letters: w a weapon, m a fixed object, @ not in an entrance or
    scene, t / d / g / r / e flags, a not with four men..., h not in the heavy modes (GamePart, g_common + 0x4a6e1, heavy)"""
    out = []
    for m in re.finditer(r'\{([^}]*)\}', text(stage, 50000).split(';')[0]):
        v = [x.strip() for x in m.group(1).replace('(', '').replace(')', '').split(',')]
        out.append(dict(id=int(v[0]), sub=int(v[1]), pos=tuple(map(float, v[2:5])), rot=tuple(map(float, v[5:8])),
                        act=int(v[8]), flags=v[9].replace(' ', '')))
    return out


def model_flags(stage):
    """50001: {model: letters}, without l(..) / m(..) lists; second value: the l(..) / m(..) ones"""
    fl, motion = {}, {}
    for line in text(stage, 50001).splitlines():
        m = re.match(r'\s*(\d+)\s*(.*)', line.split(';')[0].split('//')[0])
        if m:
            words = m.group(2).split()
            fl[int(m.group(1))] = {w for w in words if '(' not in w}
            motion[int(m.group(1))] = [w for w in words if '(' in w]
    return fl, motion


def offset(stage):
    """(dx, dz): the room's collision centred on CENTRE after the half turn, kept inside Z_LIMIT"""
    import svr08_stage as s8
    C = np.array([s8.tri_corners(r) for r in s8.hmd_read(open(os.path.join(stage, '00999.hmd'), 'rb').read())])
    lo, hi = C.min((0, 1)), C.max((0, 1))
    dx = CENTRE[0] + (lo[0] + hi[0]) / 2 + ASIDE.get(int(os.path.basename(stage)[-3:]), 0.0)
    dz = CENTRE[1] + (lo[2] + hi[2]) / 2
    dz = max(dz, -Z_LIMIT + hi[2])     # (z' = dz - z: the far end)
    if dz - lo[2] > Z_LIMIT:
        raise SystemExit('the room is deeper than 2011 finds walls in')
    return round(float(dx), 1), round(float(dz), 1)
