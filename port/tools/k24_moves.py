"""WWE 2K24's moves for moves_port.py (game id "wwe2k24"): the list of moves, the clips of one, and the retarget with the
interface of w13_retarget.Retarget. Everything is read from the player's own game folder (k24_props.entries).

How a move is stored (measured on the files, 25 Dec 2026; port/docs/K24_SUPPORT_PLAN.md 2.1):
- MoveData/CAMMoveData.jsfb: 13,625 records, field 0 the name, field 1 the motion's number ("area").
- Animation/Acts/Basic/MotionArea_<from>_<to>.anims: the clips; the bank's u16 per clip is the area, the clip's id is FNV-1a 64
  of <area, 5 digits><a attacker | b victim | c d more people><part, 3 digits>.
- The parts are numbered as WWE 2K14-2K17's blocks and 2011's x: 000 the move, 001 002 004 006 007 a hold's phases, 030 040 050 a
  dive's hits and miss, 080 ... a pin, 090-092 reversals.
- The two people of a part share one space (k24_retarget.Source.pose says which joint's), the victim at the origin, the attacker
  about 1.5 m off and turned to him: the layout moves_port's FACING_GAP describes.
"""
import os
import re
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import k24_anim  # noqa: E402
import k24_props  # noqa: E402
import k24_retarget as KR  # noqa: E402
import w13_retarget as WR  # noqa: E402

MOVES = 'movedata/cammovedata.jsfb'
BANK = re.compile(r'^animation/acts/basic/motionarea_(\d+)_(\d+)\.anims$')
PARTS = 200                                       # (the highest seen in a move is 193)
PEOPLE = 'abcd'
# thousands a player can pick a move from (the others: reactions, reaches, taunts 16 17 37 62 63, poses 29 32, chamber and
# cage parts, carries), and names of parts of other moves
KINDS = (11, 15, 22, 28, 33, 34, 38, 39, 40, 41, 42, 43, 44, 45, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60)
PART = re.compile(r'(?i)^(TBD|reach|re-?position|recover|set-?up|recovery|reversal)\b|- (loop|escape|reversals?|sync|setup)\b|not_used|unused|combo only|reversal - ')
PLACED = (34, 55, 56, 57, 59, 60)                # (thousands whose places mean something: tag team, ground, corner, apron, dives)
STANDING, OFF = -700, 250                        # (root height, 2011's units; a victim further than this from the origin is off it)


