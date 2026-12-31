"""SYM's gates (re/re_sym_world.md 2) as hctp.txt lines, their door leaves and the motions both play.

The map and the exit acts are read from the player's program (tblGateStg, tblGateAct); the place and turn of a gate from its
room's 50000 text."""
import math
import os
import struct
import sys

sys.path[:0] = [os.path.dirname(os.path.abspath(__file__))]     # (the player's Python does not look there by itself)

import sym_motion
import sym_tables as T

TRAIN, TRAIN_GATE = 140, 900   # (gate 140 leads INTO Station; the way back is the train, which is no gate in SYM)
# the way into the train until the train itself runs (sym-code): a gate of our own at its middle doorway, on the platform
# (PLACEHOLDER; the train stands on x 3, its doorways are at x -20, z -12.5 / 42.5 / 97.5)
TRAIN_PLACE = ((-22.0, -10.0, 42.5), 90.0)
WINTER = {122: 134, 124: 136}
# where man i stands coming in: offx, offz - 33 in the gate's own space (SetAny 0x13f0b0; HCTP's numbers)
OFFX = (-9.0, 9.0, -9.0, 9.0, -12.0, 12.0, 0.0, 14.0)
OFFZ = (8.0, 8.0, -8.0, -8.0, 0.0, 0.0, 0.0, -10.0)
BACK = 33.0
LEAF_REST = {12922: 12936}     # (doorscene.cpp RestKey: the double door's rest key; every other leaf's is 12937)
FADE_FRAMES = 32               # (event 18 at 1/64 an update, two updates a frame)


def table(unpacked):
    """{gate: (room it leads to, or 0 the arena; gate there; exit act)}"""
    return {115 + i: (s + 100 if s >= 20 else 0, g, a) for i, (s, g, a) in enumerate(T.gates(unpacked))}


def key(act):
    return 12900 + act - 15900


def bank_with(unpacked, bank):
    """a 2011 bank + the exit acts (12900 + n: the man) and the door leaves (12920 + n: SYM's part 1, as an object's own
    track; 12936 / 12937 shut) -> (bank, {key: frames}, {act: the frame its fade starts})"""
    import bank_rekey
    raw = open(os.path.join(unpacked, 'm', 'TAG.bin'), 'rb').read()
    man = lambda i, x, y: (key(i), 0, 0) if 15900 <= i < 15920 and x == y == 0 and i != 15916 else None  # noqa: E731
    leaf = lambda i, x, y: (key(i) + 20, 0, 0) if i in (15900, 15901, 15902, 15910) and (x, y) == (0, 1) else None  # noqa: E731
    bank, frames, _ = sym_motion.add(bank, raw, man)
    bank, leaves, _ = sym_motion.add(bank, raw, leaf, objects=True)
    for src, rest in ((12922, 12936), (12920, 12937)):
        bank = bank_rekey.copy_track(bank, (src, 0, 0), (rest, 0, 0), frames=1)
    return bank, {**frames, **leaves}, fades(raw)


def fades(raw):
    """{exit act: the frame of its screen fade (event 18)}"""
    E = sym_motion.E
    sizes, ents = sym_motion.entries(raw)
    out = {}
    for e in ents:
        if 15900 <= e['id'] < 15920 and e['x'] == e['y'] == 0:
            for f, r in E.records_hw(e['data']):
                ev = E.Y.split_record(r)[0]
                if ev and any(op == 18 for op, _ in E.Y.parse_events(ev, sizes)[0]):
                    out.setdefault(e['id'], f)
    return out


def of_room(unpacked, room, rooms):
    """the room's gates that lead to one of rooms: [(our id, SYM's id, (x, y, z), turn in degrees, id it leads to, act)]"""
    tab, out, seen = table(unpacked), [], set()
    target = {r - 100: r for r in rooms}
    for w, r in WINTER.items():
        if r in rooms:
            target[w - 100] = r
    for o in T.objects(os.path.join(unpacked, 'bg', 'stg_%04d' % room)):
        g = o['id']
        if g not in tab or 'm' not in o['flags']:
            continue
        to, there, act = tab[g]
        if to - 100 not in target:
            continue
        if g == TRAIN:
            there = TRAIN_GATE
        n = g if g not in seen else g + 1000      # (119 stands twice in the Corridor; men arrive at the first)
        seen.add(g)
        out.append((n, g, o['pos'], o['rot'][1], there, act))
    if room == 123 and ({124, 136} & set(rooms)):
        out.append((TRAIN_GATE, TRAIN_GATE, *TRAIN_PLACE, TRAIN, 15906))
    return out


def model_of(stage, g):
    p = os.path.join(stage, '%05d.yobj' % (1000 + 10 * g))
    return p if os.path.exists(p) else None


def lines(gate, dx, dz, frames, fade, leaf):
    """the gate's 'door' line, as hctp/build_world.gate_line writes HCTP's (x' = dx - x, z' = dz - z)"""
    n, g, p, ry, there, act = gate
    a = math.radians(ry)
    wrap = lambda v: (v + math.pi) % (2 * math.pi) - math.pi  # noqa: E731
    spots = []
    for ox, oz in zip(OFFX, OFFZ):
        vz = oz - BACK
        spots.append((dx - (p[0] + ox * math.cos(a) + vz * math.sin(a)), dz - (p[2] - ox * math.sin(a) + vz * math.cos(a))))
    k = key(act)
    lk = k + 20 if leaf and k + 20 in frames else 0
    at = fade.get(act, 68)
    return 'door %d %d %.2f %.2f %.2f %d %.4f %s %.4f %s %d %d %d %d' % (
        n, there, dx - p[0], p[1], dz - p[2], k, wrap(a), ';'.join('%.2f,%.2f' % s for s in spots), wrap(a + math.pi),
        'door%d' % n if lk else '-', lk, at, FADE_FRAMES, at + FADE_FRAMES), spots
