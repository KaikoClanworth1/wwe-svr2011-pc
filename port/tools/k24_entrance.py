"""WWE 2K24 entrance -> SvR 2011 entrance (tools/entrance_port.py, game id wwe2k24).

What 2K24 has (measured on the files, 25 Dec 2026):
- Cutscene/CutsceneAssembly/Entrance/<n>_ENT_<kind>_<name>_<M|F>_<Face|Heel>.jsfb: 602 entrances, five scenes each, Intro Stage
  Ramp RingIn Ring - 2011's own five segments (x 0 5 10 15 20), and CaeAdvanced/<10000 + 1000k + n>: 2011's own part numbers.
- Animation/Entrance/<n>.anims: every track of it; a clip's id is FNV-1a 64 of its name in small letters:
  <n>_a_<x>_<m|wm> the entrant (_facial the face), <n>_<x>_c0 the camera, <n>_<x>_o<prop>, <n>_<x>_r<object> the ropes.
- The world is 2011's (stage, ramp, ringside and ring at the same places, 1 unit = 1 cm); only the ring is lower: people stand
  10.6 on it above the floor, 2011's 11.9. height() moves that much, people and cameras alike.
- The camera: track CAM the eye's place and turn (it looks along +y of its own axes), track ZOOM three view angles in radians
  (not a rotation): up-down at 4:3, across, up-down at 5:3.

The script is 2011's General Entrance (522): its first segment (the hidden intro), lights and start events; the entrant's body
and fingers and the camera are 2K24's. Not converted: 2K24's intro scene, ropes, props, face, events (sounds, fire, lights).

Team entrances (27 Dec 2026, read on the files; none has run in a game): 2K24 has no assembly file for them, only
Cutscene/<n>_cdef.jsfb, whose clip lines are "<object>, <clip>.yma" between backslashes and whose last text is the name (1301_ENT_TAG_Hardy_Boyz_M_Face,
cut at 30 letters). The members are on 2011's own objects: the entrant 0, the partners 4 and 5 (clips <n>_b_.., <n>_c_..; a
woman beside a man <n>_a_.._wm on 4). Tag teams are mostly 1300-1399 and the champions' 12xx, trios 18xx; a fourth member
(object 6, 9 entrances) has no place in 2011 and is left out. Their places in the script: the entrant's own slots under the
partner's track number; the people already out stand where 2011's own tag (702) / trio (770) scripts put them.
"""
import math
import os
import re
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import face_tracks as FACE  # noqa: E402
import finger_retarget as FR  # noqa: E402
import k24_anim  # noqa: E402
import k24_face  # noqa: E402
import k24_moves as KM  # noqa: E402
import k24_props  # noqa: E402
import k24_retarget as KR  # noqa: E402
import ps2_teams  # noqa: E402
import svr08_entrance as S  # noqa: E402
import w13_retarget as WR  # noqa: E402
import wwe13_entrance as W13  # noqa: E402
import ymks  # noqa: E402

DONOR = 522
SCENES = (5, 10, 15, 20)
ASSEMBLY = re.compile(r'^cutscene/cutsceneassembly/entrance/(\d+)_ent_(.+)\.jsfb$')
CAM, ZOOM = 0x063bdce7, 0xa159b3e5
CDEF = re.compile(r'^cutscene/(\d+)_cdef\.jsfb$')
PARTNERS = (4, 5)                                  # (2011's and 2K24's objects of a team's second and third member)
MODEL_ENTRANT = 16102                              # (the preview body: the entrant takes its place)
# heights, 10 cm, of a standing person's pelvis: (2K24's, where 2011's goes for the feet to stand as 2011's own do: ankles at
# 11.0 / -1.0 / -8.0) on the turnbuckle's middle pad, on the mat, on the floor - measured over 60 of 2011's entrances
LEVELS = ((-18.7, -16.5), (-10.5, -9.5), (0.1, 2.5))
LEG24 = 103.0                                      # (cm: the pelvis over the toes of a standing person)
FINGERS = ('Thumb', 'Index', 'Middle', 'Ring', 'Pinky')


