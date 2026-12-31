"""An HCTP backstage room -> a SvR2011 backstage row mod (Mods/Backstage/<name>), all in Python
(build_room.sh / make_bank.sh did it in sh; tools/backstage_port.py calls build()).

    py build_room.py <room 30..36> <HCTP unpacked folder> <2011 pac folder> <work folder> <mod folder>

Inputs: the HCTP files hctp_unpack.py writes (bg/stg_00NN, gm/GMMC_GOBJ, m/MOT_GAME) and 2011's
pac/bg/bg78.pac + pac/gm.pac (the player's own game). The room goes into bg78's parking slot turned a
half turn, its centre on the parking fight-box centre (125, -410) (ROOMS: offset, optional crop. Room 34 was
cropped for 2011's stage vertex window until a stage over it was placed elsewhere, 2.1.5 - src/model_mem.cpp).
"""
import collections
import os
import re
import shutil
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path.insert(0, TOOLS)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # (its own folder: the embeddable Python doesn't add it)
sys.path.insert(0, os.path.join(HERE, 'mot'))

# every row's needs=: the first release with HCTP's rooms. The game switches a row with hctp= on only from this value up: rooms made
# with the converters of 2.1.0 - 2.1.5 (their layout is not read any more) stay off
NEEDS = '2.3.0'


def gimmick_entry(room):
    """the room's own GMGB entry (78R0 .. 78R6): every installed HCTP mod gets its gimmicks, arena_mods.cpp
    (before 2.1.6 every room was 78H3 and only the first mod's played)"""
    return '78R%d' % (room - 30)
# room -> (dx, dz, crop x0,x1,z0,z1 or None, row name)
# Every room's collision must lie within z -590 .. 590: 2011's stage collision looks up its z cells only for
# |z| < 600 (sub_821E5910, cells 2 x int(|z| / 10) + (z < 0) below 120 - re_fighter_2011.md 4.4), so a wall past
# z -600 holds nobody. Rooms 33, 35 and 36 reached z -687 / -716 / -727 (Times Square's shop-window wall at z -620
# was walked through): moved up by 100 / 127.5 / 138 (they were at dz -408 / -617.5 / -607).
# (the names HCTP's stage menu shows, re_play_rules.md 12.1b; 36 is not in it)
ROOMS = {
    30: (180.0, -440.0, None, 'Arena Back Entrance'),
    31: (140.0, -437.7, None, 'Parking Lot'),
    32: (103.5, -388.0, None, 'Training Room'),
    33: (86.5, -308.0, None, 'Times Square'),
    34: (205.0, -334.0, None, 'Outside Arena A'),
    35: (235.0, -490.0, None, 'Outside Arena B'),
    36: (235.0, -469.0, None, 'Outside Arena B (water)'),
}
# Where the two men start (x, z, facing in degrees; a world: its first room's), HCTP's places: SetGameStartPos 0x1fc900,
# 15 to each side of the room's centre; 32, 33 and 34 have a table of six, one for each slot whatever his team
# (re_play_rules.md 12.2).
# 15 places: 2 (one on one), 3, 4, then 6 men - the core shows a row in the 3 / 4 / 6-man menus only with exactly 15.
def common_starts(cx, cz):
    """HCTP's layout of rooms 30, 31, 35 and 36 round a room's centre (2011 place; re_play_rules.md 12.2). Its men 5 and 6
    both stand on the centre: ours 20 to either side of it"""
    three = ((-18, 19, -45), (18, 19, 45), (-18, -19, -135))
    four = ((-20, 20, -45), (20, 20, 45), (-20, -20, -135), (20, -20, 135))
    both = ((-15, 0, -90), (15, 0, 90)) + three + four + four + ((0, 20, 0), (0, -20, 180))
    return ';'.join('%g,%g,%g' % (cx - x, cz - z, (a + 180) % 360) for x, z, a in both)   # (the room is turned half round)


def slot_starts(room, places):
    """rooms 32 to 34: HCTP's six places (x, z, angle) in the order of the slots"""
    dx, dz = ROOMS[room][:2]
    q = ['%g,%g,%g' % (round(dx - x, 2), round(dz - z, 2), (a + 180) % 360) for x, z, a in places]
    return ';'.join(q[:2] + q[:3] + q[:4] + q)


