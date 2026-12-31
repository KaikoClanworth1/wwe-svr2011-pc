"""The four tables the converter takes from SYM's program, found by what they hold, never by an address:

    start_pos_tbl_stage   40 rows of 4 floats: where the men start round, for each stage
    start_pos_tbl_arena   8 rows (1 to 8 teams) x 8 teams x 3 men x s16 {x, y, z in tenths, yaw / 4096}
    tblGateStg            2 bytes a gate: its stage, its door object
    tblGateAct            u16 a gate: its exit act

find(program, floors, doors) -> ({name: bytes}, how). First the content of the release we know (by checksum), which says that a table
is the same wherever it lies; else a search by form. More than one place that fits, or none: NotFound, never a guess.
check() then holds every table against the disc's own rooms, whichever way it was found.

    py sym_find.py <unpacked folder>          tries all ways on a disc's program: by name, by content, by form
"""
import hashlib
import os
import struct
import sys
import zlib

import numpy as np

SIZE = {'start_pos_tbl_stage': 640, 'start_pos_tbl_arena': 1536, 'tblGateStg': 58, 'tblGateAct': 58}
ACTS = (15900, 15919)
ROOMS = (20, 22, 23, 24, 25, 26, 27, 28, 29, 32, 33, 34, 36, 38)
# checksums of the tables of SLES_512.83: (CRC-32 of the first 32 bytes, SHA-256 of all)
KNOWN = {'start_pos_tbl_stage': (0x5f5a1861, '431922b3ea00107561028a925191e52e6ba6a095cea9827a3485c317d43116f9'),
         'start_pos_tbl_arena': (0xa6111a62, '45083a10db36b1e0387c20dfe117f62a19c24b600baff9388e3661e5268d25e4'),
         'tblGateStg': (0xbb6f6fb1, '63a2b39e9f1f821b5fe64bc6d3b785fe0537f0e1fec20c496ca36fdb93bbe640'),
         'tblGateAct': (0xf37c0116, 'f3dc95209bea0d4c3c5f614dca87279a86d6058da216ff746570953e6a7b9a86')}


class NotFound(Exception):
    pass


def by_content(e, name):
    if name not in KNOWN:
        return None
    crc, sha = KNOWN[name]
    n, m = SIZE[name], memoryview(e)
    for i in range(0, len(e) - n, 4):
        if zlib.crc32(m[i:i + 32]) == crc and hashlib.sha256(m[i:i + n]).hexdigest() == sha:
            return e[i:i + n]
    return None


def _one(name, places, e, n):
    got = {e[i:i + n] for i in places}          # (the same content twice is one answer)
    if len(got) != 1:
        raise NotFound('%s: %s' % (name, 'not in the program' if not got else '%d places fit' % len(got)))
    return got.pop()


def acts_by_form(e):
    """the one run of 20 to 60 exit act numbers"""
    a = np.frombuffer(e[:len(e) & ~1], '<u2')
    ok = np.concatenate([[0], ((a >= ACTS[0]) & (a <= ACTS[1])).astype(np.int8), [0]])
    d = np.flatnonzero(np.diff(ok))
    runs = [(s, t - s) for s, t in zip(d[::2], d[1::2]) if 20 <= t - s <= 60]
    if len(runs) != 1:
        raise NotFound('tblGateAct: %d places fit' % len(runs))
    s, n = runs[0]
    return e[2 * s:2 * (s + n)]


