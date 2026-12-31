"""A prop's own motion, WWE '12 - 2K17 -> SvR 2011 (wwe13_entrance.convert_tracks): the bag Jake Roberts carries, swings
and puts down, Alberto Del Rio's car, a belt over a shoulder.

2011's prop pose is the record 0x75 [count][3h root][24-bit joint mask][3h angles per joint in the mask]. Measured on
the entrances WWE '13 and 2011 share (29 Dec 2026, 73 s for the disc; Jake Roberts is 559 there and 132 here, the same
bag 2551, the same segment lengths):
- bit 0 is the prop itself (the source's root channel), bit N the joint named "bone0N" - by its NAME, not its place in
  the model's list (2551 lists bone07 first, 2085 bone05); median error 0.02 degrees on the bag;
- a joint's angles are its own turn as it is in the source, Rz(c) Ry(b) Rx(a); positions x 10;
- the prop itself stands in the frame of what it is on, by the source's last attach event - of an earlier segment too:
      none / 179 (2011's 180: a place of the entrance)   as it is                 3143 of 3435 poses
      161, 220   (184 n: on the body part n)              (x, -y, -z)              4241 of 4472
      167        (188: in the right hand)                 (x, z, -y)               1561 of 1717
      166        (187: in the left hand)                  (x, -z, y)               1579 of 1948
  (the others: 2011's own keys between two of the source's, or a take of its own).
      164        (183: on the head)                      as it is                 34 of 34 of the shared scenes' segments,
                 20 of 36 of the shared entrances' (hats, 520's 2084); the other 16 are Edge's and Christian's
                 sunglasses in '12, turned alike within 1.4 degrees and set 0.6-1 cm off 2011's; as 167: none
Before, a prop 2011 has too got ONE of 2011's tracks for that prop, in every segment and for every copy: the bag in
his hand and the bag in the ring moved alike, with the wrong length; a joint never turned; the left hand's was turned over.
"""
import math
import struct

import numpy as np

import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))   # (the Mod Maker's own Python does not add a script's folder: Python 3.14 embeddable, its ._pth)
import yanm_decode as Y
import ymks

ROOT = '#0c5879e5'                 # (the prop's own channel)
JOINTS = 23                        # (bits 1-23 of the mask)
_PLAIN = np.eye(3)
_BODY = np.array([[1, 0, 0], [0, -1, 0], [0, 0, -1]], dtype=float)
_RIGHT = np.array([[1, 0, 0], [0, 0, 1], [0, -1, 0]], dtype=float)
_LEFT = np.array([[1, 0, 0], [0, 0, -1], [0, 1, 0]], dtype=float)
FRAMES = {179: _PLAIN, 161: _BODY, 220: _BODY, 167: _RIGHT, 164: _PLAIN, 166: _LEFT}


def _key(name):
    h = Y.name_hash(name)
    return Y.NAMES.get(h, '#%08x' % h)


JOINT_KEYS = {n: _key('bone%02d' % n) for n in range(1, JOINTS + 1)}


def attaches(events):
    """a segment's attach events [(2011 frame, event id)], in order (events: wwe13_entrance.block_events)"""
    return [(e['frame'] // 2, c['id']) for e in events for c in e['commands'] if c['id'] in FRAMES]


def is_person(m):
    """the track moves a whole body (the Godfather's guests, 2601 / 2602): not a prop's joints"""
    return any(k.startswith('Bip ') for k in m['tracks'])


def joints(m):
    """{mask bit: source channel} of the joints the track turns"""
    return {n: k for n, k in JOINT_KEYS.items() if k in m['tracks']}


def left_out(m):
    """how many channels 2011's record has no place for"""
    known = set(JOINT_KEYS.values()) | {ROOT}
    return sum(1 for k, t in m['tracks'].items() if k not in known and any(t['parts'].values()))


def _matrix(q):
    x, y, z, w = q
    n = math.sqrt(x * x + y * y + z * z + w * w) or 1.0
    x, y, z, w = x / n, y / n, z / n, w / n
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def _angles(R):
    """R = Rz(c) Ry(b) Rx(a) -> 2011's 3h (a, b, c)"""
    b = math.asin(max(-1.0, min(1.0, -R[2, 0])))
    if abs(R[2, 0]) < 0.99999:
        a, c = math.atan2(R[2, 1], R[2, 2]), math.atan2(R[1, 0], R[0, 0])
    else:                              # (straight up or down: the turn is all in a)
        a, c = math.atan2(-R[1, 2], R[1, 1]), 0.0
    out = []
    for v in (a, b, c):
        v = int(round(v / ymks.ANG)) & 0xFFFF
        out.append(v - 65536 if v >= 32768 else v)
    return struct.pack('<3h', *out)


def poses(m, nf, marks, before=None):
    """-> [pose record bytes per 2011 frame] or None (no root channel). marks: attaches(); before: the attach event an
    earlier segment left it on"""
    tr = m['tracks'].get(ROOT)
    if tr is None:
        return None
    jn, last, out = joints(m), m['frames'] - 1, []
    mask = sum(1 << n for n in jn) | 1
    for f in range(nf):
        on = before
        for at, ev in marks:
            if at <= f:
                on = ev
        M = FRAMES.get(on, _PLAIN)
        r = Y.sample_track(tr, min(2 * f, last))
        pos = M @ (10 * np.array(r['pos'] if r['pos'] is not None else (0.0, 0.0, 0.0), dtype=float))
        p = bytes([0x75, 0]) + struct.pack('<3h', *(max(-32768, min(32767, int(round(float(v))))) for v in pos))
        p += struct.pack('<I', mask)[:3]
        p += _angles(M @ _matrix(r['rot'] if r['rot'] is not None else (0.0, 0.0, 0.0, 1.0)))
        for n in sorted(jn):
            q = Y.sample_track(m['tracks'][jn[n]], min(2 * f, last))['rot']
            p += _angles(_matrix(q if q is not None else (0.0, 0.0, 0.0, 1.0)))
        out.append(p)
    return out


def track(m, nf, events, marks, before=None):
    """-> 2011 prop track data (a record where the pose changes or an event is), or None. events: {frame: [bytes]}"""
    ps = poses(m, nf, marks, before)
    if ps is None:
        return None
    recs, prev = [], None
    for f, p in enumerate(ps):
        ev = b''.join(events.get(f, []))
        if p != prev or ev:
            recs.append((f, ymks.join_record(ev, p if p != prev else b'')))
        prev = p
    return ymks.build_stream(ymks.make_stream(recs, nf))
