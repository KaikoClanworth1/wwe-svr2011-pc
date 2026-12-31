#!/usr/bin/env python3
"""WWE 2K24's weapon animations for the Mod Maker's Weapons page, read from the player's own copy of the game.

  k24_weapon_anims.py list    --src <2K24's folder>
  k24_weapon_anims.py convert --src <2K24's folder> --move <a list row's key> --id <2011 motion id> --like <weapon id>
                              --game <SvR 2011 folder> --out <folder>
  k24_weapon_anims.py own     --me <file> [--him <file>] [--hit <seconds>] --id ... --like ... --game ... --out ...

list: every move of 2K24's weapon bank, its clips put together (attacker, victim), with the 2011 motions it fits.
convert: that move as 2011's motion --id: <out>/anim.ymks, a bank with the motion's tracks under x 128 (docs/
K24_WEAPON_MODMAKER.md has the slots). The frames come from the clips' own events (k24_anim.clip_events): the hit is
the victim's "Attack", in a miss the weapon clip's "AttackOff", a pick-up's hand "PropTake"; the end is where everybody
has come to rest. The work itself is k24_retarget.write_motion / write_pair.

own: the same from the player's own FBX, as svrfmt/motion_fbx.cpp writes a person's movement (--me the superstar, --him
the opponent). Size, front, up and floor come from the skeleton itself, so how the file was exported doesn't matter.

The bank holds events of the player's own m.pac: it is for looking at on this PC, NOT for a mod (section 8.1 there).
JSON on stdout, "progress <0-100> <text>" lines on stderr. Exit: 0 done, 2 with {"ok": false, "error"}.
"""
import argparse
import contextlib
import json
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import k24_anim  # noqa: E402
import k24_props  # noqa: E402

Bad, progress = k24_props.Bad, k24_props.progress

X = 128           # a mod weapon's own x: never a stock type's
MISS, HIT, RUN_MISS, RUN_HIT, FLOOR, PICKUP = 15120, 15121, 15110, 15111, 15150, 15080
PAIRS = (HIT, RUN_HIT)
_WEAPONS = (('stop_?sign', 'Stop sign'), ('steel_steps', 'Steel steps'), ('trash_?can', 'Trash can'), ('megaphone', 'Megaphone'),
            ('football', 'Football'), ('kendo', 'Kendo stick'), ('chair', 'Chair'), ('ladder', 'Ladder'), ('table', 'Table'),
            ('sledgehammer|hammer', 'Sledgehammer'), ('trombone', 'Trombone'), ('belt|title', 'Title belt'), ('bottle', 'Bottle'),
            ('apple', 'Apple'), ('mitb', 'Briefcase'), ('searchlight', 'Searchlight'), ('mic', 'Microphone'))
_WORDS = {'strk': 'strike', 'atk': 'attack', 'f': 'from the front', 'b': 'from behind', 'l': 'from the left', 'r': 'from the right',
          'rev': 'reversed', 'vs': 'at', 'stand': 'standing', 'run': 'running', 'supine': 'lying opponent', 'kneel': 'kneeling opponent',
          'kneeling': 'kneeling opponent', 'pickup': 'pick up', 'sync': '', 'cop': 'fight over it', 'ss': '', 'mrope': 'middle rope',
          'trope': 'top rope', 'conrer': 'corner', 'hiac': 'cell', 'facedown': 'face down', 'faceup': 'face up', 'mir': '', 'wpn': '',
          'male': '', 'm': ''}


