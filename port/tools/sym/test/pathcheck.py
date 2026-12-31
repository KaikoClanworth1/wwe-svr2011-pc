"""Before a game is queued: can the test's man reach every spot of his tour? No game; the room's own floor and walls (played.Nav).

    py pathcheck.py gates:<world> <mods folder>                 every gate of a world, from every place one comes in at
    py pathcheck.py starts:<tests file> <mods folder>           the start places of every test in it: a floor there, no wall within a man's width
    py pathcheck.py <realmatch test> <mods folder> [...]      e.g.  py pathcheck.py weapons "E:/SvR2011 Work/sym/mods_7"

The tours of realmatch.py are walked by a man on paper: goto = a way over the room's collision, gate = the way to the gate, then the
first place of arrival behind it, push = straight on until a wall. Not known here: the opponent, traffic, the train's timetable, what
a button does. Exit 1: a spot can't be reached. A spot he is only meant to push from counts within the tour's own tolerance.
"""
import quiet  # noqa: F401  (ends here while hctp-baseline measures)
import numpy as np  # noqa: E402
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import realmatch as R  # noqa: E402
import symtest  # noqa: E402

TESTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'tests', 'realmatch.txt')


def doors(mod):
    """-> {door: (its room, the door behind, (x, y, z), its first place of arrival)}, the first room"""
    out, room, first = {}, None, None
    for l in open(os.path.join(mod, 'hctp.txt'), encoding='utf-8'):
        w = l.split()
        if w[:1] == ['room']:
            room = int(w[1])
            first = first or room
        elif w[:1] == ['door']:
            a = [float(v) for v in w[8].split(';')[0].split(',')]
            out[int(w[1])] = (room, int(w[2]), tuple(map(float, w[3:6])), a)
    return out, first


class Paper(R.Man):
    def __init__(self, mod, start):
        self.mod, self.navs, self.frame, self.bad = mod, {}, 0, []
        self.doors, room = doors(mod)
        if not start:                                   # (no places of the test's own: the room's)
            start = next(l[6:] for l in open(os.path.join(mod, 'manifest.txt'), encoding='utf-8') if l.startswith('start='))
        man = [tuple(float(v) for v in p.split(',')) for p in start.strip().split(';')[:2]]
        self.s = {i: {'room': room, 'pose': 'idle', 'pos': (p[0], p[3] if len(p) > 3 else 0.0, p[1])} for i, p in enumerate(man)}
        for i in self.s:
            self.floor(i)

    def floor(self, i=0):
        p = self.s[i]
        x, y, z = p['pos']
        h = self.nav(p['room']).heights(round(x / 2), round(z / 2))
        p['pos'] = (x, min(h, key=lambda v: abs(v - y)) if h else y, z)

    def say(self, ok, text):
        print(('  ok   ' if ok else '  BAD  ') + text)
        if not ok:
            self.bad.append(text)

    def goto(self, x, z, y=None, tol=2.5, sec=25, run=False, quiet=False):
        p = self.s[0]
        way, off = self.nav(p['room']).path(p['pos'], (x, p['pos'][1] if y is None else y, z), tol)
        far = sum(math.dist(a[::2], b[::2]) for a, b in zip([p['pos']] + way, way))
        at = way[-1] if way else p['pos']
        need = far / (47 if run else 18)                # (units a second at a run and at a walk)
        ok = off <= max(tol, 3.0)
        self.say(ok, f'room {p["room"] or ""}: ({p["pos"][0]:.0f}, {p["pos"][2]:.0f}) -> ({x:g}, {z:g}): '
                     + (f'{far:.0f} units, {need:.0f} s' if ok else f'comes only within {off:.0f}, to ({at[0]:.0f}, {at[2]:.0f})'))
        if ok and need > sec * 1.5:
            self.say(False, f'  too far for the {sec:g} s he has')
        p['pos'] = at
        return ok

    def push(self, dx, dz, sec, btn='-'):
        p, L = self.s[0], math.hypot(dx, dz) or 1
        nav, (x, y, z) = self.nav(p['room']), p['pos']
        x0, z0 = x, z
        for _ in range(int(sec * (47 if btn == 'LB' else 18))):
            nx, nz = x + dx / L, z + dz / L
            h = [v for v in nav.heights(round(nx / 2), round(nz / 2)) if abs(v - y) < 3.2]
            if not h or nav.blocked(round(nx / 2), round(nz / 2), h[0]):
                break
            x, y, z = nx, h[0], nz
        p['pos'] = (x, y, z)
        print(f'       pushes ({dx:g}, {dz:g}) for {sec:g} s: {math.hypot(x - x0, z - z0):.0f} units, to ({x:.0f}, {z:.0f})')

    def stick(self, dx, dz, ms, btn='-', mag=1.0):
        pass                                            # (short nudges)

    def gate(self, x, z, dx, dz):
        near = [(math.dist((x, z), d[2][::2]), n) for n, d in self.doors.items() if d[0] == self.s[0]['room']]
        off, n = min(near) if near else (1e9, None)
        self.say(off < 6, f'room {self.s[0]["room"]}: gate at ({x:g}, {z:g}) is door {n}' + ('' if off < 6 else f', but {off:.0f} away'))
        if not self.goto(x - 8 * dx, z - 8 * dz, tol=4, sec=15) or off >= 6:
            return False
        there = self.doors.get(self.doors[n][1])
        self.say(there is not None, f'door {n} leads to door {self.doors[n][1]}, room {there[0] if there else "none here"}')
        if not there:
            return False
        for i, m in self.s.items():
            m.update(room=there[0], pos=(there[3][0] + 20 * i, there[2][1], there[3][1]))
        self.floor()
        return True

    def climb(self, x, z, dx, dz, sec=3):
        self.goto(x - 20 * dx, z - 20 * dz, tol=2.5, sec=12)
        self.push(dx, dz, 1.0, 'LB')

    def until(self, text, sec):
        print(f'       waits for: {text}')
        return True

    def poll(self): pass
    def wait(self, sec, cond=None): pass
    def press(self, b, ms=120): pass
    def shot(self, name): pass
    def me(self): return self.s[0]
    def com(self): return self.s[1]
    def tell(self, i=0): return str(self.s[i]['pos'])
    def feet(self, i=0): return True