# 31: HCTP's 19 and 20 to the cars' side are 15 here: the cars' side is at 21.4, and a place is 6 or more from a wall.
# 32: HCTP's own, two of them 1.5 and 5.3 from the locker wall (the first is a ONE ON ONE place that has been played).
# 30: moved clear of the cage and the crate stack where they touched them; its walls are 6 or more from every place.
STARTS = {30: '195,-440,90;165,-440,270;198,-459,135;166,-454,225;198,-421,45;200,-460,135;166,-454,225;200,-420,45;'
              '168,-418,315;200,-460,135;166,-454,225;200,-420,45;168,-418,315;180,-460,180;180,-420,0',
          31: common_starts(140, -437.7).replace(',-456.7,', ',-452.7,').replace(',-457.7,', ',-452.7,'),
          32: slot_starts(32, ((-9, 4.5, -107), (-2.6, 22.5, 74), (9, 4.5, -141), (15.3, 22.5, 0), (27, 4.5, 96), (33, 22.5, 72))),
          33: slot_starts(33, ((-80, 140, -74), (-50, 140, 74), (-80, 120, -88), (-50, 120, 88), (-80, 100, -120), (-50, 100, 120))),
          34: slot_starts(34, ((50, 90, -74), (80, 90, 74), (50, 70, -88), (80, 70, 88), (50, 50, -120), (80, 50, 120))),
          35: common_starts(235, -364), 36: common_starts(235, -343)}
Z_LIMIT = 590.0   # (|z| of every collision triangle: checked at build)
# Where a converted act jumps at its end to an HCTP act outside the converted set, it goes to 2011's act for how that
# HCTP act has him - THE one table (END_JUMP: on his feet 20500, lying face up 443, face down 476; never 0, 1 or 1000:
# 2011's act 0 left him lying, 0 / 1 are no stance). Still to be proven in a game run (the core's act player lets go
# when a motion jumps by itself). The HCTP targets the converted acts use (MOT_GAME 0 / 4: ops 49 / 50, every one at
# an act's end) and how each has him, from the act's first frame on HCTP's skeleton (koshi / atama / momo); 1660 is
# on no bank of the disc: how the act jumping to it ends (12032 face up).
END_JUMP = {'stand': 20500, 'up': 443, 'down': 476}
HCTP_TARGET_STATE = {0: 'up', 1: 'down', 153: 'down', 443: 'up', 448: 'up', 476: 'down', 1662: 'down', 1900: 'stand',
                     1660: 'up', 446: 'up'}
# The fall off the forklift (12091 jumps to it): HCTP's act 683, MOT_GAME 0, which has only the phases of a fall as
# variants: 110 lets go, 111 in the air (the code moves him), 112 lands; no variant 0.
FALL_ACT, FALL_KEY = 683, 12970
JUMPMAP = ','.join(['%d=%d' % (t, END_JUMP[s]) for t, s in sorted(HCTP_TARGET_STATE.items())] + ['%d=%d' % (FALL_ACT, FALL_KEY)])


def log(*a):
    print(*a, file=sys.stderr, flush=True)


def py(args, env=None, cwd=None, out=None):
    """A tool script in this Python; its output to the file out (or the log)."""
    r = subprocess.run([sys.executable] + [str(a) for a in args], env={**os.environ, **(env or {})}, cwd=cwd,
                       capture_output=True, text=True)
    if out:
        open(out, 'w').write(r.stdout + r.stderr)
    if r.returncode:
        raise RuntimeError('%s failed: %s' % (os.path.basename(str(args[0])), (r.stderr or r.stdout)[-600:]))
    return r.stdout


def acts(bank_path, add, keep):
    """'id=id+add,...' for the motions of an HCTP bank whose id passes keep"""
    import hbank
    _, e, _ = hbank.streams(open(bank_path, 'rb').read())
    return ','.join('%d=%d' % (k, k + add) for k in sorted({x['id'] for x in e}) if keep(k))


def bank_78pk(pac11, out):
    import svrfmt as f
    import svr08_gimmick as G
    _, _, pk = G.find(os.path.join(pac11, 'gm.pac'), b'GMGB', b'78PK')
    top = dict(f.pach_read(pk))
    sub = {i: G.unpack(b) for i, b in f.pach_read(top[0])}
    open(out, 'wb').write(sub[5])


