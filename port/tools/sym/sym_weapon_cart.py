"""SYM's shopping cart (weapon 10, room 124) as HCTP's: a prop the core drives (hctp.txt kind pushcart, src/hctp/rides.cpp),
no 2011 weapon (docs/sym_modding/70_weapons.md 2.6).

2011's own cart (weapon 66, type 34) can't be taken hold of. SYM's model is HCTP's byte for byte and SYM has all its acts.
The motions: with SYM_HCTP_WEAPONS set, HCTP's, copied from <SYM_HCTP_WEAPONS>/../hctp34/gimmick.pac (the combined mod);
without it SYM's own, from <unpacked>/m/TAG.bin, two of them fitted to the core's times (own_take, own_let_go).
build_room.py calls all of it."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.dirname(HERE), os.path.join(HERE, '../hctp')]     # (the player's Python does not look there by itself)

import hctp2jboy
import hctp_light
import jboy
import sym_stage
import yobj

NUMBER, MODEL, KIND, REST = 10, 1100, 'pushcart', 12950
# HCTP's and SYM's acts (class 4) in the order of the core's keys, 12950 first (hctp/build_room.py RIDES)
ACTS = (15000, 15020, 15030, 15040, 15050, 15060, 15070, 15080, 15090, 15100, 15110, 15120, 15150, 15160, 15170, 15250,
        15251, 15252, 15490, 15500)
LONE = (15000, 15160, 15170)       # (the cart alone: its track is track 0)
TAKE, LET_GO = 15080, 15090
# rides.cpp's cart let go, from where SYM's track ends: (frame = its update / 2, how far before him x 100)
ROLL = ((22, 2410), (32, 3340), (36, 3380), (39, None))
# HCTP's motions, only without SYM_HCTP_WEAPONS SYM's own: the one question sym_weapons.OWN_SEVEN asks too
OWN_MOTIONS = not os.environ.get('SYM_HCTP_WEAPONS')
KEYS = {**{REST + k: a for k, a in enumerate(ACTS)}, 12971: 15472}


def model(stage, unpacked, room, tmpl, path):
    """the cart in the men's light, as hctp/build_props.py makes HCTP's; -> its texture names"""
    M = yobj.read(open(os.path.join(stage, '%05d.yobj' % MODEL), 'rb').read())
    J = hctp2jboy.convert(hctp_light.bake(M, sym_stage.lights(unpacked, room, 0), soft=True), tmpl, keep_nodes=True, double_sided=True)
    hctp2jboy.bones_in_order(J, wheels=False)
    hctp2jboy.drop_model_node(J)
    hctp2jboy.parents_first(J)
    hctp2jboy.palette_from_1(J)
    open(path, 'wb').write(jboy.write(J))
    return J.textures


def line(n, pos, ry, rec):
    return 'prop %s%d_%d %d %s 0 %.2f %.2f %.2f %.4f recs=%d tris= p= m=%d' % (KIND, NUMBER, n, NUMBER, KIND, *pos, ry, rec, MODEL)


def in_rooms(unpacked, rooms):
    import sym_tables as T
    return any(o['id'] == NUMBER and 'w' in o['flags'] and 't' not in o['flags']
               for r in rooms for o in T.objects(os.path.join(unpacked, 'bg', 'stg_%04d' % r)))


def _from_hctp(bank, weapons):
    """HCTP's motions, from the room its converter built"""
    import svr08_gimmick as G
    import svrfmt as f
    import ymks
    # (HCTP's room of the cart by itself, or the world it lies in: the same motions, compared 25 Dec with mods_b49; the Mod Maker's set has the world only)
    held = [os.path.join(os.path.dirname(os.path.abspath(weapons)), r) for r in ('hctp34', 'hctpworld')]
    room = next((r for r in held if os.path.isfile(os.path.join(r, 'gimmick.pac'))), None)
    if not room:
        raise SystemExit("sym_weapon_cart: HCTP's set has neither hctp34 nor hctpworld beside its weapons: " + weapons)
    man = dict(l.strip().split('=', 1) for l in open(os.path.join(room, 'manifest.txt'), encoding='utf-8') if '=' in l)
    pk = G.find(os.path.join(room, 'gimmick.pac'), b'GMGB', man['gimmick'].encode())[2]
    theirs = ymks.read_bank({i: G.unpack(b) for i, b in f.pach_read(dict(f.pach_read(pk))[0])}[5])
    ours, frames = ymks.read_bank(bank), {}
    if theirs.T != ours.T:
        raise SystemExit('sym_weapon_cart: the two banks have other event sizes')
    for e in theirs.entries:
        if e['id'] in KEYS and e['x'] == 0:
            ymks.insert_motion(ours, e['id'], 0, e['y'], bytes(e['data']), e['frames'], e['rt'])
            if e['y'] == 0:
                frames[e['id']] = e['frames']
    if set(frames) != set(KEYS):
        raise SystemExit('sym_weapon_cart: %s has no motion %s' % (room, sorted(set(KEYS) - set(frames))))
    return ymks.write_bank(ours), frames