class Game:
    """The weapon bank, its clips' names and events."""
    def __init__(self, src):
        if not os.path.isdir(src) or not k24_props.archives(src):
            raise Bad("Pick the game's own folder (the one with the .cak files): the animations are read from there.")
        ents = k24_props.entries(src)
        first = next(iter(ents.values()))[0]
        self.of = {} if isinstance(first, k24_props.Loose) else k24_props.of(first)
        progress(40, 'Reading the weapon animations')

        def read(end):
            hit = sorted(p for p in ents if p.endswith(end))
            if not hit:
                raise Bad('This game has no %s where WWE 2K24 has it: its weapon animations are not read yet.' % end.rsplit('/', 1)[-1])
            c, e = ents[hit[0]]
            return c.read(e)
        self.bank_data, self.skel = read('/weapons.anims'), read('/skel_male_std.jsfb')
        self.model = read('/basemodel/basemodel.mdl')
        ad = k24_anim.adefs_open(read('/ratanim.adefs'))
        self.bank = k24_anim.Bank(self.bank_data)
        words = set(m.group().decode() for m in re.finditer(rb'[A-Za-z0-9_]{3,}', ad))
        self.names = k24_anim.clip_names(self.bank, {w.lower() for w in words if len(w) > 3})
        self.index = {n: i for i, n in self.names.items()}
        self.events = self._events(ad, words)

    def _events(self, ad, words):
        """name -> {event: [frames]}: k24_anim.clip_events for every clip in one pass (a clip has several nodes: the fullest)."""
        by = {k24_anim.fnv64(w): w for w in words}
        out = {}
        for m in re.finditer(rb'[A-Za-z0-9_]{6,}\x00', ad):
            n = m.group()[:-1].decode().lower()
            if n not in self.index:
                continue
            end = ad.find(b'edon', m.end())
            node, ev, count = ad[m.start():min(end if end > 0 else len(ad), m.start() + 60000)], {}, 0
            for frame, word, _args in k24_anim.triggers(node, by):   # (a trigger's name stands before it: k24_anim.triggers)
                if word:
                    ev.setdefault(word, []).append(int(round(frame)))
                    count += 1
            if count > out.get(n, (0,))[0]:
                out[n] = (count, ev)
        return {n: v[1] for n, v in out.items()}

    def moves(self):
        """stem -> {'a': clip name, 'b': ..., 'w': ...}"""
        out = {}
        for n in self.index:
            if not n.startswith('wpn_'):
                continue
            m = re.match(r'(.+)_(a|atk|b|def|w|wpn|prop)$', n)
            stem, role = (m.group(1), {'a': 'a', 'atk': 'a', 'b': 'b', 'def': 'b'}.get(m.group(2), 'w')) if m else (n, 'a')
            out.setdefault(stem, {}).setdefault(role, n)
        try:
            body = {n for n, i in self.index.items() if len(self.bank.clip(i).tracks) > 40}
        except (ValueError, struct.error, IndexError) as ex:
            raise Bad('This game stores its animations another way: they are not read yet (%s).' % ex)
        out = {s: {r: n for r, n in c.items() if r == 'w' or n in body} for s, c in out.items()}
        return {s: c for s, c in out.items() if 'a' in c}


def weapon_of(stem):
    return next((name for rx, name in _WEAPONS if re.search(r'(^|_)(%s)(_|$)' % rx, stem)), 'Other')


def fits(stem, clips):
    """The 2011 motions a move is meant for, by its name."""
    if re.search(r'_rev|_cop_|_steal|_taunt|_throw|_grip|_drop|_mantle|_dismount|_block|_ring_in|_leg_sweep|_retrieve', stem):
        return []
    if '_pickup' in stem:
        return [] if re.search(r'under_ring|hiac|apron|corner|setup', stem) else [PICKUP]
    if not re.search(r'_strk|_strike|_atk', stem) or re.search(r'rope|corner|conrer|apron|ambulance', stem):
        return []
    if 'supine' in stem:
        return [FLOOR]
    if 'miss' in stem or 'b' not in clips:
        return [RUN_MISS if '_run' in stem else MISS]
    return [RUN_HIT if '_run' in stem else HIT]


def pretty(stem):
    rx = next((r for r, n in _WEAPONS if n == weapon_of(stem)), None)
    s = re.sub(r'(^|_)(%s)(?=_|$)' % rx, '', stem[3:], count=1) if rx else stem[3:]
    s = ' '.join(filter(None, (_WORDS.get(w, w) for w in s.split('_') if w)))
    return s[:1].upper() + s[1:]


def _speed(np, src, clip, joints):
    """Per frame, how far the quickest of `joints` goes (cm)."""
    P = np.array([src.pose(clip, f)[0][joints] for f in range(clip.frames)])
    return np.linalg.norm(P[1:] - P[:-1], axis=2).max(axis=1) if len(P) > 1 else np.zeros(1)


