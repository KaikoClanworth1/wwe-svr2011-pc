#!/usr/bin/env python3
"""SvR 2011's face track (y1 of a person in a YMKs bank): reader and writer.

Worked out from the game's own files (29 Dec 2026); what it rests on is in port/docs/FACE_TRACKS.md.

A y1 record's pose is a run of sub-records, one bone each:

  [id] [n] [u32 little-endian]          the bone's full local turn, reached n + 1 frames later:
                                         x in the lowest 10 bits, y in the next 11, z in the top 11, each a full
                                         circle (Rz * Ry * Rx, as the character file's own node angles)
  [7b] [id] [n] [3 x s16 little-endian] a shift added to the bone's place in its parent, in SHIFT_UNIT model units

ids are the game's own table (0x820135C0 in the program: name, id): 30 - 50 and 57 - 66 are the 31 bones
under atama, 51 - 56 the tongue (sita_00 .. 05, which most models don't have). 0 - 29 are the fingers (y2 / y3).

  face_rig.py info <game pac folder> <entrance number>     what a stock entrance's face tracks hold
"""
import math
import struct
import sys

IDS = {30: 'l_eye', 31: 'r_eye', 32: 'l_mabuta', 33: 'r_mabuta', 34: 'l_meziri', 35: 'r_meziri',
       36: 'l_mayu_00', 37: 'l_mayu_01', 38: 'l_mayu_02', 39: 'r_mayu_00', 40: 'r_mayu_01', 41: 'r_mayu_02',
       42: 'u_kuchi', 43: 'u_kuchi_00', 44: 'l_u_kuchi', 45: 'r_u_kuchi', 46: 'd_kuchi', 47: 'd_kuchi_00',
       48: 'd_kuchi_01', 49: 'l_kuchi', 50: 'r_kuchi', 51: 'sita_00', 52: 'sita_01', 53: 'sita_02', 54: 'sita_03',
       55: 'sita_04', 56: 'sita_05', 57: 'l_hoho', 58: 'r_hoho', 59: 'hana', 60: 'l_mayu_03', 61: 'r_mayu_03',
       62: 'miken', 63: 'l_hoho01', 64: 'r_hoho01', 65: 'l_hoho02', 66: 'r_hoho02'}
ID_OF = {n: i for i, n in IDS.items()}
SHIFT = 0x7b
SHIFT_UNIT = 0.01           # (the body root's s16 unit; by pictures of stock tracks too: at 0.001 a keyed frown does not show)

# the bones the game lets a shift move (type 2 in its table at 0x820136FC). For any other its reader goes on 3 bytes
# instead of 9 and takes the shift's six bytes for a turn: of another bone, when x's low byte is a bone's number
SHIFTED = frozenset((34, 35, 36, 37, 39, 40, 42, 44, 45, 46, 47, 49, 50, *range(57, 67)))


def unpack_turn(v):
    """u32 -> (x, y, z) in radians"""
    return ((v & 0x3ff) * math.tau / 1024, ((v >> 10) & 0x7ff) * math.tau / 2048, (v >> 21) * math.tau / 2048)


def pack_turn(r):
    x, y, z = r
    return (int(round(x / math.tau * 1024)) & 0x3ff) | (int(round(y / math.tau * 2048)) & 0x7ff) << 10 \
        | (int(round(z / math.tau * 2048)) & 0x7ff) << 21


def read_pose(pose):
    """a record's pose bytes -> [('turn', id, n, (x, y, z)) | ('shift', id, n, (x, y, z) in units)]"""
    out, p = [], 0
    while p < len(pose):
        k = pose[p]
        if k == SHIFT:
            if p + 9 > len(pose):
                raise ValueError('face record: a shift cut short')
            out.append(('shift', pose[p + 1], pose[p + 2], struct.unpack_from('<3h', pose, p + 3)))
            p += 9
        elif k in IDS:
            if p + 6 > len(pose):
                raise ValueError('face record: a turn cut short')
            out.append(('turn', k, pose[p + 1], unpack_turn(struct.unpack_from('<I', pose, p + 2)[0])))
            p += 6
        else:
            raise ValueError('face record: unknown sub-record 0x%02x' % k)
    return out


def write_pose(subs):
    out = bytearray()
    for kind, k, n, v in subs:
        if kind == 'shift':
            out += struct.pack('<BBB3h', SHIFT, k, n, *(max(-32768, min(32767, int(round(c)))) for c in v))
        else:
            out += struct.pack('<BBI', k, n, pack_turn(v))
    return bytes(out)


