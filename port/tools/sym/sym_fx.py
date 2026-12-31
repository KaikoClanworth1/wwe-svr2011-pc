"""SYM's placed emitters (types 0-3, 5, 48, 61, 70 of a room's table 50103) -> 2011 effect scripts in the mod's own pack and the
core's 'fx' lines (hctp/hctp_fx.py writes the scripts; re/re_sym_formats.md 8).

    fx <SYM id> 3 <effect id> 0 0 0 0 0                       444, 445, 452: the code gives the place
    fx <SYM id> 3 <effect id> <x> <y> <z> <yaw> <always>       always 1: types 0, 1 (they never stop); the others wait for
                                                              the code: type 2 on / off by its two times, 5 / 48 / 70 when a
                                                              gimmick switches the id on (after p0 updates, for p1)

A record (CParticleInitBaseParam 0x2e4c90, LocalAction 0x2e6550, LoacalActionInitParticle 0x2e6850): h0 particles at most, h1
tried an update, 1 in h2 of them born, life h3 + h4; f0 place +-, f1 speed along the emitter's -z, f2 the same in every
direction (part of f1), f3-5 the model's scale, f6-8 drift, f9 + pi f10 growth of the scale an update, f11 spin +-, f12 / f13
end of the fade in / start of the fade out (parts of the life), f14 gravity (down), f15 drift down; model: a flat square."""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path[:0] = [HERE, TOOLS, os.path.join(TOOLS, 'hctp'), os.path.join(TOOLS, 'hctp', 'mot')]
import numpy as np  # noqa: E402

import hctp_fx as X  # noqa: E402
import hctp_props  # noqa: E402
import svrfmt as f  # noqa: E402
import sym_gimmicks as K  # noqa: E402
import yobj  # noqa: E402

FIRST, LAST = 100, 254       # effect ids free in 78PK's pack (hctp_fx.NATIVE uses the same)
ADD = (1, 3, 70)             # drawn additive (the constructors' drawType)
SWEAT = (230, 231, 232, 233)   # one per man, the code's too (type 6; a fifth man: none, sym_effects.cpp)
BY_CODE = (444, 445, 452) + SWEAT      # no place of their own: snow puffs at a man hit by a ball, the extinguisher's spray (453, the foot
#                                print, is a flat model instead: sym_lines.py)
LIVE = 160                   # particles alive at most per emitter


def direction(g):
    """the emitter's -z in the frame the effect is placed in (turned by its yaw only), and that frame"""
    Y = np.array(hctp_props.rot_y(g['rot'][1]))
    return K.turned([[0.0, 0.0, -1.0]], g['rot'])[0] @ np.linalg.inv(Y), Y


def script(g, stage, tex):
    r = g['rec']
    pool, tries, chance, life, more = r['h']
    v = r['f']
    M = yobj.read(open(os.path.join(stage, '50101', '%05d.yobj' % r['model']), 'rb').read())
    P = np.concatenate([m['pos'] for m in M.meshes])
    half = np.abs(P).max(0)
    across = max(half[0] * v[3], half[1] * v[4])
    grow = (v[9] + math.pi * v[10]) * max(half[0], half[1])
    life = max(2, life + more)
    d, Y = direction(g)
    side = np.full(3, abs(v[1] * v[2]) * 0.7)            # (rand - rand: most near the middle)
    speed = v[1]
    if g['type'] == 48 and r['p'][2]:                   # (turned away by up to p2 degrees, any way: LocalActionVecLimit)
        a = math.radians(min(180.0, abs(r['p'][2])))
        side = side + abs(v[1]) * (1 - math.cos(a)) / a * np.sqrt(np.clip(1 - d * d, 0, 1))
        speed = v[1] * math.sin(a) / a
    vel = d * speed + np.array([v[6], v[7] + v[15], v[8]]) @ np.linalg.inv(Y)
    rate = tries / max(1, chance)
    rate = min(rate, pool / life)                       # (no free place, no birth)
    births = (round(rate), 0) if rate >= 0.75 else (0, max(1, round(rate * 4)))
    cmds = [X._cmd(0, (births[0], births[1], life, 0, 0, 0, 0, 0), start=1),
            X._cmd(22, (0,) * 8, tex=tex, extra=0x60),
            X._cmd(20, [float(q) for q in vel] + [float(q) for q in side] + [0, 0]),
            X._cmd(21, (0, 0, 0, 0, 0, 360, 0, 0)),
            X._cmd(13, (across, max(0.05, across + grow * life), 0, 0, life, 0, 0, 0)),
            X._cmd(2, (round(life * v[12]), round(life * (1 - v[13])), 0, 0, 0, 0, 0, 0), extra=0x10)]
    if v[14]:
        cmds.append(X._cmd(1, (0, v[14], 0, 1, 0, 0, 0, 0)))
    if v[0]:
        cmds.append(X._cmd(3, (abs(v[0]), 0, 0, 0)))
    if abs(v[11]) >= 0.005:
        cmds.append(X._cmd(5, (0, 180, 0, math.degrees(v[11]) / 2, 0, 0, 0, 0)))
    return X.write_prtc(1 if g['type'] in ADD else 0, min(LIVE, max(1, min(pool, math.ceil(rate * life) + 2))), cmds, tex), M.textures[0]

