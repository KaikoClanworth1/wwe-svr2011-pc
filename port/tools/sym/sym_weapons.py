"""Which weapon a SYM room gets for each of SYM's, and the mods of the few only SYM has (docs/sym_modding/70_weapons.md).

    py sym_weapons.py <unpacked folder> <2011 pac folder> <mods folder>
                                                       (with SYM_HCTP_WEAPONS=<HCTP's _hctp_weapons folder>)

The user's rule (24 Dec): SYM and HCTP become one mod, so a weapon 2011 or HCTP's mod has is not made again.
  STOCK  2011's own, by its number: its grip, its motions, its model
  HCTP   the mod HCTP's converter made (hctp/hctp_weapons.py), copied into <mods>/_hctp_weapons unchanged. Without that
         folder (a mod maker with SYM's disc alone): made from SYM's disc by HCTP's recipe, as sym_chair ..
  OWN    only SYM has it: made here, with hctp_weapons.py's model code, from SYM's model 1000 + 10 n of a room that has it
like= is the 2011 weapon that gives grip, swing, damage and hit balls; its type must be one a backstage match loads.
The folder is the core's own (Mods/Backstage/_hctp_weapons): it reads no other. Disc data: never in git."""
import os
import shutil
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path[:0] = [HERE, TOOLS, os.path.join(TOOLS, 'hctp'), os.path.join(TOOLS, 'hctp', 'mot')]
import hctp_weapons as W  # noqa: E402
import sym_stage  # noqa: E402

CHAIR, MIC = 4, 142
# SYM's class 1 (foam hands, snowball) plays SYM's own motions, a set in the room's bank (sym_weapon_motions.py), which say where the
# model is. Only a quarter turn round its handle (x), the set's weapon tracks have the same: with it 2011's microphone motions
# (type 63), the few SYM has none for, hold it flat too (acts 15000 and 15020 of both games compared, 24 Dec).
MIC_TURN = np.array([[1.0, 0, 0], [0, 0, -1.0], [0, 1.0, 0]])     # (a row vector's: x stays, y -> -z, z -> y)
# SYM weapon -> 2011's number. 5: the table (its motions: src/sym/sym_weapons.cpp). 150: the kendo stick, type 44
# (never like=102: the hammer's type 2 holds and swings a stick as a sledgehammer)
STOCK = {5: 5, 150: 88}
# SYM weapon -> HCTP's mod; the two games number them alike. (A thing that leaves a weapon must name a mod's folder: the
# core makes no stock number from an object - so 4, 13 and 148 could not be 2011's)
# (10, the shopping cart, is no weapon here: HCTP's driven prop, sym_weapon_cart.py)
HCTP = {4: 'hctp_chair', 7: 'hctp_bat', 8: 'hctp_lid', 9: 'hctp_can', 13: 'hctp_extinguisher',
        102: 'hctp_hammer', 148: 'hctp_pipe'}
# The seven are HCTP's (the user, 24 and 25 Dec). Only for a mod maker with SYM's disc alone, SYM_HCTP_WEAPONS not set, they are SYM's own, as sym_chair ..:
# the game takes the first folder of a name it finds, so two mods with another hctp_chair each would spoil each other's rooms (70_weapons.md 2.8).
# That variable alone decides, for every tool of a run and for the cart's motions (sym_weapon_cart.py)
OWN_SEVEN = not os.environ.get('SYM_HCTP_WEAPONS')
if OWN_SEVEN:
    HCTP = {n: 'sym_' + f[5:] for n, f in HCTP.items()}