def timing(np, src, cl, ev, mid, hit=None):
    """(first frame, frame of the hit or the grab, last frame, how the hit was found). cl: role -> clip, ev: role ->
    its events, hit: the frame when it is known."""
    who = [src.ix[j] for j in ('J_Hips', 'J_Wrist_L', 'J_Wrist_R', 'J_Head')]
    hand, how = [src.ix['J_Wrist_R']], 'the game\'s own mark'
    pair = mid in PAIRS

    def first(role, name, least=1):
        return next((f for f in sorted(ev.get(role, {}).get(name, [])) if f >= least), None)
    if hit is not None:
        how = 'where you put it'
    elif mid == PICKUP:
        hit = first('a', 'PropTake')
        if hit is None:   # (no mark: where the hand is lowest; y goes down)
            low = [max(src.pose(cl['a'], f)[0][j][1] for j in who[1:3]) for f in range(min(cl['a'].frames, 200))]
            hit, how = int(np.argmax(low)), 'where the hand is lowest'
    elif pair:
        hit = next((h for h in (first('b', 'Attack'), first('a', 'Attack')) if h is not None), None)
        if hit is None:   # (no mark: where the victim's head starts to go, 0-3 frames off the mark in most clips that have one)
            v = np.nonzero(_speed(np, src, cl['b'], [src.ix['J_Head']])[:150] > 2.0)[0]
            hit, how = int(v[0]) if len(v) else 0, 'where the opponent starts to move'
    else:
        hit = first('w', 'AttackOff')
    if hit is None:
        v = _speed(np, src, cl['a'], hand)
        hit, how = int(np.argmax(v[:150])), 'where the hand is quickest'
    hit = min(hit, cl['a'].frames - 1)
    end = 0
    for c in cl.values() if pair else [cl['a']]:
        v = _speed(np, src, c, who)
        busy = np.nonzero(v > 0.8)[0]    # (more than about 50 cm a second)
        end = max(end, int(busy[-1]) + 2 if len(busy) else 0)
    free = first('a', 'Breakout')
    if free is not None:                 # (what comes after it is a slow settle)
        end = min(end, max(free, hit + 60, max(ev.get('b', {}).get('RingShake', [0])) + 30) + 24 if pair else free + 24)
    end = max(min(end, max(c.frames for c in cl.values()) - 1), hit + 8)
    return hit if pair or mid == PICKUP else 0, hit, end, how


def convert(a):
    try:
        import numpy as np
        import k24_retarget as KR
        import k24_weapon_motions as KM
        import ymks
    except ImportError as ex:
        raise Bad('Python lacks %s.' % ex.name)
    pair = a.id in PAIRS
    if a.cmd == 'own':
        if pair and not a.him:
            raise Bad('A hit that connects needs the opponent\'s animation too.')
        progress(30, 'Reading your animation')
        tgt = KR.Target()
        src = OwnSource(np, KR, tgt)
        cl = {'a': src.person(a.me, 'your animation')}
        if pair:
            cl['b'] = src.person(a.him, 'the opponent\'s animation')
        tgt.calibrate(src)
        known = None if a.hit is None else int(round(a.hit * 60))
        start, hit, end, how = timing(np, src, cl, {}, a.id, known)
        src.floor(KM, KR, a.game, a.like, cl)
        note = src.meet(cl, hit) if pair else ''
        out = write(a, KR, KM, ymks, src, tgt, cl, start, hit, end)
        out.update({'hit': hit, 'how': how, 'note': note, 'rest': src.rest})
        return out
    game = Game(a.src)
    clips = game.moves().get(a.move)
    if not clips:
        raise Bad('There is no move called %s in this game.' % a.move)
    if pair and 'b' not in clips:
        raise Bad('This move has no opponent in it: it can\'t be a hit that connects.')
    progress(60, 'Turning it into this game\'s animation')
    src = KR.Source(game.skel, game.bank_data, game.model)
    tgt = KR.Target()
    tgt.calibrate(src)
    cl = {}
    for r in ('a', 'b') if pair else ('a',):
        cl[r] = src.bank.clip(game.index[clips[r]])
        cl[r].name = clips[r]
    ev = {r: game.events.get(n, {}) for r, n in clips.items()}
    start, hit, end, how = timing(np, src, cl, ev, a.id)
    out = write(a, KR, KM, ymks, src, tgt, cl, start, hit, end)
    out.update({'name': pretty(a.move), 'weapon': weapon_of(a.move), 'from': start, 'hit': hit, 'to': end, 'how': how})
    return out


