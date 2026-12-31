"""SYM's I QUIT acts -> keys of a room's 2011 bank: the man with the microphone asks a man who is down (IQuit 0x169b70).

    13950  1005 (TAG)   asks him, from the one side
    13951  1105 (TAG)   from the other
    13952  1050 (APP)   turns a man on his front over first, before 1005
    13953  1150 (APP)   the same before 1105
    13954  39 (APP)     what the man who is down goes on to after 13950 and 13951, alone

Track 0 is the man who asks, 1 the man who is down, 2 the microphone (13950 and 13951 only). The microphone is 2011's own (model 142,
type 63): its track gets the quarter turn of sym_weapon_motions._weapon (with it 1005 holds it 4.7 degrees from 2011's own hold, act 15020,
without it 89.7). At the end the man who asks goes on to that hold, not to the empty hands' 20500, which lets it fall. SYM's camera of the two acts (tracks 50 and 51) is not taken.

    bank, frames = add(bank, unpacked)"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE]

KEYS = {('TAG', 1005): 13950, ('TAG', 1105): 13951, ('APP', 1050): 13952, ('APP', 1150): 13953, ('APP', 39): 13954}
TRACKS = {13950: 3, 13951: 3, 13952: 2, 13953: 2, 13954: 1}
HOLD = 15020


def add(bank, unpacked, rep=None):
    """-> (bank, {key: frames of track 0})"""
    import collections

    import hctp2ymks
    import sym_acts
    import sym_entrance as E
    import sym_motion
    import sym_weapon_motions
    import ymks
    ours, frames, done = ymks.read_bank(bank), {}, collections.Counter()
    rep = collections.Counter() if rep is None else rep
    types, narrow = E.H.H_TYPES, list(E.H.H_TYPES)          # (a man's pose: SYM's wide turns, as sym_motion.add)
    types[:] = E.H.H_TYPES_WIDE
    # (the hold keeps its type byte, all other jumps go to 2011's plain acts)
    jumps = {**sym_acts.ENDS, 39: KEYS['APP', 39], HOLD: HOLD}
    T11 = sym_weapon_motions.HM._five(ours.T)
    # (which jumps lose their variant is the converter's own state: set here and put back, as in sym_weapon_motions.add)
    outside = set(hctp2ymks.OUTSIDE)
    hctp2ymks.OUTSIDE.clear()
    hctp2ymks.OUTSIDE.update(set(jumps) - {HOLD})
    try:
        for name in ('TAG', 'APP'):
            T, ents = sym_motion.entries(open(os.path.join(unpacked, 'm', name + '.bin'), 'rb').read())
            T = sym_weapon_motions.HM._five(T)
            for e in ents:
                key = KEYS.get((name, e['id']))
                if not key or e['x'] or e['y'] > 2:
                    continue
                thing = e['y'] == 2
                kind, recs = sym_motion.records(e, objects=thing)
                if not thing and kind != 'char':
                    raise ValueError('act %d track %d is not a man' % (e['id'], e['y']))
                if thing:
                    recs = sym_weapon_motions._weapon(recs)
                recs = sym_weapon_motions._jumps(recs, T, sym_weapon_motions.TYPE)
                data = hctp2ymks.conv_track(E.frame_hctp(recs, e['frames']), 'obj' if thing else 'char', T, T11, 'keep', jumps, rep)
                ymks.insert_motion(ours, key, 0, e['y'], data, e['frames'])
                done[key] += 1
                if e['y'] == 0:
                    frames[key] = e['frames']
    finally:
        types[:] = narrow
        hctp2ymks.OUTSIDE.clear()
        hctp2ymks.OUTSIDE.update(outside)
    if dict(done) != TRACKS:
        raise SystemExit("sym_iquit: SYM's banks have other tracks than expected: %s" % dict(done))
    return ymks.write_bank(ours), frames


def sources():
    """actsrc.txt rows: SYM's own acts, for their sounds (sym_sound.py)"""
    return ['%d m/%s.bin %d 0' % (key, name, act) for (name, act), key in KEYS.items()]