def matrix(r):
    """Rz * Ry * Rx as nested lists (no numpy needed to read a track)"""
    x, y, z = r
    cx, sx, cy, sy, cz, sz = math.cos(x), math.sin(x), math.cos(y), math.sin(y), math.cos(z), math.sin(z)
    return [[cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx],
            [sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx],
            [-sy, cy * sx, cy * cx]]


def euler(M, near=None):
    """a 3 x 3 turn -> (x, y, z) of Rz * Ry * Rx; at y = +-90 degrees (where x and z turn about one line, as in
    the rest pose of most face bones) z is taken from `near`, so that neighbouring keys stay close"""
    sy = -M[2][0]
    if abs(sy) > 0.99999:
        z = near[2] if near else 0.0
        y = math.copysign(math.pi / 2, sy)
        # Rz Ry Rx with y = 90: M[0][1] = sin(x - z), M[1][1] = cos(x - z)   (y = -90: -sin(x + z), cos(x + z))
        if sy > 0:
            x = z + math.atan2(M[0][1], M[1][1])
        else:
            x = -z + math.atan2(-M[0][1], M[1][1])
        return x, y, z
    return math.atan2(M[2][1], M[2][2]), math.asin(max(-1.0, min(1.0, sy))), math.atan2(M[1][0], M[0][0])


def keys_of(frames, tol, longest=60):
    """frames: [value tuple a frame] -> [(frame, n, value)]: keys such that going straight from each key to the
    next stays within tol of every frame between (n + 1 = the frames a key takes to be reached; the first has 0).
    The first record only sets the bone, at frame 1's value, and the first move is written at frame 1, as in 2011's own
    tracks. Two keys for one bone in one record: the game (sub_823B1940) starts the second from the bone as it
    stands, so the set value was lost and the first move came from the page before"""
    N = len(frames)
    a = min(1, N - 1)
    out = [(0, 0, frames[a])]
    while a < N - 1:
        b = a + 1
        while b + 1 < N and b + 1 - a <= longest:
            c = b + 1
            ok = all(abs(frames[a][i] + (frames[c][i] - frames[a][i]) * (f - a) / (c - a) - frames[f][i]) <= tol
                     for f in range(a + 1, c) for i in range(len(frames[a])))
            if not ok:
                break
            b = c
        out.append((a, b - a - 1, frames[b]))      # (written at frame a: "be at this value n + 1 frames on")
        a = b
    return out


def build_track(turns, shifts, nframes, first_events=b'', tol_turn=math.radians(0.4), tol_shift=0.6):
    """turns: {bone name: [(x, y, z) radians a frame]}, shifts: {bone name: [(x, y, z) units a frame]} ->
    [(frame, record bytes)] for ymks.make_stream: every bone given is set at frame 0, then keyed where it moves. A shift
    of a bone the game does not shift is left out"""
    import ymks
    at = {}
    for kind, tracks, tol in (('turn', turns, tol_turn), ('shift', shifts, tol_shift)):
        for name in sorted(tracks, key=lambda n: ID_OF[n]):
            fr = tracks[name]
            if len(fr) != nframes:
                raise ValueError('%s %s: %d frames for a track of %d' % (kind, name, len(fr), nframes))
            if kind == 'shift' and ID_OF[name] not in SHIFTED:
                continue
            for f, n, v in keys_of(fr, tol):
                at.setdefault(f, []).append((kind, ID_OF[name], n, v))
    out = []
    for f in sorted(at):
        subs = sorted(at[f], key=lambda s: (s[0] == 'shift', s[1], s[2]))
        out.append((f, ymks.join_record(first_events if f == 0 else b'', write_pose(subs))))
    return out


def main(a):
    if len(a) == 3 and a[0] == 'info':
        import collections
        import face_tracks
        import ymks
        bank = face_tracks.stock_bank(a[1], int(a[2]))
        if bank is None:
            sys.exit('entrance %s is not in %s' % (a[2], a[1]))
        for x, (data, frames, _rt) in sorted(face_tracks.donor_faces(bank).items()):
            n, moved = 0, collections.Counter()
            for _f, r in ymks.parse_stream(data).records():
                for kind, k, _n, _v in read_pose(ymks.split_record(r)[1]):
                    n += 1
                    moved[IDS[k] + (' shift' if kind == 'shift' else '')] += 1
            print('scene %d: %d frames, %d keys; %s' % (x // 5, frames, n, ', '.join('%s %d' % kv for kv in moved.most_common(8))))
        return
    sys.exit(__doc__)


if __name__ == '__main__':
    main(sys.argv[1:])