def has_sweat(stage, rec, bank):
    p = rec and os.path.join(stage, '50101', '%05d.yobj' % rec['model'])
    return bool(p) and os.path.exists(p) and yobj.read(open(p, 'rb').read()).textures[0] in bank


class Pack:
    """the effects of one mod: rooms add their emitters, write() gives the package's entry 1"""

    def __init__(self, gm11):
        self.pk = X._entry1(gm11, '78PK')
        self.out = {i: b for i, b in self.pk.items() if i != 16000}
        self.head = dict(f.pach_read(f.unbpe(X._entry1(gm11, '78HW')[25])))[1]
        self.next, self.looks, self.pairs, self.names, self.left = FIRST, {}, [], {}, []
        self.sweat = {}

    def room(self, stage, bank, dx, dz):
        """-> the room's fx lines"""
        lines, own = [], []
        snow = {g['id'] for g in K.placed(stage)}
        for n in BY_CODE:
            rec = K.table(stage).get(n)
            if n in self.sweat:                                     # (one set of drops for all rooms of a world)
                if has_sweat(stage, rec, bank):
                    lines.append(self.sweat[n])
                continue
            if n in SWEAT and not has_sweat(stage, rec, bank):      # (125, 126, 134: no model; 122, 138: no texture)
                continue
            if rec and (n in snow or n == 452 or n in SWEAT) and os.path.exists(os.path.join(stage, '50101', '%05d.yobj' % rec['model'])):
                own.append(dict(id=n, n=0, pos=None, rot=(0.0, 0.0, 0.0), type=rec['type'], rec=rec))
        for g in K.placed(stage) + own:
            if g['type'] not in K.EMITTERS + (6, 65) or (g['type'] == 61 and g['pos'] is not None):
                continue
            while self.next in self.out:
                self.next += 1
            if self.next > LAST:
                self.left.append(g['id'])
                continue
            look = (g['rec']['model'], g['type'], tuple(g['rec']['h']), g['rec']['f'], tuple(g['rec']['p'][:3]) if g['type'] == 48 else 0,
                    round(g['rot'][0], 1), round(g['rot'][2], 1))
            eff, self.next = self.next, self.next + 1
            if look in self.looks:                                  # (a copy: the script alone, its textures by 16000)
                master, prtc = self.looks[look]
                self.out[eff] = X._pack(f.pach_write([(0, prtc)]))
                self.pairs.append((eff, master))
            else:
                tex = 'Sfx%05d' % eff
                prtc, name = script(g, stage, tex)
                if name not in bank:
                    raise SystemExit('effect %d: texture %s not in the room' % (g['id'], name))
                self.out[eff] = X._pack(f.pach_write([(0, prtc), (1, X._texture_block(self.head, [(tex, X._dds(bank[name]))]))]))
                self.looks[look] = (eff, prtc)
            if g['pos'] is None:
                lines.append('fx %d 3 %d 0 0 0 0 0' % (g['id'], eff))
                if g['id'] in SWEAT:
                    self.sweat[g['id']] = lines[-1]
                continue
            pos, a = hctp_props.to_2011(g['pos'], g['rot'][1], dx, dz)
            lines.append('fx %d 3 %d %.2f %.2f %.2f %.4f %d' % (g['id'], eff, *pos, -a, g['type'] in (0, 1)))
        return lines

    def write(self):
        ents = sorted(self.out.items()) + [(16000, X.share_table(self.pk[16000], self.pairs) if self.pairs else self.pk[16000])]
        return f.pach_write(ents)
