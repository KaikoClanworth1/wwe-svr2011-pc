#!/usr/bin/env python3
"""WWE 2K24 body clips -> SvR 2011 body keys (the 21 motion bones of ymks.py), with an offline preview.

The rule is w13_retarget's: a bone keeps its own turn from the rest pose, R11 = M x R24 x C with
C = R24rest'^T x R11rest (docs/K24_FORMATS.md has what is measured):

1. Each person is taken in the pair's shared frame: (J_anim_origin's world transform)^-1 x his pose. That
   transform is the same on every frame of a clip.
2. 2K24's rest pose is the bone table of a model file (--bind <a .mdl>; k24_anim.mdl_bones): arms out, upright,
   left +x, up -y, front -z, as 2011's. The legs, which a base model lacks, come from skel_*.jsfb (they agree
   where both have a bone). skel_*.jsfb alone is NOT used: its arm bones are another pose.
3. The two rest poses are not the same pose (2K24's elbows are 20 degrees bent, its arms slope differently), so
   each 2K24 rest bone is first turned the shortest way onto the direction of 2011's rest bone (R24rest'). A
   straight arm then stays straight and the roll about the bone is the bone's own.
4. The pelvis sits at M x (scale x J_Hips); M puts the first person's start at the origin facing -z (2011's
   front); scale = 0.1 (cm -> 10 cm units) x the leg length ratio of the two skeletons.
5. The 2011 angles come from w13_retarget.Retarget.solve (parents first, each bone's own axes).
Keys are 30 a second: 2K24 frame 2k is key k.

  k24_retarget.py preview <bank.anims> <ratanim.adefs> <skel.jsfb> <out.png> <clip> [second clip of the pair]
                  --bind <model.mdl> [--end <2K24 frame>]
  k24_retarget.py write <bank.anims> <ratanim.adefs> <skel.jsfb> <mod folder> <clip> --bind <model.mdl>
                  --id <2011 motion id> --hit <2K24 frame of the hit> --end <2K24 frame> --game <SvR 2011 folder>
  k24_retarget.py pair <bank.anims> <ratanim.adefs> <skel.jsfb> <mod folder> <attacker's clip> <victim's clip>
                  --bind <model.mdl> --id <2011 two-person motion id> --start <2K24 frame of the contact>
                  --end <2K24 frame> --game <SvR 2011 folder> [--events-type <weapon type, default 3>]
write also takes: --start <2K24 frame> (the motion begins there), --travel <2K24 frame> (a running clip: the way
gone by that frame is the front), --hand-at <weapon type> (a pick-up: our right hand's first key lands where that
type's motion has its hands), --end-turn (write and pair: the end event gets our last key's turn),
--gap <units> (pair, a standing hit: the distance the game slides the two bases to; see write_pair),
--events-type <type> (the body track's events from that type's motion), --right-hand <pose id | 2k24 | none>
(2k24: the right hand's pose events come from the clip's own finger bones - the nearest of 2011's hand shapes, a
new one only where 2K24's fingers move; none: no right-hand events), --hand-every <keys> (with 2k24: the pose in
force is asked again every so many keys).
write makes one of a weapon mod's own motions (k24_weapon_motions.py): the body track from the clip, with the
events of the like= weapon's own motion of that id (from the player's m.pac) moved in time - its hit window's
start goes to --hit, its last key to ours - and that motion's other tracks (the weapon's) moved the same way.
The preview draws the right hand's weapon line twice: green where 2K24's hand points it, black where the solved
2011 hand does. They should lie on each other.
"""
import math
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import k24_anim  # noqa: E402
import ymks  # noqa: E402

# 2011 motion bone <- 2K24 joint
MAP = {'root': 'J_Hips', 'koshi': 'J_Spine1', 'mune': 'J_Chest', 'kubi': 'J_Neck', 'atama': 'J_Head',
       'l_sakotsu': 'J_Clavicle_L', 'l_ninoude': 'J_Shoulder_L', 'l_kote': 'J_Elbow_L', 'l_te': 'J_Wrist_L',
       'r_sakotsu': 'J_Clavicle_R', 'r_ninoude': 'J_Shoulder_R', 'r_kote': 'J_Elbow_R', 'r_te': 'J_Wrist_R',
       'l_momo': 'J_Leg_L', 'l_sune': 'J_Knee_L', 'l_ashi': 'J_Foot_L', 'l_tsumasaki': 'J_Toe_L',
       'r_momo': 'J_Leg_R', 'r_sune': 'J_Knee_R', 'r_ashi': 'J_Foot_R', 'r_tsumasaki': 'J_Toe_R'}
# the joint a bone points at
CHILD = {'koshi': 'mune', 'kubi': 'atama', 'l_sakotsu': 'l_ninoude', 'l_ninoude': 'l_kote', 'l_kote': 'l_te',
         'r_sakotsu': 'r_ninoude', 'r_ninoude': 'r_kote', 'r_kote': 'r_te', 'l_momo': 'l_sune', 'l_sune': 'l_ashi',
         'l_ashi': 'l_tsumasaki', 'r_momo': 'r_sune', 'r_sune': 'r_ashi', 'r_ashi': 'r_tsumasaki'}