ENTRANCE_FACES = True      # (2K24's own face on an entrance; False: every scene takes 2011's own face, as before the face work)


def height(y):
    """a 2K24 height (cm, downward) in 2011's world (cm): by LEVELS between its levels, past the ends the distance is kept"""
    a, b = [[10 * v[i] for v in LEVELS] for i in (0, 1)]
    at = min(max(y, a[0]), a[-1])
    return float(np.interp(at, a, b)) + y - at


class Fingers(FR.Retarget):
    """2K24's finger bones for finger_retarget: the rest pose from the skeleton, the pose from the clip"""

    def __init__(self, bones):
        self.bones = bones
        self.at = {b.name: i for i, b in enumerate(bones)}
        pos, rot = k24_anim.pose(bones, _Still(), 0)
        rest = {}
        for y, (_s11, s13, _kb) in FR.HANDS.items():
            side = s13.strip()[-1] if s13.strip()[-1] in 'LR' else ('L' if ' L' in s13 else 'R')
            for F, nm in enumerate(FINGERS):
                parent = self.at[KR.MAP['l_te' if side == 'L' else 'r_te']]
                for J in range(3):
                    i = self.at['J_%sF%d_%s' % (nm, J + 1, side)]
                    Rp = KR.qmat(rot[parent])
                    rest[FR.name13(s13, F, J)] = (tuple(Rp.T @ (np.array(pos[i]) - np.array(pos[parent]))),
                                                  tuple(FR.euler_zyx(Rp.T @ KR.qmat(rot[i]))))
                    parent = i
        self.side = {s13: ('L' if s13.strip()[-1] == 'L' or ' L' in s13 else 'R') for _a, s13, _k in FR.HANDS.values()}
        FR.Retarget.__init__(self, fingers13=rest)

    def _local13(self, m, f, s13):
        if m.get('_at') != f:
            m['_at'], m['_rot'] = f, k24_anim.pose(self.bones, m['clip'], f)[1]
        rot, side, out = m['_rot'], self.side[s13], {}
        for F, nm in enumerate(FINGERS):
            p = KR.qmat(rot[self.at[KR.MAP['l_te' if side == 'L' else 'r_te']]])
            for J in range(3):
                q = KR.qmat(rot[self.at['J_%sF%d_%s' % (nm, J + 1, side)]])
                out[(F, J)] = p.T @ q
                p = q
        return out


class _Still:
    tracks, frames = (), 1


def finger_tracks(ft, clip, nf):
    out, m = {}, dict(clip=clip)
    moved = {t.hash for t in clip.tracks}
    for y, (_s11, s13, _kb) in FR.HANDS.items():
        if not any(k24_anim.track_hash('J_%sF1_%s' % (n, ft.side[s13])) in moved for n in FINGERS):
            continue
        recs, last = [], None
        for f in range(nf):
            shape = ft.hand_angles(m, min(2 * f, clip.frames - 1), y)
            if shape != last or f == nf - 1:
                recs.append((f, FR._record(shape, f == 0)))
                last = shape
        out[y] = ymks.build_stream(ymks.make_stream(recs, nf))
    return out


def zoom(ch, x, frames):
    """the up-down view angle (radians) of ZOOM's channel at a frame: the three values without the fourth number the reader
    makes for a rotation - the one whose absence leaves 4:3 between the first two"""
    v = ch.values[min(len(ch.values) - 1, int(round(x * (len(ch.values) - 1) / max(1, frames - 1))))]
    q = [v[1], v[2], v[3], v[0]]
    best = min((abs(math.tan(b / 2) / max(1e-6, math.tan(a / 2)) - 4 / 3.0), a) for i in range(4)
               for a, b, _c in [[w for k, w in enumerate(q) if k != i]] if 0 < a < 3 and 0 < b < 3)
    return best[1]


