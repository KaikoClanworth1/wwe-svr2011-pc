"""SYM's backstage acts of the wrestlers -> keys of a room's 2011 bank.

An act with a job the core knows from HCTP goes on the core's key, with SYM's own motion (re/re_sym_vs_hctp.md 5.1: most are the
same motion); an act only SYM has goes on 13900-13999. Track 0 is the man, 1 the other man or the thing."""
import os
import struct
import sys

sys.path[:0] = [os.path.dirname(os.path.abspath(__file__))]     # (the player's Python does not look there by itself)

import sym_iquit
import sym_motion

CORE = {   # (bank, act, variant): the core's key (port/src/hctp/wallclimb.cpp, rides.cpp)
    ('APP', 256, 0): 12501, ('APP', 256, 1): 12541, ('APP', 256, 2): 12542,      # climbs up at a run
    ('APP', 262, 0): 12502, ('APP', 262, 1): 12543, ('APP', 262, 2): 12544,      # the same, whipped
    ('APP', 263, 0): 12503,                                                      # up the ladder
    ('APP', 664, 0): 12504,                                                      # whipped into a wall
    ('APP', 340, 0): 12516,                                                      # thrown down by an object
    **{('TAG', 1900 + k, 0): 12940 + k for k in range(10)},                      # the motorbike
}
OWN = {    # ... : a key of SYM's own, for port/src/sym
    ('APP', 256, 3): 13900, ('APP', 262, 3): 13901,      # climb byte 0xFC
    ('APP', 679, 0): 13902,                              # whipped over the rail (0xF7)
    ('APP', 282, 0): 13903,                              # down the ladder
    ('TAG', 1657, 0): 13904, ('TAG', 1658, 0): 13905, ('TAG', 1659, 0): 13906, ('TAG', 1660, 0): 13907,   # the hard wall
    ('TAG', 1661, 0): 13908, ('TAG', 1662, 0): 13909, ('TAG', 1663, 0): 13910,   # the locker: into it, held, out
    ('APP', 676, 0): 13911,
    ('APP', 678, 0): 13912, ('APP', 678, 110): 13913, ('APP', 678, 111): 13914, ('APP', 678, 112): 13915,  # thrown by fire
    ('APP', 319, 0): 13916, ('APP', 380, 0): 13917, ('APP', 341, 0): 13918, ('APP', 342, 0): 13919,
    ('APP', 3381, 0): 13920, ('APP', 3381, 10): 13921,   # strikes the alarm box
    ('TAG', 15475, 1): 13922,                            # takes the thing from the Corridor stall
    **{('APP', 660, k): 13925 + k for k in range(4)},    # falling
    **{('APP', 330, k): 13930 + k for k in range(10)},   # hit from the front
    **{('TAG', 1910 + k, 0): 13940 + k for k in (0, 1, 2, 3, 7)},                # the cars
}
# where a motion jumps at its end: the core's table of hctp/build_room.py (on his feet 20500, face up 443, face down 476) and
# SYM's 2 (on all fours), 21 and 48 (up from the knees); 1660 and 1662 are the held poses, here with keys of their own
ENDS = {0: 443, 1: 476, 153: 476, 2: 476, 21: 476, 48: 476, 1660: 13907, 1662: 13909, 15020: 20500}


def rolling(e, recs):
    """the cars' ride tracks (1910-1912, track 1) with their wheels turning, once in 36 frames as in the bike's 1900: SYM turns bone01 to
    bone03 in code, about x alone, once in 21.363 on the way (CCarTire 0x37e040), so a wheel's own turn in the track goes. The game plays the
    track at the frame the wheels have rolled to (port/src/sym/vehicles.cpp), the body still"""
    if e['id'] not in (1910, 1911, 1912) or e['y'] != 1:
        return recs
    Y, H = sym_motion.E.Y, sym_motion.E.H
    last, out = Y.split_record(recs[-1][1])[1], []
    root = H.decode_obj(last)['subs'][0]['bones'][0]
    # (a key says where to go from its frame on, and its count + 1 is how many frames that takes: from frame 1 to 37 here)
    for f, count, turn in (0, 0, 0), (1, 8, 0x4000), (10, 8, -0x8000), (19, 8, -0x4000), (28, 8, 0), (37, 0, 0):
        bones = [(root['x'], root['y'], root['z'])] + [(turn, 0, 0)] * 3
        out.append((f, struct.pack('<BB3hBH12h', 0x7A, count, 0, 0, 0, 15, 0, *(v for b in bones for v in b))))
    events = Y.split_record(recs[-1][1])[0]
    return out + [(recs[-1][0], Y.join_record(events, out[-1][1]))]


def write_sources(path, stages):
    """actsrc.txt, for sym_sound.py: which of SYM's acts each key came from; stages: [(stage folder's name, {(id, x, y): key})]"""
    rows = ['%d m/%s.bin %d %d' % (k, b, i, x) for (b, i, x), k in {**CORE, **OWN}.items()]
    rows += ['%d bg/%s/50102.bin %d %d %d' % (k, s, i, x, y) for s, keys in stages for (i, x, y), k in keys.items()]
    rows += sym_iquit.sources()
    open(path, 'w', newline='\n').write('\n'.join(rows) + '\n')


def add(bank, unpacked):
    """-> (bank, {key: frames})"""
    frames, table = {}, {**CORE, **OWN}
    for name in ('APP', 'TAG'):
        raw = open(os.path.join(unpacked, 'm', name + '.bin'), 'rb').read()
        pick = lambda i, x, y, n=name: (table[n, i, x], 0, y) if y < 2 and (n, i, x) in table else None  # noqa: E731
        bank, got, _ = sym_motion.add(bank, raw, pick, jumps=ENDS, change=rolling)
        frames.update(got)
    bank, got = sym_iquit.add(bank, unpacked)      # (I QUIT: 13950 to 13954)
    frames.update(got)
    return bank, frames