# two directions: (left joint, right joint, up from, up to)
TWO = {'root': ('l_momo', 'r_momo', 'root', 'koshi'), 'mune': ('l_ninoude', 'r_ninoude', 'mune', 'kubi')}
ENDS = {'atama': 'kubi', 'l_te': 'l_kote', 'r_te': 'r_kote', 'l_tsumasaki': 'l_ashi', 'r_tsumasaki': 'r_ashi'}


def qmat(q):
    w, x, y, z = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def unit(v):
    n = np.linalg.norm(v)
    return v / n if n > 1e-9 else v


def shortest(a, b):
    """The rotation matrix that turns unit a onto unit b the shortest way."""
    v = np.cross(a, b)
    c = float(np.dot(a, b))
    if c < -0.999999:
        p = unit(np.cross(a, [1.0, 0, 0]) if abs(a[0]) < 0.9 else np.cross(a, [0, 1.0, 0]))
        return 2 * np.outer(p, p) - np.eye(3)
    K = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
    return np.eye(3) + K + K @ K / (1 + c)


def frame2(side, up):
    """An orthonormal frame from a sideways and an up direction (columns: side, up', forward)."""
    s = unit(side)
    u = unit(up - s * np.dot(up, s))
    return np.stack([s, u, np.cross(s, u)], axis=1)


class Source:
    """A 2K24 skeleton and one bank; poses in each clip's shared frame; the rest pose."""

    def __init__(self, skel_data, bank_data, model_data=None):
        self.bones = k24_anim.load_skeleton(skel_data)
        self.ix = {b.name: i for i, b in enumerate(self.bones)}
        self.bank = k24_anim.Bank(bank_data) if bank_data else None
        # rest pose: the skeleton file's, its base turn left out (clips have it as no turn), with the model's
        # bone table over it where the model has the bone
        over = {n: (t, q) for n, _p, t, q in (k24_anim.mdl_bones(model_data) if model_data else [])}
        self.bind_from_model = sorted(set(over) & set(self.ix))
        P, R = [], []
        for b in self.bones:
            t, q = over.get(b.name, (b.t, b.q))
            if b.name in ('base', 'vector'):
                t, q = (0.0, 0.0, 0.0), (1.0, 0.0, 0.0, 0.0)
            L = qmat(q)
            if b.parent >= 0:
                P.append(P[b.parent] + R[b.parent] @ np.array(t))
                R.append(R[b.parent] @ L)
            else:
                P.append(np.array(t, float))
                R.append(L)
        self.bindP, self.bindR = np.array(P), np.array(R)

    def pose(self, clip, frame):
        """-> (positions [n, 3], rotations [n, 3, 3]) in the frame the people of a motion share: J_anim_origin's where the
        clip moves that joint (73 tracks: weapons, newer moves), else the base's (25 or 63 tracks: the moves 2K24 has from
        older games). Measured: hands reach the other person that way."""
        pos, rot = k24_anim.pose(self.bones, clip, frame)
        P = np.array(pos)
        R = np.array([qmat(q) for q in rot])
        o = self.ix['J_anim_origin' if any(t.hash == k24_anim.ORIGIN for t in clip.tracks) else 'base']
        Ro, po = R[o], P[o]
        return (P - po) @ Ro, np.einsum('ji,njk->nik', Ro, R)     # Ro^T (P - po), Ro^T R

    def leg(self):
        b = self.bones
        return sum(np.linalg.norm(b[self.ix[n]].t) for n in ('J_Knee_L', 'J_Foot_L'))


class Target:
    def __init__(self):
        from w13_retarget import Retarget, Skel11
        self.S = Skel11('rest')
        self.rt = Retarget.__new__(Retarget)        # its solver only: no WWE '13 pose needed
        self.rt.s11, self.rt.twist = self.S, True
        self.rt.targets = lambda t: t
        self.rest = self.S.pose((0.0, 0.0, 0.0), [[0, 0, 0]] * 21)
        self.C = None
        self.scale = 0.1

    def leg(self):
        p = [self.rest[self.S.idx[n]][:3, 3] for n in ('l_momo', 'l_sune', 'l_ashi')]
        return np.linalg.norm(p[1] - p[0]) + np.linalg.norm(p[2] - p[1])

    def calibrate(self, src):
        """The fixed turn per bone from the two rest poses."""
        S = self.S
        self.scale = 0.1 * self.leg() / (0.1 * src.leg())
        j = {b: src.ix[s] for b, s in MAP.items()}
        P, R = src.bindP, src.bindR
        r11 = {b: S.Wbind[S.idx[b]][:3, :3] for b in MAP}
        p11 = {b: S.Wbind[S.idx[b]][:3, 3] for b in MAP}
        self.C, self.rest_turn = {}, {}
        for b in sorted(MAP, key=lambda x: x in ENDS):
            Q = np.eye(3)
            if b in CHILD:
                c = CHILD[b]
                Q = shortest(unit(P[j[c]] - P[j[b]]), unit(p11[c] - p11[b]))
            elif b in ENDS:
                Q = self.rest_turn[ENDS[b]]          # an end bone goes with the bone it hangs on
            self.rest_turn[b] = Q
            self.C[b] = (Q @ R[j[b]]).T @ r11[b]
        self.j = j
        # how far the two rest poses are apart, bone by bone (degrees): a large number = not the same pose
        return {b: math.degrees(math.acos(max(-1.0, min(1.0, (np.trace(self.rest_turn[b]) - 1) / 2)))) for b in MAP}

    def start(self, P, R):
        """M (rotation about the vertical, translation): the person at the origin facing -z."""
        j = self.j
        side = P[j['l_momo']] - P[j['r_momo']]
        side[1] = 0
        up = np.array([0.0, -1.0, 0.0])
        G = frame2(np.array([1.0, 0, 0]), up) @ frame2(side, up).T
        h = self.scale * (G @ P[j['root']])
        return G, np.array([-h[0], 0.0, -h[2]])

    def solve(self, P, R, M):
        """One pose -> (root raw, ang [21][3], the wanted joint positions {bone: xyz})."""
        G, t = M
        S = self.S
        want = {b: G @ (self.scale * P[self.j[b]]) + t for b in MAP}
        tg = {S.idx[b]: (G @ R[self.j[b]] @ self.C[b], want[b]) for b in MAP}
        root, ang = self.rt.solve(tg)
        self.last_targets = {b: tg[S.idx[b]][0] for b in MAP}
        return root, ang, want

    def joints(self, root, ang):
        W = self.S.pose(root, ang)
        return {n['name']: W[i][:3, 3] for i, n in enumerate(self.S.nodes)}, W


