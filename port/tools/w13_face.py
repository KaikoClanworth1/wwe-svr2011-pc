#!/usr/bin/env python3
"""WWE '12 / '13 / 2K14 face motion -> SvR 2011's face track (y1). Used by wwe13_entrance.py.

These games kept 2011's face rig: the hashed tracks between `Bip Head` and the clavicles of a body record are 2011's
own 31 face bones under their own names (l_eye, r_mabuta, d_kuchi ...), with the same rest directions. Only three
things differ (port/docs/FACE_TRACKS.md section 5):
  - the head bone's axes: Bip Head is atama turned half round about x, so what hangs from the head gets that turn;
  - the unit: cm, 2011's shift is 0.01 model unit (10 cm a unit), so 10 to the cm;
  - one bone more, d_kuchi_t, between the jaw and the lower lip: folded into the lip's place under the jaw.

WWE '12 keys the bones themselves. WWE '13 and 2K14 key the strength of 53 named expressions instead, in the part
0x0002 of the track `l_eye`, and every character file carries the same library of what each does to the bones (child
0x6e: a motion of 62 frames, the rest pose and 61 expressions). The library is read from the maker's own disc.
"""
import math
import os
import re
import struct

import numpy as np

import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))   # (the Mod Maker's own Python does not add a script's folder: Python 3.14 embeddable, its ._pth)
import face_rig
import ymks
import yanm_decode as Y

Y.add_names([n for n in face_rig.IDS.values()] + ['d_kuchi_t'])

CM = 0.1 / face_rig.SHIFT_UNIT           # 2011 shift units in a source cm
ON_HEAD = np.diag([1.0, -1.0, -1.0])     # Bip Head's axes in atama's
CHILDREN = {'u_kuchi_00', 'd_kuchi_01', 'l_kuchi', 'r_kuchi'}    # under another face bone, the same one in both games
LIP, LIP_PARENT = 'd_kuchi_00', 'd_kuchi_t'
LIP_PARENT_REST = np.array(face_rig.matrix((math.radians(-35), math.radians(-90), 0.0)))
STILL_TURN, STILL_SHIFT = math.radians(1.0), 1.0   # a face that never leaves its first pose by more is no face motion


# WWE '13 / 2K14: control (the hash of its name) -> its frame in the library, or two for a slider that goes both ways
# (above zero, below zero). Worked out by least squares on the 663 entrance scenes that '12 has with the same length.
EXPRESSIONS = {
    0x001370e4: 1, 0x0efdae72: 2, 0x7dfcb97c: 3, 0xf902f451: 4, 0x60fa6689: 5, 0x8e7400e1: 6, 0xdb803eb2: 7,
    0x167cb892: 8, 0xdfdc077e: 9,                                                                     # brows
    0x5745c72e: (10, 11), 0x1eba75eb: 12, 0xae4ac829: 13, 0xc4e45aa2: 14,                             # lids
    0xed7d683d: (15, 16), 0x4e6ed303: (17, 18), 0x3e5bf9f5: 19, 0x0a53e64c: 20,                       # eyes
    0xf89a2c6b: (21, 22), 0x48f426bf: (23, 24), 0x2af17339: 25,                                       # jaw
    0x3dba7660: 26, 0x6e5bfbea: 27, 0x3dd87969: 28, 0x8b46ac22: 29, 0x42d65f30: 30, 0x144ab800: 31,   # mouth
    0xc4dc4e7f: 32, 0x1752e4c8: 33, 0x48f22a7e: 34, 0x142f81ea: 35, 0x0a5873e5: 36, 0x0011e952: 37,
    0x3cfc6abb: 38, 0x2e14efe7: 39, 0x8c44fc19: 40, 0xc3fe42b3: 41, 0x270bc790: 42, 0x26094f0a: 43,
    0xe527cb66: 44, 0xfc4ec92a: 45, 0x8cb977ed: (46, 47), 0xab252f24: (48, 49), 0x21b6c3fd: (50, 51),
    0x0837e0c8: 52, 0x1bfde0fd: 53, 0x5bfdf2f0: 54, 0x08b7fbe5: 55, 0x0011afd6: 56, 0x00000067: 57,   # speech
    0x24135054: 58, 0x0000006f: 59, 0x00000077: 60, 0x08735e10: 61}
FULL, FULL_EYES, EYES = 10.0, 15.0, (0xed7d683d, 0x4e6ed303)   # the strength at which a pose is reached in full
LIBRARY_CHILD, LIBRARY_FRAMES, LIBRARY_GAMES = 0x6e, 62, ('wwe13', 'wwe2k14', 'wwe2k15')