def write(a, KR, KM, ymks, src, tgt, cl, start, hit, end):
    """The motion's bank -> {'ok', 'file', 'x', 'keys'}."""
    pair, own = a.id in PAIRS, a.cmd == 'own'
    hand = None if own else '2k24'
    wtype = KM.weapon_type(a.game, a.like)
    keys = KM.base_keys

    def people(g, t):                    # (a drink's splash and the like, track 60: not needed to look at it)
        T, ents = keys(g, t)
        return T, [e for e in ents if e['y'] <= 2]
    KM.base_keys = people
    T, ents = KM.base_keys(a.game, wtype)
    if not any(e['id'] == a.id and e['x'] == wtype for e in ents):
        raise Bad('The weapon it acts like has no motion of this kind to replace. Pick another one under "Acts like".')
    os.makedirs(a.out, exist_ok=True)
    for n in os.listdir(a.out):          # (this tool's own files of the last time)
        if re.fullmatch(r'motions\.txt|manifest\.txt|anim\.ymks|m\d+_\d+\.bin', n):
            os.remove(os.path.join(a.out, n))
    with open(os.path.join(a.out, 'manifest.txt'), 'w', encoding='utf-8') as f:
        f.write('type=weapon\nlike=%d\n' % a.like)

    def make(travel):
        if pair:
            return KR.write_pair(src, tgt, cl['a'], cl['b'], a.out, a.game, a.id, start, end, 3, turn=a.id == RUN_HIT,
                                 gap=10.0 if a.id == HIT else None, hand=hand)
        return KR.write_motion(src, tgt, cl['a'], a.out, a.game, a.id, hit, end, None if own else 3, start=start, travel=travel,
                               turn=a.id in (RUN_MISS, PICKUP), hand_at=3 if a.id == PICKUP else None, hand=hand)
    try:
        report = make(hit if a.id == RUN_MISS else None)
    except ValueError as ex:
        if a.id != RUN_MISS or 'heading' not in str(ex):
            raise
        report = make(None)              # (he hardly moves: his first frame's front)
    print('\n'.join(report), file=sys.stderr)
    _, own, _ = KM.own_keys(a.out)
    for (mid, y), (frames, data) in own.items():
        why = KM.track_refusal(data, frames, T)
        if why:
            raise Bad('The game would refuse this animation: %s.' % why)
    kids = dict(KM.svrfmt.pach_read(KM.SM.unpack(KM.SM.entry_get(KM._mot(a.game), b'MOT ', b'WE00'))))
    bank = ymks.read_bank(KM.SM.unpack(kids[wtype]))
    bank.lead = b''
    bank.entries = [{'id': mid, 'x': X, 'y': y, 'frames': fr, 'rt': 0, 'data': d} for (mid, y), (fr, d) in sorted(own.items())]
    out = os.path.join(a.out, 'anim.ymks')
    with open(out, 'wb') as f:
        f.write(ymks.write_bank(bank))
    return {'ok': True, 'file': out, 'x': X, 'keys': own[(a.id, 0)][0]}


class OwnClip:
    def __init__(self, name, P, R):
        self.name, self.P, self.R, self.frames = name, P, R, len(P)