def bank_h3(unpacked, pac11, mot):
    """Room 30's bank (make_bank.sh): 2011's 78PK + HCTP's climbs / cage / gimmick acts + room 30's objects."""
    out = os.path.join(mot, 'bank_h3.bin')
    if os.path.exists(out):
        return out
    hb = os.path.join(unpacked, 'm', 'MOT_GAME')
    conv = os.path.join(HERE, 'mot', 'hctp2ymks.py')
    bank_78pk(pac11, os.path.join(mot, '78PK_bank.bin'))
    py([conv, os.path.join(hb, '00000.bin'), '256=12501,262=12502,263=12503,664=12504,340=12516',
        '--into', os.path.join(mot, '78PK_bank.bin'), '--out', os.path.join(mot, 'b1.bin'), '--jumpmap', JUMPMAP])
    py([conv, os.path.join(hb, '00004.bin'),
        '12572=12505,12092=12506,12045=12507,12046=12508,12047=12509,12035=12510,12036=12511,12037=12512,'
        '12034=12513,12043=12514,12014=12515,12060=12545',
        '--into', os.path.join(mot, 'b1.bin'), '--out', os.path.join(mot, 'b2.bin'), '--jumpmap', JUMPMAP])
    py([conv, os.path.join(unpacked, 'bg', 'stg_0030', '50102.bin'),
        '23=12523,24=12524,25=12525,26=12526,27=12527,28=12528,29=12529,30=12530,31=12531,32=12532,33=12533',
        '--objects', '--into', os.path.join(mot, 'b2.bin'), '--out', os.path.join(mot, 'b3.bin')])
    sys.path.insert(0, HERE)
    import bank_rekey
    d = open(os.path.join(mot, 'b3.bin'), 'rb').read()
    m = {(12501, 1): (12541, 0), (12501, 2): (12542, 0), (12502, 2): (12544, 0), (12502, 1): (12543, 0),
         (12528, 0): (12558, 0), (12526, 0): (12556, 0), (12525, 0): (12555, 0), (12524, 0): (12554, 0)}
    fr = {(12558, 0): 1, (12556, 0): 1, (12555, 0): 1, (12554, 0): 1}
    d = bank_rekey.rekey(d, m, fr)
    d = bank_rekey.copy_track(d, (12513, 0, 2), (12559, 0, 0), frames=1)  # (the equipment crate's rest pose)
    open(out, 'wb').write(d)
    return out


def room_bank(room, unpacked, pac11, mot):
    """Room 30: bank_h3. Others: bank_h3 + every HCTP backstage act 12000-12099 as 12600 + n (12500-12599,
    the high-ground acts, as 12800 + n; 15900-15919, the gates' exit acts, as 12900 + n - build_world.py) + the
    room's object acts (50102) n as 12700 + n."""
    h3 = bank_h3(unpacked, pac11, mot)
    # (room 30 as the others since 17 Dec: the shared climb / fall tables name acts of every room - bank_check.py
    # found nine missing there. Its own 125xx keys stay in bank_h3; the crate run-in 12032 is 12632 of the set.)
    conv = os.path.join(HERE, 'mot', 'hctp2ymks.py')
    hb = os.path.join(unpacked, 'm', 'MOT_GAME', '00004.bin')
    wr = os.path.join(mot, 'bank_wx.bin')
    if not os.path.exists(wr):
        ids = ','.join((acts(hb, 600, lambda k: 12000 <= k < 12100), acts(hb, 300, lambda k: 12500 <= k < 12600),
                        acts(hb, -3000, lambda k: 15900 <= k < 15920)))
        half = os.path.join(mot, 'bank_wx0.bin')
        py([conv, hb, ids, '--into', h3, '--out', half, '--jumpmap', JUMPMAP])
        py([conv, os.path.join(unpacked, 'm', 'MOT_GAME', '00000.bin'), '%d=%d' % (FALL_ACT, FALL_KEY), '--into', half,
            '--out', wr, '--jumpmap', JUMPMAP])
    out = os.path.join(mot, 'bank_r%d.bin' % room)
    objs = os.path.join(unpacked, 'bg', 'stg_00%d' % room, '50102.bin')
    if os.path.exists(objs):
        py([conv, objs, acts(objs, 12700, lambda k: True), '--objects', '--into', wr, '--out', out])
    else:
        shutil.copy(wr, out)
    return out