def gates_by_form(e, n, doors):
    """n pairs (stage, door): each door an object of its stage"""
    a = np.frombuffer(e, np.uint8)
    ok = np.zeros((256, 256), bool)
    for s, ids in doors.items():
        ok[s, 0] = True
        for i in ids:
            if i < 256:
                ok[s, i] = True
    ok[0, 0] = ok[0, 100:200] = True            # (gates of stages the disc does not have)
    out = []
    for odd in (0, 1):
        p = a[odd:odd + (len(a) - odd) // 2 * 2].reshape(-1, 2)
        d = np.flatnonzero(np.diff(np.concatenate([[0], ok[p[:, 0], p[:, 1]].astype(np.int8), [0]])))
        for i, j in zip(d[::2], d[1::2]):           # (the whole run, less the empty bytes round it: never a part of a list)
            used = np.flatnonzero(p[i:j].any(1))
            if len(used) and used[-1] - used[0] + 1 == n and len(set(p[i + used[0]:i + used[-1] + 1, 0])) >= 8 and \
                    len(set(p[i + used[0]:i + used[-1] + 1, 1])) >= 20:
                out.append(odd + 2 * int(i + used[0]))
    return _one('tblGateStg', out, e, 2 * n)


def centres_by_form(e, floors):
    """40 rows x, y, z, 0: each room's stands on that room's floor"""
    n = SIZE['start_pos_tbl_stage']
    out = []
    for at in (0, 4, 8, 12):
        a = np.frombuffer(e, '<f4', (len(e) - at) // 16 * 4, at).reshape(-1, 4)
        with np.errstate(invalid='ignore', over='ignore'):
            size = np.abs(a[:, :3])
            ok = (a[:, 3] == 0) & np.all((size == 0) | ((size >= 0.01) & (size <= 400)), axis=1)
        c = np.concatenate([[0], np.cumsum(ok)])
        out += [at + 16 * int(i) for i in np.flatnonzero(c[40:] - c[:-40] == 40) if not starts_wrong(a[i:i + 40].tobytes(), floors)]
    return _one('start_pos_tbl_stage', out, e, n)


def places_by_form(e):
    """as many teams stand somewhere as the row is for, none on another's place"""
    n = SIZE['start_pos_tbl_arena']
    a = np.frombuffer(e[:len(e) // 8 * 8], '<i2').reshape(-1, 4)
    ok = (a[:, 1] == 0) & (np.abs(a[:, 0].astype(int)) <= 1000) & (np.abs(a[:, 2].astype(int)) <= 1000) & (np.abs(a[:, 3].astype(int)) <= 4096)
    c = np.concatenate([[0], np.cumsum(ok)])
    out = [8 * int(i) for i in np.flatnonzero(c[192:] - c[:-192] == 192) if not places_wrong(e[8 * i:8 * i + n])]
    return _one('start_pos_tbl_arena', out, e, n)


def places_wrong(b):
    t = np.frombuffer(b, '<i2').reshape(8, 8, 3, 4).astype(int)
    used = t[..., [0, 2]].any(-1)
    if not used[7, :, 0].all() or used[7, :, 1:].any() or used[2:4, :, 2].any():
        return 'the places are not in 8 rows of 8 teams'
    for teams in (2, 3, 4):
        p = t[teams - 1, :teams, 0][:, [0, 2]]
        apart = [np.hypot(*(p[i] - p[j])) for i in range(teams) for j in range(i)]
        if min(apart) < 50 or np.hypot(p[:, 0], p[:, 1]).min() < 50 or np.any(t[teams - 1, teams:, 0, [0, 2]]):
            return 'the places for %d teams' % teams
        for i in range(teams):                       # (each looks at the middle: SYM's yaw counts from behind him)
            r = t[teams - 1, i, 0, 3] * 2 * np.pi / 4096
            if (p[i, 0] * np.sin(r) + p[i, 1] * np.cos(r)) < 0.5 * np.hypot(*p[i]):
                return 'man %d of %d looks away' % (i + 1, teams)
    return ''


def floor_under(tris, x, y, z):
    """what a man at this place stands on: 'floor', 'ground' (the game's own at 0) or None. In the disc we know every start
    fits, to 0.6"""
    if len(tris):
        a, b, c = tris[:, 0], tris[:, 1], tris[:, 2]
        side = np.stack([(q[:, 0] - p[:, 0]) * (z - p[:, 2]) - (q[:, 2] - p[:, 2]) * (x - p[:, 0]) for p, q in ((a, b), (b, c), (c, a))])
        for t in tris[(side.min(0) >= -1e-6) | (side.max(0) <= 1e-6)]:
            n = np.cross(t[1] - t[0], t[2] - t[0])
            if abs(n[1]) > 1e-6 and abs(t[0][1] - ((x - t[0][0]) * n[0] + (z - t[0][2]) * n[2]) / n[1] - y) <= 1:
                return 'floor'
    return 'ground' if abs(y) <= 1 else None


def starts_wrong(b, floors):
    c = np.frombuffer(b, '<f4').reshape(40, 4)
    on = {s: floor_under(floors[s], *c[s, :3]) for s in ROOMS}
    bad = ['the start of stage %d does not stand on its floor' % s for s in ROOMS if not on[s]]
    # (a table of anything at height 0 would pass that: some of the rooms must start on a raised floor)
    if sum(on[s] == 'floor' and c[s, 1] < -1 for s in ROOMS) < 3:
        bad.append('no start stands on a raised floor')
    return bad


def check(tables, floors, doors):
    """every table against the disc's rooms -> [what is wrong]"""
    bad = []
    for n in ('start_pos_tbl_stage', 'start_pos_tbl_arena'):
        if len(tables[n]) != SIZE[n]:
            bad.append('%s has %d bytes' % (n, len(tables[n])))
    acts = struct.unpack('<%dH' % (len(tables['tblGateAct']) // 2), tables['tblGateAct'])
    g = [(tables['tblGateStg'][2 * i], tables['tblGateStg'][2 * i + 1]) for i in range(len(tables['tblGateStg']) // 2)]
    if len(acts) != len(g) or len(acts) != 29:
        bad.append('%d gates and %d exit acts instead of 29' % (len(g), len(acts)))
    if not all(ACTS[0] <= a <= ACTS[1] for a in acts):
        bad.append('an exit act out of range')
    for s, d in g:
        if s and s not in doors:
            bad.append('a gate in stage %d' % s)
        elif s and d and d not in doors[s]:
            bad.append('stage %d has no door %d' % (s, d))
    if bad:
        return bad
    bad += starts_wrong(tables['start_pos_tbl_stage'], floors)
    w = places_wrong(tables['start_pos_tbl_arena'])
    return bad + ([w] if w else [])


def find(e, floors, doors, content=True):
    out, how = {}, {}
    for n in SIZE:
        out[n] = by_content(e, n) if content else None
        how[n] = 'content'
    if out['tblGateAct'] is None:
        out['tblGateAct'], how['tblGateAct'] = acts_by_form(e), 'form'
    if out['tblGateStg'] is None:
        out['tblGateStg'], how['tblGateStg'] = gates_by_form(e, len(out['tblGateAct']) // 2, doors), 'form'
    if out['start_pos_tbl_stage'] is None:
        out['start_pos_tbl_stage'], how['start_pos_tbl_stage'] = centres_by_form(e, floors), 'form'
    if out['start_pos_tbl_arena'] is None:
        out['start_pos_tbl_arena'], how['start_pos_tbl_arena'] = places_by_form(e), 'form'
    return out, how


def rooms_of(unpacked):
    """({stage: floor triangles}, {stage: object ids}) of the unpacked rooms"""
    import hctp_coll
    import svr08_stage as s8
    import sym_tables as T
    floors, doors = {}, {}
    for s in range(20, 39):
        d = os.path.join(unpacked, 'bg', 'stg_%04d' % (s + 100))
        if not os.path.isdir(d):
            continue
        doors[s] = {o['id'] for o in T.objects(d)}
        if s in ROOMS:
            r = [np.asarray(r) for r in s8.hmd_read(open(os.path.join(d, '00999.hmd'), 'rb').read())]
            floors[s] = np.array([s8.tri_corners(q) for q in r if hctp_coll.front(q)[1] < -0.5])
    return floors, doors


if __name__ == '__main__':
    HERE = os.path.dirname(os.path.abspath(__file__))
    sys.path[:0] = [HERE, os.path.dirname(HERE), os.path.join(os.path.dirname(HERE), 'hctp')]
    import sym_tables as T
    E = T.elf(sys.argv[1])
    named = {n: E.at(*E.syms[n]) for n in SIZE}
    for n, b in named.items():
        print("         '%s': (0x%08x, '%s')," % (n, zlib.crc32(b[:32]), hashlib.sha256(b).hexdigest()))
    F, D = rooms_of(sys.argv[1])
    print('by name, checked against the rooms:', check(named, F, D) or 'right')
    for c in (True, False):
        for n in SIZE:
            try:
                if c:
                    r = by_content(E.e, n)
                else:
                    r = {'tblGateAct': lambda: acts_by_form(E.e), 'tblGateStg': lambda: gates_by_form(E.e, 29, D),
                         'start_pos_tbl_stage': lambda: centres_by_form(E.e, F), 'start_pos_tbl_arena': lambda: places_by_form(E.e)}[n]()
                print('content' if c else 'form', n, 'the same as by name' if r == named[n] else 'ANOTHER' if r else 'none')
            except NotFound as x:
                print('form', x)