def own_take(recs):
    """SYM's take-hold: he stands 11.8 behind the cart and 2.7 before the act's place. The core has the cart 10 before that
    place: so he starts 1.8 behind it, his hands on the bar, and is at it when the holding act begins"""
    import hmot
    import sym_entrance as E
    import ymks
    last, out = max(f for f, r in recs if len(ymks.split_record(r)[1]) > 1), []
    for f, r in recs:
        ev, p = ymks.split_record(r)
        if len(p) > 1:
            d = hmot.decode_body(p, E.H.H_TYPES_WIDE)
            for s in d['subs']:
                if s.get('root') is not None:
                    s['root'] = (*s['root'][:2], round(176 * (1 - f / last)))
            r = ymks.join_record(ev, hmot.encode_body(d, E.H.H_TYPES_WIDE))
        out.append((f, r))
    return out


def own_let_go(recs):
    """SYM's cart let go: its track ends at frame 22 and SYM's code rolls it on. The core moves it by HCTP's track to its end,
    33.8 before him, so the track goes on there: ROLL. (Without it the cart stood still at 17 and jumped at the end)"""
    import struct

    import hmot
    import ymks
    out = [(f, r) for f, r in recs if f < ROLL[0][0]]
    turn = hmot.decode_obj(ymks.split_record(out[-1][1])[1])['subs'][0]['bones']      # (it rolls on as it stands)
    for (f, z), (n, _) in zip(ROLL, ROLL[1:]):
        out.append((f, ymks.join_record(b'', hmot.encode_obj({'subs': [
            {'op': 0, 'count': n - f - 1, 'bones': turn},
            {'op': 0x7E, 'count': n - f - 1, 'root': (0, 0, -z)}], 'trail': b''}))))
    out.append((ROLL[-1][0], ymks.join_record(struct.pack('<BHB', 50, 15000, 4), b'')))      # (then it lies there)
    return out


def _from_sym(bank, unpacked):
    """SYM's own motions"""
    import collections

    import hctp2ymks
    import sym_acts
    import sym_entrance as E
    import sym_motion
    import ymks
    T, ents = sym_motion.entries(open(os.path.join(unpacked, 'm', 'TAG.bin'), 'rb').read())
    ours, frames, rep, key = ymks.read_bank(bank), {}, collections.Counter(), {a: k for k, a in KEYS.items()}
    types, narrow = E.H.H_TYPES, list(E.H.H_TYPES)          # (a man's pose: SYM's wide turns, as sym_motion.add)
    types[:] = E.H.H_TYPES_WIDE
    try:
        for e in ents:
            if e['id'] not in key or e['x'] != 4 or e['y'] > 2:
                continue
            kind, recs = sym_motion.records(e, objects=e['id'] in LONE)
            n = e['frames']
            if (e['id'], e['y']) == (TAKE, 0):
                recs = own_take(recs)
            elif (e['id'], e['y']) == (LET_GO, 1):
                recs, n = own_let_go(recs), ROLL[-1][0] + 1
            # (as HCTP's: the core itself starts the man's ride in the cart, 15472, and lets it end)
            jumps = {15472: key[15472]} if e['id'] == 15472 else {a: k for a, k in key.items() if a != 15472}
            data = hctp2ymks.conv_track(E.frame_hctp(recs, n), 'char' if kind == 'char' else 'obj', T, ours.T, 'keep',
                                        {**sym_acts.ENDS, **jumps}, rep)
            ymks.insert_motion(ours, key[e['id']], 0, e['y'], data, n)
            if e['y'] == 0:
                frames[key[e['id']]] = n
    finally:
        types[:] = narrow
    if set(frames) != set(KEYS):
        raise SystemExit("sym_weapon_cart: SYM's TAG.bin has no motion %s" % sorted(set(KEYS) - set(frames)))
    return ymks.write_bank(ours), frames


def add(bank, unpacked=None):
    """the cart's motions added to a room's bank; -> (bank, {key: frames})"""
    if not OWN_MOTIONS:
        return _from_hctp(bank, os.environ['SYM_HCTP_WEAPONS'])
    if not unpacked:
        raise SystemExit("sym_weapon_cart: neither SYM_HCTP_WEAPONS nor SYM's unpacked folder given: no motions for the cart")
    return _from_sym(bank, unpacked)


def sources():
    """actsrc.txt rows: SYM's own acts, for their sounds (sym_sound.py)"""
    return ['%d m/TAG.bin %d 4' % kv for kv in sorted(KEYS.items())]