def gates(mod):
    """from each door's first place of arrival to each other gate of that room -> how many can't be reached"""
    m = Paper(mod, None)
    for a, da in m.doors.items():
        for b, db in m.doors.items():
            if da[0] == db[0]:
                x, z = da[3][0], da[3][1]
                m.s[0].update(room=da[0], pos=(x, da[2][1], z))
                m.floor()
                (gx, gy, gz), at = db[2], db[3]
                d = math.hypot(gx - at[0], gz - at[1]) or 1
                m.goto(gx - 8 * (gx - at[0]) / d, gz - 8 * (gz - at[1]) / d, gy, tol=6, sec=60)         # (Y works from further off than that)
                if m.bad and m.bad[-1][0] != '*':
                    m.bad[-1] = '*'
                    print('       ^ in at door %d, to door %d' % (a, b))
    return len(m.bad)


def starts(file, mods):
    import re
    bad = 0
    for l in open(file, encoding='utf-8'):
        m = re.match(r'\[([^:\]]+)', l)
        if m:
            name, room = m[1].strip(), None
        elif l.startswith('room '):
            room = l.split()[1]
        elif l.startswith('start ') and room and os.path.isdir(os.path.join(mods, room)):
            mod = os.path.join(mods, room)
            man = Paper(mod, None)
            for i, q in enumerate(l[6:].strip().split(';')):
                v = [float(x) for x in q.split(',')]
                nav, c = man.nav(man.s[0]['room']), (round(v[0] / 2), round(v[1] / 2))
                y, h = v[3] if len(v) > 3 else 0.0, nav.heights(*c)
                on = min(h, key=lambda k: abs(k - y))
                edge = np.concatenate([nav.floors, nav.walls]).reshape(-1, 3)      # (a room may have no floor piece of its own)
                out = any(not edge[:, k].min() <= w <= edge[:, k].max() for k, w in ((0, v[0]), (2, v[1])))
                why = 'outside the room' if out else f'floor at {on:.0f}, not {y:.0f}' if abs(on - y) > 4 else 'a wall within 4.6' if nav.blocked(*c, on) else ''
                if why:
                    bad += 1
                    print(f'  BAD  {name} ({room}): man {i} at ({v[0]:g}, {v[1]:g}): {why}')
    return bad


def main(argv):
    bad = 0
    tests = argv[:-1]
    for name in tests:
        if name.startswith('starts:'):
            n = starts(os.path.join(os.path.dirname(TESTS), name[7:]), argv[-1])
            print(f'[{name}] {n} start places to look at')
            bad += n
            continue
        if name.startswith('gates:'):
            n = gates(os.path.join(argv[-1], name[6:]))
            print(f'[{name}] ' + ('every gate can be reached' if not n else f'{n} ways can NOT be walked'))
            bad += n
            continue
        t = symtest.load(TESTS, name)[0]
        print(f'[{name}] {t["room"]}')
        m = Paper(os.path.join(argv[-1], t['room']), t.get('start'))
        if name in R.PLANS:
            for spot, x, z, y, _ in R.PLANS[name]:
                m.goto(x, z, y, tol=5, sec=9)
        else:
            getattr(m, 't_' + name)() if hasattr(m, 't_' + name) else [m.goto(w[1], w[3], w[2]) for w in R.Man.arms(m)]    # (arms<room>)
        print(f'  {"every spot can be reached" if not m.bad else "%d spots can NOT be reached" % len(m.bad)}')
        bad += len(m.bad)
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
