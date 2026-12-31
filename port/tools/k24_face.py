#!/usr/bin/env python3
"""WWE 2K24 face motion -> SvR 2011's face track (y1).

2K24 moves a face with shapes; a face clip (a "<body clip>_facial" beside an entrance's body clip, or one of the
418 "face_anim_*" of animbanks/ingame/general_purpose/facial.anims) holds, after its bone tracks (eyes, jaw,
tongue), one CURVE a shape: how far that shape is on, frame by frame. 2011 moves a face with 31 bones.

The bridge is a table made from the maker's own 2K24 files, nothing of it is kept in the tools: for each face unit
(au027_u jaw open, au045_l blink ...) what the 2011 bones must do so the skin moves as the shape moves it. It is
fitted on a 2K24 head that k24_char has given 2011's face bones: least squares over the head's vertices, a shift a
bone, and a turn for the jaw and the two upper lids (which 2011 turns, as its own tracks show).

The clip format (after the header's +0x18 offset): u32 curves, u32 keys in all, three u64 offsets (each from its own
field) to the curve table, the key frames (u16) and the key values (u8); a curve is u16 keys, u8, u8, f32 step,
f32 lowest, u32 CRC-32C of the unit's name in lower case, u32 first key; value = lowest + step * u8.

  k24_face.py clips <2K24 folder> <bank.anims>                       the face clips of a bank
  k24_face.py table <2K24 folder> <character> <attire> <template ch.pac> <out.json>
  k24_face.py sheet <table.json> <bank.anims> <clip index> <template ch.pac> <out.png> [frames]

Not done: the eyes' own turns (2K24's J_Eye bones), the tongue, the corrections for two units together (2K24 works
them out while it plays, they are not in a clip).
"""
import json
import math
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import k24_anim  # noqa: E402
import face_rig  # noqa: E402

JAW = ('d_kuchi', 'd_kuchi_00', 'd_kuchi_01', 'l_kuchi', 'r_kuchi')
RIDGE = 0.2
TABLE_VERSION = 9                                        # (raise when unit_table changes: kept tables are made again)
FACE_IDS = (1000, 1099)                                  # (2011's face motions a move's event plays)
LID_DONOR = 522                                          # (2011's General Entrance: its face tracks show how far a lid turns)
LID_SHUT_FACE = 1002                                     # (2011's face motion "eyes shut and calm")
CALM_FACE = 1000                                         # (2011's face motion "calm": what its other faces are measured from)
POSE_MOST = 1.2                                          # (the most of one of 2011's poses a single 2K24 shape may take)
EYE_UNITS = ('au061', 'au062', 'au063', 'au064')         # (2K24's shapes for where the eye looks)
# (2K24's shapes that round or press the mouth: pucker, funnel, tightener, presser, lips sucked in. They bring the
# mouth's corners together, which a turn about a corner's own joint can hardly do; ROUND_SHARE is the share of them
# that is used - 1 until a game shows them wrong; SVR2011_TEST_K24_ROUND_SHARE sets it for a test kit)
ROUND_UNITS = ('au018', 'au022', 'au023', 'au024', 'au028')
ROUND_SHARE = float(os.environ.get('SVR2011_TEST_K24_ROUND_SHARE', '1.0'))


def curves(d, base):
    """a clip's curves {hash: (key frames, values)} and its frames; {} when it has none"""
    import numpy as np
    a = base + 16
    frames = struct.unpack_from('<H', d, a + 0x26)[0]
    rel = struct.unpack_from('<I', d, a + 0x18)[0]
    if not rel:
        return {}, frames
    hd = a + 0x18 + rel
    n, _keys = struct.unpack_from('<II', d, hd)
    T, K, V = (hd + 8 + 8 * i + struct.unpack_from('<Q', d, hd + 8 + 8 * i)[0] for i in range(3))
    out = {}
    for i in range(n):
        cnt, _a, _b, step, low, h, off = struct.unpack_from('<HBBffII', d, T + 20 * i)
        out[h] = (np.frombuffer(d, '<u2', cnt, K + 2 * off).astype(float),
                  np.frombuffer(d, 'u1', cnt, V + off) * step + low)
    return out, frames


def face_clips(bank):
    """[(clip index, frames, curves that move)] of a bank"""
    out = []
    for i in range(bank.count):
        c, fr = curves(bank.d, bank.offsets[i])
        if c:
            out.append((i, fr, sum(1 for _t, v in c.values() if len(v) and v.max() - v.min() > 1e-3)))
    return out


def k24_char_mouth(P, share):
    import k24_char
    return k24_char._mouth(P, share)


def _share24(V24, fields24, jfit):
    """how far each 2K24 vertex follows the jaw (k24_char.jaw_share)"""
    import numpy as np
    if not jfit or 'au027_u' not in fields24:
        return np.zeros(len(V24))
    r = np.sqrt((V24[:, 1] - jfit[1]) ** 2 + (V24[:, 2] - jfit[2]) ** 2)
    return np.clip(np.linalg.norm(np.asarray(fields24['au027_u'], float), axis=1) / (abs(jfit[0]) * np.maximum(r, 0.3)), 0, 1)