WEAPON = np.array([-2.3, 0.0, 0.0])      # the weapon's line in the 2K24 hand's own frame: 23 cm toward -x (2011 units)


def convert(src, tgt, clip, M=None, end=None):
    """A clip -> (keys [(root, ang)] at 30 a second, M, per key: joint errors in 2011 units, the right hand's
    turn error in degrees, and the weapon line where 2K24's hand points it and where the solved hand does)."""
    last = clip.frames - 1 if end is None else min(end, clip.frames - 1)
    keys, errs = [], []
    S = tgt.S
    for f in range(0, last + 1, 2):
        P, R = src.pose(clip, f)
        if M is None:
            M = tgt.start(P, R)
        root, ang, want = tgt.solve(P, R, M)
        got, W = tgt.joints(root, ang)
        e = {b: float(np.linalg.norm(got[b] - want[b])) for b in ('l_te', 'r_te', 'l_ashi', 'r_ashi', 'atama')}
        for hand in ('r_te', 'l_te'):
            Rw, Rg = tgt.last_targets[hand], W[S.idx[hand]][:3, :3]
            e[hand + '_turn'] = math.degrees(math.acos(max(-1.0, min(1.0, (np.trace(Rw.T @ Rg) - 1) / 2))))
        Rw, Rg = tgt.last_targets['r_te'], W[S.idx['r_te']][:3, :3]
        local = tgt.C['r_te'].T @ WEAPON          # the line in the 2011 hand's frame
        e['weapon'] = (want['r_te'], want['r_te'] + Rw @ local, got['r_te'], got['r_te'] + Rg @ local)
        G, t = M
        e['source'] = (tgt.scale * P) @ G.T + t          # 2K24's own joints, in 2011's frame and units
        errs.append(e)
        keys.append((root, ang))
    return keys, M, errs


def preview(tgt, people, out, title, weapon=None, source=None, src=None):
    """Stick figures of the solved 2011 keys (person 0 black, 1 red): front row and side row."""
    from PIL import Image, ImageDraw
    S = tgt.S
    n = max(len(k) for k in people)
    F = min(8, n)
    fr = [round(i * (n - 1) / max(1, F - 1)) for i in range(F)]
    cw, ch, sc = 220, 250, 9.0
    rows = 4 if source else 2
    img = Image.new('RGB', (cw * F, ch * rows + 16), 'white')
    dr = ImageDraw.Draw(img)
    dr.text((4, 2), title, fill='black')
    floor = max(float(tgt.joints(*people[0][0])[0][b][1]) for b in ('l_tsumasaki', 'r_tsumasaki'))
    cols = ((0, 0, 0), (210, 0, 0))
    for jx, f in enumerate(fr):
        for row in range(rows):
            hx = (0, 2)[row % 2]
            own = bool(source) and row < 2          # the top two rows: 2K24's own skeleton
            ox, oy = cw * jx + cw // 2, 16 + ch * row + ch - 24
            dr.line([(cw * jx + 4, oy), (cw * jx + cw - 4, oy)], fill=(190, 190, 190))
            dr.text((cw * jx + 4, 18 + ch * row), '%s %s key %d' % ('2K24' if own else '2011', ('front', 'side')[row % 2], f),
                    fill=(90, 90, 90))
            for y, keys in enumerate(people):
                if own:
                    P = source[y][min(f, len(source[y]) - 1)]
                    for i, b in enumerate(src.bones):
                        pa = src.bones[b.parent].name if b.parent >= 0 else ''
                        if b.name.startswith('J_') and pa.startswith('J_') and pa not in ('J_Root', 'J_anim_origin') \
                                and 'F' not in b.name[-5:-2]:
                            a, c = P[i], P[b.parent]
                            dr.line([(ox + a[hx] * sc, oy + (a[1] - floor) * sc), (ox + c[hx] * sc, oy + (c[1] - floor) * sc)],
                                    fill=cols[y], width=2)
                    continue
                _, W = tgt.joints(*keys[min(f, len(keys) - 1)])
                for i, nd in enumerate(S.nodes):
                    if nd['parent'] >= 0:
                        a, c = W[i][:3, 3], W[nd['parent']][:3, 3]
                        dr.line([(ox + a[hx] * sc, oy + (a[1] - floor) * sc), (ox + c[hx] * sc, oy + (c[1] - floor) * sc)],
                                fill=cols[y], width=2)
            if weapon and not own:
                a, b, c, d = weapon[min(f, len(weapon) - 1)]
                for (u, v), col, wd in (((a, b), (0, 170, 0), 4), ((c, d), (0, 0, 0), 2)):
                    dr.line([(ox + u[hx] * sc, oy + (u[1] - floor) * sc), (ox + v[hx] * sc, oy + (v[1] - floor) * sc)],
                            fill=col, width=wd)
    img.save(out)