# (the SYM room each of the seven is read from: the models with OWN_SEVEN, the hit balls always)
HCTP_ROOM = {4: 132, 7: 125, 8: 126, 9: 126, 13: 128, 102: 134, 148: 126}
# SYM breaks no hand weapon (its CWeaponEvent is made for the arena's things only) and has one strength for them all: backstage the act's
# own 4 a body part (CCharExSetAtk 0x17F080 makes it 12 only where rule byte 0x1D is set, never backstage). damage= below changes nothing
# that was measured: 2011 takes a blow's strength from the act (70_weapons.md 5.2)
# (one that never breaks isn't let go after four hits either: the game's own rule for the weapons in _hctp_weapons, core 0de2a454)
NEVER = {'break_hits': 0}
# only SYM's: (folder, shown name, like=, SYM's class, room its model is read from, manifest keys over like='s)
OWN = {
    66: ('sym_hand66', 'FOAM HAND', MIC, 1, 120, {**NEVER, 'damage': 2.0}),      # (from the Corridor's stall)
    67: ('sym_hand67', 'FOAM HAND', MIC, 1, 120, {**NEVER, 'damage': 2.0}),
    68: ('sym_hand68', 'FOAM HAND', MIC, 1, 120, {**NEVER, 'damage': 2.0}),
    95: ('sym_snowball', 'SNOWBALL', MIC, 1, 134, {**NEVER}),     # (from the heaps of the winter rooms)
    97: ('sym_hand97', 'FOAM HAND', MIC, 1, 120, {**NEVER, 'damage': 2.0}),      # (97-99, 159-161: unlocked in SYM's shop, here always there)
    98: ('sym_hand98', 'FOAM HAND', MIC, 1, 120, {**NEVER, 'damage': 2.0}),
    99: ('sym_hand99', 'FOAM HAND', MIC, 1, 120, {**NEVER, 'damage': 2.0}),
    149: ('sym_sheet', 'STEEL SHEET', CHAIR, 3, 127, {**NEVER, 'damage': 2.0, 'bend': 'turn z 5'}),
    159: ('sym_hand159', 'FOAM HAND', MIC, 1, 120, {**NEVER, 'damage': 2.0}),
    160: ('sym_hand160', 'FOAM HAND', MIC, 1, 120, {**NEVER, 'damage': 2.0}),
    161: ('sym_hand161', 'FOAM HAND', MIC, 1, 120, {**NEVER, 'damage': 2.0}),
}
# what a room's lines name each by: a mod's folder, or 2011's number as text
FOLDER = {**{n: str(k) for n, k in STOCK.items()}, **HCTP, **{n: w[0] for n, w in OWN.items()}}


class Files(dict):
    """a stage folder as {entry: bytes}, read when asked"""
    def __init__(self, folder):
        super().__init__()
        self.names = {int(n[:5]): os.path.join(folder, n) for n in os.listdir(folder) if n[:5].isdigit() and '.' in n}

    def __missing__(self, k):
        self[k] = open(self.names[k], 'rb').read()
        return self[k]


# SYM bends its steel sheet as the lid (CWeaponChairBend 0x17A980, 70_weapons.md "The bending"): what hangs on its bone01 gets the node HCTP's three have
SHEET_BEND = {149: 'bone04'}


def _all_levels(pac):
    """has a weapon.pac its textures with every level (hctp_weapons.MIP_CHAIN)? None: no texture found in it"""
    tex = dict(W.svrfmt.pach_read(open(pac, 'rb').read())).get(10, b'')
    tex, at, counts = W._unpack(tex), -1, []
    while (at := tex.find(b'DDS \x7c\0\0\0', at + 1)) >= 0:
        counts.append(int.from_bytes(tex[at + 28:at + 32], 'little') > 1)
    return all(counts) if counts else None


def _last_node(pack):
    """the name of the last node of a weapon.pac's model: the one the core turns or moves for bend= (src/hctp/bend.cpp)"""
    import jboy
    model = dict(W.svrfmt.pach_read(W._unpack(pack)))[0]
    return jboy.read(W._unpack(model)).nodes[-1]['name']