# The gates' door leaves (re_doors.md 1.4 / 4.3): gate -> (its model, stage file 1000 + 10 x id; the key it plays
# with the exit act; its rest key). The leaf's track is y1 of the exit act (12900 + n in the bank); an object plays
# y0, so the tracks are copied: whole for the opening, frame 0 for the rest (both shut - the double doors' left leaf
# is modelled 25 degrees ajar, frame 0 of 15902 turns it shut as 15916 does).
DOOR_LEAF = {202: (3020, 12920, 12937), 203: (3030, 12927, 12937), 204: (3040, 12922, 12936), 205: (3050, 12922, 12936)}
DOOR_KEYS = {12920: ((12900, 0, 1), None), 12927: ((12907, 0, 1), None), 12922: ((12902, 0, 1), None),
             12936: ((12902, 0, 1), 1), 12937: ((12900, 0, 1), 1)}


# Room 32's toilet door (gmToilet 405, model 1293): HCTP has no track for it, its code turns the hinge, bone01's y
# (DoorMotion 0x2b44d0, tables 0x41b9d0 / 0x41ba00; rest -168 set by its constructor 0x2b3f90): (count, degrees),
# linear in between. Counts are HCTP's act clock, 60 a second, two a data frame (SetKey 0x1c20f0: +0xB0 >> 1).
# It stands open, swings shut behind the man thrown in (from the hit), stays shut, and he pushes it open again on his
# way out (from count 254 after the hit, with his act 12077).
TOILET_DOOR = 1293
TOILET_REST, TOILET_SHUT, TOILET_OPEN = 12931, 12932, 12933
TOILET_KEYS = {
    TOILET_REST: ((0, -168),),
    TOILET_SHUT: ((0, -168), (18, -156), (26, -162), (52, -110), (72, -65), (82, 0), (88, -7), (94, 0)),
    TOILET_OPEN: ((0, 0), (28, -88), (36, -95), (50, -78), (68, -24), (84, -151), (102, -154), (114, -168)),
}


