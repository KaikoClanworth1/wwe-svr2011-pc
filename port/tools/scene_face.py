#!/usr/bin/env python3
"""Faces a Story Designer scene CALLS by number (WWE '13 and later) -> SvR 2011's face track (y1).

107 of WWE '13's scenes hold no face motion of their own (w13_face.py reads the others'): a person's face is an event,
id 0 type 3, `ss <number u16> <blend u8> ..` (ss 0 the face; 1 / 2 the left / right hand, not used here). The number is a
face motion of the library both games have, 2011's own in m.pac MVMT/STAT/99, which its moves call with `10 00 <number>`.
Measured 30 Dec 2026: the same number is the same face (length within a frame, bones 0.4 - 2 degrees, about 1 mm; 1099
differs, no scene calls it), and in the moves '13 left as they were the numbers agree in 8,250 of 8,450 moments.

2011's scenes have no such event, only the track: so the motions are written into the track, each in its loop (their
last record is event 1 to frame 0) until the next call, over the call's blend (60 a second in the source). The numbers
2011 lacks are mostly copies in the source's own library (moves_port.COPIED_FACES); any other one, or one that is not
shown to be the same face there (OTHER_FACES), changes nothing: the face before it
stays. Only for the games in GAMES: the numbers have to be measured first ('12's copies are others, moves_port).
"""
import collections
import os
import struct

import numpy as np

import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))   # (the Mod Maker's own Python does not add a script's folder: Python 3.14 embeddable, its ._pth)
import face_rig
import ymks
from face_tracks import FACE_Y, FIRST_EVENTS

FACES = (1000, 1099)
# (which numbers are copies, and which are not to go by, game by game: moves_port's tables, measured)
GAMES = ('wwe13', 'wwe2k14', 'wwe2k15')


_libraries = {}


def library(game_pac):
    """{number: (frames, {(kind, bone): values a frame})} of the 2011 game's own face motions, {} without them"""
    import svr10_moves as SM
    import svrfmt
    if game_pac in _libraries:
        return _libraries[game_pac]
    _libraries[game_pac] = {}
    try:
        _h, groups, _t = svrfmt.epac_read(open(os.path.join(game_pac, 'm.pac'), 'rb').read())
        bank = ymks.read_bank(SM.tree_get(SM.entry_get(groups, b'MVMT', b'STAT'), [99]))
    except (OSError, KeyError, ValueError, IndexError, TypeError, struct.error):
        return {}
    _libraries[game_pac] = read_library([(e['id'], e['x'], e['y'], e['frames'], e['data']) for e in bank.entries])
    return _libraries[game_pac]


def read_library(entries):
    out = {}
    for n, x, y, frames, data in entries:
        if FACES[0] <= n < FACES[1] and not x and not y and data and n not in out:
            try:
                out[n] = (frames, states(data, frames))
            except ValueError:
                continue
    return out


def states(data, frames, late=0):
    """a face track -> {('turn', bone): quaternions, ('shift', bone): units} a frame. A key written at frame f with
    count n is there at f + n (FACE_TRACKS.md section 5's measure), the first one from frame 0; late 1: as
    face_rig.build_track counts, one frame later"""
    keys = collections.defaultdict(list)
    for f, r in ymks.parse_stream(data).records():
        for kind, k, n, v in face_rig.read_pose(ymks.split_record(r)[1]):
            row = keys[kind, face_rig.IDS[k]]
            if not row:
                row.append((0, v))
            row.append((f + n + (late if len(row) > 1 or f else 0), v))
    t, out = np.arange(max(1, frames)), {}
    for (kind, bone), v in keys.items():
        at = np.array([a for a, _ in v], float)
        X = np.array([quat(b) if kind == 'turn' else b for _, b in v], float)
        if kind == 'turn':
            for i in range(1, len(X)):
                if X[i] @ X[i - 1] < 0:
                    X[i] = -X[i]
        X = np.stack([np.interp(t, at, X[:, j]) for j in range(X.shape[1])], 1)
        out[kind, bone] = X / np.linalg.norm(X, axis=1)[:, None] if kind == 'turn' else X
    return out