def outdated(source):
    """the folders of HCTP's seven in source that hctp_weapons.py would write otherwise today: another manifest, the textures' smaller levels there or
    missing against MIP_CHAIN, no node for the part that bends (BEND, 9d4fb46d; no manifest shows it), or - all seven - another made_with.txt or none (core 4a17064f: the switches a folder was made with; a different painted
    light shows nowhere else)"""
    if hasattr(W, 'made_with'):
        try:
            made = open(os.path.join(source, W.MADE_WITH), 'rb').read().split()
        except FileNotFoundError:
            made = None
        def counts(words):      # (nothing is painted on a weapon the game lights: how the paint is reckoned makes no difference then)
            return [w for w in words or [] if not (w.startswith(b'seen_light=') and b'lit_by_code=1' in words)]
        if made is None or counts(made) != counts(W.made_with().encode().split()):
            return sorted(HCTP.values())
    old = []
    for n, f in sorted(HCTP.items(), key=lambda x: x[1]):
        d = os.path.join(source, f)
        if open(os.path.join(d, 'manifest.txt'), 'rb').read() != W.manifest(n).encode() or \
                _all_levels(os.path.join(d, 'weapon.pac')) is not bool(getattr(W, 'MIP_CHAIN', False)) or \
                n in getattr(W, 'BEND', {}) and _last_node(open(os.path.join(d, 'weapon.pac'), 'rb').read()) != W.BEND[n]:
            old.append(f)
    return old


def from_hctp(source, shared, log=print):
    """HCTP's mods, copied as they are. An old folder is refused (outdated)"""
    old = outdated(source)
    if old:
        raise SystemExit("HCTP's weapons were made by another version of its converter (%s). Make HCTP's rooms anew first, then SYM's: %s" % (', '.join(old), source))
    texts = {f: open(os.path.join(source, f, 'manifest.txt'), 'rb').read() for f in sorted(HCTP.values())}
    for folder, text in texts.items():
        d = os.path.join(shared, folder)
        os.makedirs(d, exist_ok=True)
        shutil.copyfile(os.path.join(source, folder, 'weapon.pac'), os.path.join(d, 'weapon.pac'))
        with open(os.path.join(d, 'manifest.txt'), 'wb') as f:
            f.write(text)
        log("weapon %s: HCTP's" % folder)


def _class1(convert):
    """hctp2jboy.convert for SYM's class 1: turned, in SYM's own place"""
    return lambda M, tmpl, **kw: convert(M, tmpl, **{**kw, 'xform': (MIC_TURN, np.zeros(3))})


def slots_line(stage):
    """hctp.txt's 'weapon_slots ...' of a room, None where the core's own count is right (it takes a weapon's place in the list). A thrown weapon hurts the body part
    its slot in g_pWeapon picks (0 head, 1-2 body, 3-8 arms, 9-14 legs, 15 up none). SYM's MakeStgObj 0x14cbe0 gives EVERY row of 50000
    the first free slot, doors and fixed things too, so a weapon's slot is its row: w = the next start weapon of build_room's list, p = taken.
    (Six men or more: the rows with letter h aren't made and those after them move up. Room 25 alone has such weapons; this line can't say it)"""
    import sym_tables
    import sym_weapon_cart
    words = ['w' if 'w' in o['flags'] and 't' not in o['flags'] and o['id'] != sym_weapon_cart.NUMBER and o['id'] in FOLDER else 'p'
             for o in sym_tables.objects(stage)]
    return 'weapon_slots ' + ' '.join(words) if 'w' in words and 'p' in words else None


class _Placed(Exception):
    """a model's (R, t): its own space -> as built"""


def _placed(M, tmpl, **kw):
    raise _Placed(*kw['xform'])


def spheres_lines(unpacked, pac11, need=None):
    """hctp.txt's 'weapon_spheres <folder> x y z r ...' lines: SYM's hit balls (WPON/PROP) in the space of the model as built. For a thrown weapon against a man.
    From SYM's data alone; where a set has HCTP's seven, build_room.py takes HCTP's own lines for them. Not 2011's own two (no mod).
    The space is asked of the converter itself, stopped where it would make the model"""
    import build_room
    todo = {**{n: (HCTP[n], *W.WEAPONS[n][1:3], None, room, {}) for n, room in HCTP_ROOM.items()}, **OWN}
    packs, out = W.stock_packs(pac11), []
    lights = open(os.path.join(unpacked, 'm', 'STG.bin'), 'rb').read()
    keep, sets = (W.WEAPONS, W.ROOM_LIT, W.hctp2jboy.convert), getattr(W, 'SET_OF', None)
    try:                        # (as in build)
        if sets is not None:
            W.SET_OF = {**sets, 149: 3}
        W.WEAPONS = {n: (w[0], w[1], w[2], w[4] - 100) for n, w in todo.items()}
        W.ROOM_LIT = ()
        for n in sorted(todo if need is None else set(need) & set(todo)):
            balls = [s for s in build_room.balls(unpacked, n) if s[3]]
            if not balls:
                continue
            W.hctp2jboy.convert = _class1(_placed) if todo[n][2] == MIC else _placed
            try:
                W.model(n, Files(os.path.join(unpacked, 'bg', 'stg_%04d' % todo[n][4])), packs, lights)
            except _Placed as e:
                R, t = e.args
            v = [x for *c, r in balls for x in (*(np.array(c) @ R + t), r)]
            out.append('weapon_spheres %s %s' % (todo[n][0], ' '.join('%.2f' % (round(float(x), 2) + 0.0) for x in v)))
    finally:
        W.WEAPONS, W.ROOM_LIT, W.hctp2jboy.convert = keep
        if sets is not None:
            W.SET_OF = sets
    return out