def camera_track(clip, nf, events):
    by = {t.hash: t for t in clip.tracks}
    if CAM not in by or by[CAM].pos is None:
        raise ValueError('a camera laid out in a way that is not read yet')
    recs = []
    for f in range(nf):
        x = min(2 * f, clip.frames - 1)
        eye, R = np.array(clip.sample(by[CAM].pos, x), float), KR.qmat(clip.sample(by[CAM].rot, x))
        ax = -R[:, 1]
        up = min((R[:, 0], -R[:, 0], R[:, 2], -R[:, 2]), key=lambda a: a[1])   # (up is -y)
        ay = -up                                   # (2011's camera: x back, y down, z across)
        rot = WR.euler_zyx(np.column_stack([ax, ay, np.cross(ax, ay)]))
        fov = zoom(by[ZOOM].rot, x, clip.frames) if ZOOM in by else 0.7217
        eye[1] = height(eye[1])
        pose = ymks.encode_camera(dict(mode=1, count=0, raw=(tuple(float(v) * 10.0 for v in eye), rot, float(fov))))
        recs.append((f, ymks.join_record(b''.join(events.get(f, [])), pose)))
    return ymks.build_stream(ymks.make_stream(recs, nf))


def start_events(data, T, nf, keep=()):
    """{frame: [event]} of a donor track: what it sets as the segment starts, and ops of `keep` at their share of it"""
    out, recs = {}, list(ymks.parse_stream(data).records()) if data else []
    last = max([f for f, _r in recs] + [1])
    for f, r in recs:
        ev, _p = ymks.split_record(r)
        for op, b in (ymks.parse_events(ev, T)[0] if ev else ()):
            if f == 0 or op in keep:
                out.setdefault(min(nf - 1, f * (nf - 1) // last), []).append(bytes(b))
    return out


class Game:
    def __init__(self, src):
        self.ents = k24_props.entries(src)
        self.names, self._teams, self.cache = {}, None, None   # (cache: a folder the scene-file list is kept in)
        self.src = src
        for p in self.ents:
            m = ASSEMBLY.match(p)
            if m:
                self.names[int(m.group(1))] = m.group(2)
        if not self.names:
            raise k24_props.Bad('This game has no entrances where WWE 2K24 has them: they are not read yet.')

    def read(self, path):
        c, e = self.ents[path]
        return c.read(e)

    def cdef(self, n):
        """(the entrance's name in its scene file or None, {object: [(clip name, m | wm)]} of the people with a body clip)"""
        try:
            d = self.read('cutscene/%d_cdef.jsfb' % n)
        except KeyError:
            return None, {}
        who = {}
        for m in re.finditer(rb'\\(\d\d)\\%d_([A-Za-z0-9_]+?)_05_(W?M)\.yma' % n, d):
            who.setdefault(int(m.group(1)), []).append((m.group(2).decode().lower(), m.group(3).decode().lower()))
        names = re.findall(rb'\d+_ENT_([\x21-\x7e]{3,})', d, re.I)
        return (names[-1].decode() if names else None), who

    def teams(self):
        """{number: (name, 'tag' | 'trio' | None)}: the entrances without an assembly file (the team ones among them), by their
        scene files; one that has no bank or no name isn't an entrance (victories, talk scenes)."""
        if self._teams is None:
            # (the names are in some 450 scene files, 20 seconds to read on the whole game: read once and kept in the
            # player's Mods\.convert, under the archives' names, sizes and dates)
            import hashlib
            import json
            kept = None
            if self.cache and os.path.isdir(self.src):
                mark = sorted((n.lower(), os.path.getsize(os.path.join(self.src, n)), int(os.path.getmtime(os.path.join(self.src, n))))
                              for n in os.listdir(self.src) if n.lower().endswith('.cak'))
                kept = os.path.join(self.cache, 'k24_entrances_%s.json' % hashlib.sha1(repr(mark).encode()).hexdigest()[:12])
                try:
                    with open(kept, encoding='utf-8') as f:
                        self._teams = {int(k): tuple(v) for k, v in json.load(f).items()}
                    return self._teams
                except (OSError, ValueError):
                    pass
            self._teams = {}
            for p in self.ents:
                m = CDEF.match(p)
                n = int(m.group(1)) if m else None
                if n is None or n in self.names or 'animation/entrance/%d.anims' % n not in self.ents:
                    continue
                name, who = self.cdef(n)
                if name and 0 in who:
                    more = [o for o in PARTNERS if o in who]
                    self._teams[n] = (name, {(4,): 'tag', (4, 5): 'trio'}.get(tuple(more)), 6 in who)
            if kept:
                try:
                    os.makedirs(self.cache, exist_ok=True)
                    with open(kept, 'w', encoding='utf-8') as f:
                        json.dump(self._teams, f)
                except OSError:
                    pass
        return self._teams

    def list(self):
        """[(number, name, team)]: team = None for a single entrance"""
        cut = r'(?:_(?:m|f|mf|fm|w))?(?:_(?:face|heel|fac|fa|hee|he|h))?_?$'
        out = []
        for n, s in sorted(self.names.items()):
            m = re.match(r'(single|gen|mang|tag|trio)_(.+?)' + cut, s)
            name = m.group(2) if m else s
            out.append((n, name.replace('_', ' ').title(), None))
        for n, (s, team, four) in sorted(self.teams().items()):
            low = s.lower()                        # (a generic one keeps its words: "Generic Trio M Heel Var1")
            champ = bool(re.match(r'(?:tag_)?champ_', low))   # (the same superstar's walk with a title belt)
            name = 'generic_' + low[4:] if low.startswith('gen_') else re.sub(cut, '', re.sub(r'^(?:(?:tag|trio|champ|single|mang)_)+', '', low)) or s
            # (a team of four: 2011 has places for three - the list says so before the player picks it)
            out.append((n, name.replace('_', ' ').title() + (' (champion)' if champ else '') + (' (three of four)' if four and team else ''), team))
        return out

    def people(self, n):
        """{object: [(name, m | wm)]} the members' clips are called by: the entrant's <n>_a_<x>_m (_wm for women, a few by the
        superstar's name), a partner's <n>_b_.. / <n>_c_.. on objects 4 and 5"""
        who = self.cdef(n)[1]
        out = {0: [('a', 'm'), ('a', 'wm')] + who.get(0, [])}
        for o in PARTNERS:
            if o in who and (o == 4 or 4 in out):
                out[o] = who[o]
        return out

    def bank(self, n):
        return k24_anim.Bank(self.read('animation/entrance/%d.anims' % n))


_open = {}


def game(src):
    return _open.setdefault(src, Game(src)) if src in _open else _open.setdefault(src, Game(src))


def convert(src, entrance, number, name, rep, game_pac, progress=None):
    g = game(src)
    if entrance not in g.names and entrance not in g.teams():
        raise k24_props.Bad('2K24 has no entrance %d.' % entrance)
    stock, _props = W13.stock_2011(game_pac)
    if DONOR not in stock:
        raise ValueError("2011's General Entrance (%d) isn't in the game's pac folder" % DONOR)
    evp0, bank0 = stock[DONOR]
    bank = g.bank(entrance)
    at = {x: i for i, x in enumerate(bank.ids)}

    def clip(*names):
        i = next((at[k24_anim.fnv64(n)] for n in names if k24_anim.fnv64(n) in at), None)
        return None if i is None else bank.clip(i)
    who = g.people(entrance)
    bodies = {o: {x: clip(*('%d_%s_%02d_%s' % (entrance, a, x, b) for a, b in names)) for x in SCENES} for o, names in who.items()}
    lost = [x for x in SCENES if bodies[0][x] is None]
    if lost:
        raise k24_props.Bad('This entrance is stored another way (no body in scene %s): not read yet.' % ', '.join(str(x // 5) for x in lost))
    for o in PARTNERS:                             # (a partner without all four scenes: left out, and so is the one after him)
        if o in bodies and any(c is None for c in bodies[o].values()):
            rep['warnings'].append('member %d has no body in every scene: left out' % (PARTNERS.index(o) + 2))
            bodies = {k: v for k, v in bodies.items() if k < o}
    members = sorted(bodies)
    find = lambda end: g.read(next(p for p in sorted(g.ents) if p.endswith('/' + end)))   # noqa: E731
    source = KR.Source(find('skel_male_std.jsfb'), None, find('basemodel/basemodel.mdl'))
    R = KM.Retarget(source)
    legs = R.p13.ratio                             # (2011 is smaller: legs 0.94)
    R.p13.ratio = 1.0                              # (centimetres)
    ft = Fingers(source.bones)

    e = dict(evp0, num=number, objs=[dict(o, slots=list(o['slots'])) for o in evp0['objs']])
    nm = (name or dict((n, t) for n, t, _k in g.list())[entrance].replace(' (three of four)', '').replace(' (champion)', ' Champ')).encode('latin-1', 'replace')[:29]
    e['name'] = nm + bytes(30 - len(nm))
    e['tail'] = dict(evp0['tail'], num=number) if isinstance(evp0.get('tail'), dict) else evp0.get('tail')
    e['objs'][0]['model'] = MODEL_ENTRANT
    if len(members) > 1:
        # (a team: the people already out where 2011's own tag / trio scripts have them - ps2_teams.members' way - and each
        # partner the entrant's own slots under his own track number)
        if ps2_teams.WAITING[len(members) - 1] not in stock:
            raise ValueError("2011's entrance %d (the waiting people's places) isn't in the game's pac folder" % ps2_teams.WAITING[len(members) - 1])
        waiting = stock[ps2_teams.WAITING[len(members) - 1]][0]['objs']
        for i in ps2_teams.PLACES:
            if i < len(e['objs']) and i < len(waiting) and waiting[i]['nslots'] == e['objs'][i]['nslots']:
                e['objs'][i] = dict(waiting[i], slots=list(waiting[i]['slots']))
        for o in members[1:]:
            slots = []
            for sl in e['objs'][0]['slots']:
                sl = bytearray(sl)
                struct.pack_into('>I', sl, 4, 25000 + o)
                slots.append(bytes(sl))
            e['objs'][o] = dict(e['objs'][0], idx=o, slots=slots)
    for i, o in enumerate(e['objs']):              # (ropes and turnbuckles: they stay still)
        if W13.kind(o) in ('rope', 'turnbuckle'):
            o['slots'] = [s[:2] + b'\0' + s[3:] for s in o['slots']]
    cam = next(i for i, o in enumerate(e['objs']) if W13.kind(o) == 'camera')
    ropes = {25000 + i for i, o in enumerate(e['objs']) if W13.kind(o) in ('rope', 'turnbuckle')}
    ents = [dict(z) for z in bank0.entries if z['id'] not in ropes and not (z['id'] in (25000, 25000 + cam) and z['x'] in SCENES)
            and z['id'] - 25000 not in members[1:]]
    for o in members[1:]:                          # (outside the four scenes - the hidden intro - a partner does what the entrant does)
        ents += [dict(z, id=25000 + o, share=False) for z in bank0.entries if z['id'] == 25000 and z['x'] not in SCENES and z.get('data')]
    donor = {(z['id'], z['x']): z['data'] for z in bank0.entries if z['y'] == 0}

    def add(obj, x, y, nf, data):
        ents.append(dict(y=y, x=x, id=25000 + obj, frames=nf, rt=S.RT_2011, data=data, share=False, tail_off=None))
    lengths = {}
    # 2K24's own face motion: beside each body clip a "<clip>_facial" of curves, one a face shape (k24_face)
    table = rig = None
    faces, face_units = {}, set()
    template = os.path.join(game_pac, 'ch', 'ch104.pac') if game_pac else None
    if template and os.path.isfile(template):
        try:
            table = k24_face.table_for(src, template, g.cache, progress)
            rig = k24_face.Rig(template)
        except Exception as e:   # noqa: BLE001  (the face is an extra: the entrance is made without it)
            rep['warnings'].append("2K24's face motion not converted (%s): 2011's own face stands in" % e)

    def face_clip(o, x):
        for a_, b_ in who[o]:
            i = at.get(k24_anim.fnv64('%d_%s_%02d_%s_facial' % (entrance, a_, x, b_)))
            if i is not None:
                return bank.offsets[i]
        return None
    for k, x in enumerate(SCENES):
        if progress:
            progress(k, len(SCENES), 'scene %d' % (k + 1))
        for o in members:
            c = bodies[o][x]
            nf = (c.frames + 1) // 2
            if o == 0:
                lengths[x] = nf
            keys = []
            for f in range(nf):
                W = R.p13.world(dict(clip=c), min(2 * f, c.frames - 1))
                p = W[0][:3, 3].copy()             # (the pelvis; his size is 2011's, his path 2K24's)
                # (where he stands decides, not his pelvis: a man kneeling on the mat is still on the mat)
                stand = max(w[1, 3] for w in W) - LEG24
                to = np.array([p[0], p[1] + height(stand) - stand, p[2]])
                for w in W:
                    w[:3, 3] = to + legs * (w[:3, 3] - p)
                keys.append(R.solve(W))
            add(o, x, 0, nf, WR.body_track(keys, start_events(donor.get((25000, x)), bank0.T, nf, (193,))))
            for y, data in finger_tracks(ft, c, nf).items():
                add(o, x, y, nf, data)
            fo = face_clip(o, x) if table and ENTRANCE_FACES else None
            if fo is not None:
                try:
                    data, used = k24_face.segment(table, rig, bank.d, fo, nf, FACE.FIRST_EVENTS)
                except Exception as e:   # noqa: BLE001  (a face clip stored another way: 2011's own face on that scene)
                    data, used = None, []
                    rep['warnings'].append("scene %d: 2K24's face clip not read (%s): 2011's own face stands in" % (x // 5, e))
                if data:
                    add(o, x, FACE.FACE_Y, nf, data)
                    faces.setdefault(o, {})[x] = nf
                    face_units.update(used)
        cc = clip('%d_%02d_c0' % (entrance, x))
        if cc is None:
            raise k24_props.Bad('This entrance is stored another way (no camera in scene %d): not read yet.' % (x // 5))
        cn = (cc.frames + 1) // 2
        data = camera_track(cc, cn, start_events(donor.get((25000 + cam, x)), bank0.T, cn))
        add(cam, x, 0, cn, data)
        if any(z['id'] == 25000 + cam and z['x'] == x and z['y'] == 1 for z in bank0.entries):
            add(cam, x, 1, cn, data)
    for o in members:   # (2011's own face on the scenes 2K24 has no face clip for)
        ents += FACE.face_entries({x: n for x, n in lengths.items() if x not in faces.get(o, {})}, o, [(DONOR, bank0)], rep)
    if faces:
        rep['notes'].append("face: 2K24's own on %d scene(s) (%d face units, turned into 2011's face bones; first try, eyes "
                            'and tongue not moved)' % (sum(len(v) for v in faces.values()), len(face_units)))
    ents.sort(key=lambda z: ymks.key_of(z['id'], z['x'], z['y']))
    out = ymks.Bank(b'YMKs' + bytes([0, 1, 0, 0]) + bytes(8) + S.T11, ents)
    out.lead = b''
    rep['notes'].append('scenes: ' + ', '.join('%d frames' % lengths[x] for x in SCENES) + " (30 a second); before them 2011's own hidden intro")
    rep['notes'].append("the script, lights and start events are 2011's General Entrance's; body, fingers and camera are 2K24's")
    rep['dropped'].append("2K24's intro scene, moving ropes, props, %ssounds, fire and lights" % ('' if faces else 'face, '))
    if len(members) > 1:
        rep['notes'].append('a team entrance: %d members (objects %s)' % (len(members), ', '.join(map(str, members))))
    if 6 in g.cdef(entrance)[1]:
        rep['dropped'].append('the fourth member (2011 has places for three)')
    return S.build_evp(e), ymks.write_bank(out)