def hinge_track(table):
    """(a 2011 object track turning bone01 through the table, its data frames)"""
    import ymks
    def key(count, deg):   # (single bone: op = the bone, frames to get there - 1, x y z in 65536ths of a turn)
        return ymks.join_record(b'', bytes([1, count]) + struct.pack('<3h', 0, round(deg * 65536 / 360), 0))
    recs = [(0, key(0, table[0][1]))]   # (so the turns run one data frame late)
    for (c0, _), (c1, deg) in zip(table, table[1:]):
        recs.append((c0 // 2 + 1, key((c1 - c0) // 2 - 1, deg)))
    n = table[-1][0] // 2 + 2 if len(table) > 1 else 1
    return ymks.build_stream(ymks.make_stream(recs, n)), n


# The motorbike (HCTP weapon 35) and the shopping cart (weapon 10): HCTP carries them as weapons, 2011 has no grip for
# either, so they are props the core drives as the forklift (hctp.txt prop kinds bike / pushcart, build_props.py). Their
# acts are HCTP's: track 0 the man, 1 the bike or cart (with a victim: 1 the victim, 2 the bike or cart), all from one
# place and turn. (first key, MOT_GAME bank, the grip's variant, HCTP acts in key order; what each is: re_effects.md 13)
RIDES = {
    'bike': (12940, 0, 0, tuple(range(1900, 1910))),
    'pushcart': (12950, 4, 4, (15000, 15020, 15030, 15040, 15050, 15060, 15070, 15080, 15090, 15100, 15110, 15120, 15150,
                               15160, 15170, 15250, 15251, 15252, 15490, 15500)),
    'cartride': (12971, 4, 4, (15472,)),   # (the man rides on in the cart, no pusher: track 0 the man, 1 the cart)
}
RIDE_REST = {'bike': 12949, 'pushcart': 12950}
RIDE_LONE = {1909, 15000, 15160, 15170}   # (the bike or cart alone: its track is track 0)
# OUR ADDITION, not HCTP's (Main, 25 Dec): event key 64 on the man's track while he rides (ride, lean left / right,
# reverse): root, hands and feet at size 1.0, so that a tall or a small man's hands reach the grips. HCTP has no such key
# on 1900-1909, its men's hands miss them a little too. 2011 obeys it by itself (sub_823C5588 -> sub_823C4D28) [C]
RIDE_SIZE = {1900, 1901, 1902, 1908}
SIZE_KEY = bytes([64, 1, 1, 1, 1, 1])


def with_event(data, ev, T):
    """a track with one event more, first in its record of frame 0"""
    import ymks
    st = ymks.parse_stream(data)
    if len(ev) != T[ev[0]] or not st.items or st.items[0][0] != 'rec':
        raise ValueError('event %d: its size or a track without a record at frame 0' % ev[0])
    old, pose = ymks.split_record(st.items[0][1])
    st.items[0] = ('rec', ymks.join_record(ev + old, pose))
    return ymks.build_stream(st)


def ride_keys(bank, unpacked):
    """the motorbike's and the cart's acts added to a bank"""
    sys.path.insert(0, os.path.join(HERE, 'mot'))
    import hctp2ymks
    import hmot
    import ymks
    B = ymks.read_bank(bank)
    jm = dict(tuple(map(int, s.split('='))) for s in JUMPMAP.split(','))
    for first, n, grip, ids in RIDES.values():
        Th, ents = hmot.read_bank(open(os.path.join(unpacked, 'm', 'MOT_GAME', '%05d.bin' % n), 'rb').read())
        jumps = {**jm, **{a: first + k for k, a in enumerate(ids)}}   # (to each other: their own keys)
        rep = collections.Counter()
        for e in ents:
            if e['id'] not in ids or e['x'] != grip or e['y'] > 2:
                continue
            kind = 'obj' if e['id'] in RIDE_LONE else hmot.track_kind(e['data'], e['y'])
            data = hctp2ymks.conv_track(e['data'], kind, Th, B.T, 'keep', jumps, rep)
            if e['id'] in RIDE_SIZE and first == RIDES['bike'][0] and e['y'] == 0:
                data = with_event(data, SIZE_KEY, B.T)
            ymks.insert_motion(B, first + ids.index(e['id']), 0, e['y'], data, e['frames'])
    return ymks.write_bank(B)


# HCTP's own reactions of a standing man to a hit (MOT_GAME 0, track 0; GetYarareAction 0x1ca9d0): (HCTP act, how many
# variants, 2011's act for the same hit). The bank has them under 2011's number, so that 2011's rules for a man in a hit
# act go on applying, with kind HIT_KIND + HCTP's variant (2011's own kinds are 0 to 5). The core's React (act.cpp) asks
# for them and plays 2011's where a set hasn't got them. The last row is not a hit: 380's end, he gets up from all fours.
HIT_KIND = 60
HIT_ACTS = ((300, 6, 300), (370, 3, 303), (390, 2, 306), (391, 2, 307), (400, 3, 302), (410, 1, 308), (411, 1, 309),
            (330, 5, 330), (360, 4, 360), (380, 1, 380))
HIT_UP = (48, (380, HIT_KIND + 1))
# How he lies in the big down (re_play_rules.md 17.22): HCTP's acts 0, on his back, and 1, on his face, variant 1. They go
# round by themselves (their last event is a jump to an update of their own). Kind 65: 2011 has a 1 of its own under both.
LYING = {(0, 1): (0, 65), (1, 1): (1, 65)}
# Their jumps (op 49, a plain act): 0 and 1 are 2011's too, as its own 360 / 380 have them. HCTP's 2 (on knees and
# forearms) has no counterpart in 2011: 1, flat on his face, as 360's third variant ends (a known difference).
HIT_JUMPS = {0: 0, 1: 1, 2: 1, HIT_UP[0]: HIT_UP[0]}


def hit_keys():
    """{(HCTP act, variant): (2011 act, kind)} of the reactions, and of how he lies in the big down"""
    keys = {(h, x): (t, HIT_KIND + x) for h, n, t in HIT_ACTS for x in range(n)}
    keys[HIT_UP[0], 0] = HIT_UP[1]
    keys.update(LYING)
    return keys


def hit_acts(bank, unpacked):
    """HCTP's reactions to a hit added to a bank"""
    sys.path.insert(0, os.path.join(HERE, 'mot'))
    import hctp2ymks
    import hmot
    import ymks
    B = ymks.read_bank(bank)
    Th, ents = hmot.read_bank(open(os.path.join(unpacked, 'm', 'MOT_GAME', '00000.bin'), 'rb').read())
    want = hit_keys()
    # (380's jump to 48: op 49 names no kind, op 50 does)
    old, new = struct.pack('<BH', 49, HIT_UP[0]), struct.pack('<BHB', 50, *HIT_UP[1])
    for e in ents:
        key = want.get((e['id'], e['x']))
        if not key or e['y'] or not e['data']:
            continue
        del want[e['id'], e['x']]
        rep = collections.Counter()
        data = hctp2ymks.conv_track(e['data'], 'char', Th, B.T, 'keep', HIT_JUMPS, rep)
        lost = [k for k in rep if 'dropped' in k or 'cut' in k]
        if lost:
            raise ValueError('hit reaction %d: %s' % (e['id'], lost))
        st = ymks.parse_stream(data)
        for i, it in enumerate(st.items):
            if it[0] == 'rec':
                ev, pose = ymks.split_record(it[1])
                lst = ymks.parse_events(ev, B.T)[0]
                if any(b == old for _, b in lst):
                    st.items[i] = ('rec', ymks.join_record(b''.join(new if b == old else b for _, b in lst), pose))
        ymks.insert_motion(B, key[0], key[1], 0, ymks.build_stream(st), e['frames'])
    if want:
        raise ValueError('hit reactions not on the disc: %s' % sorted(want))
    return ymks.write_bank(B)


def weapon_keys(bank, unpacked, pac11):
    """HCTP's weapon motions added to a bank, as sets under a private x (hctp_weapon_motions.py, re_weapons.md):
    the game asks for them only with the core's search rule, so a build without it plays as before."""
    import hctp_weapon_motions
    game4 = open(os.path.join(unpacked, 'm', 'MOT_GAME', '00004.bin'), 'rb').read()
    return hctp_weapon_motions.add_sets(bank, game4, pac11, jumpmap=JUMPMAP, log=log)


def door_keys(bank):
    """the door leaves' keys (and the toilet door's) added to a bank that holds the exit acts (12900 + n)"""
    import bank_rekey
    import ymks
    for dst, (src, frames) in sorted(DOOR_KEYS.items()):
        bank = bank_rekey.copy_track(bank, src, (dst, 0, 0), frames=frames)
    B = ymks.read_bank(bank)
    for key, table in sorted(TOILET_KEYS.items()):
        ymks.insert_motion(B, key, 0, 0, *hinge_track(table))
    return ymks.write_bank(B)


def build(room, unpacked, pac11, work, mod, name=None, progress=lambda p, t: None, mod_id=None):
    """-> report dict; mod gets arena.pac, gimmick.pac, hctp.txt, manifest.txt."""
    import svrfmt as f
    import svr08_stage as s8
    dx, dz, crop, row = ROOMS[room]
    name = name or '%s (HCTP)' % row
    stg = os.path.join(unpacked, 'bg', 'stg_00%d' % room)
    bg78 = os.path.join(pac11, 'bg', 'bg78.pac')
    mot = os.path.join(work, 'out', 'mot')
    os.makedirs(mot, exist_ok=True)
    os.makedirs(mod, exist_ok=True)
    out = os.path.join(work, 'out')
    progress(10, 'room models')
    fake = os.path.join(out, 'fake56_%d.pac' % room)
    py([os.path.join(HERE, 'hctp_fake56.py'), stg, bg78, fake, '--report', '--climb-df'],
       env={'HCTP_UNPACKED': unpacked}, out=os.path.join(out, 'fake56_%d.log' % room))
    progress(35, 'stage')
    stage_log = os.path.join(out, 'bg78_hctp%d.log' % room)
    if os.environ.get('HCTP_STAGE_CROP') == '1':   # (the old way: cropped to the stock parking floor, stock rooms kept)
        wrapped = os.path.join(out, 'bg78_hctp%d.pac' % room)
        args = [os.path.join(HERE, 'stage_wrap.py'), fake, bg78, wrapped, '--rotate', '180', '--offset', '%g,%g' % (dx, dz),
                '--drop-2011-cars', '--report']
        if crop:
            args[-1:-1] = ['--footprint', ','.join('%g' % v for v in crop)]
        py(args, out=stage_log)
        # the real stage first in STG; empty parking ids get stub models (the game looks some of them up by id)
        h, g, t = f.epac_read(open(wrapped, 'rb').read())
        ty, e = g[0]
        _, _, _, _, e78 = s8.stage(bg78)
        d78 = dict(e78)
        k = [i for i, (n, b) in enumerate(e) if n == b'0078'][0]
        ents = f.pach_read(e[k][1])
        have = {i for i, b in ents}
        ents += [(i, f.bpe_pack(s8.stub_model(s8.unpack(d78[i])))) for i in range(20) if i not in have and i in d78]
        ents.sort(key=lambda x: x[0])
        e[k] = (b'0078', f.pach_write(ents))
        open(os.path.join(mod, 'arena.pac'), 'wb').write(f.epac_write(h, [(ty, e)], t))
        m = re.search(r'x (-?[\d.]+)\.\.(-?[\d.]+), z (-?[\d.]+)\.\.(-?[\d.]+)\)', open(stage_log).read())
        area = tuple(map(float, m.groups()))
    else:
        # The whole room, as the worlds have it (world_stage.py with one room): the stock parking floor's crop cut
        # rooms 34-36's ground off at the camera's side (a black band past the ground's edge) and took the square's
        # buildings and street round it (black void); every stock model 0-199 is a stub, so nothing of 2011's corridor
        # shows through the uncut room.
        import hctp_light
        import world_stage
        st = world_stage.build(bg78, os.path.join(mod, 'arena.pac'), [(fake, (dx, dz), crop)],
                               lit=hctp_light.on() and hctp_light.lights_of(stg) is not None)
        open(stage_log, 'w').write('\n'.join(st['log']) + '\n')
        area = st['areas'][0]
    progress(55, 'motions')
    bank = room_bank(room, unpacked, pac11, mot)
    progress(75, 'props')
    py([os.path.join(HERE, 'build_props.py')], cwd=work,
       env={'HCTP_BANK': bank, 'HCTP_ROOM': str(room), 'HCTP_DX': str(dx), 'HCTP_DZ': str(dz), 'HCTP_OUT': mod,
            'HCTP_UNPACKED': unpacked, 'SVR11_PAC': pac11},
       out=os.path.join(out, 'props_%d.log' % room))
    # the manifest: own row, the fight box = the room's extent, its weapons and the models its props drop
    x0, x1, z0, z1 = area
    if z0 < -Z_LIMIT or z1 > Z_LIMIT:
        log('warning: room %d collision reaches z %.0f .. %.0f: past |z| %g the game finds no wall (ROOMS)' % (room, z0, z1, Z_LIMIT))
    wfile = os.path.join(mod, 'weapons.txt')
    weapons = open(wfile).read().strip() if os.path.exists(wfile) else 'none'
    if os.path.exists(wfile):
        os.remove(wfile)
    drops = sorted({l.split()[2] for l in open(os.path.join(mod, 'hctp.txt')) if l.startswith('weapon ')})
    # (id: the install folder's name - the launcher installs a mod under Mods/<type>/<id>)
    mod_id = mod_id or re.sub(r'[^A-Za-z0-9_]', '_', os.path.basename(os.path.normpath(mod))) or 'hctp_room_%d' % room
    lines = ['type=backstage', 'id=%s' % mod_id, 'name=%s' % name, 'author=HCTP port', 'version=1.0', 'area=0',
             'needs=%s' % NEEDS, 'row=%s' % name, 'gimmick=%s' % gimmick_entry(room),
             'box=%.1f,%.1f,%.1f,%.1f' % ((x0 + x1) / 2, (z0 + z1) / 2, (x1 - x0) / 2, (z1 - z0) / 2),
             'camera_height=45', 'hctp=%d' % room, 'weapons=%s' % weapons]
    if room in STARTS:
        lines.append('start=%s' % STARTS[room])
    if drops:
        lines.append('load_weapons=%s' % ','.join(drops))
    open(os.path.join(mod, 'manifest.txt'), 'w', newline='').write('\r\n'.join(lines) + '\r\n')
    import bank_check   # (every act, effect and sound the core or hctp.txt names: fails on any HCTP has)
    bank_check.gate(mod, unpacked)
    import vs_picture   # (the match set-up screen's background)
    vs_picture.add(mod, pac11, room, log)
    progress(100, 'done')
    sizes = {n: os.path.getsize(os.path.join(mod, n)) for n in os.listdir(mod)}
    return {'room': room, 'name': name, 'id': mod_id, 'files': sizes, 'weapons': weapons, 'stage_log': open(stage_log).read()[-400:]}


if __name__ == '__main__':
    a = sys.argv[1:]
    import json
    print(json.dumps(build(int(a[0]), a[1], a[2], a[3], a[4], progress=lambda p, t: log('progress', p, t)), indent=1))