def build(unpacked, pac11, mods, need=None, log=print):
    shared = os.path.join(mods, W.SHARED)
    todo = dict(OWN)
    if not OWN_SEVEN:
        from_hctp(os.environ['SYM_HCTP_WEAPONS'], shared, log)
    else:
        log("the seven weapons SYM shares with HCTP and the cart's motions are SYM's own here (no HCTP set given): another mod than the one with HCTP's, not the same online")
                                # (the same recipe, SYM's model, texture and light)
        todo.update({n: (HCTP[n], *W.WEAPONS[n][1:3], None, room, {}) for n, room in HCTP_ROOM.items()})
    packs = W.stock_packs(pac11)
    lights = open(os.path.join(unpacked, 'm', 'STG.bin'), 'rb').read()
    # (the seven: HCTP's own text to the letter, asked before its table is swapped)
    texts = {n: W.manifest(n) for n in HCTP}
    keep = W.WEAPONS, W._bank, W.ROOM_LIT, W.hctp2jboy.convert
    sets = getattr(W, 'SET_OF', None)       # (a type whose set is on: the model stays in its own frame, the sheet as the chair)
    try:
        if sets is not None:
            W.SET_OF = {**sets, 149: 3}
        W.WEAPONS = {n: (w[0], w[1], w[2], w[4] - 100) for n, w in todo.items()}   # (its light: by SYM's stage number)
        W.ROOM_LIT = ()
        for n in sorted(need or todo):
            folder, name, like, _, room, over = todo[n]
            stage = os.path.join(unpacked, 'bg', 'stg_%04d' % room)
            W._bank = lambda files, s=stage: sym_stage.texbank(s)
            W.hctp2jboy.convert = _class1(keep[3]) if like == MIC else keep[3]
            bend = {**getattr(W, 'BEND', {}), **SHEET_BEND}.get(n)     # (the lid, pipe and can only when they are SYM's own here)
            b = W.pack(n, Files(stage), packs, lights, bend=bend)
            if bend and _last_node(b) != bend:
                raise SystemExit('weapon %d: its last node is %s, not %s: another part would bend' % (n, _last_node(b), bend))
            d = os.path.join(shared, folder)
            os.makedirs(d, exist_ok=True)
            open(os.path.join(d, 'weapon.pac'), 'wb').write(b)
            keys = {'type': 'weapon', 'name': name, 'like': like, 'pool': 'backstage', **over}
            if getattr(W, 'LIT_BY_CODE', False):        # (no light painted on it: the core lights a room's own weapon that says so, core 79d81420)
                keys['light'] = 'code'
            text = texts[n] if n in texts else ''.join('%s=%s\r\n' % kv for kv in keys.items())
            open(os.path.join(d, 'manifest.txt'), 'w', newline='').write(text)
            log('weapon %d -> %s (like %s, %d KB)' % (n, folder, keys['like'], len(b) // 1024))
    finally:
        W.WEAPONS, W._bank, W.ROOM_LIT, W.hctp2jboy.convert = keep
        if sets is not None:
            W.SET_OF = sets


if __name__ == '__main__':
    build(*sys.argv[1:4])