def controls(leaf, off, m):
    """{name hash: [(time at 60 a second, strength, control point before, after)]} of a WWE '13 / 2K14 motion
    (leaf: its record, off: its block there, m: the block decoded), {} without any"""
    part = m['tracks'].get('l_eye', {}).get('parts', {}).get('unk2')
    if not part:
        return {}
    at, count = struct.unpack('>II', bytes(part))
    base, out = off + 8, {}
    for i in range(count):
        h, keys, n, kind, size = struct.unpack_from('>IIHBB', leaf, base + at + 12 * i)
        if (kind, size) != (4, 16):
            raise ValueError('face control of another kind (%d, %d)' % (kind, size))
        out[h] = [struct.unpack_from('>I3f', leaf, base + keys + 16 * j) for j in range(n)]
    return {h: k for h, k in out.items() if k}


def strength(keys, t):
    """a control's strength at the times t: between two keys a line, pulled towards the keys' control points (squad)"""
    k = np.array(keys, float)
    T, V, before, after = k.T
    if len(T) < 2:
        return np.full(len(t), V[0])
    j = np.clip(np.searchsorted(T, t, 'right') - 1, 0, len(T) - 2)
    u = np.clip((t - T[j]) / np.maximum(T[j + 1] - T[j], 1), 0, 1)
    h = 2 * u * (1 - u)
    return (1 - h) * (V[j] + (V[j + 1] - V[j]) * u) + h * (after[j] + (before[j + 1] - after[j]) * u)


def _logs(R):
    """turns -> the vectors they turn about, as long as the angle"""
    a = np.arccos(np.clip((np.einsum('nii->n', R) - 1) / 2, -1, 1))
    s = np.sin(a)
    s[s < 1e-6] = 1
    return np.stack([R[:, 2, 1] - R[:, 1, 2], R[:, 0, 2] - R[:, 2, 0], R[:, 1, 0] - R[:, 0, 1]], 1) / 2 * (a / s)[:, None]


def _turns(w):
    a = np.linalg.norm(w, axis=1)
    x, y, z = (w / np.where(a < 1e-9, 1, a)[:, None]).T
    o = np.zeros(len(w))
    K = np.stack([np.stack([o, -z, y], -1), np.stack([z, o, -x], -1), np.stack([-y, x, o], -1)], -2)
    return np.eye(3) + np.sin(a)[:, None, None] * K + (1 - np.cos(a))[:, None, None] * (K @ K)


class Library:
    """what each of the 61 expressions does to the face bones: {bone: (rest turn, turn vectors, places in cm)}"""

    def __init__(self, blob):
        m = Y.decode(blob, y=blob.index(b'YANM'), sample=False)
        self.bones = {}
        for name in list(face_rig.ID_OF) + [LIP_PARENT]:
            tr = m['tracks'].get(name)
            if tr is None:
                continue
            s = [Y.sample_track(tr, f) for f in range(LIBRARY_FRAMES)]
            if s[0]['rot'] is None:
                continue
            R = _qmats([v['rot'] for v in s])
            p = np.array([v['pos'] for v in s], float) if s[0]['pos'] is not None else np.zeros((LIBRARY_FRAMES, 3))
            self.bones[name] = (R[0], _logs(R @ R[0].T), p - p[0])
        if len(self.bones) < 20:
            raise ValueError('no face library')

    def play(self, ctl, nframes):
        """controls -> {bone: (turns, places in cm)} at 2011's frames"""
        t = 2.0 * np.arange(nframes)
        w = np.zeros((nframes, LIBRARY_FRAMES))
        for h, keys in ctl.items():
            to = EXPRESSIONS.get(h)
            if to is None:
                continue
            s = strength(keys, t) / (FULL_EYES if h in EYES else FULL)
            if isinstance(to, tuple):
                w[:, to[0]] += np.maximum(s, 0)
                w[:, to[1]] += np.maximum(-s, 0)
            else:
                w[:, to] += s
        return {n: (_turns(w @ v) @ R0, w @ p) for n, (R0, v, p) in self.bones.items()}


_libraries = {}


def library(src, svrmod):
    """the expression library from a WWE '13 / 2K14 disc or folder (entrance_port.FolderSource, discfs): the smallest
    character file that has it; None when the source has no character files"""
    import ch_tool
    import svrfmt
    import wwe13_entrance as W
    key = id(src)
    if key in _libraries:
        return _libraries[key][1]
    found = None
    try:
        files = [f for f in src.listdir('pac/ch') if re.match(r'(?i)ch\d+\.pac$', f)]
        if hasattr(src, 'size'):
            files.sort(key=lambda f: src.size('pac/ch/' + f))
    except Exception:   # noqa: BLE001  (a lone entrance file, a disc without the folder)
        files = []
    for f in files[:6]:
        try:
            for (group, _n), b in W.epk8_entries(W.xdec(src.read('pac/ch/' + f), svrmod)).items():
                if group.strip() == 'EMD':
                    kids = dict(svrfmt.pach_read(ch_tool.unpack(b)))
                    if LIBRARY_CHILD in kids:
                        found = Library(ch_tool.unpack(kids[LIBRARY_CHILD]))
                        break
        except (ValueError, IndexError, KeyError, struct.error, OSError, W.ToolMissing):
            continue
        if found:
            break
    _libraries[key] = (src, found)      # (src kept: its id stays its own)
    return found