def quat(r):
    """(x, y, z) of Rz * Ry * Rx -> x, y, z, w"""
    (a, b, c), (d, e, f) = np.cos(np.array(r) / 2), np.sin(np.array(r) / 2)
    return np.array([d * b * c - a * e * f, a * e * c + d * b * f, a * b * f - d * e * c, a * b * c + d * e * f])


def matrix(q):
    x, y, z, w = q
    return [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
            [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
            [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]


def calls(events, game='wwe13'):
    """a segment's events -> [(2011 frame, 2011's number, blend in 2011 frames)], in order"""
    out = []
    if game not in GAMES:
        return out
    import moves_port as M                          # (late: it imports the converters)
    same, other = M.COPIED_FACES.get(game, M.COPIED_FACES_LATER), M.OTHER_FACES.get(game, M.OTHER_FACES_LATER)
    for e in events:
        for c in e['commands']:
            if c['id'] == 0 and c['type'] == 3 and c['data'][:2] == '00':
                d = bytes.fromhex(c['data'])
                n = struct.unpack_from('<H', d, 1)[0]
                if n not in other:
                    out.append((e['frame'] // 2, same.get(n, n), d[3] // 2))
    return sorted(out, key=lambda q: q[0])


def entries(people, obj, own, lib, rt, rep):
    """the face tracks of one person: people {x: (events, frames)}, own: the segments whose face is keyed in the source
    -> [YMKs entries], for ymks as face_tracks.face_entries'"""
    out, before, missing = [], None, []
    for x, (events, frames) in sorted(people.items()):
        if x in own:
            before = None
            continue
        data, before, lacks = segment(events, frames, lib, before, FIRST_EVENTS)
        missing += lacks
        if data:
            out.append(dict(y=FACE_Y, x=x, id=25000 + obj, frames=frames, rt=rt, data=data, share=False, tail_off=None))
    if out:
        rep['notes'].append('object %d: face: the source\'s calls, by 2011\'s own face motions, on %d of %d segment(s)%s' % (
            obj, len(out), len(people), ' (2011 has no %s)' % ', '.join(map(str, sorted(set(missing)))) if missing else ''))
    return out


def segment(events, nframes, lib, before=None, first_events=b''):
    """-> (y1 stream or None, what goes on into the next segment, numbers 2011 lacks). before: what the segment before
    left on: (number, frames it has played)"""
    todo, missing = [], []
    for f, n, blend in calls(events):
        if n in lib:
            todo.append((min(f, nframes - 1), n, blend))
        else:
            missing.append(n)
    if before is None and todo and todo[0][0]:      # (nothing to show until the first call: it stands from the start)
        todo[0] = (0, todo[0][1], 0)
    if before is None and not todo:
        return None, None, missing
    on, start, blend, last, frames = (before[0], -before[1], 0, None, []) if before else (None, 0, 0, None, [])
    for f in range(nframes):
        for at, n, b in todo:
            if at == f:
                last, on, start, blend = (frames[-1] if frames else None), n, f, b
        length, st = lib[on]
        now = {k: v[(f - start) % length] for k, v in st.items()}
        if last is not None and f - start < blend:
            u = (f - start + 1) / (blend + 1)
            for k in set(now) & set(last):
                a, b = last[k], now[k]
                if k[0] == 'turn' and a @ b < 0:
                    a = -a
                v = a + (b - a) * u
                now[k] = v / np.linalg.norm(v) if k[0] == 'turn' else v
        if frames:                                  # (a bone this motion does not name stays where it was)
            now = {**frames[-1], **now}
        frames.append(now)
    for k in frames[-1]:                            # (one that comes in later stands at its first place before)
        first = next(fr[k] for fr in frames if k in fr)
        for fr in frames:
            if k in fr:
                break
            fr[k] = first
    turns, shifts = {}, {}
    for kind, bone in frames[0]:
        if kind == 'shift':
            shifts[bone] = [tuple(fr[kind, bone]) for fr in frames]
        else:
            prev, turns[bone] = None, []
            for fr in frames:
                prev = face_rig.euler(matrix(fr[kind, bone]), near=prev)
                turns[bone].append(prev)
    recs = face_rig.build_track(turns, shifts, nframes, first_events)
    return ymks.build_stream(ymks.make_stream(recs, nframes)), (on, nframes - start), missing