def time_map(stock_hit, stock_last, hit, last):
    """A stock key's frame -> ours: the hit window's start lands on our hit, the last key on our last."""
    def tm(f):
        if stock_hit <= 0 or f <= stock_hit:
            return int(round(f * hit / stock_hit)) if stock_hit > 0 else min(f, last)
        return hit + int(round((f - stock_hit) * (last - hit) / max(1, stock_last - stock_hit)))
    return tm


def hand_events(b, attacker, right_pose):
    """One event of another weapon type's body track, for ours: the left hand's pose becomes the ring idle hand
    (the steel chair is held in both), the right hand's `right_pose` if one is asked for."""
    b = bytes(b)
    if attacker and b[0] == 0x15 and b[1] == 1:
        return b[:2] + bytes([10, 0]) + b[4:]
    if attacker and right_pose is not None and b[0] == 0x15 and b[1] == 2:
        return b[:2] + bytes([right_pose & 0xFF, right_pose >> 8]) + b[4:]
    return b


def first_hit(body, weapon_data):
    """The key a motion's hit window opens on: op 87 in the body track, else in its weapon track."""
    f = next((k['frame'] for k in body if any(b[0] == 0x57 for b in k['events'])), 0)
    if f or weapon_data is None:
        return f
    for g, r in ymks.parse_stream(weapon_data).records():
        ev = ymks.split_record(r)[0]
        if ev and 0x57 in ev:
            return g
    return 0


def travel_frame(src, tgt, clip, frame):
    """M for a clip whose person runs: at the origin on the first frame, and the way he has gone by 2K24 frame
    `frame` is 2011's front (-z). The hips of a running first frame are not the way he runs (measured: the
    microphone's running miss runs 45 degrees off its first frame's hips)."""
    G, t = tgt.start(*src.pose(clip, 0))
    P, _ = src.pose(clip, min(frame, clip.frames - 1))
    d = G @ (tgt.scale * P[tgt.j['root']]) + t
    n = math.hypot(d[0], d[2])
    if n < 1.0:
        raise ValueError('the person has gone %.2f units by frame %d: too little to take a heading from' % (n, frame))
    c, s = -d[2] / n, d[0] / n
    Rm = np.array([[c, 0.0, s], [0.0, 1.0, 0.0], [-s, 0.0, c]])
    return Rm @ G, Rm @ t


def end_turn(events, keys):
    """The motion's end event (op 82, `52 llhh`) is given our last key's turn of the root about the vertical,
    65536 a turn. Measured on 2011's own motions: the number is the root's turn on the last key (type 58's
    15111: 114.8 against 114.6 degrees, its 15110: -9.7 / -9.7, the kendo stick's 15121 victim: 180 / 177.7).
    What the game does with it is not traced; taken to be the turn the person keeps when the motion ends."""
    v = int(round(keys[-1][1][0][0])) & 0xFFFF
    n = 0
    for f in events:
        for i, b in enumerate(events[f]):
            if b[0] == 0x52 and len(b) == 3:
                events[f][i] = bytes([0x52, v & 0xFF, v >> 8])
                n += 1
    return n, (v - 65536 if v >= 32768 else v) * 360.0 / 65536


def stock_hands(game, wtype, mid):
    """Where type `wtype`'s motion `mid` has the two hands' middle on its first key (2011 units, x and z)."""
    import k24_weapon_motions as KM
    T, ents = KM.base_keys(game, wtype)
    e = [e for e in ents if e['id'] == mid and e['x'] == wtype and e['y'] == 0][0]
    k = [k for k in ymks.body_keys(e['data'], T) if k['has_pose']][0]
    j, _ = Target().joints(k['root'], [[k['bones'][i].get(a, 0) for a in 'xyz'] for i in range(21)])
    m = (j['r_te'] + j['l_te']) / 2
    return float(m[0]), float(m[2])