def has_face(m):
    """does a decoded source motion (yanm_decode.decode) carry the face rig?"""
    return sum(n in m['tracks'] for n in face_rig.ID_OF) >= 20


def _qmats(q):
    x, y, z, w = np.asarray(q, float).T
    return np.stack([np.stack([1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], -1),
                     np.stack([2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], -1),
                     np.stack([2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)], -1)], -2)


def _sampled(tr, nframes):
    """a source track at 2011's frames (every second one of its 60 a second) -> (turns or None, places in cm)"""
    s = [Y.sample_track(tr, 2 * f) for f in range(nframes)]
    R = _qmats([v['rot'] for v in s]) if s[0]['rot'] is not None else None
    p = np.array([v['pos'] for v in s], float) if s[0]['pos'] is not None else np.zeros((nframes, 3))
    return R, p


def tracks(bones, nframes, lip_rest=None):
    """{source bone: (turns or None, places in cm)} -> (turns, shifts) for face_rig.build_track, None when the face
    never moves. lip_rest: the lower lip's place under the jaw in 2011's template, model units (None: not used)"""
    turns, shifts, moves = {}, {}, False
    for name in face_rig.ID_OF:
        if name not in bones:
            continue
        R, p = bones[name]
        if name == LIP:
            if LIP_PARENT in bones:
                T, tp = bones[LIP_PARENT]
                if T is None:
                    T = np.repeat(LIP_PARENT_REST[None], nframes, 0)
            else:
                T, tp = np.repeat(LIP_PARENT_REST[None], nframes, 0), np.zeros((nframes, 3))
            p = tp + np.einsum('nij,nj->ni', T, p)
            if lip_rest is not None:       # (the parent turns about the jaw's joint: the lip goes round with it)
                p = p + np.einsum('nij,j->ni', T @ LIP_PARENT_REST.T - np.eye(3), np.asarray(lip_rest, float) * 10.0)
            R = T @ R if R is not None else None
        elif name not in CHILDREN:
            R, p = (ON_HEAD @ R if R is not None else None), p @ ON_HEAD
        if R is not None:
            out, prev = [], None
            for M in R:
                prev = face_rig.euler(M.tolist(), near=prev)
                out.append(prev)
            turns[name] = out
            c = (np.einsum('ij,nij->n', R[0], R) - 1) / 2
            moves = moves or float(np.arccos(np.clip(c, -1, 1)).max()) > STILL_TURN
        p = p * CM
        if float(np.abs(p).max()) >= 0.5:
            shifts[name] = [tuple(v) for v in p]
            moves = moves or float(np.ptp(p, axis=0).max()) > STILL_SHIFT
        else:                              # (set once: the face before may have left the bone shifted)
            shifts[name] = [(0.0, 0.0, 0.0)] * nframes
    return (turns, shifts) if moves else None


_lip = {}


def lip_rest(game_pac, template='ch104'):
    """the lower lip's place under the jaw in the game's own character file, None without the pac folder"""
    path = os.path.join(game_pac or '', 'ch', template + '.pac')
    if path not in _lip:
        _lip[path] = None
        if game_pac and os.path.isfile(path):
            import ch_tool
            import svrfmt
            import w13_char
            try:
                _, groups = ch_tool.epk8_read(open(path, 'rb').read())
                kids = dict(svrfmt.pach_read(ch_tool.unpack(groups[0][1][0][1])))
                _lip[path] = next(n['t'] for n in w13_char.read13_nodes(ch_tool.unpack(kids[0])) if n['name'] == LIP)
            except (ValueError, OSError, KeyError, IndexError, StopIteration):
                pass
    return _lip[path]


def segment(m, nframes, first_events=b'', lip=None, leaf=None, off=0, lib=None):
    """a decoded source motion -> the y1 stream of a 2011 segment of nframes, None without face motion. leaf, off: its
    record and block there, lib: the Library (WWE '13 / 2K14's expressions)"""
    if nframes < 1:
        return None
    if has_face(m):
        bones = {n: _sampled(m['tracks'][n], nframes) for n in list(face_rig.ID_OF) + [LIP_PARENT] if n in m['tracks']}
    else:
        ctl = controls(leaf, off, m) if lib is not None and leaf is not None else {}
        if not ctl:
            return None
        bones = lib.play(ctl, nframes)
    got = tracks(bones, nframes, lip)
    if got is None:
        return None
    return ymks.build_stream(ymks.make_stream(face_rig.build_track(got[0], got[1], nframes, first_events), nframes))