def lid_turns(template):
    """(shut, wide): how far 2011 itself turns an upper lid to shut it and to open it past rest, in radians about
    the model's x - read from the face tracks of the game's own General Entrance beside the template (pac/evt): the
    largest turn each way. None when the tracks are not there."""
    import numpy as np
    import face_tracks
    import w13_char as W
    import ymks
    bank = face_tracks.stock_bank(os.path.dirname(os.path.dirname(os.path.abspath(template))), LID_DONOR)
    if bank is None:
        return None
    c = W.Conv(template)
    names = [n['name'] for n in c.tnodes]
    Wn = []
    for i in range(len(names)):
        M = W.rot(c.tframe[i]['r'])
        Wn.append(M if i == 0 else Wn[c.tframe[i]['parent']] @ M)
    got = []
    for bone in ('l_mabuta', 'r_mabuta'):
        if bone not in names:
            continue
        i = names.index(bone)
        L, Rp = W.rot(c.tframe[i]['r']), Wn[c.tframe[i]['parent']]
        for _x, (data, _fr, _rt) in face_tracks.donor_faces(bank).items():
            for _f, r in ymks.parse_stream(data).records():
                for kind, k, _n, v in face_rig.read_pose(ymks.split_record(r)[1]):
                    if kind == 'turn' and face_rig.IDS[k] == bone:
                        D = Rp @ np.array(face_rig.matrix(v)) @ L.T @ Rp.T      # (the turn from rest, world axes)
                        got.append(math.atan2(D[2, 1] - D[1, 2], D[1, 1] + D[2, 2]))
    if len(got) < 50:
        return None
    lo, hi = min(got), max(got)        # (a blink at its fullest)
    # (a blink in passing stops short of shut - 21 degrees, and on a stock diva a slit stays open: the game's own
    # "eyes shut" face motion, 1002 of pac/m.pac, holds the lid further, at 25)
    try:
        held = []
        i, bone = names.index('l_mabuta'), 'l_mabuta'
        L, Rp = W.rot(c.tframe[i]['r']), Wn[c.tframe[i]['parent']]
        for _f, r in ymks.parse_stream(stock_faces(os.path.dirname(os.path.dirname(os.path.abspath(template))))[LID_SHUT_FACE]).records():
            for kind, k, _n, v in face_rig.read_pose(ymks.split_record(r)[1]):
                if kind == 'turn' and face_rig.IDS[k] == bone:
                    D = Rp @ np.array(face_rig.matrix(v)) @ L.T @ Rp.T
                    held.append(math.atan2(D[2, 1] - D[1, 2], D[1, 1] + D[2, 2]))
        if held and hi < sorted(held)[len(held) // 2] < math.radians(40):
            hi = sorted(held)[len(held) // 2]
    except Exception:  # noqa: BLE001  (no face library: the blink's angle stands)
        pass
    return (float(hi), float(-lo)) if hi > math.radians(8) and lo < 0 else None


def stock_ranges(template):
    """{bone: (largest turn from rest in radians, largest shift in track units, ordinary turn, ordinary shift, the
    turn it is held at, the shift it is held at)} over 2011's own face tracks:
    the General Entrance's beside the template (pac/evt) and the face motions of pac/m.pac. This is how the game's
    makers use the rig - most bones are turned, a few are shifted, some both - and a converted face keeps to it:
    a bone 2011 never shifts is not shifted (it carries its skin flat with it: a nose shifted 1.4 cm up and mouth
    corners 2.5 cm, on a stock diva, run a306f of 30 Dec). None when the tracks are not there."""
    import numpy as np
    import face_tracks
    import ymks
    pac = os.path.dirname(os.path.dirname(os.path.abspath(template)))
    datas = []
    try:
        bank = face_tracks.stock_bank(pac, LID_DONOR)
        if bank is not None:
            datas += [d for d, _fr, _rt in face_tracks.donor_faces(bank).values()]
    except Exception:  # noqa: BLE001
        pass
    try:
        datas += list(stock_faces(pac).values())
    except Exception:  # noqa: BLE001
        pass
    if not datas:
        return None
    rig = Rig(template)
    rest = {n: np.array(face_rig.matrix(rig.rest[n])) for n in rig.bones}
    out = {n: ([], []) for n in rig.bones}
    keys = 0
    for data in datas:
        for _f, r in ymks.parse_stream(data).records():
            for kind, k, _n, v in face_rig.read_pose(ymks.split_record(r)[1]):
                n = face_rig.IDS.get(k)
                if n not in out:
                    continue
                keys += 1
                if kind == 'turn':
                    c = (np.trace(np.array(face_rig.matrix(v)) @ rest[n].T) - 1.0) / 2.0
                    out[n][0].append(math.acos(max(-1.0, min(1.0, float(c)))))
                else:
                    out[n][1].append(float(np.linalg.norm(v)))
    if keys < 500:
        return None
    # (for each of turn and shift: the most the game does - which says whether it uses the bone that way at all -,
    # its ordinary use - the median of its keys: what a bone's work is counted against -, and the high end of its
    # ordinary use - the 90th percentile: where a converted face is held. The most is a scream's, once; a smile held
    # through an entrance at the most drew the mouth's corners up to points - baseline's runs a306x and k24x, 30 Dec)
    res = {}
    for n, (tu, sh) in out.items():
        row = []
        for a in (tu, sh):
            a = np.array(a or [0.0])
            most, hold = float(a.max()), float(np.percentile(a, 90))
            hold = hold if hold > 0.25 * most else most        # (a bone it uses seldom: its few keys are its use)
            row.append((most, max(float(np.median(a)), 0.25 * hold), hold))
        res[n] = (row[0][0], row[1][0], row[0][1], row[1][1], row[0][2], row[1][2])
    return res


def _other_side(name, bone=False):
    """a bone's or a unit's name on the other side of the face; the name itself for one in the middle"""
    if bone:
        return ('r_' if name[0] == 'l' else 'l_') + name[2:] if name[:2] in ('l_', 'r_') else name
    head, _, tail = name.rpartition('_')
    return head + '_' + ('r' if tail[0] == 'l' else 'l') + tail[1:] if head and tail[:1] in ('l', 'r') else name


def mirrored(units):
    """the table with both sides of the face alike: a left unit and its right one are each the mean of itself and
    the other's mirror picture, a unit in the middle the mean of itself and its own. (Fitted apart on a head that is
    not quite even, a smile came out sharper on one side.) x is across the face: a shift's x and a turn's y and z
    change sign."""
    def flip(u):
        return {kind: {_other_side(b, True): [v[0] * sg[0], v[1] * sg[1], v[2] * sg[2]] for b, v in u[kind].items()}
                for kind, sg in (('shift', (-1, 1, 1)), ('turn', (1, -1, -1)))}
    out = {}
    for name, u in units.items():
        o = _other_side(name)
        if o not in units:
            out[name] = u
            continue
        f = flip(units[o])
        new = {}
        for kind, digits in (('shift', 4), ('turn', 5)):
            new[kind] = {}
            for b in sorted(set(u[kind]) | set(f[kind])):
                a, c = u[kind].get(b, [0.0, 0.0, 0.0]), f[kind].get(b, [0.0, 0.0, 0.0])
                new[kind][b] = [round((a[k] + c[k]) / 2.0, digits) for k in range(3)]
        out[name] = new
    return out


def unit_table(src, template):
    """src: k24_char.build(face_only=True). -> {'units': {name: {'shift': {bone: [x y z]}, 'turn': {bone: [x y z]}}},
    'fit': {name: share of the shape's movement the bones give back}}; shifts in model units and turns as a turn
    vector in radians, both in the model's own (world) axes at rest (x across the face, y down, z to the back).

    Turns do not come from the head's own joints (a stock superstar, a 2K24 port and another mod have theirs in
    different places, and each closes its lid or opens its jaw when the bone turns): the jaw's is the turn of the
    jaw's vertices about the hinge 2K24's own jaw-open shape shows; a lid's is 2011's own closing angle (lid_turns:
    read from the game's stock tracks) by how far the unit brings the lid down next to the blink unit. The other bones' turns
    and shifts
    are fitted (least squares) on what is left of the unit once the jaw's turn is taken off."""
    import numpy as np
    V24, _rows, _bones, fields24, jfit, align, (P, up, low, share) = src
    lids_ = lid_turns(template)        # (None: the lids are left alone)
    LID_CLOSED, LID_WIDE = lids_ or (0.0, 0.0)
    # onto the TEMPLATE's own head (a stock superstar's skin and weights): each of its vertices takes the move of the
    # 2K24 vertex lying on it, the two faces laid over each other as k24_char lays them (eyes on eyes, mouth on mouth)
    sc, e24, e11, dz = align
    V24 = np.asarray(V24, float)
    V = np.asarray(P, float)
    nv = len(V)
    # (k24_char lays the eyes' JOINTS on each other, and the template's lids sit a centimetre off their joint: here
    # the upper lids' edges go on each other - where the blink unit moves 2K24's skin, where the template's lid bones
    # hold theirs - and the mouths; depth counts little in the look-up)
    lids11 = [np.array([u.get(n, 0.0) for u in up]) for n in ('l_mabuta', 'r_mabuta')]
    lids24 = [np.linalg.norm(np.asarray(fields24[u], float), axis=1) if u in fields24 else np.zeros(len(V24))
              for u in ('au045_l', 'au045_r')]
    if all((w > 0.5).sum() >= 3 for w in lids11) and all(m.max() > 1e-4 for m in lids24):
        c11 = [V[w > 0.5].mean(0) for w in lids11]
        c24 = [V24[m > 0.3 * m.max()].mean(0) for m in lids24]
        mouth11 = k24_char_mouth(V, np.asarray(share, float))
        mouth24 = k24_char_mouth(V24, _share24(V24, fields24, jfit))
        e11b, e24b = (c11[0] + c11[1]) / 2, (c24[0] + c24[1]) / 2
        sx = abs(c11[0][0] - c11[1][0]) / max(abs(c24[0][0] - c24[1][0]), 1e-6)
        if mouth11 is not None and mouth24 is not None:
            sy = abs(mouth11[1] - e11b[1]) / max(abs(mouth24[1] - e24b[1]), 1e-6)
            sc = np.array([sx, sy, (sx + sy) / 2])
            e24, e11 = e24b, e11b
            dz = float(mouth11[2] - ((mouth24 - e24) * sc + e11)[2]) * 0.5      # (half way between lids and lips)
    lay = lambda X: (np.asarray(X, float) - e24) * sc + e11 + np.array([0.0, 0.0, dz])   # noqa: E731
    A24 = lay(V24)
    DEPTH = np.array([1.0, 1.0, 0.35])
    share = np.asarray(share, float)
    # (a closed mouth's two lips lie on each other: a vertex of the lower lip must take a lower lip's move, so each
    # template vertex looks only among the 2K24 vertices on its own side of the mouth - with the jaw or with the head)
    s24 = _share24(V24, fields24, jfit)
    sides = [np.nonzero(s24 <= 0.5)[0], np.nonzero(s24 > 0.5)[0]]
    near = np.zeros(nv, int)
    for i in range(nv):
        pool = sides[1 if share[i] > 0.5 else 0]
        if not len(pool):
            pool = np.arange(len(V24))
        near[i] = pool[int((((A24[pool] - V[i]) * DEPTH) ** 2).sum(1).argmin())]
    fields = {n: np.asarray(f, float)[near] * sc for n, f in fields24.items()}
    wt = {}
    for v in range(nv):
        for b, w in up[v].items():
            wt.setdefault(b, np.zeros(nv))[v] += w * (1.0 - share[v])
        for b, w in low[v].items():
            wt.setdefault(b, np.zeros(nv))[v] += w * share[v]
    zero = np.zeros(nv)
    jw = sum((wt.get(b, zero) for b in JAW), zero)
    lid = {n: wt.get(n, zero) for n in ('l_mabuta', 'r_mabuta')}
    hinge = lay(np.array([float(np.asarray(V24)[:, 0].mean()), jfit[1], jfit[2]])) if jfit else None
    # (the jaw's rigid part: where 2K24's own jaw-open shape moves most - the chin; lips and cheeks follow by weight)
    jo = np.linalg.norm(np.asarray(fields['au027_u'], float), axis=1) if 'au027_u' in fields else zero
    jv = np.nonzero((jw > 0.6) & (jo >= np.percentile(jo[jo > 0], 85)))[0] if (jo > 0).sum() >= 64 else np.zeros(0, int)
    # The other bones, as 2011 itself uses them (stock_ranges): a turn for the bones its tracks turn, a shift for the
    # ones they shift, fitted on the template's own skin with its own skeleton (Skin: what each small turn or shift
    # does to every vertex, its children with it).
    ranges = stock_ranges(template)
    if not ranges:
        raise ValueError("2011's own face tracks are not beside the template (pac/evt, pac/m.pac)")
    rig = Rig(template)
    skin = Skin(template)
    P11 = skin.P
    onto = np.array([int((((V - q) * DEPTH) ** 2).sum(1).argmin()) for q in P11])     # (the same head, read twice)
    # What the bones are asked to do is put together from 2011's OWN faces: the poses of its face motions (m.pac),
    # each as what it does past the game's calm face, split into the face's left and right half. A smile then moves
    # corner, lip and cheek together the way the game's makers moved them; bones fitted freely, each for itself, drew
    # the mouth's corners up to points where 2011's own smile draws them out (baseline's runs a306x and k24x, 30 Dec).
    # Jaw and lids are done on their own (above and below) and the nose stays the wearer's, so those are left out
    # of the poses.
    OUT = ('l_eye', 'r_eye', 'atama', 'l_mabuta', 'r_mabuta', 'd_kuchi', 'hana')
    names11 = [n for n in rig.bones if n not in OUT and not n.startswith('sita')]

    def world(turns, shifts):
        """a track state -> ({bone: turn vector from rest, world axes}, {bone: shift, world axes, model units})"""
        tw, sw = {}, {}
        for n in names11:
            Rp, L = rig.parent[n], rig.local[n]
            if n in turns:
                D = Rp @ np.array(face_rig.matrix(turns[n])) @ L.T @ Rp.T
                ang = math.acos(max(-1.0, min(1.0, (float(np.trace(D)) - 1.0) / 2.0)))
                ax = np.array([D[2, 1] - D[1, 2], D[0, 2] - D[2, 0], D[1, 0] - D[0, 1]])
                tw[n] = ax / np.linalg.norm(ax) * ang if np.linalg.norm(ax) > 1e-9 and ang < 3.0 else np.zeros(3)
            if n in shifts and face_rig.ID_OF[n] in face_rig.SHIFTED:
                sw[n] = Rp @ (np.array(shifts[n], float) * face_rig.SHIFT_UNIT)
        return tw, sw

    def field_of(tw, sw):
        turns = {n: face_rig.euler((rig.parent[n].T @ _rodrigues(w) @ rig.parent[n] @ rig.local[n]).tolist(), near=rig.rest[n])
                 for n, w in tw.items()}
        shifts = {n: tuple((w @ rig.parent[n]) / face_rig.SHIFT_UNIT) for n, w in sw.items()}
        return skin.field(turns, shifts)
    lib = stock_faces(os.path.dirname(os.path.dirname(os.path.abspath(template))))
    if CALM_FACE not in lib or len(lib) < 8:
        raise ValueError("2011's own face motions are not beside the template (pac/m.pac)")
    calm = [world(t, sh_) for t, sh_ in track_states(lib[CALM_FACE], 2)]
    calm_t = {n: np.median([c[0].get(n, np.zeros(3)) for c in calm], 0) for n in names11}
    calm_s = {n: np.median([c[1].get(n, np.zeros(3)) for c in calm], 0) for n in names11}
    poses, seen = [], []
    for fid in sorted(lib):
        got = []
        for t, sh_ in track_states(lib[fid], 2):
            tw, sw = world(t, sh_)
            dt = {n: tw.get(n, calm_t[n]) - calm_t[n] for n in names11}
            ds = {n: sw.get(n, calm_s[n]) - calm_s[n] for n in names11}
            got.append((dt, ds, field_of(dt, ds)))
        got.sort(key=lambda g: -float((g[2] ** 2).sum()))
        for dt, ds, F in got:          # (its strongest pose, then any that is not close to one already taken)
            size = float((F ** 2).sum())
            if size < 1e-4 or len([1 for g in poses if g[3] == fid]) >= 3:
                break
            if all(float(((F - G) ** 2).sum()) > 0.35 * max(size, float((G ** 2).sum())) for G in seen):
                seen.append(F)
                poses.append((dt, ds, F, fid))
    dofs, cols = [], []
    # (each pose in four parts - left and right, brows and the rest - so that a shape of the mouth does not bring the
    # brows of the game's smile with it, nor a one-sided shape the other side)
    brow = lambda n: 'mayu' in n or 'meziri' in n or n == 'miken'      # noqa: E731
    for dt, ds, _F, fid in poses:
        for side in ('l', 'r'):
            for upper in (True, False):
                part = lambda d: {n: v * (1.0 if n[:2] == side + '_' else 0.0 if n[:2] in ('l_', 'r_') else 0.5)   # noqa: E731
                                  for n, v in d.items() if brow(n) == upper}
                ht, hs = part(dt), part(ds)
                F = field_of(ht, hs)
                if float(np.abs(F).max()) > 1e-3:
                    dofs.append((fid, side, ht, hs))
                    cols.append(F.reshape(-1))
    A_all = np.array(cols).T
    moved = np.abs(A_all).reshape(len(P11), 3, -1).max((1, 2))
    use = np.nonzero(moved > 1e-3)[0]
    rows3 = (3 * use[:, None] + np.arange(3)).reshape(-1)
    A = A_all[rows3]
    AtA = A.T @ A
    AtA_r = AtA + RIDGE * np.eye(A.shape[1]) * np.trace(AtA) / A.shape[1]
    step = 1.0 / float(np.linalg.eigvalsh(AtA_r)[-1])

    def shares(y):
        """how much of each pose: least squares with no share below 0 (a face is not built by taking a smile away
        from a scream) and none above POSE_MOST"""
        Aty, c = A.T @ y, np.zeros(A.shape[1])
        for _ in range(600):
            c = np.clip(c - step * (AtA_r @ c - Aty), 0.0, POSE_MOST)
        return c
    shifted = sorted({n for _f, _s, _t, hs in dofs for n, v in hs.items() if float(np.abs(v).max()) > 1e-6},
                     key=lambda n: face_rig.ID_OF[n])
    turned = sorted({n for _f, _s, ht, _h in dofs for n, v in ht.items() if float(np.abs(v).max()) > 1e-6},
                    key=lambda n: face_rig.ID_OF[n])

    def cross_m(r):   # (rows: the matrix M with M w = w x r)
        M = np.zeros((len(r), 3, 3))
        M[:, 0, 1], M[:, 0, 2] = r[:, 2], -r[:, 1]
        M[:, 1, 0], M[:, 1, 2] = -r[:, 2], r[:, 0]
        M[:, 2, 0], M[:, 2, 1] = r[:, 1], -r[:, 0]
        return M
    Mj = cross_m(V[jv] - hinge) if hinge is not None and len(jv) >= 16 else None

    # (how much of the blink is in a unit: the unit's move laid on the blink unit's own, over the lid's edge - the
    # vertices the blink moves most. A brow that comes down pushes the skin above the lid, not the edge.)
    edge, blink = {}, {}
    for n, u in (('l_mabuta', 'au045_l'), ('r_mabuta', 'au045_r')):
        B = np.asarray(fields[u], float) if u in fields else np.zeros((nv, 3))
        mag = np.linalg.norm(B, axis=1)
        edge[n] = np.nonzero((mag > 0.3 * mag.max()) & (lid[n] > 0.2))[0] if mag.max() > 1e-4 else np.zeros(0, int)
        blink[n] = B[edge[n]]

    def lid_share(f, n):
        den = float((blink[n] ** 2).sum())
        return float((f[edge[n]] * blink[n]).sum()) / den if len(edge[n]) >= 4 and den > 1e-9 else 0.0
    units, fit = {}, {}
    for name in sorted(fields):
        f = np.asarray(fields[name], float)
        if float(np.abs(f).max()) < 1e-4:
            continue
        tu, rest_ = {}, f.copy()
        if Mj is not None:
            w = np.linalg.lstsq(Mj.reshape(-1, 3), f[jv].reshape(-1), rcond=None)[0]
            if float(np.abs(w).max()) > math.radians(0.3):
                tu['d_kuchi'] = [round(float(c), 5) for c in w]
                rest_ -= jw[:, None] * np.cross(w, V - hinge)
        for n in lid:
            # (where the eye looks - au061 to au064 - the lid follows the eyeball in 2K24. The eyes are not moved here,
            # so the lid is not either: looking down held a stock diva's lids half over eyes that looked straight
            # ahead, 40 % of Asuka's entrance - baseline's run a306d of 30 Dec)
            a = 0.0 if name[:5] in EYE_UNITS else LID_CLOSED * lid_share(f, n)
            if True:
                if abs(a) > math.radians(0.5):
                    tu[n] = [round(float(max(-LID_WIDE, min(LID_CLOSED * 1.15, a))), 5), 0.0, 0.0]
        # (what the lid's own turn does to the skin around the eye is taken off too: left in, the brows were turned
        # to follow a blink and held the eye half open)
        target = rest_[onto]
        for n in lid:
            if n in tu and n in rig.bones:
                e = face_rig.euler((rig.parent[n].T @ _rodrigues(np.array(tu[n])) @ rig.parent[n] @ rig.local[n]).tolist(),
                                   near=rig.rest[n])
                target = target - skin.field({n: e}, {})
        y = target[use].reshape(-1)
        x = shares(y)
        sh, by_bone = {}, {}
        for k, (_fid, _side, ht, hs) in enumerate(dofs):
            if x[k] > 1e-4:
                for kind, d in (('turn', ht), ('shift', hs)):
                    for n, v in d.items():
                        by_bone[(n, kind)] = by_bone.get((n, kind), np.zeros(3)) + x[k] * v
        for (n, kind), v in by_bone.items():
            # (one unit alone never asks more of a bone than 2011's own tracks ordinarily do)
            most = ranges[n][4] if kind == 'turn' else ranges[n][5] * face_rig.SHIFT_UNIT
            size = float(np.linalg.norm(v))
            if size > most > 0:
                v = v * (most / size)
            if kind == 'turn' and float(np.abs(v).max()) > math.radians(0.3):
                tu[n] = [round(float(c), 5) for c in v]
            elif kind == 'shift' and float(np.abs(v).max()) > 2e-3:
                sh[n] = [round(float(c), 4) for c in v]
        if sh or tu:
            units[name] = {'shift': sh, 'turn': tu}
            whole = float((y ** 2).sum())
            fit[name] = round(1.0 - float(((A @ x - y) ** 2).sum()) / whole, 3) if whole > 1e-12 else 1.0
    units = mirrored(units)
    return {'units': units, 'fit': fit, 'vertices': int(len(use)), 'bones_shifted': shifted, 'bones_turned': turned,
            'lids': bool(lids_), 'poses': len(poses), 'ranges': {n: [round(float(c), 5) for c in r] for n, r in ranges.items()}}


def _rodrigues(w):
    import numpy as np
    a = float(np.linalg.norm(w))
    if a < 1e-9:
        return np.eye(3)
    k = np.asarray(w, float) / a
    K = np.array([[0, -k[2], k[1]], [k[2], 0, -k[0]], [-k[1], k[0], 0]])
    return np.eye(3) + math.sin(a) * K + (1 - math.cos(a)) * (K @ K)


class Rig:
    """the template's face bones at rest: each one's parent's world turn and its own local turn"""

    def __init__(self, template):
        import numpy as np
        import w13_char as W
        c = W.Conv(template)
        names = [n['name'] for n in c.tnodes]
        Wn = []
        for i in range(len(names)):
            M = W.rot(c.tframe[i]['r'])
            Wn.append(M if i == 0 else Wn[c.tframe[i]['parent']] @ M)
        self.bones = [n for n in face_rig.ID_OF if n in names]
        self.local = {n: W.rot(c.tframe[names.index(n)]['r']) for n in self.bones}
        self.rest = {n: tuple(float(x) for x in c.tframe[names.index(n)]['r']) for n in self.bones}
        self.parent = {n: Wn[c.tframe[names.index(n)]['parent']] for n in self.bones}
        self.np = np


def tracks(table, cv, clip_frames, nframes, rig, gain=1.0):
    """the face track's turns and shifts for a 2011 segment of nframes from a clip's curves (the clip spread over the
    segment) -> (turns {bone: [(x y z) a frame]}, shifts {bone: [(x y z) units a frame]}, units used)"""
    np = rig.np
    by = {k24_anim.track_hash(n): n for n in table['units']}
    at = np.arange(nframes) * (max(clip_frames - 1, 1) / max(nframes - 1, 1))
    on = {}
    for h, (t, v) in cv.items():
        if h in by and len(v) and float(np.abs(v).max()) > 1e-3:
            on[by[h]] = np.clip(np.interp(at, t, v), 0.0, 1.5) * gain * (ROUND_SHARE if by[h][:5] in ROUND_UNITS else 1.0)
    S = {n: np.zeros((nframes, 3)) for n in rig.bones}
    Tn = {n: np.zeros((nframes, 3)) for n in rig.bones}
    for name, w in on.items():
        u = table['units'][name]
        for b, s in u['shift'].items():
            if b in S:
                S[b] += w[:, None] * np.array(s)
        for b, s in u['turn'].items():
            if b in Tn:
                Tn[b] += w[:, None] * np.array(s)
    # (a lid is shut at the turn of the unit that shuts it most; a blink, a squint and a lowered lid at once add up to
    # more - 47 degrees in Asuka's entrance where shut is 21 - and the lid would go on through the cheek)
    for n in ('l_mabuta', 'r_mabuta'):
        if n in Tn:
            most = max([float(np.linalg.norm(u['turn'][n])) for u in table['units'].values() if n in u['turn']] or [0.0])
            size = np.linalg.norm(Tn[n], axis=1)
            Tn[n] *= np.where(size > most, most / np.maximum(size, 1e-9), 1.0)[:, None]
    # (and all the units together never ask more of a bone than 2011's own tracks do)
    ranges = table.get('ranges') or {}
    for n in rig.bones:
        if n in ranges and n not in ('l_mabuta', 'r_mabuta', 'd_kuchi'):
            for M, most in ((Tn[n], ranges[n][4]), (S[n], ranges[n][5] * face_rig.SHIFT_UNIT)):
                size = np.linalg.norm(M, axis=1)
                M *= np.where(size > most, most / np.maximum(size, 1e-9), 1.0)[:, None]
    shifted = set(table.get('bones_shifted') or rig.bones)
    turns, shifts = {}, {}
    for n in rig.bones:
        Rp = rig.parent[n]
        if n in Tn and float(np.abs(Tn[n]).max()) > 1e-4:
            out, prev = [], rig.rest[n]
            for f in range(nframes):
                prev = face_rig.euler((Rp.T @ _rodrigues(Tn[n][f]) @ Rp @ rig.local[n]).tolist(), near=prev)
                out.append(prev)
            turns[n] = out
        else:
            turns[n] = [rig.rest[n]] * nframes      # (every bone is set: a face track leaves what the last motion left)
        loc = (S[n] @ Rp) / face_rig.SHIFT_UNIT     # (rows s -> Rp^T s)
        if n in shifted:        # (only the bones 2011's own tracks shift get a shift key)
            shifts[n] = [tuple(float(x) for x in r) for r in np.round(loc)]
    return turns, shifts, sorted(on)


def segment(table, rig, d, base, nframes, first_events=b''):
    """a face clip (bank bytes, the clip's offset) -> the y1 stream of a 2011 segment of nframes, or None when
    nothing in it moves a bone of the table; also the units it used"""
    import ymks
    cv, frames = curves(d, base)
    if not cv:
        return None, []
    turns, shifts, used = tracks(table, cv, frames, nframes, rig)
    if not used:
        return None, []
    return ymks.build_stream(ymks.make_stream(face_rig.build_track(turns, shifts, nframes, first_events), nframes)), used


# 2K24's moves set a face with the event "PlayFace" (argument Expression: a name, 78 of them in the moves), 2011's with
# the event `10 00 <id>`: one of its own face motions (m.pac MVMT/STAT/99, ids 1000 and up). Which 2011 motion stands
# for which expression is a choice made by looking at both (pictures of 2011's on the stock head, 29 Dec 2026):
# 1000 calm, 1001 lips apart, 1002 eyes shut and calm, 1003 teeth clenched in anger, 1011 gritted teeth in pain,
# 1012 teeth bared, 1013 a small open mouth (effort), 1020 / 1022 / 1024 a scream with the eyes shut (long / long /
# short), 1023 a shout with the eyes open, 1026 a hard stare, 1027 eyes wide and mouth open, 1028 eyes shut and mouth
# open (spent), 1040 a laugh, 1054 a smile. The first rule whose words are all in the name wins.
FACE_RULES = (
    (('custom',), None),
    (('pain', 'hit', 'heavy'), 1020), (('pain', 'hit'), 1024), (('pain', 'large', 'yell'), 1020),
    (('pain', 'extreme'), 1022), (('pain', 'yell'), 1020), (('pain', 'scream'), 1022),
    (('pain', 'clench'), 1011), (('gritting',), 1011), (('pain', 'submission', 'passout'), 1028),
    (('pain', 'submission'), 1012), (('pain', 'wince'), 1012), (('breathe', 'pain'), 1028), (('pain',), 1012),
    (('dazed',), 1028), (('tired',), 1028), (('passout',), 1028),
    (('clench', 'eyesclosed'), 1011), (('clench',), 1003), (('grimace',), 1003), (('bite',), 1003),
    (('roar',), 1023), (('scream',), 1023), (('yell', 'short'), 1013), (('yell',), 1023), (('shout',), 1023),
    (('woooo',), 1023), (('surprise',), 1027), (('fear',), 1027), (('scared',), 1027),
    (('laugh',), 1040), (('smile',), 1054), (('happy',), 1054), (('excited',), 1054),
    (('lifting',), 1013), (('carrying',), 1013), (('labored',), 1011), (('exhale',), 1001),
    (('eyesclosed',), 1002), (('breathe',), 1001), (('talk',), 1001),
    (('angry',), 1026), (('aggressive',), 1026), (('annoyed',), 1026), (('determined',), 1026),
    (('stare',), 1000), (('neutral',), 1000), (('smirk',), 1000), (('smug',), 1000), (('serious',), 1000),
)


def stock_face(expression):
    """the 2011 face motion for a 2K24 expression name (None: no event; an unknown name: calm)"""
    n = (expression or '').lower()
    for words, face in FACE_RULES:
        if all(w in n for w in words):
            return face
    return 1000


class Skin:
    """the template's face skin, to see what a face pose does to it: field(turns, shifts) -> each vertex's move"""

    def __init__(self, template):
        import numpy as np
        import w13_char as W
        c = W.Conv(template)
        self.np, self.W, self.c = np, W, c
        self.names = [n['name'] for n in c.tnodes]
        a, z = self.names.index('atama'), self.names.index('onaka')
        P, Wt = [], []
        for s in c.body.meshes:
            if s.shader == 'yReflect':
                continue   # (the eyeballs)
            nw, flat = len(s.weights), [x for blk in s.weights for x in blk]
            for v in range(len(s.verts)):
                row = np.zeros(len(self.names))
                for j in range(nw):
                    b, w = flat[v * nw + j][0][0], flat[v * nw + j][1]
                    if b != 255 and w > 0:
                        row[s.palette[b] - 1] += w
                if row[a + 1:z].sum() > 0.3:     # (skin a face bone holds)
                    P.append(s.verts[v][:3])
                    Wt.append(row)
        self.P, self.Wt = np.array(P, float), np.array(Wt)
        self.used = [int(i) for i in np.nonzero(self.Wt.sum(0))[0]]
        self.rest = self._worlds({}, {})
        self.inv = [np.linalg.inv(M) for M in self.rest]

    def _worlds(self, turns, shifts):
        np, out = self.np, []
        for i, n in enumerate(self.c.tnodes):
            fr, M = self.c.tframe[i], np.eye(4)
            M[:3, :3] = np.array(face_rig.matrix(turns[n['name']])) if n['name'] in turns else self.W.rot(fr['r'])
            M[:3, 3] = np.array(n['t'], float) + (np.array(shifts[n['name']], float) * face_rig.SHIFT_UNIT if n['name'] in shifts else 0)
            out.append(M if i == 0 else out[fr['parent']] @ M)
        return out

    def field(self, turns, shifts):
        np = self.np
        Wn = self._worlds(turns, shifts)
        Ph = np.c_[self.P, np.ones(len(self.P))]
        Q = np.zeros((len(self.P), 3))
        for b in self.used:
            Q += self.Wt[:, b:b + 1] * (Ph @ (Wn[b] @ self.inv[b]).T)[:, :3]
        return Q - self.P


def track_states(data, step=4):
    """a y1 track's poses every `step` frames: [(turns {bone: xyz}, shifts {bone: xyz})], each key taken as reached
    when it is written (no blending: for a look at the whole motion, not for one frame)"""
    import ymks
    turns, shifts, out, nxt = {}, {}, [], 0
    for f, r in ymks.parse_stream(data).records():
        while nxt < f:
            if turns or shifts:
                out.append((dict(turns), dict(shifts)))
            nxt += step
        for kind, k, _n, v in face_rig.read_pose(ymks.split_record(r)[1]):
            if not face_rig.IDS[k].startswith('sita'):
                (turns if kind == 'turn' else shifts)[face_rig.IDS[k]] = v
    out.append((dict(turns), dict(shifts)))
    return out


def stock_faces(game_pac):
    """2011's own face motions {id: track bytes} (m.pac MVMT/STAT/99, the hand poses' library: ids 1000 and up, the
    first variant of each) - what a move's event `10 00 <id>` plays"""
    import svrfmt
    import ymks
    out = {}
    d = open(os.path.join(game_pac, 'm.pac'), 'rb').read()
    _h, groups, _t = svrfmt.epac_read(d)
    for ty, es in groups:
        if ty != b'MVMT':
            continue
        for n, b in es:
            if n.strip() != b'STAT':
                continue
            b = svrfmt.bpe_decode(b) if b[:4] == b'BPE ' else b
            lib = dict(svrfmt.pach_read(b))[99]
            lib = svrfmt.bpe_decode(lib) if lib[:4] == b'BPE ' else lib
            for e in ymks.read_bank(lib).entries:
                if FACE_IDS[0] <= e['id'] <= FACE_IDS[1] and e['data'] and e['x'] == 0 and e['y'] == 0:
                    out.setdefault(e['id'], e['data'])
    return out


def look(skin, states):
    """what a face motion looks like as numbers: the skin's mean move over the motion, and its largest"""
    np = skin.np
    F = np.array([skin.field(t, s) for t, s in states])
    return np.concatenate([F.mean(0).reshape(-1), 0.5 * F[np.linalg.norm(F, axis=2).sum(1).argmax()].reshape(-1)])


def expression_map(table, rig, skin, bank, names, game_pac):
    """{2K24 expression clip name: 2011 face motion id}: for each of facial.anims' clips (names: {clip index: name})
    the stock face motion whose look on the template's skin is nearest"""
    np = skin.np
    stock = {i: look(skin, track_states(d)) for i, d in stock_faces(game_pac).items()}
    ids = sorted(stock)
    S = np.array([stock[i] for i in ids])
    out = {}
    for i, name in sorted(names.items()):
        cv, frames = curves(bank.d, bank.offsets[i])
        if not cv:
            continue
        nf = max(2, (frames + 1) // 2)
        turns, shifts, used = tracks(table, cv, frames, nf, rig)
        if not used:
            continue
        st = [({b: v[f] for b, v in turns.items()}, {b: v[f] for b, v in shifts.items()}) for f in range(0, nf, max(1, nf // 12))]
        v = look(skin, st)
        out[name] = ids[int(((S - v) ** 2).sum(1).argmin())]
    return out


_tables = {}


def table_for(game, template, cache=None, progress=None):
    """the unit table from the maker's own 2K24 folder: fitted on the first character whose head can be laid over the
    template's (kept in `cache`, a folder, under the game's archives' names, sizes and dates and the template's)"""
    import hashlib
    import tempfile
    key = (os.path.abspath(game), os.path.abspath(template))
    if key in _tables:
        return _tables[key]
    kept = None
    if cache:
        mark = [(f, os.path.getsize(os.path.join(game, f)), int(os.path.getmtime(os.path.join(game, f))))
                for f in sorted(os.listdir(game)) if f.lower().endswith('.cak')]
        mark.append((os.path.getsize(template), TABLE_VERSION))
        kept = os.path.join(cache, 'k24_face_units_%s.json' % hashlib.sha1(repr(mark).encode()).hexdigest()[:12])
        if os.path.isfile(kept):
            try:
                _tables[key] = json.load(open(kept))
                return _tables[key]
            except (OSError, ValueError):
                pass
    import k24_cak
    import k24_char
    people = {}
    for f in sorted(os.listdir(game)):
        if not f.lower().endswith('.cak'):
            continue
        c = k24_cak.Cak(os.path.join(game, f))
        for e in c.find('characters/'):
            q = e.path.lower().split('/')
            if len(q) >= 4 and q[-1].endswith('_attire.mdl'):
                people.setdefault(q[1], set()).add(q[2])
            elif len(q) >= 4 and q[2] == 'basemodel' and q[-1] == 'basemodel.mdl':
                people.setdefault(q[1], set()).add('')
        c.close()
    last = None
    tried = 0
    for who in sorted(people):
        attires = sorted(x for x in people[who] if x)
        if '' not in people[who] or not attires:
            continue
        tried += 1
        if tried > 6:
            break
        if progress:
            progress(0, 1, 'Reading how 2K24 moves a face')
        try:
            with tempfile.TemporaryDirectory() as tmp:
                src = k24_char.build(game, who, attires[0], tmp, template, face_only=True)
            if src is None or src[5] is None or src[4] is None:
                continue
            t = unit_table(src, template)
        except Exception as e:   # noqa: BLE001  (a character stored another way: the next one)
            last = e
            continue
        if len(t['units']) >= 40:
            t['from'] = who
            _tables[key] = t
            if kept:
                try:
                    os.makedirs(cache, exist_ok=True)
                    json.dump(t, open(kept, 'w'))
                except OSError:
                    pass
            return t
    raise ValueError("no 2K24 head could be read for the face table%s" % (' (%s)' % last if last else ''))


def main(a):
    if len(a) == 3 and a[0] == 'clips':
        bank = k24_anim.Bank(open(a[2], 'rb').read())
        for i, fr, mv in face_clips(bank):
            print('%d|%d frames|%d curves move' % (i, fr, mv))
        return
    if len(a) == 6 and a[0] == 'table':
        import tempfile
        import k24_char
        with tempfile.TemporaryDirectory() as tmp:
            src = k24_char.build(a[1], a[2], a[3], tmp, a[4], face_only=True)
        if src is None:
            sys.exit("this head could not be laid over the template's: no table")
        t = unit_table(src, a[4])
        json.dump(t, open(a[5], 'w'))
        good = sorted(t['fit'].items(), key=lambda kv: kv[1])
        print('%d units from %d vertices; the bones give back at least half of %d; worst %s; best %s' % (
            len(t['units']), t['vertices'], sum(1 for _n, f in good if f >= 0.5),
            ', '.join('%s %.2f' % kv for kv in good[:5]), ', '.join('%s %.2f' % kv for kv in good[-5:])))
        return
    sys.exit(__doc__)


if __name__ == '__main__':
    main(sys.argv[1:])