class OwnSource:
    """People from an FBX, as k24_retarget's Source gives 2K24's: every person on one skeleton (2011's rest pose, 90 cm
    legs, no turns), left +x, up -y, front -z. A bone's turn is its turn away from the file's rest pose; for arms and legs
    from that pose with the limb laid along 2011's (T and A poses alike)."""
    LIMBS = [s + b for s in ('l_', 'r_') for b in ('ninoude', 'kote', 'te', 'momo', 'sune')]
    ABOVE = {'koshi': 'root', 'mune': 'koshi', 'kubi': 'mune', 'l_sakotsu': 'mune', 'r_sakotsu': 'mune', 'l_tsumasaki': 'l_ashi',
             'r_tsumasaki': 'r_ashi'}
    LEG = 90.0

    def __init__(self, np, KR, tgt):
        self.np, self.KR = np, KR
        self.bones = list(KR.MAP)
        self.at = {b: i for i, b in enumerate(self.bones)}
        self.ix = {KR.MAP[b]: i for i, b in enumerate(self.bones)}
        self.k11 = self.LEG / tgt.leg()
        self.p11 = {b: tgt.S.Wbind[tgt.S.idx[b]][:3, 3] for b in self.bones}
        self.bindP = np.array([self.p11[b] * self.k11 for b in self.bones])
        self.bindR = np.array([np.eye(3)] * len(self.bones))
        self.tgt, self.rest = tgt, True

    def leg(self):
        return self.LEG

    def pose(self, clip, frame):
        f = min(frame, clip.frames - 1)
        return clip.P[f], clip.R[f]

    def person(self, path, name):
        np, KR = self.np, self.KR
        with open(path, 'rb') as f:
            head = json.loads(f.readline())
            d = np.frombuffer(f.read(), '<f4').astype(float)
        J = head['joints']
        d = d.reshape(-1, len(J), 12)
        have = {b: i for i, b in enumerate(J)}
        P0, R0, P, R = d[0, :, :3], d[0, :, 3:].reshape(-1, 3, 3), d[1:, :, :3], d[1:, :, 3:].reshape(len(d) - 1, -1, 3, 3)

        def frame(side, up):
            return KR.frame2(np.array([1.0, 0, 0]), np.array([0, -1.0, 0])) @ KR.frame2(side, up).T
        tall = P0[have['atama']] - (P0[have['l_ashi']] + P0[have['r_ashi']]) / 2
        n = int(np.argmax(np.abs(tall)))
        up0 = np.eye(3)[n] * np.sign(tall[n])
        A = frame(P0[have['l_momo']] - P0[have['r_momo']], up0)
        up = np.array(head.get('up') or up0, float)
        B = frame(np.eye(3)[(int(np.argmax(np.abs(up))) + 1) % 3], up)
        leg = sum(np.linalg.norm(P0[have[a]] - P0[have[b]]) for a, b in (('l_momo', 'l_sune'), ('l_sune', 'l_ashi')))
        if leg < 1e-6:
            raise Bad('The legs in %s have no length: export it with its real size.' % name)
        k = self.LEG / leg
        rest = {b: k * (A @ P0[i]) for b, i in have.items()}

        def way(b, c):
            return KR.unit(rest[c] - rest[b])
        # the rest pose must be somebody standing: legs down, arms not up
        if way('l_momo', 'l_ashi')[1] < 0.7 or way('r_momo', 'r_ashi')[1] < 0.7 or min(way(s + 'ninoude', s + 'te')[1] for s in ('l_', 'r_')) < -0.6:
            raise Bad('The rest pose in %s isn\'t somebody standing. Export the model together with its animation, so its T or A '
                      'pose is in the file.' % name)
        self.rest = self.rest and head['rest']
        outP, outR = np.zeros((len(P), len(self.bones), 3)), np.zeros((len(P), len(self.bones), 3, 3))
        turn = {}
        for b in self.bones:
            if b not in have:
                continue
            Q = np.eye(3)
            if b in self.LIMBS:
                Q = turn[KR.ENDS[b]] if b in KR.ENDS else KR.shortest(way(b, KR.CHILD[b]), KR.unit(self.p11[KR.CHILD[b]] - self.p11[b]))
            turn[b] = Q
            i = have[b]
            outP[:, self.at[b]] = k * (P[:, i] @ B.T)
            outR[:, self.at[b]] = B @ R[:, i] @ (Q @ A @ R0[i]).T
        # (2011's pelvis is level with the tops of the legs; the hips of many skeletons are higher)
        outP[:, self.at['root']] = (outP[:, self.at['l_momo']] + outP[:, self.at['r_momo']]) / 2
        for b, over in self.ABOVE.items():
            if b in have:
                continue                  # (a bone the file lacks goes with the one it hangs on)
            o = self.k11 * (self.p11[b] - self.p11[over])
            outR[:, self.at[b]] = outR[:, self.at[over]]
            outP[:, self.at[b]] = outP[:, self.at[over]] + outR[:, self.at[over]] @ o
        return OwnClip(name, outP, outR)

    def floor(self, KM, KR, game, like, cl):
        """Everybody's lowest ankle goes where 2011's is when somebody stands."""
        np, tgt, ymks = self.np, self.tgt, KR.ymks
        wtype = KM.weapon_type(game, like)
        T, ents = KM.base_keys(game, wtype)
        e = next((e for e in ents if e['id'] in (MISS, RUN_MISS) and e['y'] == 0), None)
        ks = [k for k in ymks.body_keys(e['data'], T) if k['has_pose']] if e else []
        if not ks:
            raise Bad('The weapon it acts like has no motions here. Pick another one under "Acts like".')
        low = []
        for k in ks:
            j, _ = tgt.joints(k['root'], [[k['bones'][i].get(a, 0) for a in 'xyz'] for i in range(21)])
            low.append(max(j['l_ashi'][1], j['r_ashi'][1]))
        want = float(np.percentile(low, 80)) * self.k11
        for c in cl.values():
            ankles = c.P[:, [self.at['l_ashi'], self.at['r_ashi']], 1].max(axis=1)
            c.P[:, :, 1] += want - float(np.percentile(ankles, 80))

    def meet(self, cl, hit):
        """Two animations that weren't made together: the opponent goes 90 cm in front, face to face, at the hit."""
        np = self.np

        def at(c):
            f = min(hit, c.frames - 1)
            side = c.P[f, self.at['l_momo']] - c.P[f, self.at['r_momo']]
            front = np.cross(side, [0, -1.0, 0])
            front[1] = 0
            root = c.P[f, self.at['root']].copy()
            root[1] = 0
            return root, front / max(1e-9, np.linalg.norm(front))
        (pa, fa), (pb, fb) = at(cl['a']), at(cl['b'])
        apart = float(np.linalg.norm(pa - pb))
        if 30 <= apart <= 250:
            return ''
        c, s = float(-fa @ fb), float(np.cross(fb, -fa)[1])
        T = np.array([[c, 0, s], [0, 1.0, 0], [-s, 0, c]])
        b = cl['b']
        b.P = (b.P - pb) @ T.T + pa + fa * 90.0
        b.R = T @ b.R
        return 'The two were %.1f m apart, so the opponent was put in front of the superstar.' % (apart / 100)


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument('cmd', choices=['list', 'convert', 'own'])
    ap.add_argument('--src')
    ap.add_argument('--me')
    ap.add_argument('--him')
    ap.add_argument('--hit', type=float)
    ap.add_argument('--move')
    ap.add_argument('--id', type=int, choices=[MISS, HIT, RUN_MISS, RUN_HIT, FLOOR, PICKUP])
    ap.add_argument('--like', type=int)
    ap.add_argument('--game')
    ap.add_argument('--out')
    a = ap.parse_args(argv)
    if a.cmd != 'own' and not a.src:
        raise Bad('--src is needed')
    if a.cmd != 'list':
        if not ((a.me if a.cmd == 'own' else a.move) and a.id and a.like is not None and a.game and a.out):
            raise Bad('--move or --me, --id, --like, --game and --out are needed')
        with contextlib.redirect_stdout(sys.stderr):   # (stdout is the answer's)
            return convert(a)
    game = Game(a.src)
    rows = []
    for stem, clips in game.moves().items():
        c = game.bank.clip(game.index[clips['a']])
        rows.append({'key': stem, 'weapon': weapon_of(stem), 'name': pretty(stem), 'people': 2 if 'b' in clips else 1,
                     'fits': fits(stem, clips), 'seconds': round(c.frames / 60.0, 1)})
    rows.sort(key=lambda r: (r['weapon'] == 'Other', r['weapon'], r['name'], r['key']))
    seen = {}
    for r in rows:   # (two of the same name)
        n = seen[r['weapon'], r['name']] = seen.get((r['weapon'], r['name']), 0) + 1
        if n > 1:
            r['name'] += ' (%d)' % n
    return dict(game.of, ok=True, moves=rows)


if __name__ == '__main__':
    try:
        print(json.dumps(main(sys.argv[1:])))
    except (Bad, OSError, ValueError, KeyError, IndexError, RuntimeError, struct.error, ImportError) as ex:
        print(json.dumps({'ok': False, 'error': str(ex) if isinstance(ex, Bad) else "it can't be read (%s: %s)" % (type(ex).__name__, ex)}))
        sys.exit(2)