def _ids(area):
    """{clip id: (person, part)} of an area, by the names a clip can have"""
    h = np.uint64(0xCBF29CE484222325)
    prime = np.uint64(0x100000001B3)
    digits = '%05d' % area
    n = len(PEOPLE) * PARTS
    v = np.full(n, h, np.uint64)
    text = np.array([[ord(c) for c in '%s%s%03d' % (digits, p, k)] for p in PEOPLE for k in range(PARTS)], np.uint64)
    with np.errstate(over='ignore'):
        for i in range(text.shape[1]):
            v = (v ^ text[:, i]) * prime
    return {int(x): (i // PARTS, i % PARTS) for i, x in enumerate(v)}


def plain(name):
    """a name as 2011 can write it (2K24's are UTF-8: curly quotes, accents)"""
    try:
        name = name.encode('latin-1').decode('utf-8')
    except (UnicodeEncodeError, UnicodeDecodeError):
        pass
    for a, b in (('\u2018', "'"), ('\u2019', "'"), ('\u201c', '"'), ('\u201d', '"'), ('\u2013', '-'), ('\u2014', '-'), ('\u2026', '...')):
        name = name.replace(a, b)
    return name.encode('latin-1', 'ignore').decode('latin-1').strip()


def move_table(data):
    """[(name, area)] from CAMMoveData.jsfb"""
    fb = k24_anim.FB(data)
    root = fb.u32(0)
    for i in range(len(fb.fields(root))):
        o = fb.at(root, i)
        if not o:
            continue
        v = fb.ind(o)
        out = []
        for k in range(fb.u32(v)):
            t = fb.ind(v + 4 + 4 * k)
            a, b = fb.at(t, 0), fb.at(t, 1)
            if a and b:
                out.append((fb.string(a).strip(), fb.u32(b)))
        return out
    raise ValueError('the list of moves is laid out in a way that is not read yet')


class Clips:
    """What w13_retarget.Retarget asks its source for: world(block, frame) -> a 4x4 per bone of KR.MAP, in 10 x 2011's units."""

    def __init__(self, bones, ratio):
        self.ratio = ratio
        need = set()
        ix = {b.name: i for i, b in enumerate(bones)}
        for n in list(KR.MAP.values()) + ['J_anim_origin', 'base']:
            i = ix[n]
            while i >= 0 and i not in need:
                need.add(i)
                i = bones[i].parent
        order = sorted(need)
        new = {i: k for k, i in enumerate(order)}
        self.bones = []
        for i in order:
            b, c = bones[i], k24_anim.Bone()
            for s in ('name', 'hash', 't', 'q'):
                setattr(c, s, getattr(b, s))
            c.parent = new.get(b.parent, -1)
            self.bones.append(c)
        at = {b.name: i for i, b in enumerate(self.bones)}
        self.pick = [at[s] for s in KR.MAP.values()]
        self.origin, self.base = at['J_anim_origin'], at['base']

    def world(self, m, f):
        clip = m['clip']
        pos, rot = k24_anim.pose(self.bones, clip, f)
        o = self.origin if any(t.hash == k24_anim.ORIGIN for t in clip.tracks) else self.base
        Ro, po = KR.qmat(rot[o]), np.array(pos[o])
        out = []
        for i in self.pick:
            W = np.eye(4)
            W[:3, :3] = Ro.T @ KR.qmat(rot[i])
            W[:3, 3] = self.ratio * (Ro.T @ (np.array(pos[i]) - po))
            out.append(W if m.get('pre') is None else m['pre'] @ W)
        return out


class Retarget(WR.Retarget):
    def __init__(self, src):
        T = KR.Target()
        T.calibrate(src)
        self.s11, self.twist = T.S, True
        self.p13 = Clips(src.bones, 10 * T.scale)
        self.C = [(T.S.idx[b], T.C[b]) for b in KR.MAP]

    def targets(self, W):
        return {j: (w[:3, :3] @ C, 0.1 * w[:3, 3]) for w, (j, C) in zip(W, self.C)}


class Game24:
    def __init__(self, src):
        self.ents = k24_props.entries(src)
        self.situation, self.skipped = {}, []
        d = self._read(MOVES, 'list of moves')
        self.waze = {}
        for name, area in move_table(d):
            name = plain(name)
            if area // 1000 in KINDS and re.search(r'[A-Za-z0-9]', name) and not PART.search(name):
                self.waze.setdefault(area, name)
        self.banks = sorted((int(m.group(1)), int(m.group(2)), p) for p in self.ents for m in [BANK.match(p)] if m)
        if not self.banks:
            raise k24_props.Bad('This game has no moves where WWE 2K24 has them: they are not read yet.')
        self._bank = (None, None)
        self._index = None
        self._rt = None

    def _read(self, path, what):
        e = next((self.ents[p] for p in sorted(self.ents) if p == path or p.endswith('/' + path)), None)
        if e is None:
            raise k24_props.Bad('This game has no %s where WWE 2K24 has it: its moves are not read yet.' % what)
        return e[0].read(e[1])

    def index(self):
        """{area: {0: (category, area)}} - the category is the area's thousand (2K24's own is not read)"""
        if self._index is None:
            self._index = {a: {0: ('K%02d' % (a // 1000), a)} for a in self.waze if any(lo <= a <= hi for lo, hi, _p in self.banks)}
        return self._index

    def record(self, cat, area):
        """[{'block': <part, 4 digits><person, 4>, 'frames', 'tracks', 'clip'}] of a move, as yanm_decode's blocks"""
        ids, out = _ids(area), []
        for lo, hi, p in self.banks:
            if not lo <= area <= hi:
                continue
            if self._bank[0] != p:
                c, e = self.ents[p]
                self._bank = (p, k24_anim.Bank(c.read(e)))
            b = self._bank[1]
            for i, x in enumerate(b.ids):
                if b.extra[i] == area and x in ids:
                    who, part = ids[x]
                    clip = b.clip(i)
                    out.append(dict(block='%04d%04x' % (part, who), frames=clip.frames, tracks={}, clip=clip))
        if not out:
            raise k24_props.Bad('2K24 has the name of this move but no animation for it.')
        self._square(area, out)
        return sorted(out, key=lambda b: b['block'])

    def _square(self, area, blocks):
        """Some standing pairs are stored a quarter or half turn round and off the origin (F-5 2, Rock Bottom 2: 90 degrees, 38 cm):
        b['pre'] brings the victim to the origin facing -z, as in the other moves, and the attacker with him."""
        at = {b['block']: b for b in blocks}
        if area // 1000 in PLACED or not {'00000000', '00000001'} <= set(at):
            return
        R, S = self.retarget(), self.retarget().s11
        (ra, _a), (rv, ang) = (R.solve(R.p13.world(at[k], 0)) for k in ('00000000', '00000001'))
        if ra[1] > STANDING or rv[1] > STANDING:
            return
        f = S.pose(rv, ang)[S.idx['koshi']][:3, 2]
        turn = np.round(np.arctan2(f[0], f[2]) / (np.pi / 2)) * (np.pi / 2)
        if not turn and np.hypot(rv[0], rv[2]) < OFF:
            return
        pre, c, s = np.eye(4), np.cos(-turn), np.sin(-turn)
        pre[:3, :3] = [[c, 0, s], [0, 1, 0], [-s, 0, c]]
        v = R.p13.world(at['00000001'], 0)[0][:3, 3].copy()   # (his pelvis)
        v[1] = 0
        pre[:3, 3] = -(pre[:3, :3] @ v)
        for b in blocks:
            b['pre'] = pre

    def face_events(self, area, part, who):
        """(the clip's frames, [(clip frame at 60 a second, 2K24 expression name)]) of a move's clip - its "PlayFace"
        events, read from AnimSystem/ratanim.adefs (k24_anim.triggers / arguments) - or None when it has none"""
        if getattr(self, '_adefs', None) is None:
            ad = k24_anim.adefs_open(self._read('animsystem/ratanim.adefs', 'events'))
            want = ('PlayFace', 'Expression')
            self._adefs = (ad, {k24_anim.fnv64(w): w for w in want}, k24_anim.arguments(ad), {})
        ad, by, pool, names = self._adefs
        name = '%05d%s%03d' % (area, PEOPLE[who], part)
        best = None
        for m in re.finditer(name.encode() + rb'\x00', ad):      # (a clip has several nodes: the fullest)
            end = ad.find(b'edon', m.end())
            node = ad[m.start():min(end if end > 0 else len(ad), m.start() + 60000)]
            got = []
            for frame, ev, args in k24_anim.triggers(node, by):
                if ev != 'PlayFace':
                    continue
                h = next((pool[i][1] for i in args if i < len(pool) and by.get(pool[i][0]) == 'Expression'), None)
                if h is None:
                    continue
                if h not in names:
                    if not names:   # (the expressions' names: every text of the file that starts as they do)
                        for w in set(re.findall(rb'(?i)(?:Face_|Custom)[A-Za-z0-9_]*', ad)):
                            names.setdefault(k24_anim.fnv64(w.decode()), w.decode())
                    names.setdefault(h, '')
                got.append((int(round(frame)), names[h]))
            if got and (best is None or len(got) > len(best)):
                best = got
        if not best:
            return None
        frames = 0
        want = next((x for x, v in _ids(area).items() if v == (who, part)), None)
        for lo, hi, p in self.banks:
            if lo <= area <= hi and not frames:
                if self._bank[0] != p:
                    c, e = self.ents[p]
                    self._bank = (p, k24_anim.Bank(c.read(e)))
                b = self._bank[1]
                for i, x in enumerate(b.ids):
                    if b.extra[i] == area and x == want:
                        frames = struct.unpack_from('<H', b.d, b.offsets[i] + 16 + 0x26)[0]
        return frames, best

    def retarget(self):
        if self._rt is None:
            skel = self._read('skel_male_std.jsfb', 'skeleton')
            model = self._read('basemodel/basemodel.mdl', 'body')
            self._rt = Retarget(KR.Source(skel, None, model))
        return self._rt