def write_motion(src, tgt, clip, mod_dir, game, mid, hit_frame, end, ev_type=None, right_pose=None,
                 start=0, travel=None, turn=False, hand_at=None, hand=None, hand_every=0):
    """-> lines of what was written. Body track y 0 from the clip; every other track of the like's motion `mid`
    with its records moved in time."""
    import k24_weapon_motions as KM
    from w13_retarget import body_track
    keys, M, errs = convert(src, tgt, clip, travel_frame(src, tgt, clip, travel) if travel else None, end)
    keys, errs = keys[start // 2:], errs[start // 2:]
    hit_frame = max(0, hit_frame - start)
    last, hit = len(keys) - 1, min(hit_frame // 2, len(keys) - 1)
    wtype = KM.weapon_type(game, int(KM.manifest(mod_dir)['like']))
    moved = None
    if hand_at is not None:
        # (a pick-up: 2011's starts bent over the weapon, and the game has put the person so that the weapon lies
        # under the hands of ITS first key. Our right hand's first key goes there.)
        hx, hz = stock_hands(game, hand_at, mid)
        g = tgt.joints(*keys[0])[0]['r_te']
        moved = (hx - float(g[0]), hz - float(g[2]))
        keys = [((r[0] + moved[0] / ymks.ROOT_UNIT, r[1], r[2] + moved[1] / ymks.ROOT_UNIT), a) for r, a in keys]
    T, ents = KM.base_keys(game, wtype)
    base = {e['y']: e for e in ents if e['id'] == mid and e['x'] == wtype}
    if 0 not in base:
        raise ValueError('the like\'s type %d has no motion %d: a weapon mod can only replace motions of the weapon '
                         'it is like' % (wtype, mid))
    stock = ymks.body_keys(base[0]['data'], T)
    stock_last = stock[-1]['frame']
    stock_hit = first_hit(stock, base[1]['data'] if 1 in base else None)
    tm = time_map(stock_hit, stock_last, hit, last)
    evsrc, tme = stock, tm
    if ev_type is not None and ev_type != wtype:
        # (the body track's events from another type's motion: what a match plays today for a type it doesn't load)
        T2, ents2 = KM.base_keys(game, ev_type)
        if bytes(T2) != bytes(T):
            raise ValueError('type %d\'s bank has another event size table than type %d\'s' % (ev_type, wtype))
        other = {e['y']: e for e in ents2 if e['id'] == mid and e['x'] == ev_type}
        evsrc = ymks.body_keys(other[0]['data'], T)
        tme = time_map(first_hit(evsrc, other[1]['data'] if 1 in other else None), evsrc[-1]['frame'], hit, last)
    events = {}
    for k in evsrc:
        for b in k['events']:
            events.setdefault(tme(k['frame']), []).append(hand_events(b, ev_type is not None, right_pose))
    hand_lines = []
    if hand == '2k24':
        plan, hand_lines = finger_plan(src, clip, game, start, len(keys))
        right_hand(events, plan, hand_every, len(keys))
    elif hand == 'none':
        right_hand(events, [])
        hand_lines = ['  right hand: no pose events (it keeps the shape it has when the motion starts)']
    else:
        grip_keep(events)
    out = ['%s -> motion %d: %d keys (%.2f s; the like\'s has %d), hit at key %d (the like\'s %d)' % (
        clip_name(clip), mid, len(keys), len(keys) / 30.0, stock_last + 1, hit, stock_hit)]
    out += hand_lines
    if start:
        out.append('  from 2K24 frame %d' % start)
    if travel:
        out.append('  heading: the way gone by 2K24 frame %d is the front' % travel)
    if moved:
        out.append('  moved %.2f to the side, %.2f back: the right hand\'s first key is where type %d\'s hands are'
                   % (moved[0], moved[1], hand_at))
    if turn:
        n, deg = end_turn(events, keys)
        out.append('  end turn: %.1f degrees, written to %d end event(s)' % (deg, n))
    files = {0: (len(keys), body_track(keys, events))}
    for y, e in sorted(base.items()):
        if y == 0:
            continue
        recs, used = [], set()
        for f, r in ymks.parse_stream(e['data']).records():
            g = tm(f)
            while g in used:
                g += 1
            used.add(g)
            recs.append((g, r))
        n = max(len(keys), max(used) + 1) if used else len(keys)
        files[y] = (n, ymks.build_stream(ymks.make_stream(sorted(recs), n)))
    path = os.path.join(mod_dir, 'motions.txt')
    lines = [l.rstrip('\n') for l in open(path, encoding='utf-8')] if os.path.exists(path) else KM.start_lines(game, wtype)
    if 'base like' in [' '.join(l.split()) for l in lines] and KM.base_refusal(game, wtype):
        raise ValueError(KM.base_refusal(game, wtype))
    for y, (frames, data) in sorted(files.items()):
        name = 'm%d_%d.bin' % (mid, y)
        open(os.path.join(mod_dir, name), 'wb').write(data)
        lines = [l for l in lines if l.split()[:3] != ['motion', str(mid), str(y)]]
        lines.append('motion %d %d %d %s' % (mid, y, frames, name))
        out.append('  track %d: %d frames, %d bytes -> %s' % (y, frames, len(data), name))
    open(path, 'w', encoding='utf-8', newline='\n').write('\n'.join(lines) + '\n')
    back = ymks.body_keys(files[0][1], T)       # (read back as the game would)
    out.append('  read back: %d keys, events on keys %s' % (len(back), [k['frame'] for k in back if k['events']]))
    num = [b for b in errs[0] if b not in ('weapon', 'source')]
    out.append('  joints off their 2K24 place, mean (2011 units): %s' % {
        b: round(sum(e[b] for e in errs) / len(errs), 2) for b in num if not b.endswith('_turn')})
    r0, r1 = keys[0][0], keys[-1][0]
    out.append('  root: starts %s, ends %s (0.01 units); the like\'s starts %s, ends %s' % (
        [round(v) for v in r0], [round(v) for v in r1], [round(v) for v in stock[0]['root']],
        [round(v) for v in stock[-1]['root']]))
    return out


def finger_bends(src, P, side='R'):
    """The bend at the knuckle and the middle joint of the four fingers of one 2K24 hand, degrees (8 numbers),
    from the joints' places: nothing here depends on either game's rest pose."""
    out = []
    for fn in ('Index', 'Middle', 'Ring', 'Pinky'):
        p = [P[src.ix['J_%sF%d_%s' % (fn, j, side)]] for j in range(4)]
        for a, b in ((p[1] - p[0], p[2] - p[1]), (p[2] - p[1], p[3] - p[2])):
            c = float(np.dot(a, b) / (np.linalg.norm(a) * np.linalg.norm(b)))
            out.append(math.degrees(math.acos(max(-1.0, min(1.0, c)))))
    return out


def library_bends(game, hand=2):
    """{pose id: the same 8 numbers} for 2011's own hand shapes (m.pac MVMT/STAT/99, docs/HAND_POSES.md)."""
    import hand_tracks
    lib = hand_tracks.library(os.path.join(game, 'pac'))
    lo = 200 if hand == 2 else 0
    out = {}
    for i, p in lib.items():
        if lo <= i <= lo + 105:
            out[i] = [math.sqrt(sum(c * c for c in p[f * 3 + j][1:])) * 1.40625 for f in range(1, 5) for j in (0, 1)]
    return out


def finger_plan(src, clip, game, start, nkeys, change=15.0):
    """2K24's own right-hand fingers over the keys we write -> ([(key, 2011 pose id)], report lines). A new
    entry only where the fingers have moved `change` degrees (mean over the 8 joints) from the last entry's
    frame: a grip that 2K24 holds still gives ONE entry, on key 0."""
    lib = library_bends(game)
    if not lib:
        raise ValueError('the hand shapes (m.pac MVMT/STAT/99) were not found in %s' % game)

    def near(v):
        return min((math.sqrt(sum((a - b) ** 2 for a, b in zip(lib[i], v)) / 8.0), i) for i in lib)
    plan, last, moved = [], None, 0.0
    for k in range(nkeys):
        P, _ = src.pose(clip, min(start + 2 * k, clip.frames - 1))
        v = finger_bends(src, P)
        if last is not None:
            d = sum(abs(a - b) for a, b in zip(v, last)) / 8.0
            moved = max(moved, d)
            if d < change:
                continue
        err, pid = near(v)
        if not plan or plan[-1][1] != pid:
            plan.append((k, pid, err, v))
        last = v
    out = ['  right hand from 2K24\'s fingers: %s; between entries the fingers move at most %.1f degrees' % (
        ', '.join('key %d pose %d (%.0f degrees off a joint)' % (k, i, e) for k, i, e, _v in plan), moved)]
    out.append('  2K24 bends on key %d (index, middle, ring, little: knuckle, middle joint): %s' % (
        plan[0][0], ' '.join('%.0f' % x for x in plan[0][3])))
    return [(k, i) for k, i, _e, _v in plan], out


def right_hand(events, plan, every=0, nkeys=0, blend=5):
    """The right hand's pose events are replaced by `plan` [(key, pose id)]; [] = none at all (the hand keeps
    the shape it has when the motion starts). every > 0: the pose in force is asked again every `every` keys."""
    for f in list(events):
        events[f] = [b for b in events[f] if not (b[0] == 0x15 and b[1] == 2)]
        if not events[f]:
            del events[f]
    asks = dict(plan)
    if every and plan:
        cur = None
        for k in range(nkeys):
            cur = asks.get(k, cur)
            if cur is not None and k % every == 0:
                asks[k] = cur
    for k, pid in sorted(asks.items()):
        events.setdefault(k, []).append(bytes([0x15, 2, pid & 0xFF, pid >> 8, blend & 0xFF, blend >> 8]))


def hand_mode(opt):
    """--right-hand: a pose id (the like's right-hand events get that id, as before), "2k24" (from the clip's
    own fingers), "none" (no right-hand events). -> (pose id or None, mode or None)"""
    v = opt.get('--right-hand')
    if v in ('2k24', 'none'):
        return None, v
    return (int(v) if v is not None else None), None


def grip_keep(events, hand=2, more=(1, 2)):
    """The first hand-pose event (op 21) of `hand` is given again on the next keys. Seen in a match (23 Dec): the
    swing's right fist, asked for on key 0 only, was an open hand 12 frames in; 2011's own motions often give
    theirs twice (the chair's pick-up on keys 0 and 2)."""
    for f in sorted(events):
        for b in events[f]:
            if b[0] == 0x15 and b[1] == hand:
                for d in more:
                    if not any(c[0] == 0x15 and c[1] == hand for c in events.get(f + d, [])):
                        events.setdefault(f + d, []).append(bytes(b))
                return


def write_pair(src, tgt, atk, dfn, mod_dir, game, mid, start, end, ev_type, right_pose=None, turn=False,
               gap=None, hand=None, hand_every=0):
    """A two-person motion (2011's 15121: the hit that connects) from 2K24's pair of clips, from 2K24 frame
    `start` (the contact) to `end`. Track 0 the attacker, 1 the victim, 2 the weapon.
    Each person's root is about his own base, as 2011 has it (body = base + Ry(yaw) x root; the game sets the
    bases): the attacker's base is his place at `start`, facing as the clip's first frame; the victim's is his
    place at `start`, turned half round. Events: the body tracks' from type `ev_type`'s motion (what a match
    plays today for a type it doesn't load: the steel chair's, 3), spread over our length, the attacker's left
    hand left idle (the chair is held in both); the weapon track is the like's own (its place in the hand).
    `gap` (a standing hit; measured in a match, 24 Dec: 10.0 for 15121, the chair's and ours alike): from the
    pair's first frame the game turns the attacker to face the victim and slides the attacker's base back along
    the line between them until the bases are `gap` apart, the rest of the way shrinking to 0.6 every 4 frames;
    the victim's base stays. So with `gap` the two frames are the line's (the attacker's front is the way to
    the victim at `start`), and the attacker's root goes forward by what the base goes back: he stays where
    the contact happened, 2K24's distance from the victim."""
    import k24_weapon_motions as KM
    from w13_retarget import body_track
    wtype = KM.weapon_type(game, int(KM.manifest(mod_dir)['like']))
    T, ents = KM.base_keys(game, wtype)
    like = {e['y']: e for e in ents if e['id'] == mid and e['x'] == wtype}
    if sorted(like) != [0, 1, 2]:
        raise ValueError('the like\'s type %d has tracks %s for motion %d, not 0 1 2' % (wtype, sorted(like), mid))
    T2, ents2 = KM.base_keys(game, ev_type)
    if bytes(T2) != bytes(T):
        raise ValueError('type %d\'s bank has another event size table than type %d\'s' % (ev_type, wtype))
    evs = {e['y']: e for e in ents2 if e['id'] == mid and e['x'] == ev_type}
    k0 = start // 2
    ka, M, _ = convert(src, tgt, atk, None, end)
    G, t = M
    apart = None
    if gap is not None:
        kd, _, _ = convert(src, tgt, dfn, M, end)
        d = (np.array(kd[k0][0], dtype=float) - np.array(ka[k0][0], dtype=float)) * ymks.ROOT_UNIT
        apart = math.hypot(d[0], d[2])
        c, s = -d[2] / apart, d[0] / apart
        Rm = np.array([[c, 0.0, s], [0.0, 1.0, 0.0], [-s, 0.0, c]])
        G, t = Rm @ G, Rm @ t
        M = (G, t)
    half = np.diag([-1.0, 1.0, -1.0])
    out = ['%s + %s -> motion %d, from 2K24 frame %d to %d' % (clip_name(atk), clip_name(dfn), mid, start, end)]
    files = {}
    first = {}
    for y, clip in ((0, atk), (1, dfn)):
        keys, _, _ = convert(src, tgt, clip, M, end)
        r = np.array(keys[k0][0], dtype=float) * ymks.ROOT_UNIT
        first[y] = r
        t2 = t - np.array([r[0], 0.0, r[2]])
        My = (G, t2) if y == 0 else (half @ G, half @ t2)
        keys, _, errs = convert(src, tgt, clip, My, end)
        keys = keys[k0:]
        if y == 0 and gap is not None:
            keys = [((r[0], r[1], r[2] - (gap - apart) * (1.0 - 0.6 ** (i / 2.0)) / ymks.ROOT_UNIT), a)
                    for i, (r, a) in enumerate(keys)]
        last = len(keys) - 1
        stock = ymks.body_keys(evs[y]['data'], T)
        stock_last = max(1, stock[-1]['frame'])
        events = {}
        for k in stock:
            for b in k['events']:
                events.setdefault(int(round(k['frame'] * last / stock_last)), []).append(
                    hand_events(b, y == 0, right_pose))
        if y == 0 and hand == '2k24':
            plan, lines = finger_plan(src, atk, game, start, len(keys))
            right_hand(events, plan, hand_every, len(keys))
            out += lines
        elif y == 0 and hand == 'none':
            right_hand(events, [])
        elif y == 0:
            grip_keep(events)
        if y == 0:
            if turn:
                n, deg = end_turn(events, keys)
                out.append('  attacker\'s end turn: %.1f degrees, written to %d end event(s)' % (deg, n))
        files[y] = (len(keys), body_track(keys, events))
        back = ymks.body_keys(files[y][1], T)
        out.append('  track %d (%s): %d keys; type %d\'s has %d; events on keys %s' % (
            y, ('attacker', 'victim')[y], len(keys), ev_type, stock_last + 1, [k['frame'] for k in back if k['events']]))
        out.append('    root: starts %s, ends %s (0.01 units); type %d\'s starts %s, ends %s' % (
            [round(v) for v in keys[0][0]], [round(v) for v in keys[-1][0]], ev_type,
            [round(v) for v in stock[0]['root']], [round(v) for v in stock[-1]['root']]))
        num = [b for b in errs[0] if b not in ('weapon', 'source') and not b.endswith('_turn')]
        out.append('    joints off their 2K24 place, mean (2011 units): %s' % {
            b: round(sum(e[b] for e in errs[k0:]) / len(errs[k0:]), 2) for b in num})
    d = first[1] - first[0]
    out.append('  at the contact the two are %.2f units apart in 2K24 (side %.2f, ahead %.2f)' % (
        float(np.hypot(d[0], d[2])), d[0], -d[2]))
    n = files[0][0]
    recs = [(f, r) for f, r in ymks.parse_stream(like[2]['data']).records() if f < n]
    files[2] = (n, ymks.build_stream(ymks.make_stream(sorted(recs), n)))
    path = os.path.join(mod_dir, 'motions.txt')
    lines = [l.rstrip('\n') for l in open(path, encoding='utf-8')] if os.path.exists(path) else KM.start_lines(game, wtype)
    if 'base like' in [' '.join(l.split()) for l in lines] and KM.base_refusal(game, wtype):
        raise ValueError(KM.base_refusal(game, wtype))
    for y, (frames, data) in sorted(files.items()):
        name = 'm%d_%d.bin' % (mid, y)
        open(os.path.join(mod_dir, name), 'wb').write(data)
        lines = [l for l in lines if l.split()[:3] != ['motion', str(mid), str(y)]]
        lines.append('motion %d %d %d %s' % (mid, y, frames, name))
        out.append('  track %d: %d frames, %d bytes -> %s' % (y, frames, len(data), name))
    open(path, 'w', encoding='utf-8', newline='\n').write('\n'.join(lines) + '\n')
    return out


def clip_name(clip):
    return getattr(clip, 'name', None) or 'clip'


def main(a):
    if len(a) < 6 or a[0] not in ('preview', 'write', 'pair'):
        print(__doc__)
        return 1
    opt = {}
    rest = []
    i = 1
    while i < len(a):
        if a[i] in ('--end', '--bind', '--id', '--hit', '--game', '--start', '--events-type', '--right-hand',
                    '--travel', '--hand-at', '--gap', '--hand-every'):
            opt[a[i]] = a[i + 1]
            i += 2
        elif a[i] == '--end-turn':
            opt[a[i]] = True
            i += 1
        else:
            rest.append(a[i])
            i += 1
    bank_p, adefs_p, skel_p, out = rest[:4]
    clips = rest[4:]
    if '--bind' not in opt:
        print('no --bind <model.mdl>: the rest pose is skel_*.jsfb alone, whose arm bones are another pose')
    src = Source(open(skel_p, 'rb').read(), open(bank_p, 'rb').read(),
                 open(opt['--bind'], 'rb').read() if '--bind' in opt else None)
    names = k24_anim.clip_names(src.bank, k24_anim.adefs_words(open(adefs_p, 'rb').read()))
    by = {n: i for i, n in names.items()}
    tgt = Target()
    apart = tgt.calibrate(src)
    print('rest pose: %d bones from the model. 2K24 rest bone to 2011 rest bone, degrees: %s' % (
        len(src.bind_from_model), {b: round(v) for b, v in apart.items() if v >= 0.5}))
    end = int(opt['--end']) if '--end' in opt else None
    rh, hand = hand_mode(opt)
    every = int(opt.get('--hand-every', 0))
    if a[0] == 'pair':
        ca, cd = src.bank.clip(by[clips[0]]), src.bank.clip(by[clips[1]])
        ca.name, cd.name = clips[0], clips[1]
        for line in write_pair(src, tgt, ca, cd, out, opt['--game'], int(opt['--id']), int(opt['--start']), end,
                               int(opt.get('--events-type', 3)), rh, '--end-turn' in opt,
                               float(opt['--gap']) if '--gap' in opt else None, hand, every):
            print(line)
        return 0
    if a[0] == 'write':
        clip = src.bank.clip(by[clips[0]])
        clip.name = clips[0]
        for line in write_motion(src, tgt, clip, out, opt['--game'], int(opt['--id']), int(opt['--hit']), end,
                                 int(opt['--events-type']) if '--events-type' in opt else None, rh,
                                 int(opt.get('--start', 0)), int(opt['--travel']) if '--travel' in opt else None,
                                 '--end-turn' in opt, int(opt['--hand-at']) if '--hand-at' in opt else None,
                                 hand, every):
            print(line)
        return 0
    people, M, weapon, source = [], None, None, []
    for nm in clips:
        clip = src.bank.clip(by[nm])
        keys, M, errs = convert(src, tgt, clip, M, end)
        people.append(keys)
        source.append([e['source'] for e in errs])
        if weapon is None:
            weapon = [e['weapon'] for e in errs]
        num = [b for b in errs[0] if b not in ('weapon', 'source')]
        worst = {b: max(e[b] for e in errs) for b in num}
        mean = {b: sum(e[b] for e in errs) / len(errs) for b in num}
        print('%s: %d keys (%.2f s)' % (nm, len(keys), len(keys) / 30.0))
        print('   joint off its 2K24 place, 2011 units (10 cm): mean %s, worst %s' % (
            {b: round(mean[b], 2) for b in num if not b.endswith('_turn')},
            {b: round(worst[b], 2) for b in num if not b.endswith('_turn')}))
        print('   hand turn off 2K24\'s, degrees: right mean %.1f worst %.1f, left mean %.1f worst %.1f' % (
            mean['r_te_turn'], worst['r_te_turn'], mean['l_te_turn'], worst['l_te_turn']))
        g = [tgt.joints(*k)[0] for k in keys]
        feet = [max(j['l_tsumasaki'][1], j['r_tsumasaki'][1]) for j in g]
        print('   lowest foot height over the clip: %.2f .. %.2f units from its first key' % (
            min(feet[0] - f for f in feet), max(feet[0] - f for f in feet)))
    if len(people) == 2:
        d0 = np.linalg.norm(np.array(people[0][0][0]) - np.array(people[1][0][0])) * ymks.ROOT_UNIT
        print('   the two start %.2f units apart (scale %.3f)' % (d0, tgt.scale))
    preview(tgt, people, out, '2K24 -> 2011: %s  (%d keys, scale %.3f; weapon line: green 2K24, black solved)' % (
        ' + '.join(clips), len(people[0]), tgt.scale), weapon, source, src)
    print(out)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
