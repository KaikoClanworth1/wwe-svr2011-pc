"""HCTP's place sounds for a built room / world mod (hctp-audio's spec, stage 2):

  actse <mod act id> <HCTP frame> <se> <variant>     one per motion op 192 key of an act the mod's bank carries
     (a reaction to a hit: act + 65536 x kind, build_room.HIT_ACTS)
  se <room> <se> <variant> sounds/r<room>_se<se>_<variant>.wav    (hctp_se.Sounds.write, hctp-audio's)

The acts: the mod's room bank keys traced back to HCTP's - 12600 + n = MOT_GAME 12000 + n, 12800 + n = 12500 + n,
12900 + n = 15900 + n (wrestler acts, variant 0), the room's object acts <obj base> + n = its stage's 50102 act n
(variant = the prop's material: the cars' acts 34-39 in room 31 are 5 - HCTP falls back to the 0 row, hctp_se too
- else 0), and bank_h3's own 125xx keys through the table it was built with (H3, OBJ_H3). The SEs: every (se, variant) the actse lines name plus the
ones HCTP's room code plays itself (CODE_SE, re_effects.md 1.4). An SE with no list row in HCTP is silent there and
gets no 'se' line.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, 'mot'))
sys.path.insert(0, os.path.join(HERE, '..'))

SE_OP = 192
# (se, variant) HCTP's room code plays (not from an act's keys)
CODE_SE = {30: [162, 124, 101, 102, 114, 115, 118, 119, 120, 144, (33, 0)],
           31: [111, (33, 5), 150, 148, 122, 120, 144, 6, 10, 75, 86],
           32: [126, 127, 129, 130, 131, 132, 133, 135, 137, 138, 140, 141, (33, 0), 86],
           33: [107, 109, 110, 154, 159], 34: [157], 35: [], 36: []}
CAR_OBJ_ACTS = {31: set(range(34, 40))}
# bank_h3's own keys (build_room.bank_h3: 2011's 125xx numbering, in every room's bank) -> (HCTP bank, act, variant
# x); 1 = MOT_GAME 00000, 4 = 00004. Wrestler acts. Room 30's object acts 23-33 are 12523-12533 (OBJ_H3).
H3 = {12501: (0, 256, 0), 12541: (0, 256, 1), 12542: (0, 256, 2), 12502: (0, 262, 0), 12543: (0, 262, 1),
      12544: (0, 262, 2), 12503: (0, 263, 0), 12504: (0, 664, 0), 12516: (0, 340, 0),
      12505: (4, 12572, 0), 12506: (4, 12092, 0), 12507: (4, 12045, 0), 12508: (4, 12046, 0), 12509: (4, 12047, 0),
      12510: (4, 12035, 0), 12511: (4, 12036, 0), 12512: (4, 12037, 0), 12513: (4, 12034, 0), 12514: (4, 12043, 0),
      12515: (4, 12014, 0), 12545: (4, 12060, 0)}
OBJ_H3 = {12500 + n: n for n in range(23, 34)}


def _op_keys(bank_path, ids, actor0_only, x=0):
    """{HCTP act id: [(frame, se)]} of the op 192 keys of those acts (actor 0, variant x only for wrestler acts)"""
    import hmot
    import ymks as Y
    if not os.path.exists(bank_path):
        return {}
    T, ents = hmot.read_bank(open(bank_path, 'rb').read())
    out = {}
    for e in ents:
        if e['id'] not in ids or not e['data'] or (actor0_only and (e['y'] != 0 or e['x'] != x)):
            continue
        for f, r in hmot.records(e['data']):
            ev, _ = Y.split_record(r)
            if not ev:
                continue
            lst, _ = Y.parse_events(ev, T)
            for op, b in lst:
                if op == SE_OP and b is not None and len(b) >= 2:
                    out.setdefault(e['id'], set()).add((f, b[1]))
    return {k: sorted(v) for k, v in out.items()}


def room_blocks(out):
    """[(room, object act base)] of a built mod: a world's 'room' lines, else its manifest's hctp="""
    rooms = []
    for l in open(os.path.join(out, 'hctp.txt')):
        p = l.split()
        if p and p[0] == 'room' and len(p) > 6:
            rooms.append((int(p[1]), int(p[6])))
    if not rooms:
        man = dict(l.strip().split('=', 1) for l in open(os.path.join(out, 'manifest.txt')) if '=' in l)
        rooms = [(int(man['hctp']), 12700)]
    return rooms


def lines(disc, out, unpacked):
    import bank_check
    import hctp_se
    _, bank, _ = bank_check.mod_bank(out)
    keys = set(bank)
    game = os.path.join(unpacked, 'm', 'MOT_GAME', '00004.bin')
    wrestler = {}
    for k in keys:
        if 12600 <= k < 12700:
            wrestler[k] = 12000 + k - 12600
        elif 12800 <= k < 12900:
            wrestler[k] = 12500 + k - 12800
        elif 12900 <= k < 12920:
            wrestler[k] = 15900 + k - 12900
    wkeys = _op_keys(game, set(wrestler.values()), True)
    act_lines, want = [], {}
    blocks = room_blocks(out)
    for k, h in sorted(wrestler.items()):
        for f, se in wkeys.get(h, []):
            act_lines.append('actse %d %d %d 0' % (k, f, se))
            for room, _ in blocks:
                want.setdefault(room, set()).add((se, 0))
    # (bank_h3's keys: in every room's bank)
    for k in sorted(keys & set(H3)):
        b, h, x = H3[k]
        got = _op_keys(os.path.join(unpacked, 'm', 'MOT_GAME', '%05d.bin' % b), {h}, True, x)
        for f, se in got.get(h, []):
            act_lines.append('actse %d %d %d 0' % (k, f, se))
            for room, _ in blocks:
                want.setdefault(room, set()).add((se, 0))
    # (the motorbike's and the shopping cart's acts: build_room.RIDES; track 0 = the man)
    from build_room import RIDES
    for first, b, grip, ids in RIDES.values():
        got = _op_keys(os.path.join(unpacked, 'm', 'MOT_GAME', '%05d.bin' % b), set(ids), True, grip)
        for k, h in enumerate(ids, first):
            for f, se in got.get(h, []) if k in keys else []:
                act_lines.append('actse %d %d %d 0' % (k, f, se))
                for room, _ in blocks:
                    want.setdefault(room, set()).add((se, 0))
    # (HCTP's reactions to a hit, build_room.HIT_ACTS: they share 2011's act numbers, so the line's act is
    # act + 65536 x kind - a game that doesn't know this finds no such act and plays no sound for it)
    from build_room import hit_keys
    game0 = os.path.join(unpacked, 'm', 'MOT_GAME', '00000.bin')
    for (h, x), (act, kind) in sorted(hit_keys().items(), key=lambda v: v[1]):
        if act not in keys:
            continue
        for f, se in _op_keys(game0, {h}, True, x).get(h, []):
            act_lines.append('actse %d %d %d 0' % (act + 65536 * kind, f, se))
            for room, _ in blocks:
                want.setdefault(room, set()).add((se, 0))
    if any(r == 30 for r, _ in blocks):   # (room 30's own objects, numbered in bank_h3)
        objs = {OBJ_H3[k]: k for k in keys & set(OBJ_H3)}
        got = _op_keys(os.path.join(unpacked, 'bg', 'stg_0030', '50102.bin'), set(objs), False)
        for n, k in sorted(objs.items()):
            for f, se in got.get(n, []):
                act_lines.append('actse %d %d %d 0' % (k, f, se))
                want.setdefault(30, set()).add((se, 0))
    for room, base in blocks:
        objs = {k - base: k for k in keys if base <= k < base + 100 and not 12600 <= k < 12700
                and not 12800 <= k < 12940}
        okeys = _op_keys(os.path.join(unpacked, 'bg', 'stg_00%d' % room, '50102.bin'), set(objs), False)
        for n, k in sorted(objs.items()):
            var = 5 if n in CAR_OBJ_ACTS.get(room, ()) else 0
            for f, se in okeys.get(n, []):
                act_lines.append('actse %d %d %d %d' % (k, f, se, var))
                want.setdefault(room, set()).add((se, var))
    se_lines = []
    for room, _ in blocks:
        S = hctp_se.Sounds(disc, room)
        # (what the acts name, by the floor's material: hctp_se.act_sounds; the room code's own keep their variant)
        ask = hctp_se.act_sounds(room, want.get(room, ()))
        ask |= {c if isinstance(c, tuple) else (c, 0) for c in CODE_SE.get(room, [])}
        for se, var in sorted(ask):
            l = S.write(se, var, out)
            if l and l not in se_lines:   # (a variant with no row of its own writes the 0 sample: once)
                se_lines.append(l)
    return act_lines + se_lines + [l for l in hctp_se.weapon_lines(disc, [r for r, _ in blocks], out) if l not in se_lines]
