"""realmatch.py - a real match in a SYM room: my man fights with the pad only, the CPU opponent is free (no aid at all).

    py realmatch.py <test of tests/realmatch.txt> <run name> --mods <folder> --exe <svr2011_dbg.exe>
    py realmatch.py --odd <run folder>          only the look for odd things in a finished run

symtest.py starts the game (hidden, muted, waits for memory and for other games); HCTP's played.py (pad only, it reads the
places from the passive per-update log) walks to the opponent, fights, throws him about and goes to the room's places.
The tours below are the same man on a fixed errand, for tests whose rooms have a slanted camera (the stick follows the camera:
a fixed script walks 30 degrees off there); they may have an aid, their test in realmatch.txt says which.
Then the log is searched for things that look wrong whatever the test was about: they are hints for the pictures, no result.
"""
import quiet  # noqa: F401  (ends here while hctp-baseline measures)
import argparse
import collections
import ctypes
import glob
import math
import os
import random
import re
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
HCTP = os.path.join(HERE, '..', '..', 'hctp', 'test')
sys.path[:0] = [HCTP, HERE]
import played  # noqa: E402
from wholelog import logsize, open  # noqa: E402,A004  (game.log with its older parts: it rolls over at 5 MB)
import ulog  # noqa: E402

RUNS = 'E:/SvR2011 Work/hctp/runs'
MAIN = 'D:/Xbox Games Ports/WWE Smackdown Vs Raw 2011/port/runs/svrtest'

# what he visits between the fights: (name, x, z, y, what he does there)
PLANS = {
    'sq': [('lane', 120, -396, None, 'wait'), ('far walk', 120, -345, None, 'whip'), ('paper', 80, -340, None, 'wait'),
           ('lane2', 180, -433, None, 'whip'), ('shops', 170, -485, None, 'press')],
    'car': [('front', 185, -350, None, 'whip'), ('side', 198, -338, None, 'climb'), ('front2', 185, -350, None, 'climb')],
    'sub': [('edge', 104, -430, -9.8, 'whip'), ('turnstiles', 185, -455, -9.8, 'press'), ('train', 97, -403, -9.8, 'train'),
            ('edge2', 104, -380, -9.8, 'whip'), ('train2', 97, -403, -9.8, 'train')],
}


USE = os.environ.get('SYM_USE', 'Y')     # (gates and things: Y up to exe_s8, A in a build with HCTP merged in)
played_on = threading.Event()
SECS = {}          # (the test's length)
SOFT = set()       # (the tests with the CPU's settings turned down: a tour of these runs for its gate at once, a gate test waits for no loss)
ROUTE = {}         # (a short tour's rooms in order, out of the test's own text: 'route 122-123-122')
EASY = 'SVR2011_TEST_DIFFICULTY=0'       # (the player's own option DIFFICULTY: EASY, no aid to a man: whether a row counts by it is SYM Main's to say; always written beside the result)
MORE = {'gate124': 't_side', 'gate133': 't_lockers', 'gate134': 't_heap', 'gate136': 't_heap'}
gate_ok = []       # (what a gate test has shown of loss, rematch, win, quit)


class Nav(played.Nav):
    """SYM rooms: where no floor piece lies there is the game's own ground at 0 (played.Nav knows that of HCTP's rooms only)"""
    def heights(self, cx, cz):
        return super().heights(cx, cz) or [0.0]

    things = ()        # (balls (x, z, radius) that stand in the way now: sliding furniture, t_slide)

    def blocked(self, cx, cz, h):
        return any(math.hypot(cx * self.STEP - x, cz * self.STEP - z) < q + 3.7 for x, z, q in self.things) or super().blocked(cx, cz, h)


class Man(played.Game):
    def nav(self, room):
        if room not in self.navs:
            self.navs[room] = Nav(self.mod, room)
        return self.navs[room]

    def __init__(self, name, mod, run, pid):   # (not played.json: that belongs to HCTP's own sessions)
        self.pid, self.run, self.name, self.mod = pid, run, name, mod
        self.ulog = f'{RUNS}/{name}.hctp_updates.log'
        self.inp, self.log = run + '/input.txt', run + '/game.log'
        self.f = open(self.ulog, encoding='utf-8', errors='replace')
        self.proc = ctypes.windll.kernel32.OpenProcess(0x100000, False, pid) if pid else 0   # (SYNCHRONIZE: only to see its end)
        self.moved, self.tail, self.s, self.frame, self.notes, self.navs, self.hist = time.time(), '', {}, 0, [], {}, []
        # (the loading writes a "match end" too: only what comes after this counts - m6_furnheld, 25 Dec, stood still for 331 s, 'over' from the start)
        self.born = logsize(self.log)
        self.poll()

    turn = 0.0          # how far the camera turns the stick in this room, beyond the heading the log gives (learned on the way)
    HEAD = re.compile(r'sym camera \(frame \d+\): room (\d+) .*?heading (-?[\d.]+) deg')

    def heading(self):
        """how far SYM's camera is turned from the way the stick was made for (looking along -z), from its last line in the update log; 0 without"""
        for f, t in reversed(self.notes[-400:]):
            if self.frame - f > 90:
                break
            if m := self.HEAD.match(t):
                return math.radians(float(m[2]) - 180) if self.s.get(0, {}).get('room') == int(m[1]) else 0.0
        return 0.0
    said = None         # (frame, room, the way asked for, his place) of the last long push

    def stick(self, dx, dz, ms, btn='-', mag=1.0):
        me, want = self.s.get(0), math.atan2(dx, dz)
        if me and self.said and self.said[1] != me.get('room'):
            self.turn, self.said = 0.0, None
        if me and self.said and self.feet(0) and self.frame - self.said[0] < 60:
            gx, gz = me['pos'][0] - self.said[3][0], me['pos'][2] - self.said[3][2]
            if math.hypot(gx, gz) > 3:
                off = math.atan2(gx, gz) - self.said[2]
                off = math.atan2(math.sin(off), math.cos(off))
                if abs(off) < 1.2:             # (more: a wall or a shove, not the camera)
                    self.turn += 0.4 * off
                self.said = None
        if me and ms >= 120 and (not self.said or abs(math.sin(want - self.said[2])) > 0.2):
            self.said = (self.frame, me.get('room'), want, me['pos'])
        head = self.heading()
        if head:            # (the log tells the camera's turn: what he has 'learned' is then a bump or a shove. m7_station, 26 Dec: it had run up to 130 degrees)
            self.turn = 0.0
        go = want - self.turn - head
        super().stick(math.sin(go), math.cos(go), ms, btn, mag)

    def goto(self, x, z, y=None, tol=2.5, sec=25, run=False, quiet=False):
        """played's, in three goes: caught on a corner he takes a step to the side first. (Only when he is caught: m6_gate122s, 25 Dec: a goto
        of 1.5 s spent half its time stepping aside, and he never reached a man who lay for 3 s)"""
        for k in range(3):
            was = self.me()['pos']
            if super().goto(x, z, y, tol, sec / 3, run, quiet or k < 2):
                return True
            p = self.me()['pos']
            dx, dz = x - p[0], z - p[2]
            if k < 2 and self.feet(0) and math.dist(p, was) < 2.5 * min(1, sec / 3):
                self.push(*((-dz, dx) if k else (dz, -dx)), 0.5)
        return False

    def fresh(self, text, sec):
        """as until(), but only for a line written from now on (m12_bikeseat2 took the line of a ride that was long over: two throws came too late)"""
        self.read = len(open(self.log, encoding='utf-8', errors='replace').read())
        return self.until(text, sec)

    def seated(self, vid, sec):
        """the computer sits on the vehicle: already (from a6e4f840 on the aid's rider stays), or as soon as the log says so"""
        self.poll()
        return str(self.com().get('act')) in ('12940', '13940') or self.fresh(f'vehicle {vid}: fighter 1 drives', sec)

    def until(self, text, sec):
        """waits for a line of the game's log written after the last one waited for"""
        t0 = time.time()
        while time.time() - t0 < sec:
            self.poll()
            new = open(self.log, encoding='utf-8', errors='replace').read()[getattr(self, 'read', 0):]
            if text in new:
                self.read = getattr(self, 'read', 0) + new.index(text) + len(text)
                print(f'{self.frame} log: {text}', flush=True)
                return True
            time.sleep(0.1)
        print(f'{self.frame} NOT in the log within {sec} s: {text}', flush=True)
        return False

    def send(self, *lines):
        """a real match: once it has ended nothing is pressed any more but rematch()'s steps (m4_tour1, 25 Dec: a blind A opened WWE Universe
        and its question whether to write over the save)"""
        if getattr(self, 'begin', None) is not None and not self.menus:
            if 'match end: step' in open(self.log, encoding='utf-8', errors='replace').read()[self.begin:]:
                lines = [l for l in lines if l.startswith('shot')]
        if lines:
            super().send(*lines)

    def stock(self):
        """how many specials he has by the update log's meter lines"""
        for n in reversed(self.notes):
            m = re.search(r'meter: fighter 0.*?(\d+)(?: left)? in stock', str(n))
            if m:
                return int(m[1])
        return 0

    def beat(self, sec=40, down_for=0):
        """played's, for a real match: holds, his special when he has one, now and then a strike. (m4_tour2a, 25 Dec: his strikes took 1 to 3 and felled
        nobody, each of his three big holds put Kane on the floor, and he had a special in stock nearly the whole match and never used it)"""
        if getattr(self, 'begin', None) is None:
            return super().beat(sec, down_for)
        t0 = time.time()
        while time.time() - t0 < sec and not self.over():
            self.poll()
            p, q, pose = self.s[0]['pos'], self.s[1]['pos'], self.s[0].get('pose')
            d, dx, dz = math.dist(p, q), q[0] - p[0], q[2] - p[2]
            if (self.downed(1) or getattr(self, 'saves', False) and self.stock() and self.s[1].get('act') == 3) and self.feet(0):
                return True
            self.tried = k = getattr(self, 'tried', 0) + 1
            if pose in ('pairdriven', 'hit', 'lyingup', 'lyingdown', 'down', 'gettingup'):
                self.send('trigger R 255 50', 'wait 40', 'press ' + 'AX'[k % 2] + ' 40')
            elif pose == 'pairdrive':                          # (his hold runs: the direction of the next part)
                x, y = ((0, 32767), (32767, 0), (0, -32768), (-32768, 0))[k // 7 % 4]
                self.send(f'stick R {x} {y} 120', 'wait 150')
            elif d > 11:
                self.goto(q[0], q[2], sec=1.5, tol=9, quiet=True)
            elif k % 5 == 0:
                self.stick(dx, dz, 70, 'X')
                self.stick(dx, dz, 60, '-')
            else:
                self.face(q[0], q[2])
                if self.stock() and k % 2 and not getattr(self, 'saves', False):
                    self.press('Y')
                    self.wait(0.5)
                else:
                    self.send('stick R 0 32767 90', 'wait 250')
        return False

    def cover(self, sec=4):
        """straight to the man who lies there and B, 2011's pin (X, which stood here till 25 Dec, is a strike at him). True when the log has the cover"""
        t0, n0, tries, best, since, last = time.time(), self.frame, 0, 99.0, time.time(), 0.0
        if self.plan.endswith('worn') and self.pid:            # (the aid lets go at a second of the match: no cover before, or it would be won through the aid)
            self.poll()
            aid = [t for f, t in self.notes if 'let go at update' in t or 'kept at no health' in t and 'let go' not in t]     # (the last word of this match)
            if not aid or 'let go' not in aid[-1]:
                return False
            print(f'{self.frame} COVER: tried after the aid: {aid[-1]}', flush=True)
        while time.time() - t0 < sec + (2.5 if last else 0) and not self.over():
            self.poll()
            if any(f >= n0 and 'cover: fighter 1 by 0' in t for f, t in self.notes[-60:]):
                print(f'{self.frame} COVER: on, after {time.time() - t0:.1f} s, {tries} times B', flush=True)
                if self.plan.endswith('worn'):                 # (the count has to be seen; m9_worn122 had no picture of it)
                    for k in range(3):
                        self.shot(f'count{k}')
                        self.wait(0.8)
                return True
            if not self.downed(1):
                if last and time.time() - last < 2.5:          # (the game writes the cover some 100 updates after B: m8_gate122s had 4, and `none` stood here)
                    time.sleep(0.05)
                    continue
                break
            p, q = self.s[0]['pos'], self.s[1]['pos']
            d = math.hypot(q[0] - p[0], q[2] - p[2])
            if d < best - 0.8:
                best, since = d, time.time()
            if not self.feet(0):
                time.sleep(0.05)
            elif d > 7 and not (d < 13 and time.time() - since > 0.7):       # (m8_gate122s: 11 away he comes no nearer, from the side of the feet: B there)
                self.stick(q[0] - p[0], q[2] - p[2], 200 if d > 12 else 110, 'LB' if d > 18 else '-')
            else:
                tries, last = tries + 1, time.time()
                self.send('wait 60', 'press B 100')
                self.wait(0.35)
        p, q = self.s[0]['pos'], self.s[1]['pos']
        print(f'{self.frame} COVER: none in {time.time() - t0:.1f} s, {tries} times B; {math.hypot(q[0] - p[0], q[2] - p[2]):.0f} apart, he '
              f'{"still lies" if self.downed(1) else "is up"}', flush=True)
        return False

    def real(self):
        """a real match begins here: see send()"""
        self.read = self.begin = len(open(self.log, encoding='utf-8', errors='replace').read())    # (a "match end" is there from the loading too)
        self.menus = False

    def dead_end(self, why):
        """the rest of the errand would show nothing: ends this game of ours (and the list), so that no slot is spent on it. The run counts as not played"""
        print(f'{self.frame} DEAD END, NOT RUN: {why}; {self.tell(0)}', flush=True)
        self.shot('dead_end')
        if self.pid:                                           # (0: the fake game of dry_play.py)
            time.sleep(2)
            subprocess.run(['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', os.path.join(HERE, 'end_run.ps1'), '-Name', self.name])

    def over(self):
        """as ended(), but only looks: the line stays unread"""
        return open(self.log, encoding='utf-8', errors='replace').read().find('match end: step', max(getattr(self, 'read', 0), self.born)) >= 0

    def gate(self, x, z, dx, dz, sec=100):
        """to 8 units before the gate at (x, z), whose way out is (dx, dz); the use button until he goes through. With a free opponent near him he
        first fights until that one lies (m4_tour1, m4_tour2, 25 Dec: he only walked, and was thrown about until he was pinned)"""
        t0, downs = time.time(), 0
        rush = 35 if self.plan in SOFT else 0                  # (SYM Main, 25 Dec: straight for the gate, before the first lock-up)
        while time.time() - t0 < sec and not self.over():
            if time.time() - t0 >= rush and math.dist(self.me()['pos'], self.com()['pos']) < 25 and self.feet(1) and not os.environ.get('SVR2011_TEST_HCTP_IDLE1'):
                downs += self.beat(8)
            if self.over():
                break
            if self.goto(x - 8 * dx, z - 8 * dz, tol=4, sec=9, run=True, quiet=True):
                self.stick(dx, dz, 120, '-', 0.6)
                self.press(USE)
                if self.until('goes through door', 1.5):
                    return self.until('arrival: held after', 20)
        p = self.me()['pos']
        print(f'{self.frame} gate not taken: {"the match ended" if self.over() else "%d s are over" % sec}, the opponent felled {downs} times, '
              f'he is {math.hypot(p[0] - x, p[2] - z):.0f} from it', flush=True)
        return False

    def climb(self, x, z, dx, dz, sec=3):
        """at a run from 20 before (x, z) at the thing in the way (dx, dz): after the merge a wall is climbed at a run only"""
        x, z = x - 20 * dx, z - 20 * dz
        print(f'{self.frame} climb from: {self.goto(x, z, tol=2.5, sec=12, run=False)} {self.tell(0)}', flush=True)
        t0 = time.time()
        while time.time() - t0 < sec and self.s[0].get('pose') != 'roomact':
            self.stick(dx, dz, 130, 'LB')
            self.wait(0.1)
        for k in range(4):
            self.shot('up%d' % k)
            self.wait(0.7)
        print(f'{self.frame} after: {self.tell(0)}', flush=True)

    # ---- the tours
    def t_chain(self):
        self.until('hits g264_15', 30)
        # (a picture every 0.1 s: the wheels must fly off, the body come down on its sills)
        self.until('(thrown by fire): a dent', 8)
        for k in range(12):
            self.shot('dent%02d' % k)
            self.wait(0.1)
        self.wait(3)
        self.shot('lies')
        print('gate:', self.gate(124.9, -296.4, 0, 1), flush=True)
        self.shot('plaza')
        print('back:', self.gate(20, -342, -1, 0), flush=True)
        self.wait(1)
        self.goto(215, -330, tol=5, sec=20)
        self.shot('cars')
        self.push(0, -1, 1.5)
        self.shot('cars2')
        self.wait(20)

    def t_climb(self):
        self.climb(198, -335, 0, -1)
        self.wait(3)
        self.climb(180, -362, 1, 0)
        self.wait(5)

    t_hurt = t_climb
    t_hurtnear = t_climb

    def t_walk(self):
        """sym-weapons' errand (70_weapons.md 2.11; a build from m4 on, set mods_10w; aid: the opponent stands still): a foam hand (walk120) or a snowball
        (walk134) in the hand; he stands, walks the four ways against his facing and runs, two pictures a way, then B.
        A picture is the frame after the stick is let go (script_input.cpp: the picture's step holds no stick): the way's motion is still on, unless it blends out at once"""
        ball = 'winter' in self.mod
        if ball:
            at, room = [], None
            for w in (l.split() for l in open(self.mod + '/hctp.txt', encoding='utf-8')):
                if w[:1] == ['room']:
                    room = int(w[1])
                elif w[:1] == ['weapon'] and 'snowball' in w[2] and room == self.me()['room']:
                    at.append((w[2], float(w[3]), None, float(w[5])))
        else:
            at = [a[:4] for a in self.arms() if a[0].startswith('sym_hand')]
        p = self.me()['pos']
        for name, x, y, z in sorted(at, key=lambda a: math.hypot(a[1] - p[0], a[3] - p[2]))[:4]:
            print(f'{self.frame} WALK to {name} at ({x:.0f} {z:.0f}): {self.goto(x, z, y, tol=7 if ball else 2.5, sec=20)}; {self.tell(0)}', flush=True)
            for k in range(6):                                     # (a heap: the first A lays the ball before him, the next takes it)
                q = self.me()['pos']
                if math.hypot(x - q[0], z - q[2]) > 1:
                    self.stick(x - q[0], z - q[2], 90, '-', 0.5)
                self.press('A')
                self.wait(1.5, self.held)
                if self.held():
                    break
            if self.held():
                break
        if not self.held():
            print(f'WALK: NOTHING IN HIS HAND; {self.tell(0)}', flush=True)
            return self.shot('nothing')
        self.wait(2)
        self.shot('stands')
        self.shot('stands2')
        for word, turn in (('back', 180), ('forwards', 0), ('left', 90), ('right', -90), ('run', 0)):
            p, q = self.me()['pos'], self.com()['pos']
            a = math.atan2(q[0] - p[0], q[2] - p[2]) + math.radians(turn)      # (left of the way (0, -1) is (-1, 0))
            x, z, b = math.sin(a), math.cos(a), 'LB' if word == 'run' else '-'
            for part, ms in (('1', 900), ('2', 500), ('', 600)):
                self.stick(x, z, ms, b)
                if part:
                    self.shot(word + part)
            self.wait(0.8)
            e, s = self.me()['pos'], self.s[0]
            far = math.dist((e[0], e[2]), (p[0], p[2]))
            acts = sorted({str(d.get('act_full')) for f, i, d in self.hist if i == 0 and f > self.frame - 180})
            print(f'{self.frame} WALK {word}: went {far:.1f}{" - TOO SHORT, something in his way" if far < 6 else ""}, held {self.held()}, acts {acts}, '
                  f'yaw {s.get("yaw")}; {self.tell(0)}', flush=True)
            if not self.held():
                print(f'WALK: OUT OF HIS HAND after {word}', flush=True)
                return self.shot('lost')
        self.wait(1)
        self.shot('stands3')
        # (the core's line as he begins to stand or walk with it, armwalk.cpp; without it 2011's own walk plays, whatever the pictures look like)
        own = self.new_lines('armed walk: fighter 0 weapon')      # (not its lines about his hands)
        print(f'WALK: {len(own)} lines "armed walk: fighter 0 weapon ..": ' + ('; '.join(sorted({l.split('armed walk: ')[1] for l in own})[:6]) if own else "FAIL, 2011's own walk"), flush=True)
        self.press('B')
        self.wait(0.4)
        self.shot('lets_go')
        self.wait(1.5)
        self.shot('lies')
        print(f'WALK: after B held {self.held()}; {self.tell(0)}', flush=True)

    def furn_sides(self, at, balls):
        """furnheld: each piece from its four sides, walking and running, then the opponent whipped at it; a picture each. The line's `in` is how deep a circle
        of 3 round his place gets into the DRAWN piece (its box, turned by its yaw), whatever is solid there"""
        half = {'163': (2.3, 2.3), '164': (7.5, 4.0), '165': (12.5, 4.2)}

        def deep(name, p):
            x, z, a = at[name]
            w, d = half[name[:3]]
            u, v = p[0] - x, p[2] - z
            u, v = abs(u * math.cos(a) + v * math.sin(a)) - w, abs(v * math.cos(a) - u * math.sin(a)) - d      # (out of the yaw)
            return 3 - (math.hypot(max(u, 0), max(v, 0)) if u > 0 or v > 0 else max(u, v))
        for name in balls:
            x, z, a = at[name]
            limit = 2                                          # (the coffee table too, since our five balls: 1.5; a set before them, up to mods_10v: 3.9)
            for side, (u, v) in dict(front=(0, 1), back=(0, -1), left=(-1, 0), right=(1, 0)).items():
                ox, oz = u * math.cos(a) - v * math.sin(a), v * math.cos(a) + u * math.sin(a)          # (that side in the room's axes; 165_3's front is low x)
                far = (half[name[:3]][0] if u else half[name[:3]][1]) + 9
                for how in ('-', 'LB'):
                    word = f'{side}_{"run" if how == "LB" else "walk"}'
                    if self.over():
                        return
                    if not self.goto(x + ox * far, z + oz * far, tol=3, sec=7, quiet=True):
                        print(f'{self.frame} FURNITURE {name} {word}: side not reached', flush=True)
                        break
                    n0, worst = self.frame, -99.0
                    for k in range(6):
                        self.push(-ox, -oz, 0.25, how)
                        if k == 3:
                            self.shot(f'{name}_{word}')
                    worst = max([deep(name, h['pos']) for f, i, h in self.hist if i == 0 and f >= n0 and h.get('pos')] or [worst])
                    pushed = len([l for l in self.new_lines('pushes fighter 0') if name in l])
                    print(f'{self.frame} FURNITURE {name} {word}: in {worst:.1f}, {pushed} pushes{"; FAULT" if worst > limit else ""}; {self.tell(0)}', flush=True)
        for name in balls:                                     # (thrown: whipped at the piece's middle)
            x, z, a = at[name]
            n = self.whip(x, z, 14)
            self.wait(1.2)
            self.shot(f'{name}_thrown')
            self.wait(2.5)
            d = max([deep(name, h['pos']) for f, i, h in self.hist if n and i == 1 and f >= n and h.get('pos')] or [-99])
            print(f'{self.frame} FURNITURE {name} thrown: {"whipped" if n else "NO WHIP"}, in {d:.1f}{"; FAULT" if d > 2 else ""}; {self.tell(1)}', flush=True)
        print('FURNITURE: done', flush=True)

    def t_furn(self):
        """G1, the user's point 4 (24 Dec): walk, then run into each piece of the VIP Room's furniture (163, 164, 165 twice), without an aid; a picture each.
        Right: he stands before it or slides along, `sym: 164_2 pushes fighter 0`; THROUGH = he came out on the far side, or his middle was inside a ball"""
        balls, at = {}, {}
        for l in open(self.mod + '/hctp.txt', encoding='utf-8'):
            w = l.split()
            if w[:1] == ['prop']:
                at[w[1]] = (float(w[5]), float(w[7]), float(w[8]))
            elif w[:1] == ['solid']:
                x, z, yaw = at[w[1]]
                n = [float(v) for v in w[2:]]                  # (already in the room's axes: turned here once more till 25 Dec, wrong)
                balls[w[1]] = [(x + n[i], z + n[i + 2], n[i + 3]) for i in range(0, len(n), 4)]
        if self.plan == 'furnback':                            # (the strip behind sofa 165_3, x 156 to 162; the other sofa's back is at the wall)
            for how in ('-', 'LB'):
                for x, z in ((158, -390), (158.5, -404)):
                    print(f'{self.frame} BACK to ({x}, {z}): {self.goto(x, z, tol=1.5, sec=12, quiet=True)}; {self.tell(0)}', flush=True)
                for k in range(8):
                    self.push(-1, 0, 0.25, how)
                    if k in (3, 7):
                        self.shot(f'back{how}{k}')
                near = min(math.dist((h['pos'][0], h['pos'][2]), q[:2]) - q[2] for f, i, h in self.hist[-240:] if i == 0 for q in balls['165_3'])
                print(f'{self.frame} BACK {"run" if how == "LB" else "walk"}: nearest {near:.2f} from a ball, right is 3; x {self.me()["pos"][0]:.1f}, the drawn back at 152.7; {self.tell(0)}', flush=True)
                self.goto(158.5, -396, tol=2, sec=5, quiet=True)
            for name, x, z, dx, dz in (('stool_right', 157, -428, -1, -0.2), ('stool_left', 141, -428, 1, -0.2)):
                there = self.goto(x, z, tol=2, sec=14, quiet=True)
                self.push(dx, dz, 1)
                self.shot(name)
                print(f'{self.frame} BACK {name}: reached {there}; {self.tell(0)}', flush=True)
            for k in range(4):                                 # (a pair in a move in the way between the table and the side sofa: stuck, trembling?)
                q = self.com()['pos']
                if not self.feet(1) or math.hypot(q[0] - 138, q[2] + 406) > 9:
                    print(f'{self.frame} BACK pair {k}: he is not in the way any more; {self.tell(1)}', flush=True)
                    break
                self.goto(q[0], q[2] + (8 if k % 2 else -8), tol=2, sec=6, quiet=True)
                self.face(q[0], q[2])
                n0 = self.frame
                self.send('stick R 0 32767 90', 'wait 250')
                for i in range(6):
                    if i in (1, 3):                            # (m6_furnback: only the hold was shown, nothing was pressed out of it)
                        self.send('stick R %d 0 120' % (32767 if k % 2 else -32768), 'wait 150')
                    self.wait(0.6)
                    self.shot(f'pair{k}_{i}')
                self.wait(6, lambda: self.feet(0) and self.s[0].get('pose') not in ('pairdrive', 'pairdriven'))
                print(f'{self.frame} BACK pair {k}, from update {n0}: acts {[a for a in self.acts(n0, 0, 999)][:6]}; {self.tell(0)} | {self.tell(1)}', flush=True)
            tx, tz = at['164_2'][:2]                           # (the coffee table: each corner on the slant, then along the long side in front of it)
            for name, sx, sz in (('front_left', -1, 1), ('front_right', 1, 1), ('back_right', 1, -1), ('back_left', -1, -1)):
                if name == 'front_left':                       # (round the table's front: straight there he walks against its end, m6_furnback)
                    self.goto(tx + 13, tz + 11, tol=2, sec=8, quiet=True)
                there = self.goto(tx + 13 * sx, tz + 10 * sz, tol=2, sec=12, quiet=True)
                self.push(-0.8 * sx, -0.6 * sz, 1.2)
                self.shot('table_' + name)
                self.push(0, -sz, 1.2)
                print(f'{self.frame} BACK table {name}: reached {there}; {self.tell(0)}', flush=True)
            n = self.whip(tx, tz, 14)
            for k in range(3):
                self.wait(0.7)
                self.shot('table_thrown%d' % k)
            print(f'{self.frame} BACK table, thrown at it: {"whipped" if n else "NO WHIP"}; {self.tell(1)}', flush=True)
            return
        if self.plan == 'furnheld':
            return self.furn_sides(at, balls)
        for name, b in balls.items():
            cx, cz = sum(q[0] for q in b) / len(b), sum(q[1] for q in b) / len(b)
            for how in ('-', 'LB'):
                word = 'run' if how == 'LB' else 'walk'
                for dx, dz in ((1, 0), (-1, 0), (0, 1), (0, -1)):         # (the first side he gets to)
                    if self.goto(cx - 15 * dx, cz - 15 * dz, tol=3, sec=8, quiet=True):
                        break
                else:
                    print(f'{self.frame} FURNITURE {name} {word}: no side reached; {self.tell(0)}', flush=True)
                    continue
                near, before = 99.0, self.me()['pos']
                for k in range(8):
                    self.push(dx, dz, 0.25, how)
                    q = self.me()['pos']
                    near = min([near] + [math.dist((q[0], q[2]), c[:2]) - c[2] for c in b])
                    if k == 3:
                        self.shot(f'{name}_{word}')
                q = self.me()['pos']
                went = (q[0] - before[0]) * dx + (q[2] - before[2]) * dz
                side = abs((q[0] - cx) * dz) + abs((q[2] - cz) * dx)
                said = [l for l in self.new_lines('pushes fighter 0') if name in l]
                self.said_points = [*self.said_points, (self.frame, f'FURNITURE {name} {word}: nearest {near:.1f}{" THROUGH" if near < 0 or went > 25 and side < 5 else ""}')]
                print(f'{self.frame} FURNITURE {name} {word}: nearest {near:.1f} from a ball\'s skin, went {went:.1f}, {side:.1f} beside its middle, {len(said)} pushes'
                      f'{"; THROUGH" if near < 0 or went > 25 and side < 5 else ""}; {self.tell(0)} | {self.tell(1)}', flush=True)
        # the COM man on his own way to him, who stands behind a piece: round it, or on the spot against it?
        for name in ('165_3', '165_4', '164_2'):
            b = balls.get(name)
            if not b:
                continue
            cx, cz = sum(q[0] for q in b) / len(b), sum(q[1] for q in b) / len(b)
            q = self.com()['pos']
            n = math.hypot(cx - q[0], cz - q[2]) or 1
            there = self.goto(cx + 13 * (cx - q[0]) / n, cz + 13 * (cz - q[2]) / n, tol=4, sec=10, quiet=True)
            f, q = self.frame, self.com()['pos']
            came = self.wait(12, lambda: math.dist(self.s[0]['pos'], self.s[1]['pos']) < 9)
            self.shot(f'com_{name}')
            e = self.com()['pos']
            print(f'{self.frame} FURNITURE COM {name}: he stands behind it {there}, the COM came to him {came} after {(self.frame - f) / 60:.1f} s, '
                  f'moved {math.dist((e[0], e[2]), (q[0], q[2])):.1f}; {self.tell(1)}', flush=True)
        # anybody on his feet with his middle inside a ball at any time (thrown or knocked in: he is to be put outside as the act ends)?
        got = collections.Counter((i, name) for f, i, d in self.hist if d.get('pose') in ('stance', 'idle', 'walk', 'run') and d.get('room') == 132
                                  for name, b in balls.items() for x, z, r in b if math.dist((d['pos'][0], d['pos'][2]), (x, z)) < r)
        print(f'FURNITURE: updates with a man on his feet inside a piece (the last {len(self.hist)} states): {dict(got) or "none"}', flush=True)

    def t_slide(self):
        """NB17 (N26 of the plan): the VIP Room's furniture slides. slideheld: each piece pushed, into a wall, into another piece, against a man beyond it,
        against a loose weapon, a man whipped at one (the opponent held). slidewin: three pieces moved, the match won, REMATCH: all back in place.
        Right, by the log: `slides, pushed by fighters 1` at about half his speed, `stands at` half a second after he stops, `is held: a wall`, `pushed by
        another piece or a weapon`, `is held: a man in its way (2)`; FAULT: no `furniture: 4 pieces` line or under 50 cells, a man inside a piece"""
        at, balls = {}, {}
        for l in open(self.mod + '/hctp.txt', encoding='utf-8'):
            w = l.split()
            if w[:1] == ['prop']:
                at[w[1]] = (float(w[5]), float(w[7]))
            elif w[:1] == ['solid']:
                n = [float(v) for v in w[2:]]
                balls[w[1]] = [(n[i], n[i + 2], n[i + 3]) for i in range(0, len(n), 4)]
        words = ('slides, pushed', 'stands at (', 'is held:', 'furniture:', 'pushes fighter')
        born = [max(0, getattr(self, 'born', 0) - 60000)]      # (the furniture's line comes just before he begins to read)

        def said(start=None):
            t = open(self.log, encoding='utf-8', errors='replace').read()[born[0] if start is None else start:]
            return [l.split('sym: ', 1)[-1].strip() for l in t.splitlines() if 'sym: ' in l and any(w in l for w in words)]

        def size():
            return len(open(self.log, encoding='utf-8', errors='replace').read())

        def off():
            """where each piece stands now, off its place; the man's own way finding is told"""
            o = {n: (0.0, 0.0) for n in balls}
            for l in said():
                m = re.match(r'(\S+) stands at \(\S+ \S+\), \((\S+) (\S+)\) off', l)
                if m and m[1] in o:
                    o[m[1]] = (float(m[2]), float(m[3]))
            nav = self.nav(self.me().get('room') or 132)
            nav.things = [(at[n][0] + o[n][0] + x, at[n][1] + o[n][1] + z, q) for n in balls for x, z, q in balls[n]]
            return o

        def shove(name, dx, dz, sec, word, tol=2):
            o = off()
            x, z = at[name][0] + o[name][0], at[name][1] + o[name][1]
            back = max(q - (bx * dx + bz * dz) for bx, bz, q in balls[name]) + 4.5
            there = self.goto(x - back * dx, z - back * dz, tol=tol, sec=14, quiet=True)
            self.shot(f'{name}_{word}_0')
            n0, k0, p0 = size(), len(self.hist), self.me()['pos']
            t = 0
            while t < sec:
                self.push(dx, dz, 0.5)
                t += 0.65
            self.shot(f'{name}_{word}_1')
            p1 = self.me()['pos']
            self.wait(1.2)                                     # (`stands at` comes 30 updates after the last step)
            e, lines = off(), said(n0)
            his, its = math.dist((p0[0], p0[2]), (p1[0], p1[2])), math.dist(o[name], e[name])
            inside = sum(1 for f, i, d in self.hist[k0:] if d.get('pose') in ('stance', 'idle', 'walk', 'run')
                         for bx, bz, q in balls[name] if math.dist((d['pos'][0], d['pos'][2]), (at[name][0] + e[name][0] + bx, at[name][1] + e[name][1] + bz)) < q - 0.6 and f > self.frame - 60)
            print(f'{self.frame} SLIDE {name} {word}: side reached {there}; he went {his:.1f}, it {its:.1f}; now off by {e[name]}; the others {[(n, v) for n, v in e.items() if n != name and v != o[n]]}; '
                  f'a man inside at the end: {inside} updates; {self.tell(0)}', flush=True)
            for l in list(dict.fromkeys(l for l in lines if 'pushes fighter' not in l))[:8]:
                print('   ', l, flush=True)
            return e

        self.until('furniture: ', 20)
        print(f'{self.frame} SLIDE {[l for l in said() if l.startswith("furniture:")] or "NO FURNITURE LINE: FAULT"}', flush=True)
        self.shot('all_before')
        if self.plan.startswith('slidegap'):                            # (NB20, 92599a53 + 1e98b771: thrown between sofa 165_3 and the wall he must not stay in it nor go through the wall)
            n0 = size()
            if self.plan == 'slidegap2':                       # (m10_slidegap: the pair in the hold pushed the sofa 7 away. The table before it holds it: no piece goes into another)
                shove('164_2', 1, 0, 3.5, 'block')
            elif self.plan == 'slidegap3':                     # (m11_slidegap2: he slid past the table, it never touched the sofa, and the sofa gave way. Short pushes, lined up anew each time)
                for k in range(7):
                    was = off()['164_2'][0]
                    now = shove('164_2', 1, 0, 0.6, f'block{k}', tol=0.8)
                    if now['164_2'][0] > 6 and now['164_2'][0] - was < 0.4:
                        break
                gap = (at['165_3'][0] + now['165_3'][0]) - (at['164_2'][0] + now['164_2'][0]) - 11.25    # (its feet reach 6.75, the sofa's balls 4.5)
                print(f'{self.frame} GAP the table stands {gap:.1f} before the sofa: {"it holds it" if gap < 1.5 else "NOT HELD, the throws show nothing about a squeeze"}', flush=True)
            else:
                shove('165_3', 1, 0, 1.5, 'to_him')
            for k in range(4):
                q = self.com()['pos']
                if q[0] < 152 or not self.wait(8, lambda: self.feet(1) and self.feet(0)):
                    print(f'{self.frame} GAP throw {k}: he is not in the gap or not up; {self.tell(1)}', flush=True)
                    continue
                q, side = self.com()['pos'], 8 if k % 2 else -8
                there = self.goto(q[0], q[2] + side, tol=2, sec=10, quiet=True)
                self.face(q[0], q[2])
                f0 = self.frame
                self.send('stick R 0 32767 90', 'wait 250')
                for i in range(8):
                    if i in (1, 3):
                        self.send('stick R %d 0 120' % (32767 if k % 2 else -32768), 'wait 150')
                    self.wait(0.6)
                    self.shot(f'gap{k}_{i}')
                self.wait(6, lambda: self.feet(0) and self.feet(1))
                self.shot(f'gap{k}_up')
                print(f'{self.frame} GAP throw {k}, from update {f0}, beside him {there}: acts {[a for a in self.acts(f0, 1, 999)][:7]}; {self.tell(0)} | {self.tell(1)}', flush=True)
                off()
            t = [l.split('sym: ', 1)[-1].strip() for l in open(self.log, encoding='utf-8', errors='replace').read()[n0:].splitlines() if "'s body is" in l]
            for l in t[:30]:
                print('   ', l, flush=True)
            n = {w: sum(w in l for l in t) for w in ('in it, act', 'is out of it', 'STILL', 'THROUGH THE WALL')}
            bad = n['THROUGH THE WALL'] or any('STILL' in l and 'after 300' in l for l in t)
            print(f'{self.frame} GAP {n}: ' + ('FAIL' if bad else 'NOT SHOWN, nobody was in the sofa' if not n['in it, act'] else 'look at the pictures: a STILL line or one without its end'
                  if n['STILL'] or n['is out of it'] < n['in it, act'] else 'right by the log, look at the pictures (his side of the wall, no jerk)'), flush=True)
            return
        if self.plan == 'slidewin':
            for a in (('164_2', 0, 1, 1.3, 'fwd'), ('165_3', 1, 0, 1.5, 'wall'), ('163_1', -1, 0, 1.3, 'left')):
                self.beat(6)                                   # (the opponent is free: he lies while the piece is pushed)
                shove(*a)
            print(f'{self.frame} SLIDE before the end: {off()}', flush=True)
            self.shot('moved')
            self.nav(self.me().get('room') or 132).things = ()     # (in the fight he walks to a man who lies beside a piece)
            how = self.fight(360)
            print(f'{self.frame} SLIDE fight: {how}', flush=True)
            if how is None:
                return self.dead_end('no win, so no REMATCH')
            n0 = size()
            ok = self.rematch('won')
            born[0] = n0                                       # (what was said before counts no more)
            self.until('furniture: ', 20)
            self.shot('all_after_rematch')
            print(f'{self.frame} SLIDE REMATCH: {ok}; {[l for l in said() if l.startswith("furniture:")] or "NO FURNITURE LINE"}; places {off()}', flush=True)
            self.beat(8)
            shove('164_2', 0, 1, 0.8, 'again')                 # (off its old place by about this push only: it had been put back)
            return
        shove('165_4', -1, 0, 1.8, 'along')                    # (the sofa along the back wall, from its right end)
        shove('163_1', -1, 0, 3.0, 'into_sofa')                # (the stool with the lamp to the left, into that sofa's end)
        shove('165_3', 0, 1, 2.5, 'weapon')                    # (the side sofa forward: the weapon at (143, -390) and the wall)
        k = self.s[0].get('weapon')
        self.goto(143, -392, tol=3, sec=6, quiet=True)
        self.press(USE)
        self.wait(1.5)
        print(f'{self.frame} SLIDE the weapon beside the sofa picked up: {self.s[0].get("weapon") not in (None, -1, k)}; {self.tell(0)}', flush=True)
        if self.s[0].get('weapon') not in (None, -1):
            self.press('B')
            self.wait(1)
        shove('165_3', 1, 0, 2.5, 'wall')
        shove('165_4', 0, -1, 1.0, 'wall')
        shove('164_2', -1, 0, 4.0, 'man')                      # (the coffee table at the held opponent)
        q = self.com()['pos']
        o = off()['164_2']
        n = self.whip(at['164_2'][0] + o[0], at['164_2'][1] + o[1], 12)
        n0 = size()
        for k in range(3):
            self.wait(0.6)
            self.shot('whipped%d' % k)
        e = off()['164_2']
        print(f'{self.frame} SLIDE whipped at the coffee table: {"yes" if n else "NO WHIP"} from {q[0]:.0f}, {q[2]:.0f}; it moved by {math.dist(o, e):.1f}; {self.tell(1)}', flush=True)
        for l in list(dict.fromkeys(said(n0)))[:6]:
            print('   ', l, flush=True)
        for name, dx, dz in (('164_2', 1, 0), ('164_2', 0, 1), ('163_1', 0, 1)):     # (longer ways, for the frame rate and the corners)
            shove(name, dx, dz, 3.0, 'far' + ('x' if dx else 'z'))
        self.shot('all_after')
        lines = said()
        for w in ('fighters 1', 'another piece or a weapon', 'held: a wall', 'held: a man in its way', 'held: another piece', 'shut somebody in'):
            print(f'SLIDE "{w}": {sum(w in l for l in lines)} lines', flush=True)

    def t_side(self):
        """K7: he stops the middle lane's car (z -396, coming from low x), steps aside and pushes at its side as it drives on, four times.
        Right: 'g423_11 .. is touched' or 'pushes fighter 0', and his z never under -382 while the car is beside him"""
        for k in range(4):
            self.goto(120, -396, tol=4, sec=15, quiet=True)
            self.until('g423_11 brakes at', 30)
            # (it stops about 100 units before him, at x 21, and is about 90 long; it waits as long as he is in its lane)
            self.goto(25 if k % 2 == 0 else 112, -378, tol=2.5, sec=8, quiet=True)      # (between the lanes)
            if k % 2:                                              # (once standing, once rolling)
                self.until('g423_11 drives on', 15)
                self.wait(1.0)
            self.shot('beside%d' % k)
            self.push(0, -1, 1.2)
            print('side %d:' % k, self.tell(0), flush=True)
            self.shot('side%d' % k)
            self.goto(self.me()['pos'][0], -374, tol=3, sec=3, quiet=True)
            self.wait(4)

    def t_edge(self):
        """V15 (T1): on the track before the next train: 2 s at the platform's edge walking, then running. Right: x stays at 87.7, then he is up"""
        self.until('the train leaves', 60)
        self.goto(100, -431, -9.8, tol=3, sec=6)
        self.push(-1, 0, 1.2)
        print('down:', self.tell(0), flush=True)
        self.push(1, 0, 2)
        print('edge:', self.tell(0), flush=True)
        self.shot('edge')
        self.push(-1, 0, 0.8)
        for _ in range(4):
            self.stick(1, 0, 350, 'LB')
        self.wait(1.5)
        print('ran:', self.tell(0), flush=True)
        self.shot('ran')
        # V19, with sym-train-watch.patch: he stands in the watched area (x under 101.3) for 6 s: braked, no push; then at 104: it rolls on past him
        self.wait(6)
        print('V19 stood in its way:', self.tell(0), flush=True)
        self.shot('held')
        self.goto(104, self.me()['pos'][2], -9.8, tol=1, sec=4, quiet=True)
        print('V19 stepped away:', self.until('the train rolls on', 6), self.tell(0), flush=True)
        self.wait(5)
        print('V19 it passed him:', self.tell(0), flush=True)
        self.shot('passed')

    def t_wall(self):
        """K9: 10 s at the closed wall of the standing train from outside; V16: meanwhile the opponent may get in and ride"""
        self.until("the train's doors are open", 60)
        self.goto(106, -431, -9.8, tol=3, sec=10)
        self.shot('outside')
        self.push(-1, 0, 8)
        print('outside:', self.tell(0), flush=True)
        self.shot('outside_after')
        self.goto(130, -431, -9.8, tol=4, sec=4, quiet=True)     # (off the edge before the train leaves)
        self.until('the train leaves', 20)
        self.shot('leaves')
        self.until('stands, its doors open', 60)
        self.wait(6)
        self.shot('again')

    def t_inside(self):
        """K9 from inside: he boards at once and pushes at the closed wall between two doors, then walks out again"""
        self.until("the train's doors are open", 60)
        self.goto(104, -403, -9.8, tol=3, sec=5)
        self.push(-1, 0, 1.4)
        self.goto(80, -425, -9.8, tol=4, sec=3)
        print('in:', self.tell(0), flush=True)
        self.push(1, 0, 3)
        print('inside:', self.tell(0), flush=True)
        self.shot('inside')
        self.goto(80, -403, -9.8, tol=3, sec=3, quiet=True)
        self.push(1, 0, 1.2)
        print('out:', self.tell(0), flush=True)
        self.shot('out')

    def t_weapons(self):
        for k in range(2):
            p = self.me()['pos']
            if k:                                      # (round the stairs' railing, should he have got behind it)
                for x, z in ((297, -440), (306, -460), (283, -481))[0 if p[2] > -445 else 2 if p[0] < 290 else 1:]:
                    if p[0] > 262:
                        self.goto(x, z, tol=6, sec=6, quiet=True)
                self.goto(256, -462, tol=4, sec=10, quiet=True)
            print('to 128:', self.gate(257, -436.9, 0.29, 0.96), flush=True)
            self.wait(1.5)
            self.shot('a%d' % k)
            if not k:
                print('back:', self.gate(74, -453.7, 0, -1), flush=True)
                self.wait(1.5)
                self.shot('b')
        self.wait(5)

    def t_cart(self):
        """the shopping cart at (21, -475.8), from any side: taken with Y, pushed, run with, shoved into the opponent"""
        for k in range(5):
            self.goto(30, -466.5, tol=2.5, sec=9, quiet=True)
            self.stick(21 - self.me()['pos'][0], -475.8 - self.s[0]['pos'][2], 120, '-', 0.6)
            self.press(USE)                                          # (Y takes it, as every object: interact.cpp)
            if self.until('takes pushcart10_', 1.5):
                break
        self.shot('taken')
        for k in range(3):
            q, p = self.com()['pos'], self.me()['pos']
            self.stick(q[0] - p[0], q[2] - p[2], 900, '-' if k == 0 else 'LB')
            self.wait(0.9)
            self.shot('push%d' % k)
        self.press('X')
        for k in range(4):
            self.shot('shove%d' % k)
            self.wait(0.4)
        self.wait(5)

    def cart_at(self):
        """where the log saw the cart last: 'pushcart10_4 stands at (x, z)', else its place in the room"""
        m = re.findall(r'pushcart10_\S* stands at \((-?[\d.]+), (-?[\d.]+)\)', open(self.log, encoding='utf-8', errors='replace').read())
        return (float(m[-1][0]), float(m[-1][1])) if m else (21.0, -475.8)

    def take_cart(self, name):
        """from the side away from the opponent, so that the cart is before him; a picture every 0.15 s of the taking (motion 12957)"""
        self.read = len(open(self.log, encoding='utf-8', errors='replace').read())
        for k in range(6):
            x, z = self.cart_at()
            way = 1 if k % 2 == 0 else -1                      # (its place in the room is near the wall: from the other side)
            self.goto(x + (9 if k % 2 == 0 and x < 30 else -9 * way), z + 9, tol=2.5, sec=8, quiet=True)
            p = self.me()['pos']
            self.stick(x - p[0], z - p[2], 120, '-', 0.6)
            self.wait(0.3)
            b = USE if k % 3 < 2 else 'Y' if USE == 'A' else 'A'   # (now and then the other button: the log tells which one it is)
            self.press(b)
            if self.until('takes pushcart10_', 1.2):
                for i in range(6):
                    self.shot('%s_take%d' % (name, i))
                    self.wait(0.15)
                self.wait(0.6)
                self.shot(name + '_holds')
                print(f'{self.frame} CART {name}: taken with {b}; {self.tell(0)}', flush=True)
                return True
        print(f'{self.frame} CART {name}: NOT TAKEN; the cart at {self.cart_at()}, {self.tell(0)}', flush=True)
        return False

    def leave_cart(self, name, button, dx=0, run=False):
        """B (sent off: motion 12958) or Y (let go) while he stands (dx 0) or goes: a picture every 0.2 s, his acts and the cart's lines"""
        n0 = self.frame
        if dx:
            self.stick(dx, 0, 1300, 'LB' if run else '-')
            self.wait(0.9)
        self.press(button)
        for i in range(9):
            self.shot('%s_%d' % (name, i))
            self.wait(0.2)
        self.wait(1.5)
        self.shot(name + '_after')
        print(f'{self.frame} CART {name}: acts {[a[1:3] for a in self.acts(n0, 0, 14)]}; the cart at {self.cart_at()}; {self.tell(0)}', flush=True)

    def t_cartown(self):
        """V12 with the set's cart motions (take 12957, let go 12958): taken, pushed, turned, run with; sent off (B) and let go (Y), standing and
        running; the running cart sent into the opponent; then blows, to see that he can fight on"""
        if not self.take_cart('a'):
            return
        for k, (dx, dz, btn, sec) in enumerate(((1, 0, '-', 1.2), (0, 1, '-', 0.8), (1, 0, '-', 0.8), (0, -1, '-', 0.8), (1, 0, 'LB', 0.9), (-1, 0, '-', 1.2))):
            self.stick(dx, dz, sec * 1000, btn)
            self.wait(sec * 0.7)
            self.shot('push%d' % k)
            self.wait(sec * 0.3)
            print(f'{self.frame} CART push {k} ({dx}, {dz}) {btn}: {self.tell(0)}', flush=True)
        self.wait(0.5)
        self.leave_cart('stand_B', 'B')
        if self.take_cart('b'):
            self.leave_cart('stand_Y', 'Y')
        if self.take_cart('c'):
            self.leave_cart('run_Y', 'Y', 1 if self.me()['pos'][0] < 80 else -1, True)
        if self.take_cart('d'):
            q, p = self.com()['pos'], self.me()['pos']
            print(f'{self.frame} CART at the opponent: {self.tell(0)} | {self.tell(1)}', flush=True)
            for _ in range(14):                    # (a run keeps its way from the press on, and the cart hits within 8: m19_cartown went by 10 beside him)
                if abs(q[2] - p[2]) < 2 or self.ended():
                    break
                self.stick(0, q[2] - p[2], 250)
                self.wait(0.35)
                p = self.me()['pos']
            print(f'{self.frame} CART lined up, {abs(q[2] - p[2]):.1f} aside: {self.tell(0)}', flush=True)
            while abs(q[0] - p[0]) > 45 and not self.ended():
                self.stick(q[0] - p[0], 0, 500, 'LB')
                self.wait(0.45)
                q, p0, p = self.com()['pos'], p, self.me()['pos']
                if math.hypot(p[0] - p0[0], p[2] - p0[2]) < 2:
                    break
            n0 = self.frame
            self.leave_cart('run_B', 'B', 0)
            print(f'{self.frame} CART the opponent: acts {[a[1:3] for a in self.acts(n0, 1, 14)]}; {self.tell(1)}', flush=True)
        self.wait(2)
        self.beat(6)
        self.shot('fights')
        print(f'{self.frame} CART he fights on: {self.tell(0)} | {self.tell(1)}', flush=True)
        for ln in re.findall(r'\] (hctp: .*(?:cart|damage).*)', open(self.log, encoding='utf-8', errors='replace').read()):
            print('CART log:', ln[:200])

    def t_cartrun(self):
        """V12 on a build from exe_m17 on (fa663880, HCTP's run with the cart): 0.8 an update from the first on, its way fixed at the press; a wall met nearly
        head-on ends the run ('cart: fighter 0's run ends at a wall'), a new press runs again. Then the way of cartown: sent into the opponent, let go"""
        if not self.take_cart('a'):
            return
        for name, dx, dz, ms in (('open', 1, 0, 1500), ('wall', -1, 0, 5000), ('again', 1, 0, 1500), ('slant', 1, 0.6, 5000)):
            n0 = self.frame
            self.stick(dx, dz, ms, 'LB')
            for k in range(3):
                self.wait(ms / 3000)
                self.shot(f'run_{name}{k}')
            self.wait(0.4)
            ps = [(f, h['pos']) for f, h in self.path(n0)]
            st = [(g, math.hypot(b[0] - a[0], b[2] - a[2]), math.degrees(math.atan2(b[0] - a[0], b[2] - a[2]))) for (f, a), (g, b) in zip(ps, ps[1:]) if g - f == 1]
            go = [x for x in st if x[1] > 0.1]
            print(f'{self.frame} CART run {name}: {len(go)} updates under way from {go[0][0] if go else None}, steps first {[round(x[1], 2) for x in go[:4]]}, most {max((x[1] for x in go), default=0):.2f}, '
                  f'last {[round(x[1], 2) for x in go[-3:]]}; ways {[round(x[2]) for x in go[::max(1, len(go) // 8)]]}; {self.tell(0)}', flush=True)
        self.leave_cart('stand_Y', 'Y')
        for ln in dict.fromkeys(re.findall(r'(note \d+ cart: .*)', open(self.ulog, encoding='utf-8', errors='replace').read())):
            print('CART note:', ln[:200])

    ROUNDS = {'sym_hand66': (20418, 4.6), 'sym_hand67': (20419, 4.2), 'sym_hand68': (20420, 4.4), 'sym_hand97': (20421, 4.7), 'sym_hand98': (20422, 5.6),
              'sym_hand99': (20423, 4.7), 'sym_hand161': (20424, 3.3), 'sym_hand160': (20425, 7.5), 'sym_hand159': (20426, 12.2)}

    def t_hands(self):
        """NB33 to NB41 (exe_m17 on, sym-weapons' the next set with the foam hands): each foam hand taken; he stands two rounds, walks off, stands half a round, strikes, lets go.
        The opponent is held by the aid. Without the aid: one hand, and he stands with it until the opponent has hit him"""
        real = self.plan == 'hands_hit'
        at = {a[0]: a[1:4] for a in self.arms() if a[0] in self.ROUNDS}
        for w in (l.split() for l in open(self.mod + '/hctp.txt', encoding='utf-8')):    # (hand 66 lies on the stall, by a line of its own)
            if w[:1] == ['weapon'] and w[2] in self.ROUNDS:
                at.setdefault(w[2], tuple(map(float, w[3:6])))
        print(f'HANDS: {len(at)} of 9 lie in the room; missing {sorted(set(self.ROUNDS) - set(at))}', flush=True)
        left = dict(at)
        while left and not self.ended():
            p = self.me()['pos']
            name = min(left, key=lambda n: math.hypot(left[n][0] - p[0], left[n][2] - p[2]))
            (x, y, z), (motion, sec) = left.pop(name), self.ROUNDS[name]
            self.goto(x, z, y, tol=2.5, sec=25, quiet=True)
            for k in range(6):
                q = self.me()['pos']
                if math.hypot(x - q[0], z - q[2]) > 1:
                    self.stick(x - q[0], z - q[2], 90, '-', 0.5)
                self.press('A')
                if self.wait(1.5, self.held) or self.held():
                    break
            if not self.held():
                print(f'HANDS {name}: NOT TAKEN; {self.tell(0)}', flush=True)
                self.shot(f'{name}_not_taken')
                continue
            n0 = self.frame
            self.new_lines()
            if real:                                               # (he does nothing: the opponent comes and hits him)
                hit = self.wait(60, lambda: self.s[0].get('pose') in ('hit', 'pairdriven', 'lyingup', 'lyingdown', 'down'))
                self.shot(f'{name}_hit')
                self.wait(3)
                self.shot(f'{name}_after')
                self.hands_say(name, 'hit' if hit else 'NEVER HIT', n0, motion)
                return
            for k, part in enumerate((0.25, 0.3, 0.25, 0.25, 0.45, 0.6)):     # (pictures at 25, 55, 80 % of the first round, 5 and 50 % of the second)
                self.wait(part * sec)
                if k < 5:
                    self.shot(f'{name}_{k}')
            self.hands_say(name, 'stands two rounds', n0, motion)
            n0, p, q = self.frame, self.me()['pos'], self.com()['pos']
            self.stick(p[0] - q[0], p[2] - q[2], 900)
            self.wait(0.15)
            self.shot(f'{name}_walks')
            self.wait(1.2)
            self.hands_say(name, 'walks off', n0, motion)
            self.wait(sec * 0.6)
            n0 = self.frame
            self.press('X')
            self.wait(0.2)
            self.shot(f'{name}_strikes')
            self.wait(1.5)
            self.hands_say(name, 'strikes', n0, motion)
            if self.held():
                self.press('B')
                self.wait(1.2)

    def hands_say(self, name, what, n0, motion):
        """the log's lines and the largest way he makes in one update"""
        ps = [(f, h['pos']) for f, h in self.path(n0)]
        far = max(((math.hypot(b[0] - a[0], b[2] - a[2]), g) for (f, a), (g, b) in zip(ps, ps[1:]) if g - f == 1), default=(0, 0))
        way = math.hypot(ps[-1][1][0] - ps[0][1][0], ps[-1][1][2] - ps[0][1][2]) if ps else 0
        own = self.new_lines('armed walk: fighter 0', 'stance: fighter 0', 'stand way: fighter 0')
        print(f'{self.frame} HANDS {name} {what}: motion {motion} {"NAMED" if any(str(motion) in l for l in own) else "not named"} in the log; largest step {far[0]:.2f} at {far[1]}, '
              f'way {way:.1f}, held {self.held()}; {self.tell(0)}', flush=True)
        for l in own[:8]:
            print('   ', l[:170], flush=True)

    def t_ride(self):
        self.until("the train's doors are open", 60)
        self.goto(104, -403, -9.8, tol=3, sec=8)
        self.push(-1, 0, 1.0)
        self.shot('aboard')
        self.until('the train leaves', 40)
        for k in range(4):
            self.shot('ride%d' % k)
            self.wait(0.5)
        self.until('arrival: held after', 20)
        self.shot('there')
        self.wait(8)

    def board(self):
        """gate 900: no button opens it, he gets into the standing train and it takes him along -> is he in another room?"""
        r = self.me().get('room')
        for k in range(2):
            self.goto(125, -403, -9.8, tol=4, sec=15, quiet=True)
            if self.until("the train's doors are open", 60) and not self.over():
                self.goto(104, -403, -9.8, tol=3, sec=6, quiet=True)
                self.push(-1, 0, 1.0)
                self.shot('aboard%d' % k)
                self.until('the train leaves', 40)
                self.wait(1.0)
                self.shot('ride%d' % k)
                self.until('arrival: held after', 20)
            if self.me().get('room') != r or self.over():
                break
        return self.me().get('room') != r

    def pushes(self):
        """how often the train has pushed him so far (the log's own line, one for each update)"""
        return open(self.log, encoding='utf-8', errors='replace').read().count('the train pushes fighter 0 by')

    def t_before(self):
        """NB8b: a train's side meets a man who stands from 3 on, one who walks from 4 on (train.cpp, FacePush; its wall is at x 99.32, the area that
        brakes it ends at 101.32). So at x 102.7 he stands while one train comes in: right is no push. While the next comes in he walks up and down
        there: right is pushed, out to 103.3"""
        for how in ('stands', 'walks'):
            self.until('the train leaves', 90)
            self.goto(108, -400, -9.8, tol=3, sec=8, quiet=True)
            self.until('the train comes again', 20)
            self.goto(102.7, -400, -9.8, tol=0.5, sec=5, quiet=True)
            n0, t0, xs, dz = self.pushes(), time.time(), [], 1
            while time.time() - t0 < 14 and not self.over():
                p = self.me()['pos']
                xs.append(p[0])
                if how == 'walks':
                    dz = 1 if p[2] < -425 else -1 if p[2] > -375 else dz
                    self.stick(max(-0.5, min(0.5, (102.7 - p[0]) * 0.4)), dz, 200)
                self.wait(0.2)
                if len(xs) == 30:
                    self.shot('before_' + how)
            print(f'{self.frame} NB8b he {how} beside the coming train: {self.pushes() - n0} pushes, x {min(xs):.2f} to {max(xs):.2f}; {self.tell(0)}', flush=True)

    def t_station(self):
        """F8 of the plan, the opponent held, in the world with six rooms: by gate 120 into the Station; no prompt and no way out without a train (V9a), the
        closed wall from outside (V9a), the edge (V15, V19), the walk beside the train (NB8b), the closed wall from inside (V9b), out by the train and
        back in this world (V18, W2b)"""
        import pathcheck
        if self.me().get('room') != 123:
            (x, _, z), a = pathcheck.doors(self.mod)[0][120][2:4]
            d = math.hypot(x - a[0], z - a[1]) or 1
            ok = self.gate(x, z, (x - a[0]) / d, (z - a[1]) / d, 90)
            print(f'{self.frame} STATION gate 120: {ok}; {self.tell(0)}', flush=True)
            if self.me().get('room') != 123:
                return self.dead_end('not got to the Station')
        self.until('the train leaves', 90)
        self.wait(1)
        self.goto(106, -403, -9.8, tol=2, sec=8, quiet=True)
        self.shot('no_train')
        self.press(USE)
        gone = self.until('goes through door', 2)
        print(f'{self.frame} STATION no train, the button pressed: {"WENT THROUGH" if gone else "nothing, right"}; {self.tell(0)}', flush=True)
        if gone:                                               # (the rest would be played in another room)
            return
        for part in (self.t_wall, self.t_edge, self.t_before, self.t_inside):
            print(f'{self.frame} STATION part {part.__name__[2:]}', flush=True)
            part()
        self.t_trainback(1)

    def t_beams(self):
        """NB14, Winter Times Square: he stands still at three places by the nearest lane (z -396, its cars come from low x at about 90 units a second);
        pictures as a car comes by, and one from the same place with no car there. Then two walks into a snow heap"""
        for name, x, z in (('behind', 150, -414), ('before', 150, -378), ('can', 120, -462)):
            self.goto(x, z, tol=2, sec=15, quiet=True)
            self.face(x, -396)
            for k in range(2):
                if not self.until('g423_15 sets off', 40):
                    continue
                self.wait(4.2)
                for i in range(9):
                    self.shot(f'{name}{k}_{i}')
                    self.wait(0.3)
                print(f'{self.frame} BEAMS {name} {k}: {self.tell(0)} | {self.tell(1)}', flush=True)
            self.wait(3)
            self.shot(name + '_empty')
        self.t_heap()

    def t_heap(self):
        """beside a match: he walks at the nearest of the room's round posts for 2 s (the snow heaps). Right: his middle stays 3 outside its edge"""
        posts = [tuple(map(float, l.split()[1:4])) for l in open(self.mod + '/hctp.txt', encoding='utf-8') if l.startswith('sympost ')]
        p = self.me()['pos']
        for x, z, r in sorted(posts, key=lambda q: math.dist(q[:2], p[::2]))[:2]:
            d = math.hypot(p[0] - x, p[2] - z) or 1
            there = self.goto(x + (p[0] - x) / d * (r + 9), z + (p[2] - z) / d * (r + 9), tol=4, sec=12, quiet=True)
            q = self.me()['pos']
            self.push(x - q[0], z - q[2], 2)
            q = self.me()['pos']
            print(f'{self.frame} HEAP at ({x:g}, {z:g}), {r:g} wide, reached {there}: his middle {math.hypot(q[0] - x, q[2] - z):.1f} from its middle, right is {r + 3:g} '
                  f'or more; {self.tell(0)}', flush=True)
            self.shot('heap%d' % x)

    def t_lockers(self):
        """beside a match in the Locker Room: the kendo stick and the table picked up, used and let go; the opponent whipped at locker 281"""
        for name, x, y, z, *_ in [w for w in self.arms() if w[0] in ('5', '88')]:       # (2011's own two)
            self.goto(x, z, y, tol=2.5, sec=15, quiet=True)
            self.press('A')
            self.wait(2, self.held)
            print(f'{self.frame} LOCKERS {name}: {"in his hand" if self.held() else "NOT PICKED UP"}; {self.tell(0)}', flush=True)
            for b in 'XB':
                self.shot(f'{name}_{b}')
                self.press(b)
                self.wait(1.5)
            self.shot(name + '_after')
        print(f'{self.frame} LOCKERS whip at 281: {self.whip(87.1, -398, 10)}; {self.tell(1)}', flush=True)
        self.wait(1)
        self.shot('locker')

    def t_trainback(self, times=2):
        """SG4, SG3: out by the train and back by gate 140, twice (sym-code, a5aceb65). Right: nobody is 'under the train's floor' or 'under the platform', no
        act 285; at the stop both at y -9.8, z -462 to -344, x 67 to 96; he walks out by a door; clear of the edge (x over 105) the train goes and comes again"""
        import pathcheck
        d = pathcheck.doors(self.mod)[0][140]
        (x, _, z), a = d[2], d[3]
        n = math.hypot(x - a[0], z - a[1]) or 1
        for k in range(1, times + 1):
            print(f'{self.frame} TRAIN {k} out: {self.board()}; {self.tell(0)} | {self.tell(1)}', flush=True)
            if self.me().get('room') == 123:
                break
            self.wait(2)
            self.gate(x, z, (x - a[0]) / n, (z - a[1]) / n, 60)
            if self.until('aboard are drawn again', 30):           # (NB15: the legs at that moment)
                self.shot('drawn%d' % k)
                self.wait(0.3)
                self.shot('drawn%d_b' % k)
                for i in range(6):                             # (from the player's camera the car's side hides the legs until it turns see-through)
                    self.wait(1.0)
                    self.shot('drawn%d_%d' % (k, i))
            self.until("the train's doors are open", 30)
            self.shot('back%d' % k)
            for i in (0, 1):
                p = self.s[i]['pos']
                print(f'{self.frame} TRAIN {k} back, man {i}: {"in the train" if -10.6 < p[1] < -9 and -462 < p[2] < -344 and 67 < p[0] < 96 else "WRONG PLACE"} {self.tell(i)}', flush=True)
            # (the doorway he came in by is at z -403; m5_trainback, 25 Dec: pushed out from z -412 he stood against the train's wall until it left)
            self.goto(78, -403, -9.8, tol=1.5, sec=4, quiet=True)
            self.push(1, 0, 2.0)
            self.goto(125, -403, -9.8, tol=4, sec=5, quiet=True)
            p = self.me()['pos']
            print(f'{self.frame} TRAIN {k} on the platform: {p[0] > 105 and p[1] < -9}; {self.tell(0)}', flush=True)
            self.shot('out%d' % k)
            print(f'{self.frame} TRAIN {k} leaves: {self.until("the train leaves", 40)}; comes again: {self.until("the train comes again", 30)}', flush=True)
        log = open(self.log, encoding='utf-8', errors='replace').read()
        for w in ("under the train's floor: put on it", 'under the platform at'):
            print(f'TRAIN "{w}": {log.count(w)} lines, right is 0', flush=True)
        print('TRAIN act 285:', any(str(a[1]).split('.')[0] == '285' for i in (0, 1) for a in self.acts(0, i, 999)), flush=True)

    def t_trainmoves(self):
        """NB57 (the user, 28 Dec): the Station on its own, the train stands with open doors while he is aboard. Moves inside at the far wall, by a door leaf and in the
        doorway, the opponent free. The update log tells (test/train_moves.py); pictures of three moves only"""
        self.real()
        self.until("the train's doors are open", 90)
        self.goto(104, -403, -9.8, tol=3, sec=10, quiet=True)
        self.push(-1, 0, 1.2)
        shown = done = 0
        spots = (('far wall', 71, -403), ('door leaf', 87, -414), ('doorway', 91, -403))
        t0 = time.time()
        while done < 15 and time.time() - t0 < 200 and not self.ended():
            name, x, z = spots[done % 3]
            self.goto(x, z, -9.8, tol=2.5, sec=3, quiet=True)
            q = self.com()['pos']
            if q[0] > 98 or q[1] > -7:                             # (not aboard yet: he comes by himself)
                self.wait(1)
                continue
            if not self.close(9, 4):
                continue
            q = self.com()['pos']
            self.face(q[0], q[2])
            n0, (u, v) = self.frame, ((0, 32767), (32767, 0), (0, -32768), (-32768, 0))[done // 3 % 4]
            print(f'{self.frame} TRAIN MOVE {done} {name}: {self.tell(0)} | {self.tell(1)}', flush=True)
            self.send('stick R 0 32767 90', 'wait 600', f'stick R {u} {v} 120')
            done += 1
            for i in range(9):
                if shown < 3 and i % 3 == 2:
                    self.shot(f'train{done}_{i}')
                self.wait(0.4)
            shown += any(str(a[1]).split('.')[0] not in ('20500', '1700') for a in self.acts(n0, 1, 14))
            print(f'{self.frame} TRAIN MOVE {done - 1} ends: {self.tell(0)} | {self.tell(1)}', flush=True)
        print(f'TRAIN MOVES asked: {done}' + ('' if done > 5 else ' NOT ASKED often enough'), flush=True)

    said_points = ()

    def t_user(self):
        """the user's own points of 24 Dec in one room, no aid: user_points.py"""
        import user_points
        user_points.play(self)

    def t_hurtpart(self):
        """NB67: hurt_part.py"""
        import hurt_part
        hurt_part.play(self)

    t_hurtpartoff = t_hurtpart

    def t_trainthrow(self):
        """the user's point 14 (faa24e39) and the round posts (3a2f0d92), the opponent free: the same four throws while the train stands, both men inside, and on
        the open platform; then holds beside the round post at (91, -339). train_land.py judges the places by the update log"""
        self.real()
        done, shown, t0 = {'train': 0, 'platform': 0, 'post': 0}, 0, time.time()
        while time.time() - t0 < 330 and not self.ended():
            where = min(done, key=lambda k: (done[k] >= {'train': 8, 'platform': 4, 'post': 6}[k], ('train', 'platform', 'post').index(k)))
            if done[where] >= {'train': 8, 'platform': 4, 'post': 6}[where]:
                break
            if where == 'train' and self.me()['pos'][0] > 92:
                self.goto(104, -403, -9.8, tol=3, sec=10, quiet=True)
                self.read = max(getattr(self, 'read', 0), len(open(self.log, encoding='utf-8', errors='replace').read()) - 3000)
                if not self.until("the train's doors are open", 60):
                    continue
                self.push(-1, 0, 1.2)
            x, z = {'train': (80, -403), 'platform': (125, -403), 'post': (99, -350)}[where]
            if where != 'train' and self.me()['pos'][0] < 96:
                self.goto(88, -403, -9.8, tol=2.5, sec=4, quiet=True)
                self.push(1, 0, 1.2)
            self.goto(x, z, -9.8, tol=3, sec=6, quiet=True)
            q = self.com()['pos']
            near = {'train': q[0] < 90, 'platform': q[0] > 105, 'post': math.hypot(q[0] - 91.4, q[2] + 339.3) < 24}[where]
            if q[1] > -7 or not near:                              # (he comes by himself)
                self.wait(0.6)
                continue
            if not self.close(9, 4):
                continue
            q, k = self.com()['pos'], done[where]
            self.face(q[0], q[2])
            n0, (u, v) = self.frame, ((0, 32767), (32767, 0), (0, -32768), (-32768, 0))[k % 4]
            print(f'{self.frame} THROW {where} {k}: {self.tell(0)} | {self.tell(1)}', flush=True)
            self.send('stick R 0 32767 90', 'wait 600', f'stick R {u} {v} 120')
            for i in range(9):
                if shown < 4 and i in (4, 8):
                    self.shot(f'{where}{k}_{i}')
                self.wait(0.4)
            came = [a for a in self.acts(n0, 1, 14) if str(a[1]).split('.')[0] not in ('20500', '1700')]
            shown += bool(came)
            done[where] += bool(came)                              # (nothing came of it: asked again)
            print(f'{self.frame} THROW {where} {k} ends, his acts {[a[1] for a in came][:6]}: {self.tell(0)} | {self.tell(1)}', flush=True)
        print(f'THROWS: {done}' + ('' if min(done.values()) > 1 else ' NOT ASKED often enough'), flush=True)

    def t_trainsheet(self):
        """NB58 (b), sym-code: he stands in the train, the computer's man comes to him from (154, -380) past the steel sheet at (153, -401); he does nothing. A second game
        on the set without the sheet tells whether it is the weapon (test/stands.py --need 25)"""
        self.real()
        self.until("the train's doors are open", 90)
        self.goto(104, -403, -9.8, tol=3, sec=10, quiet=True)
        self.push(-1, 0, 1.2)
        self.goto(76, -403, -9.8, tol=2.5, sec=4, quiet=True)
        for k in range(4):
            print(f'{self.frame} TRAIN SHEET {k}: {self.tell(0)} | {self.tell(1)}', flush=True)
            self.shot(f'sheet{k}')
            self.wait(12)
            if math.dist(self.me()['pos'], self.com()['pos']) < 12 and self.me()['pos'][0] < 95:
                self.goto(76, -403, -9.8, tol=2.5, sec=4, quiet=True)

    def t_shutin(self):
        """V16, SG7, V9b and NB16, no aid: he waits in the train so that the opponent comes in, walks out just before the doors shut, and the COM man rides away
        ALONE; pictures as he is drawn again, as the train stands, and a fight with him then. Up to three trains until he is shut in"""
        self.real()
        for k in range(1, 4):
            if self.me().get('room') != 123:                   # (m7_shutin, 26 Dec: the COM took hold of him in the train, both rode away)
                return self.dead_end('our man rode away himself')
            self.until("the train's doors are open", 90)
            if self.plan == 'shutinheld':                      # (the doors are open for 10 s: whipped in at 5, the aid keeps him where he stops)
                self.wait(4.5)
                print(f'{self.frame} SHUTIN {k}: {"whipped at the doorway" if self.whip(80, -403, 3.5) else "NO WHIP"}', flush=True)
            else:
                self.goto(104, -403, -9.8, tol=3, sec=8)
                self.push(-1, 0, 1.0)
                self.shot('in%d' % k)
                self.wait(5)
            for _ in range(3):
                if self.me()['pos'][0] > 101:
                    break
                self.push(1, 0, 1.0)
                if self.me()['pos'][0] > 101:
                    break
                self.goto(78, -403, -9.8, tol=1.5, sec=2, quiet=True)     # (the doorway is there)
            self.shot('out%d' % k)
            p, q = self.me()['pos'], self.com()['pos']
            print(f'{self.frame} SHUTIN {k}: our man {"out" if p[0] > 99 else "STILL INSIDE"}, the COM {"inside" if q[0] < 99 else "OUTSIDE"}; {self.tell(0)} | {self.tell(1)}', flush=True)
            shut = self.until('fighter 1 is shut in', 25)
            self.shot('leaves%d' % k)
            if shut and p[0] > 99:                             # (both shut in is no lone ride)
                break
        else:
            print(f'{self.frame} SHUTIN: the COM was never shut in, V16 and NB16 NOT SHOWN', flush=True)
            return
        self.until('the train comes again', 60)
        if self.until('aboard are drawn again', 30):
            self.shot('drawn')
            self.wait(1)
            self.shot('drawn_1s')
        q = self.com()
        print(f'{self.frame} SHUTIN drawn again: {self.tell(1)}, his body at {q.get("body")}', flush=True)
        self.until('the train stands, its doors open', 40)
        self.shot('stands')
        self.until('fighter 1: his pad is his again', 20)
        for i in range(3):
            self.wait(1.5)
            self.shot('walks_out%d' % i)
        print(f'{self.frame} SHUTIN he walks out: {self.com()["pos"][0] > 99}; {self.tell(1)}', flush=True)
        self.beat(20)
        self.shot('fight')
        self.until('the train leaves', 60)
        self.until('the train comes again', 60)
        self.shot('next_train')
        print(f'{self.frame} SHUTIN after the next train: {self.tell(0)} | {self.tell(1)}', flush=True)

    def t_nowhere(self):
        """V17, set mods_9r (nine_rooms.py), the opponent held: by the gates to the Station, whose train leads nowhere there. Our man boards and stays 13 s: it must not
        leave; he gets off: it shuts its doors and leaves empty. Then the opponent is whipped into the next one and stays in: that one must not leave either"""
        import pathcheck
        (doors, first), bad = pathcheck.doors(self.mod), 0
        while (here := self.me().get('room') or first) != 123:
            way, todo = {here: None}, [here]
            while todo:
                r = todo.pop(0)
                for n, d in sorted(doors.items()):
                    if n < 1000 and d[0] == r and d[1] in doors and doors[d[1]][0] not in way:
                        way[doors[d[1]][0]] = way[r] or n
                        todo.append(doors[d[1]][0])
            (x, _, z), at = doors[way[123]][2], doors[way[123]][3]
            d = math.hypot(x - at[0], z - at[1]) or 1
            ok = self.gate(x, z, (x - at[0]) / d, (z - at[1]) / d, 60)
            print(f'{self.frame} NOWHERE gate {way[123]}: {ok}; {self.tell(0)}', flush=True)
            bad += self.me().get('room') == here
            if bad > 2:
                return self.dead_end('not got to the Station, V17 not shown')

        def stays(who):
            size, left = logsize(self.log), False
            for k in range(13):
                self.wait(1)
                with open(self.log, encoding='utf-8', errors='replace') as f:
                    f.seek(size)
                    new = f.read()
                left = left or 'the train leaves' in new or 'the train shuts its doors' in new or 'is aboard' in new
            self.shot('aboard_' + who)
            p = self.s[0 if who == 'player' else 1]['pos']
            print(f'{self.frame} NOWHERE the {who} {"NOT INSIDE, NOT SHOWN: 13 s; the train left or shut: " + str(left) if p[0] > 90 else "inside 13 s: the train LEFT OR SHUT, FAULT" if left else "inside 13 s: the train stands open, right"}; '
                  f'{self.tell(0)} | {self.tell(1)}', flush=True)
        self.goto(135, -385, -9.8, tol=4, sec=8, quiet=True)   # (off his start place: m10_nowhere123's watchdog took the waiting for a game that hangs)
        self.until("the train's doors are open", 90)
        self.goto(104, -403, -9.8, tol=3, sec=10)
        self.push(-1, 0, 1.0)
        self.goto(78, -403, -9.8, tol=3, sec=4, quiet=True)    # (its area "inside" ends at x 90.6; m9_nowhere: he stood in the doorway, at 95)
        stays('player')
        self.goto(78, -403, -9.8, tol=1.5, sec=4, quiet=True)
        self.push(1, 0, 2.0)
        self.goto(125, -403, -9.8, tol=4, sec=5, quiet=True)
        print(f'{self.frame} NOWHERE he is off: shuts its doors {self.until("the train shuts its doors", 30)}, leaves {self.until("the train leaves", 30)}', flush=True)
        self.shot('left')
        self.until("the train's doors are open", 90)
        n = self.whip(80, -403, 9)
        self.wait(1.5)
        print(f'{self.frame} NOWHERE the opponent: {"whipped at the doorway" if n else "NO WHIP"}; {self.tell(1)}', flush=True)
        stays('opponent')

    def arms(self):
        """the weapons on this room's floor: (folder, x, y, z, its hit number, its drop number) from the set itself"""
        man = open(self.mod + '/manifest.txt', encoding='utf-8').read()
        se = {w[1]: w[2:4] for w in (l.split() for l in open(self.mod + '/hctp.txt', encoding='utf-8')) if w[:1] == ['wepse']}
        line = re.search(r'^weapons=(.+)$', man, re.M)[1].strip()
        return [(w[0], *map(float, w[1:4]), *se.get(w[0], ('?', '?'))) for w in (p.split(',') for p in line.split(';'))]

    def held(self):
        return int(self.me().get('weapon', -1)) >= 0

    def sounds(self, num, since):
        new = open(self.log, encoding='utf-8', errors='replace').read()[since:]
        return len(re.findall(r'hctp: se %s\.0 room .*?handle (?!-1)' % num, new)), len(re.findall(r'hctp: se %s\.0 room .*?handle -1' % num, new))

    def t_lets(self):
        """each weapon of the room picked up and let go with B twice, nobody near (tm23_e2: 2011's table fell through the Locker Room's floor): its deepest y after that"""
        deep = {}
        for name, x, y, z, *_ in reversed(self.arms()) if self.plan.endswith('s') else self.arms():
            for k in range(2):
                if k and name in deep:                         # (where it lies now)
                    x, y, z = deep[name]
                self.goto(x, z, y, tol=2.5, sec=25, quiet=True)
                for _ in range(5):
                    self.press('A')
                    if self.wait(1.5, self.held) or self.held():
                        break
                    self.stick(x - self.me()['pos'][0], z - self.me()['pos'][2], 90, '-', 0.5)
                if not self.held():
                    print(f'{self.frame} LETS {name} {k}: NOT PICKED UP; {self.tell(0)}', flush=True)
                    break
                slot, n0 = int(self.me()['weapon']), self.frame
                self.wait(1.2)
                self.press('B')
                for i in range(4):
                    self.wait(0.6)
                    self.shot(f'{name}_{k}_{i}')
                self.wait(3)
                t = [l for l in open(self.ulog, encoding='utf-8', errors='replace') if l.startswith('w ') and f' slot={slot} ' in l and int(l.split()[1]) > n0]
                p = [(int(l.split()[1]), *map(float, re.search(r' body=([-\d.]+),([-\d.]+),([-\d.]+)', l).groups()), re.search(r'act=(\S+)', l)[1]) for l in t if ' holder=-1 ' in l]
                if p:
                    d = max(p, key=lambda q: q[2])
                    deep[name] = p[-1][1:4]
                    print(f'{self.frame} LETS {name} {k}, slot {slot}: deepest y {d[2]:.1f} at update {d[0]} in act {d[4]}; now ({p[-1][1]:.1f} {p[-1][2]:.1f} {p[-1][3]:.1f}) act {p[-1][4]}'
                          f'{"; THROUGH THE FLOOR" if d[2] > y + 5 else ""}', flush=True)
                else:
                    print(f'{self.frame} LETS {name} {k}, slot {slot}: held {self.held()}, never loose in the log', flush=True)
                    break

    def t_throw(self):
        """NB61: a weapon picked up, thrown (stick and B), and picked up again where it came to rest; nobody near. In 125 the chair goes up on the stage
        (floor at -12.0, m29_thrworld): can a man get to it there?"""
        todo = {'throw125': (('hctp_lid', -1, 0), ('hctp_chair', 0, -1)), 'throw123': (('hctp_lid', 0, 1),)}[self.plan]
        lie = {w[0]: w[1:4] for w in self.arms()}

        def pick(x, y, z):
            near = self.goto(x, z, y, tol=2.5, sec=25, quiet=True)
            for _ in range(5):
                self.press('A')
                if self.wait(1.5, self.held) or self.held():
                    return near, True
                self.stick(x - self.me()['pos'][0], z - self.me()['pos'][2], 90, '-', 0.5)
            return near, False

        for name, dx, dz in todo:
            x, y, z = lie[name]
            if not pick(x, y, z)[1]:
                print(f'{self.frame} THROW {name}: NOT PICKED UP; {self.tell(0)}', flush=True)
                continue
            slot, n0 = int(self.me()['weapon']), self.frame
            self.wait(1.2)
            self.stick(dx, dz, 350, 'B')
            self.wait(5)
            t = [l for l in open(self.ulog, encoding='utf-8', errors='replace') if l.startswith('w ') and f' slot={slot} ' in l and int(l.split()[1]) > n0]
            p = [(int(l.split()[1]), *map(float, re.search(r' body=([-\d.]+),([-\d.]+),([-\d.]+)', l).groups()), re.search(r'act=(\d+)', l)[1]) for l in t if ' holder=-1 ' in l]
            if not p or self.held():
                print(f'{self.frame} THROW {name}: NOT ASKED, it never left his hand; {self.tell(0)}', flush=True)
                continue
            flew = any(q[4] == '15160' for q in p)
            _, x, y, z, act = p[-1]
            self.shot(name + '_rests')
            near, again = pick(x, y, z)
            self.shot(name + '_again')
            print(f'{self.frame} THROW {name}, slot {slot}: {"thrown" if flew else "NOT ASKED, only dropped"}, rests at ({x:.1f} {y:.1f} {z:.1f}) act {act}; '
                  f'he got there {near}, picked up again {again and int(self.me()["weapon"]) == slot}; {self.tell(0)}', flush=True)

    def t_glass(self):
        """The user's point 10 ("AI picked up a table, ran into glass: physics went mental"), potential fix f1fccea3. In the log of that game: the computer man took the
        room's own table, swung it (weaponstrike) into pane 249, and act 12516 began with it in his hands. glass128table: the opponent held; our man swings it into
        249, runs into 248 with it, whips the other into 247, sets the table up. glass128free: nobody held, he stands before a pane and waits for the blow.
        test/glass_hit.py reads the update log afterwards"""
        _, tx, ty, tz, *_ = next(a for a in self.arms() if a[0] == '5')
        broken = lambda n: re.search(r'hits g%d_\d+ \(' % n, open(self.log, encoding='utf-8', errors='replace').read()) is not None  # noqa: E731

        def pick():
            """the table, where the log says it lies now"""
            x, z = tx, tz
            for ln in open(self.ulog, encoding='utf-8', errors='replace'):
                if ln.startswith('w ') and ' model=5 ' in ln and ' holder=-1 ' in ln:
                    x, z = map(float, re.search(r' body=([-\d.]+),[-\d.]+,([-\d.]+)', ln).groups())
            for _ in range(3):
                self.goto(x, z, tol=3, sec=10, quiet=True)
                self.press('A')
                if self.wait(2, self.held) or self.held():
                    self.wait(1.2)
                    return True
                self.stick(x - self.me()['pos'][0], z - self.me()['pos'][2], 90, '-', 0.5)
            print(f'{self.frame} GLASS table NOT PICKED UP at ({x:.0f} {z:.0f}); {self.tell(0)}', flush=True)
            return False

        def after(what, n, who):
            """the hit, a second later, where he lands"""
            self.shot(what + '_hit')
            self.wait(1)
            self.shot(what + '_1s')
            self.wait(2.5)
            self.shot(what + '_lands')
            print(f'{self.frame} GLASS {what}: pane {n} {"hit" if broken(n) else "NOT ASKED, never hit"}; in the hand {self.held()}; {self.tell(who)}', flush=True)

        def swing(n, x, places, dz):
            for z in places:
                if broken(n) or not self.held():
                    break
                self.goto(x, z, tol=1.5, sec=6, quiet=True)
                self.face(x, z + 15 * dz)
                self.stick(0, dz, 70, 'X')
                if self.wait(0.9, lambda: broken(n)):
                    break

        if self.plan.endswith('free'):
            panes, t0 = [(249, 135, -383.5), (247, 111, -382), (248, 170.6, -367.5)], time.time()
            gone, new = set(), lambda: {p[0] for p in panes if broken(p[0])} - gone
            while time.time() - t0 < self.secs - 45 and not self.over():
                for n in sorted(new()):                             # (any pane, not only the one our man stands at)
                    after(f'pane{n}', n, 1)
                    gone.add(n)
                left = [p for p in panes if p[0] not in gone]
                com = self.com()
                if not left:
                    break
                if int(com.get('weapon', -1)) < 0:                  # (he is to take it: our man stands off it and leaves him alone)
                    self.goto(150, -400, tol=4, sec=2, quiet=True)
                    self.wait(0.5)
                    continue
                n, x, z = min(left, key=lambda p: math.dist(p[1:], com['pos'][::2]))
                self.goto(x, z, tol=3, sec=2, quiet=True)
                self.wait(1.5, new)
            log = open(self.log, encoding='utf-8', errors='replace').read()
            print(f'{self.frame} GLASS free: ' + ('; '.join(re.findall(r'sym: (fighter \d \(\w+\) hits g24[789]_\d+)', log)) or 'NOT ASKED, nobody hit a pane'), flush=True)
            return
        if self.plan.endswith('beside'):                            # (m33, 59830057: the falling table must still push a man who did not hold it; the other stands where its end comes down)
            for k in range(3):
                if self.held() or pick():
                    swing(249, 137, (-390, -388, -386, -384), 1)
                    q = self.com()['pos']
                    print(f'{self.frame} GLASS beside: pane 249 {"hit" if broken(249) else "NOT ASKED, never hit"}; the other man at ({q[0]:.1f} {q[2]:.1f}); {self.tell(1)}', flush=True)
                    if broken(249):
                        break
            self.shot('beside')
            self.wait(4)
            return
        if pick():                                                  # 1: swung at 249, each time a step nearer
            swing(249, 137, (-390, -388, -386, -384), 1)
            after('swing', 249, 0)
            self.wait(3, lambda: self.feet(0))
        if self.held() or pick():                                   # 1b: the same swing at what is no pane (Main, 29 Dec): the stack 243, act 12516 too
            swing(243, 149, (-411, -413, -415, -417), -1)
            self.wait(1.5)
            print(f'{self.frame} GLASS swing at the stack 243: {"hit" if broken(243) else "NOT ASKED, never hit"}; {self.tell(0)}', flush=True)
            self.wait(3, lambda: self.feet(0))
        if (self.held() or pick()) and self.goto(170.6, -398, tol=2.5, sec=12, quiet=True):      # 2: at a run into 248
            self.face(170.6, -380)
            self.stick(0, 1, 1100, 'LB')
            self.wait(0.75)
            self.stick(0, 1, 70, 'X')
            self.wait(1.2, lambda: broken(248))
            print(f'{self.frame} GLASS run: pane 248 {"hit" if broken(248) else "NOT ASKED, never hit"}; in the hand {self.held()}; {self.tell(0)}', flush=True)
            self.wait(4, lambda: self.feet(0))
        if self.held():
            self.press('B')
            self.wait(1.5)
        for _ in range(3):                                          # 3: the other man whipped into 247
            if broken(247) or not self.whip(110.9, -370, sec=12):
                break
            if self.wait(2.5, lambda: broken(247)):
                break
        after('whip', 247, 1)
        self.wait(5, lambda: self.feet(1))
        stood = None                                                # 4: the table set up. Which button does it is written nowhere: each one in turn
        for b in ('A', 'Y', 'RB', 'X'):
            if not self.held() and not pick():
                break
            q = self.com()['pos']
            self.goto(q[0] + 9, q[2], tol=3, sec=10, quiet=True)
            n0 = self.frame
            self.press(b)
            self.wait(2.5)
            acts = {re.search(r' act=(\d+)', ln)[1] for ln in open(self.ulog, encoding='utf-8', errors='replace')
                    if ln.startswith('w ') and ' model=5 ' in ln and int(ln.split()[1]) > n0}
            print(f'{self.frame} GLASS table, {b}: held {self.held()}, its acts {sorted(acts)}; his {[a[1] for a in self.acts(n0, 0, 8)]}', flush=True)
            if '15010' in acts and not self.held():
                stood = b
                break
        print(f'{self.frame} GLASS table set up: {stood or "NOT ASKED, no button stood it up"}', flush=True)
        if stood:
            for k in range(4):
                n0 = self.frame
                if not self.close(8, 8):
                    continue
                self.send('stick R 0 32767 90', 'wait 600', 'stick R 0 32767 120')
                self.wait(3.5)
                print(f'{self.frame} GLASS throw {k} by the table: his acts {[a[1] for a in self.acts(n0, 1, 12)]}; {self.tell(1)}', flush=True)
            self.shot('table_end')

    def t_arms(self):
        """V12a, V12b (70_weapons.md 5.1): each weapon of the room picked up (A), swung, the man hit with it six times (X), dropped (B)"""
        few = self.plan.startswith('arms126')                           # (the trial set of exe_m10, trial_p126.py: the men's shadows, all seven lying, held and thrown)
        if few:
            self.wait(2.5)
            for i in range(3):                                 # (E19: nobody moves, both men and the empty floor beside them)
                self.shot(f'shade{i}')
                self.wait(1.2)
        for name, x, y, z, hit, drop in self.arms():
            if few:
                self.goto(x + 9, z + (9 if z > -362 else -9), y, tol=2, sec=15, quiet=True)
                self.wait(1.5)
                self.shot(name + '_floor')
            size = logsize(self.log) if hasattr(self, 'log') else 0
            if self.plan == 'arms126c' and name != 'hctp_hammer' or self.plan == 'arms126b' and name not in ('hctp_can', 'hctp_pipe', 'hctp_bat', 'hctp_hammer'):
                continue                                       # (the three others were shown in m10_arms126)
            near = self.goto(x, z, y, tol=2.5, sec=25)
            q = self.me()['pos']
            if not near and few and (q[0] - x) ** 2 + (q[2] - z) ** 2 < 36:
                near = True                                    # (m10_arms126: he circled 3 to 4 from the can, the pipe and the bat, and A was never pressed)
                self.face(x, z)
            if not near:
                print(f'ARMS {name}: NOT REACHED; {self.tell(0)}', flush=True)
                continue
            for _ in range(5):
                self.press('A')
                self.wait(1.5, self.held)
                if self.held():
                    break
                self.stick(x - self.me()['pos'][0], z - self.me()['pos'][2], 90, '-', 0.5)
            if not self.held():
                print(f'ARMS {name}: NOT PICKED UP; {self.tell(0)}', flush=True)
                self.shot(name + '_no')
                continue
            self.wait(1.2)
            self.shot(name + '_held')
            self.press('X')
            self.wait(0.25)
            self.shot(name + '_swing')
            self.wait(1.2)
            hits, lost, t0 = 0, 0, time.time()
            while hits < (1 if few else 6) and time.time() - t0 < (12 if few else 60):
                if not self.held():                             # (2011 took it out of his hand: once more from the floor)
                    lost += 1
                    print(f'{self.frame} ARMS {name}: out of the hand after {hits} hits; {self.tell(0)}', flush=True)
                    self.shot(f'{name}_lost{lost}')
                    break
                if not self.close(9, 6):                      # (it gives up when the two stand at different heights)
                    q = self.com()['pos']
                    self.goto(q[0], q[2], q[1], tol=8, sec=15, quiet=True)
                    continue
                q = self.com()['pos']
                self.face(q[0], q[2])
                before = self.sounds(hit, size)[0]
                self.press('X')
                self.wait(1.3)
                if self.sounds(hit, size)[0] > before:
                    hits += 1
                    if hits in (1, 4, 6):
                        self.shot(f'{name}_hit{hits}')
            still = self.held()
            if still:
                if few:                                        # (away from the man and the cars, along the room)
                    q = self.me()['pos']
                    self.face(124.9, -362 if abs(q[2] + 362) > 6 else q[2] - 20)
                self.press('B')
                for k in range(3 if few else 0):
                    self.wait(0.12)
                    self.shot(f'{name}_flies{k}')
                self.wait(0.5)
                self.shot(name + '_drops')
                self.wait(1.5)
                self.shot(name + '_lies')
            (a, a0), (b, b0) = self.sounds(hit, size), self.sounds(drop, size)
            print(f'ARMS {name}: hits heard {hits}, still in the hand {still}, dropped {still and not self.held()}; hit sound {hit}: {a} (no voice {a0}), '
                  f'drop sound {drop}: {b} (no voice {b0}); {self.tell(0)}', flush=True)

    def t_look(self):
        """the choice of the weapons' light (looks A, B, C; test/light_sets.py): the same steps and places in every look, the opponent held, so the camera
        stands alike. A weapon on the floor, in the hand beside another one that lies there, turned four ways, laid down beside it"""
        if self.plan.startswith('lookcan'):                    # (sym-effects: an end cap in one picture at least, its upper side in all, nobody on it)
            x, z = {'lookcan126': (124.9, -330), 'lookcan136': (107, -475.8)}[self.plan]
            for k, (dx, dz) in enumerate(((14, 0), (10, 12), (0, 16), (-4, -16), (12, -11))):
                there = self.goto(x + dx, z + dz, tol=2, sec=8, quiet=True)
                self.wait(2.2)                                 # (the camera comes to rest)
                for i in (0, 1):
                    self.shot(f'can{k}_{i}')
                    self.wait(0.9)
                print(f'{self.frame} LOOK can {k}: {there}; the can at ({x}, {z}); {self.tell(0)} | {self.tell(1)}', flush=True)
            if self.plan == 'lookcan136':                      # (the snowball in his hand beside the shared lid)
                self.goto(231, -484, tol=3, sec=25, quiet=True)
                for _ in range(5):
                    self.stick(238.5 - self.me()['pos'][0], -491.1 - self.me()['pos'][2], 120, '-', 0.6)
                    self.press(USE)
                    if self.wait(1.5, self.held):
                        break
                self.shot('snowball_heap')
                self.goto(221, -468, tol=2, sec=10, quiet=True)
                for k, (dx, dz) in enumerate(((0, 1), (1, 0), (-1, 0))):
                    self.stick(dx, dz, 90, '-', 0.6)
                    self.wait(1.2)
                    self.shot(f'snowball_lid{k}')
                print(f'{self.frame} LOOK snowball: in the hand {self.held()}; {self.tell(0)}', flush=True)
            return
        if self.plan.startswith('look128'):                    # (5145ebe8, the weapons' own light in the Outside Corridor, trial_p126.py; look128n: the same without its line)
            self.wait(3)                                       # (lying: a can's lid end to +x at the left, one to -x at the right, a lid flat in the middle; both men beside)
            for k, (x, z) in enumerate(((139, -410.2), (134, -400), (112, -410))):
                there = k == 0 or self.goto(x, z, tol=1, sec=12, quiet=True)
                self.face(126, -396)
                self.wait(2.5)
                for i in (0, 1):
                    self.shot(f'floor{k}_{i}')
                    self.wait(0.8)
                print(f'{self.frame} LOOK floor {k}: {there}; {self.tell(0)} | {self.tell(1)}', flush=True)
            if self.plan == 'look128n':
                return
            for _ in range(5):
                self.goto(126, -396, tol=3, sec=6, quiet=True)
                self.press(USE)
                if self.wait(1.5, self.held):
                    break
            there = self.goto(130, -406, tol=2, sec=10, quiet=True)
            for name, dx, dz in (('+x', 1, 0), ('+z', 0, 1), ('-x', -1, 0), ('-z', 0, -1)):
                self.stick(dx, dz, 90, '-', 0.6)
                self.wait(1.2)
                self.shot('lid_faces' + name.replace('+', 'p').replace('-', 'm'))
                print(f'{self.frame} LOOK lid in the hand {self.held()}, sent towards {name}, at the spot {there}; {self.me()}', flush=True)
            return
        if self.plan in ('look133', 'look133s'):               # (2011's own kendo stick and table beside a shared weapon, the extinguisher)
            for what, x, z, sx, sz in (('kendo', 148.8, -397.5, 99, -388), ('table', 117.8, -422.5, 101, -390)):
                self.goto(x + 7, z + 5, tol=2, sec=12, quiet=True)
                self.wait(1)
                self.shot(what + '_floor')
                for _ in range(5):
                    self.goto(x, z, tol=3, sec=4, quiet=True)
                    self.press(USE)
                    if self.wait(1.5, self.held):
                        break
                there = self.goto(sx, sz, tol=2, sec=15, quiet=True)
                for k, (dx, dz) in enumerate(((0, 1), (1, 0), (-1, 0))):
                    self.stick(dx, dz, 90, '-', 0.6)
                    self.wait(1.2)
                    self.shot(f'{what}_held{k}')
                print(f'{self.frame} LOOK {what}: in the hand {self.held()}, beside the extinguisher {there}; {self.tell(0)}', flush=True)
                self.goto(sx + 16, sz - 12, tol=3, sec=8, quiet=True)
                self.press('B')
                self.wait(2.5)
                self.shot(what + '_laid')
            return
        name, x, z, sx, sz, y = {'look122': ('lid', 185, -357, 210, -382, None), 'look123': ('sheet', 153.4, -400.8, 175, -385, -9.8),
                                 'look120': ('hand', 76, -226.1, 84, -240, None)}[self.plan]
        self.wait(2)
        self.shot(name + '_floor')
        print(f'{self.frame} LOOK {name}: beside it {self.goto(x + 6, z, y, tol=2, sec=15)}; {self.tell(0)}', flush=True)
        self.shot(name + '_floor_near')
        for _ in range(5):
            self.goto(x, z, y, tol=2, sec=4, quiet=True)
            self.press(USE)
            if self.wait(1.5, self.held):
                break
        if not self.held():
            return self.dead_end('LOOK: not picked up')
        print(f'{self.frame} LOOK {name}: at the spot {self.goto(sx, sz, y, tol=1.5, sec=15)}; {self.tell(0)}', flush=True)
        for k, (dx, dz) in enumerate(((0, 1), (1, 0), (0, -1), (-1, 0))):
            self.stick(dx, dz, 90, '-', 0.6)
            self.wait(1.2)
            self.shot(f'{name}_held{k}')
        self.press('B')
        self.wait(2.5)
        self.shot(name + '_laid')
        self.goto(sx + 14, sz + 8, y, tol=3, sec=6, quiet=True)
        self.wait(1)
        self.shot(name + '_laid_free')
        print(f'{self.frame} LOOK {name}: laid down {not self.held()}; {self.tell(0)}', flush=True)

    # ---- the release gate (90_testing.md): no aid, the opponent free
    def ended(self):
        """has the match ended since the last line waited for?"""
        log = open(self.log, encoding='utf-8', errors='replace').read()
        at = log.find('match end: step', max(getattr(self, 'read', 0), self.born))
        if at >= 0:
            self.read = at + 20
        return at >= 0

    def fight(self, sec):
        """wins, or loses, or neither within sec -> 'win', 'loss' or None"""
        t0 = time.time()
        while time.time() - t0 < sec:
            if self.beat(6) and self.cover():
                self.wait(5, self.over)
            if self.ended():
                self.poll()
                return 'win' if self.downed(1) else 'loss' if self.downed(0) else 'win?'
        return None

    def menu(self, name, *steps):
        """the menu after a match: MATCH HIGHLIGHTS / REMATCH / EXIT, the mark on EXIT"""
        self.wait(9)
        self.shot(name)
        self.menus = True
        for b in steps:
            self.press(b, 150)
            time.sleep(1.2)
            self.shot(f'{name}_{b}')
        self.menus = False

    def rematch(self, name):
        import shutil
        self.poll()
        shutil.copy(self.ulog, f'{RUNS}/{self.name}.{name}.match.log')      # (the game writes over it now: m4_tour2, m4_tour2a lost their first match's)
        self.menu(name, 'UP', 'A')
        ok = self.until('replay recorder recording', 60)
        if ok and getattr(self, 'begin', None) is not None:
            self.begin = self.read
        self.wait(3)
        self.shot(name + '_begins')
        return ok

    def t_gate(self):
        """loss (he stands there), REMATCH, win, REMATCH, quit from the pause menu: all in one game"""
        self.real()
        got = {}
        t0 = time.time()
        while not (over := self.ended()) and time.time() - t0 < (0 if self.plan in SOFT else 200):
            self.wait(0.5)
        got['loss'] = over and self.downed(0)
        print(f'{self.frame} GATE loss: {got["loss"]} after {time.time() - t0:.0f} s; {self.tell(0)} | {self.tell(1)}', flush=True)
        got['rematch'] = over and self.rematch('lost')
        for k in range(3):
            how = self.fight(400 if self.plan in SOFT else 200)
            print(f'{self.frame} GATE fight {k + 1}: {how}; {self.tell(0)} | {self.tell(1)}', flush=True)
            got['win'] = how == 'win'
            if how is None:
                break
            got['rematch'] = self.rematch('fight%d' % (k + 1)) or got['rematch']
            if got['win']:
                break
        self.beat(12)
        if self.plan in MORE and got['rematch'] and not self.over():     # (what else the room's rows ask, in the third match, before he quits it)
            getattr(self, MORE[self.plan])()
        self.press('START', 150)
        time.sleep(1.5)
        self.shot('pause')
        for b in ('UP', 'A', 'LEFT', 'A'):
            self.press(b, 150)
            time.sleep(1.2)
            self.shot('quit_' + b)
        got['quit'] = self.until('music stop', 25)
        time.sleep(8)
        self.shot('after')
        for k, v in got.items():
            print(f'GATE {k}: {"ok" if v else "NOT SHOWN"}', flush=True)
        gate_ok.extend(k for k, v in got.items() if v)

    def t_soak(self):
        """an hour, or as long as the test lasts: through every gate in turn, a fight in each room, REMATCH when one ends"""
        import pathcheck
        doors, _ = pathcheck.doors(self.mod)
        self.read, used, t0, trips = len(open(self.log, encoding='utf-8', errors='replace').read()), {}, time.time(), 0
        while True:
            room = self.me()['room']
            print(f'{self.frame} SOAK {(time.time() - t0) / 60:.1f} min, {trips} trips: room {room}', flush=True)
            how = self.fight(25)
            if how:
                print(f'{self.frame} SOAK match ended: {how}', flush=True)
                self.rematch('soak%d' % trips)
                continue
            here = [n for n, d in doors.items() if d[0] == self.me()['room'] and d[1] in doors]
            for n in sorted(here, key=lambda n: used.get(n, 0))[:2]:
                used[n] = used.get(n, 0) + 1
                (x, _, z), a = doors[n][2], doors[n][3]
                d = math.hypot(x - a[0], z - a[1]) or 1
                if self.gate(x, z, (x - a[0]) / d, (z - a[1]) / d):
                    trips += 1
                    break
                print(f'{self.frame} SOAK gate {n} not taken; {self.tell(0)}', flush=True)

    def brawl(self, sec, name):
        """fights for sec, a picture every 3 s when both men are near each other -> has the match ended?"""
        t0, k = time.time(), 0
        while time.time() - t0 < sec:
            self.beat(3)
            if self.downed(1):                                 # (let him get up: a pin would end the match)
                self.wait(1.0)
            if math.dist(self.me()['pos'], self.com()['pos']) < 30:
                self.shot(f'{name}_{k}')
                k += 1
            if self.ended():
                return True
        return False

    # ---- the next build's rows (NB1, NB2, NB4), no aid
    def t_cover(self):
        """NB1: the room's first chair (else its first weapon) in his hand, blows until the CPU lies, then a cover, three times"""
        arms = sorted(self.arms(), key=lambda w: w[0] != 'hctp_chair')
        self.read = len(open(self.log, encoding='utf-8', errors='replace').read())
        for k in range(3):
            w = arms[0]
            if not self.held():
                self.goto(w[1], w[3], w[2], tol=2.5, sec=20, quiet=True)
                self.press('A')
                self.wait(2, self.held)
            print(f'{self.frame} COVER {k}: {w[0]} {"in his hand" if self.held() else "NOT in his hand"}', flush=True)
            t0 = time.time()
            while not self.downed(1) and time.time() - t0 < 40 and not self.ended():
                self.beat(3)
            self.shot('blow%d' % k)
            self.cover()
            self.wait(1.2)
            self.shot('cover%d' % k)
            print(f'{self.frame} COVER {k}: {self.tell(0)} | {self.tell(1)}', flush=True)
            if self.ended():
                print('COVER: the match ended by it', flush=True)
                return
            self.wait(4)

    def behind(self, reach=9.0, sec=20):
        """gets behind the CPU, who faces (-sin yaw, -cos yaw): True as our man stands there within reach, both on their feet. A free man turns
        round, so it is easiest as he gets up: he is knocked down first when it takes too long"""
        t0 = time.time()
        while time.time() - t0 < sec:
            self.poll()
            if time.time() - t0 > 6 and self.feet(1) and self.feet(0) and not self.downed(1):
                self.beat(4)
            p, q, yaw = self.me()['pos'], self.com()['pos'], self.s[1].get('yaw')
            if yaw is None or not self.feet(0):
                self.close(14, 1.5, up=False)
                continue
            bx, bz = math.sin(yaw), math.cos(yaw)                  # (his back)
            dx, dz = p[0] - q[0], p[2] - q[2]
            d = math.hypot(dx, dz) or 1
            if self.feet(1) and d <= reach and (dx * bx + dz * bz) / d > 0.7:
                return True
            self.goto(q[0] + 7 * bx, q[2] + 7 * bz, q[1], tol=2, sec=0.8, quiet=True)
        return False

    def t_moves(self):
        """NB2: six grapples from the front, six from behind, where the two start (wall, height or open floor); a picture every 0.25 s. The MOVE
        lines tell. A fault: act 12225 from the front, 7400 from behind (the rooms' own throws), unless he is stuck to an object"""
        for k in range(12):
            back = k % 2 == 1
            if not (self.behind() if back else self.close(9, 12)):
                print(f'{self.frame} MOVE {k}: not got {"behind him" if back else "to him"}', flush=True)
                continue
            n0, q = self.frame, self.com()['pos']
            self.face(q[0], q[2])
            x, y = ((0, 32767), (32767, 0), (0, -32768), (-32768, 0))[k // 2 % 4]
            self.send('stick R 0 32767 90', 'wait 600', f'stick R {x} {y} 120')
            for i in range(14):
                self.shot('m%02d%s_%02d' % (k, 'b' if back else 'f', i))
                self.wait(0.25)
            self.wait(2)
            acts = [[a[1] for a in self.acts(n0, i, 14)] for i in (0, 1)]
            bad = [a for a in ('7400', '12225') if any(str(v).split('.')[0] == a for m in acts for v in m)]
            print(f'{self.frame} MOVE {k} {"from behind" if back else "from the front"}: acts {acts[0]} | {acts[1]}; '
                  f'{"FAULT " + ", ".join(bad) if bad else "no throw of the rooms"}; ends {self.tell(0)} | {self.tell(1)}', flush=True)
        log = open(self.log, encoding='utf-8', errors='replace').read()
        print('MOVES own moves by the log: front %d, behind %d' % (log.count("the own move plays, not the room's throw"),
                                                                   log.count("the own move from behind plays, not the room's 7400")), flush=True)

    def t_back(self):
        """NB2, row (g): the Y button (signature, finisher) from behind, up to eight times; the meter is filled by an aid. The BACK lines tell"""
        got = collections.Counter()
        for k in range(8):
            if not self.downed(1):
                self.beat(6)                                   # (blows: he must be dazed, and the meter fills)
            if not self.behind():
                print(f'{self.frame} BACK {k}: not got behind him', flush=True)
                continue
            n0, q = self.frame, self.com()['pos']
            self.face(q[0], q[2])
            self.press('Y')
            for i in range(16):
                self.shot('b%d_%02d' % (k, i))
                self.wait(0.25)
            self.wait(3)
            acts = [[str(a[1]).split('.')[0] for a in self.acts(n0, i, 14)] for i in (0, 1)]
            own = [a for a in acts[0] if a in ('7309', '7449')]
            got.update(own[:1] or (['7400: FAULT'] if '7400' in acts[0] + acts[1] else ['nothing']))
            print(f'{self.frame} BACK {k}: {own[:1] or "no move of his from behind"}; acts {acts[0]} | {acts[1]}; ends {self.tell(0)} | {self.tell(1)}', flush=True)
            if self.ended():
                break
        print('BACK in all:', dict(got), flush=True)

    def new_lines(self, *words):
        """the update log's lines with one of these words since the last call"""
        t = open(self.ulog, encoding='utf-8', errors='replace').read()
        new, self.noted = t[getattr(self, 'noted', 0):], len(t)
        return [ln.strip() for ln in new.splitlines() if any(w in ln for w in words)]

    def t_rank(self):
        """NB5: a man of the lowest class (ZACK RYDER, 82) against one of the highest (UNDERTAKER, 98): a chair blow and a cover, his finisher
        (the meter is filled by an aid), then chair blows and covers again. Right: before the finishers 'class 0 against a man of class 2 with
        0 (or 1) special moves taken: no' and the match goes on; after two of them 'yes'"""
        w = sorted(self.arms(), key=lambda w: w[0] != 'hctp_chair')[0]

        def blow(k):
            if not self.held():
                self.goto(w[1], w[3], w[2], tol=2.5, sec=20, quiet=True)
                self.press('A')
                self.wait(2, self.held)
            t0 = time.time()
            while not self.downed(1) and time.time() - t0 < 40 and not self.ended():
                self.beat(3)
            self.cover()
            self.wait(1.2)
            self.shot(k)
            self.wait(5)
            print(f'{self.frame} RANK {k}: {self.new_lines("rank: ", "MARKED")[-6:]}; {"THE MATCH ENDED" if self.ended() else "goes on"}', flush=True)
        self.new_lines()
        blow('before')
        for k in range(3):
            if self.ended():
                return
            if self.held():
                self.press('A')                                # (the finisher needs free hands)
                self.wait(1)
            if self.close(8, 12):
                q = self.com()['pos']
                self.face(q[0], q[2])
                self.press('Y')
                self.wait(1.5)
                self.shot('finisher%d' % k)
                self.wait(7)
            print(f'{self.frame} RANK finisher {k}: his acts {[a[1] for a in self.acts(self.frame - 600, 0, 14)]}', flush=True)
            blow('after%d' % k)

    def t_specials(self):
        """NB11 (N2 of the plan), no aid: a normal match on normal. The COM's specials are read out of the log (specials()); our man keeps his for a man who
        lies or is dazed (2011's act 3) and does his finisher there. He covers only after the COM has done two, or after five minutes; then to the end"""
        self.real()
        self.saves, t0, own, n = True, time.time(), [], 0
        self.new_lines()
        weak = self.plan.endswith('weak')
        while time.time() - t0 < self.secs - 60:
            if weak:                                           # (he only gets up and out of covers, a blow or two now and then: the COM needs him dazed or lying near)
                self.wait(7)
                self.beat(1.5)
            else:
                self.beat(6)
            if self.ended():
                print(f'{self.frame} SPECIALS the match ended after {time.time() - t0:.0f} s; {self.tell(0)} | {self.tell(1)}', flush=True)
                break
            lies, dazed = self.downed(1), self.s[1].get('act') == 3
            if self.held() and self.stock() and (lies or dazed):   # (m11_specials125: armed since the first try, and an armed man does no finisher: four of five came to nothing)
                self.press('B')
                self.wait(1.5, lambda: not self.held())
            if not weak and not self.held() and self.stock() and self.feet(0) and (lies or dazed) and self.close(8, 3, up=False):
                q, n0, had = self.com()['pos'], self.frame, self.stock()
                self.face(q[0], q[2])
                self.new_lines()
                self.press('Y')
                self.wait(1.2)
                self.shot('own%d' % len(own))
                new = self.new_lines('fighter 0 does a special', 'fighter 0 may use his special')
                did = [ln for ln in new if 'does a special' in ln]
                own.append(bool(did))
                print(f'{self.frame} SPECIALS own finisher, {had} in stock, he {"lies" if lies else "is dazed"}: {"DONE" if did else "NOTHING, or an ordinary move"} '
                      f'(pressed at {n0}); {new}; acts {[a[1] for a in self.acts(n0, 0, 14)]}{"; FAULT: the COM rule spoke for the player" if len(new) > len(did) else ""}', flush=True)
                self.wait(5)
                continue
            n = len(set(re.findall(r'^note (\d+) meter: fighter 1 does a special', open(self.ulog, encoding='utf-8', errors='replace').read(), re.M)))
            if not weak and lies and (n >= 2 and own.count(True) >= 1 or time.time() - t0 > 300):
                if self.cover():
                    self.wait(5, self.over)
        print(f'{self.frame} SPECIALS in all: the COM did {n}, our man tried {len(own)}, done {own.count(True)}', flush=True)

    def mount(self, vid, spots):
        """Plaza B's vehicle taken with the button, the stick at rest (vehicles.cpp, VehicleUse) -> does he drive"""
        self.new_lines()
        for k in range(6):
            nav = self.nav(self.me()['room'])
            nav.things = self.vehicle_balls()                      # (round the vehicles, not through them: he'd push them on)
            self.goto(*(spots[k] if k < len(spots) else self.sides(vid)[k % 4]), tol=1.5, sec=12, quiet=True)
            nav.things = ()
            self.wait(0.6)
            self.press(USE)
            if self.until(f'vehicle {vid}: fighter 0 drives', 4):
                self.shot(f'v{vid}_on')
                return True
        print(f'{self.frame} RIDE {vid}: NOT TAKEN; {self.tell(0)}', flush=True)
        return False

    def drive_on(self, name, side, btn, n=1, ms=600):
        """n pushes of the pad with a picture after each: side -1 left, 1 right as on the screen (no camera turn: vehicles.cpp reads the pad), 0 at rest"""
        for k in range(n):
            self.send(f'stick L {side * 32767} 0 {ms} {btn}' if side else f'press {btn} {ms}')
            self.wait(ms / 1000)
            self.shot(f'{name}{k}')
        print(f'{self.frame} RIDE {name}: {self.tell(0)}', flush=True)

    def t_bike(self):
        """E24, NB22, SG2 and the rest of Plaza B: the bike driven, steered, braked, spun to both sides and left, then the two cars. SYM's pad: A goes, Y backs,
        X brakes, stick + B while it stands is the bike's spin, R1's bit gets off"""
        if self.plan in ('bike138hit', 'bike138car'):
            return self.ride_hits()
        if self.plan == 'bike138free':
            return self.ride_free()
        own = {'bike138off': self.ride_off, 'bike138win': self.ride_win, 'bike138hurt': self.ride_hurt, 'bike138seat': self.ride_seat, 'bike138runner': self.ride_runner,
               'bike138grapple': self.ride_grapple, 'bike138grapplecar': self.ride_grab, 'bike138spin': self.ride_spin, 'bike138back': self.ride_back, 'bike138walk': self.ride_walk,
               'bike138place': self.ride_place, 'bike138onoff': self.ride_onoff, 'bike138wall': self.ride_wall, 'bike138push': self.ride_push, 'bike138thru': self.ride_thru, 'bike138thru2': self.ride_thru2, 'bike138thrucorner': self.ride_thru, 'bike138thruwhip': self.ride_thruwhip, 'bike138thruwall': self.ride_thruwall}.get(self.plan)
        if own:
            return own()
        if self.plan == 'bike138worn':
            return self.ride_ends()
        self.shot('parked')
        if self.mount(44, ((135, -266), (115, -266))):
            for name, side in (('spinL', -1), ('spinR', 1)):
                self.shot(name + '_before')
                n0, p0 = self.frame, self.me()['pos']
                self.send(f'stick L {side * 32767} 0 250 B')
                for k in range(9):
                    self.shot(f'{name}{k}')
                    self.wait(0.2)
                ends = self.until('vehicle 44: the spin ends', 4)
                self.shot(name + '_after')
                ps = [p0] + [h['pos'] for f, h in self.path(n0)]
                jump = max((math.dist(a, b) for a, b in zip(ps, ps[1:])), default=0)
                print(f'{self.frame} RIDE {name}: {"ended" if ends else "NOT SEEN TO END"}; from {p0}, longest step between two updates read {jump:.1f}; '
                      f'{self.tell(0)} | {self.tell(1)}', flush=True)
                self.wait(1)
            self.drive_on('go', 0, 'A', 4)
            self.drive_on('curveL', -1, 'A', 3)
            self.drive_on('curveR', 1, 'A', 3)
            self.drive_on('brake', 0, 'X', 2)
            self.drive_on('back', 0, 'Y', 2)
            self.drive_on('stop', 0, 'X', 2)
            self.dismount(44)
        for vid, spots in ((101, ((169, -262), (201, -262))), (103, ((81, -262), (49, -262)))):
            if not self.ended() and self.mount(vid, spots):
                self.drive_on(f'car{vid}_go', 0, 'A', 4)
                self.drive_on(f'car{vid}_curve', -1 if vid == 101 else 1, 'A', 3)
                self.drive_on(f'car{vid}_brake', 0, 'X', 2)
                self.dismount(vid)
        self.wait(1)
        self.shot('all')
        self.beat(5)
        self.ride_log()

    def ride_log(self):
        for ln in dict.fromkeys(re.findall(r'\] (.*vehicles? .*)', open(self.log, encoding='utf-8', errors='replace').read())):
            print('RIDE log:', ln.strip()[:200])

    def steer(self, name, x, z, sec, near=0.0):
        """drives at a place: full lock to the side it lies on (less doesn't turn it: vehicles.cpp), back a little when it stands -> how near he came.
        near 0: straight on till it stands, no steering (a wall)"""
        t0, best, k, stood = time.time(), 999.0, 0, 0
        while time.time() - t0 < sec and not self.ended():
            m = self.me()
            p, d = m['pos'], math.hypot(x - m['pos'][0], z - m['pos'][2])
            best = min(best, d)
            if near and d < near:
                break
            err = math.atan2(-(x - p[0]), -(z - p[2])) - m['yaw']
            err = math.atan2(math.sin(err), math.cos(err))
            side = 0 if not near or abs(err) < 0.12 else 1 if err > 0 else -1
            self.send(f'stick L {side * 32767} 0 450 A' if side else 'press A 450')
            self.wait(0.45)
            if k % 2 == 0:
                self.shot(f'{name}{k // 2}')
            k += 1
            stood = stood + 1 if math.dist(self.me()['pos'], p) < 0.6 else 0
            if stood >= 3 and time.time() - t0 > 2:
                if not near:
                    break
                self.send(f'stick L {-side * 32767} 0 900 Y' if side else 'press Y 900')
                self.wait(1.0)
                stood = 0
        self.shot(name + '_end')
        print(f'{self.frame} RIDE {name}: {time.time() - t0:.1f} s, nearest {best:.1f} to ({x:.0f} {z:.0f}); {self.tell(0)} | {self.tell(1)}', flush=True)
        return best

    def ride_hits(self):
        """the man in the way, then a wall, by the bike and by a car; the opponent is held, so what he does is the vehicle's doing"""
        at = {44: ((135, -266), (115, -266)), 101: ((169, -262), (201, -262)), 103: ((81, -262), (49, -262))}
        for vid in {'bike138hit': (44, 101), 'bike138car': (101,)}[self.plan]:      # (exe_m11: nobody gets off, so one vehicle a game)
            if self.ended() or not self.mount(vid, at[vid]):
                continue
            if self.plan != 'bike138hit':
                for name, side in (('curveL', -1), ('straight', 0), ('curveR', 1)):
                    self.drive_on(f'v{vid}_{name}', side, 'A', 3)
            q, n0 = self.com()['pos'], self.frame
            self.steer(f'v{vid}_man', q[0], q[2], 22, near=11 if vid == 44 else 20)
            self.drive_on(f'v{vid}_over', 0, 'A', 3, 400)
            print(f'{self.frame} RIDE {vid} at the man, he stood at {q}: his acts {[a[1:] for a in self.acts(n0, 1, 12)]}; {self.tell(1)}', flush=True)
            n0 = self.frame
            self.steer(f'v{vid}_wall', 0, 0, 14)
            self.drive_on(f'v{vid}_against', 0, 'A', 2, 700)
            print(f'{self.frame} RIDE {vid} at the wall: his acts {[a[1:] for a in self.acts(n0, 0, 12)]}; {self.tell(0)}', flush=True)
            self.drive_on(f'v{vid}_back', 0, 'Y', 2)
            self.drive_on(f'v{vid}_stop', 0, 'X', 1)
            self.dismount(vid)
        self.wait(1)
        self.shot('all')
        self.ride_log()

    def ride_free(self):
        """car 103 with the opponent free: driven into him as he comes (is he pushed by a little an update, or from side to side? sym-code: the held man's
        jumps are the aid's), left standing beside him, pause and RESTART MATCH from the seat, driven again, off"""
        if self.mount(103, ((81, -262), (49, -262))):
            n0 = self.frame
            for k in range(4):
                q = self.com()['pos']
                self.steer(f'free{k}', q[0], q[2], 6, near=16)
            ps = [(f, d['pos'], d.get('act')) for f, i, d in self.hist if i == 1 and f >= n0 and d.get('pos')]
            big = [(b[0], round(math.dist(a[1], b[1]), 1), b[2]) for a, b in zip(ps, ps[1:]) if b[0] - a[0] == 1 and math.dist(a[1], b[1]) > 1.5]
            print(f'{self.frame} RIDE the free man: {len(ps)} updates, steps over 1.5 in one: {len(big)} {big[:12]}; {self.tell(1)}', flush=True)
            self.drive_on('stand', 0, 'X', 2)
            n0 = self.frame
            self.wait(12)
            print(f'{self.frame} RIDE stood 12 s beside him: his acts {[a[1:3] for a in self.acts(n0, 0, 8)]}; the opponent {[a[1:3] for a in self.acts(n0, 1, 12)]}; '
                  f'{self.tell(0)} | {self.tell(1)}', flush=True)
            if self.restart('seat') and self.mount(103, ((81, -262), (49, -262))):
                self.drive_on('again', 0, 'A', 4)
                self.drive_on('again_stop', 0, 'X', 2)
                self.dismount(103)
        self.ride_log()

    def restart(self, name):
        """pause, go on, pause, RESTART MATCH and YES -> has it begun anew"""
        self.press('START', 150)
        time.sleep(1.5)
        self.shot(name + '_pause')
        self.press('A', 150)
        time.sleep(1)
        self.drive_on(name + '_resumed', 0, 'A', 1)
        self.press('START', 150)
        time.sleep(1.5)
        for b in ('DOWN', 'A', 'LEFT', 'A'):
            self.press(b, 150)
            time.sleep(1.2)
        self.shot(name + '_restart')
        ok = self.until('replay recorder recording', 60)
        self.wait(3)
        self.shot(name + '_restarted')
        print(f'{self.frame} RIDE restart from the {name}: {"ok" if ok else "NOT SHOWN"}; {self.tell(0)} | {self.tell(1)}', flush=True)
        return ok

    def parked(self, vid):
        """where a vehicle stands now (27 Dec: also where a man or another vehicle has pushed it, not only where it was left)"""
        return self.stands_at(vid)[:2]

    def remount(self, vid):
        return self.mount(vid, ())

    def sides(self, vid):
        """the places at its two sides from which he gets on, where it stands now (vehicles.cpp Nearest: 14 from the bike's place, 24 from a car's: its ends are
        out of reach; nearer than 13 and 18 he pushes it)"""
        x, z, yaw = self.stands_at(vid)
        c, s, r = math.cos(yaw), math.sin(yaw), 11.5 if vid == 44 else 19
        return [(x + bx * c + bz * s, z - bx * s + bz * c) for bx, bz in ((r, 1), (-r, 1), (r, -3), (-r, -3))]

    def ride_off(self):
        """m12: RB gets him off, at a standstill and at speed, the bike and both cars; the vehicle can be taken again where it was left. The opponent is held"""
        for vid in (44, 101, 103):
            for name in ('still', 'speed'):
                if self.ended() or not self.remount(vid):
                    print(f'{self.frame} RIDE {vid} {name}: NOT TAKEN, it stands at {self.parked(vid)}', flush=True)
                    continue
                self.drive_on(f'v{vid}_{name}', 0, 'A', 3)
                if name == 'still':
                    self.drive_on(f'v{vid}_{name}_stop', 0, 'X', 3)
                p0 = self.me()['pos']
                off = self.dismount(vid)
                self.wait(1.5)
                self.shot(f'v{vid}_{name}_after')
                print(f'{self.frame} RIDE {vid} off at {name}: {off}; he was at {p0}, it stands at {self.parked(vid)}; {self.tell(0)}', flush=True)
        self.ride_log()

    def vehicle_balls(self):
        """the three where they stand now, turned as they stand"""
        return [(px + bx * math.cos(w) + bz * math.sin(w), pz - bx * math.sin(w) + bz * math.cos(w), q) for v in (44, 101, 103) for px, pz, w in (self.stands_at(v),)
                for bx, bz, q in (((0, 0, 5), (0, -6.5, 5), (0, 8, 5), (0, 12.5, 5)) if v == 44 else ((0, -18, 14), (0, -6, 14), (0, 6, 14), (0, 18, 14)))]

    def ride_walk(self):
        """hctp-baseline, 27 Dec: on exe_m16 a man walks right through HCTP's parked forklift (its push is soft). SYM's three parked vehicles, by foot from two
        sides each, walking, then running from the first side once more. THROUGH = he comes out on the far side having gone over the vehicle's middle, not round it"""
        for vid, dx, dz, how in ((v, x, z, h) for v in (44, 101, 103) for x, z, h in ((1, 0, '-'), (0, 1, '-'), (1, 0, 'LB'))):
            if self.ended():
                break
            x, z = self.parked(vid)
            far = (16 if dx else 26) if vid == 44 else 24 if dx else 42   # (a car's end balls: 18 + 14)
            name = f'v{vid}_{"x" if dx else "z"}{"run" if how == "LB" else "walk"}'
            # (m18_bikewalk, first try: his way to the start led through the bike, he never got there. The three stand in the way of the way-finder now)
            nav = self.nav(self.me()['room'])
            nav.things = self.vehicle_balls()
            there = self.goto(x + far * dx, z + far * dz, tol=2, sec=15, quiet=True)
            nav.things = ()
            self.wait(0.5)
            n0 = self.frame
            for k in range(8):
                self.push(-dx, -dz, 0.5, how)
                if k in (1, 3, 7):
                    self.shot(f'{name}{k}')
            self.poll()
            ps = [(h['pos'][0] - x, h['pos'][2] - z) for f, h in self.path(n0)]
            if not ps:
                print(f'{self.frame} RIDE {name}: NOTHING READ', flush=True)
                continue
            on = [a * dx + b * dz for a, b in ps]                        # (along his way: + his own side, - the far one)
            aside = [abs(a * dz + b * dx) for a, b in ps]                # (off the line through the middle)
            mid = next((i for i in range(1, len(on)) if on[i - 1] > 0 >= on[i]), None)
            print(f'{self.frame} RIDE {name}: at his start {there}, from {on[0]:.1f} to {on[-1]:.1f} on his way, nearest to the middle '
                  f'{min(math.hypot(*q) for q in ps):.1f}; ' + ('did not pass the middle' if mid is None else
                  f'PASSED the middle {aside[mid]:.1f} beside it' + (' = THROUGH' if aside[mid] < 4 else ', round it or over its edge: see the pictures')) + f'; {self.tell(0)}', flush=True)
        # (m16p_bikespin: the opponent stood so that only the spins to the left were near enough; the motion to the right, 12945, has its own data. Nobody need be hit)
        if not self.ended() and self.remount(44):
            for k, (way, ms) in enumerate(((1, 250), (1, 1500), (-1, 250), (-1, 1500))):    # (to the left too: the whole of NB22 on one build)
                self.send(f'stick L {way * 32767} 0 {ms} B')
                for n in range(8):
                    self.shot(f'spin{k}_{n}')
                    self.wait(0.2)
                ends = self.until('vehicle 44: the spin ends', 4)
                self.shot(f'spin{k}_end')
                print(f'{self.frame} RIDE spin {k} to the {"right" if way > 0 else "left"}, stick held {ms} ms: {"ended" if ends else "NOT SEEN TO END"}; {self.tell(0)}', flush=True)
                self.wait(1)
        self.ride_log()

    def ride_place(self):
        """doors' P0 on the shifted Plaza B (28 Dec): the four walls by foot, the text at each vehicle with the stick at rest, on, a drive along the road, off,
        the pause menu. All places from the log's vehicles (they stand at x 65, 125, 185 of the old room)"""
        dx = self.parked(44)[0] - 125
        print(f'{self.frame} PLACE: the room is {dx:.0f} aside in x', flush=True)
        for vid, r in ((44, 10), (101, 18), (103, 18)):
            x, z = self.parked(vid)
            self.goto(x + r, z, tol=1.5, sec=15, quiet=True)
            self.wait(3.5)                                         # (the picture aid asks for a text of some length)
            print(f'{self.frame} PLACE at {vid}, stick at rest, {math.dist(self.parked(vid), self.me()["pos"][::2]):.1f} from its middle; {self.tell(0)}', flush=True)
            if vid == 44:
                self.press('START')
                time.sleep(2)
                self.shot('pause')
                self.press('START')
                self.wait(1.5)
            if self.mount(vid, [(x + r, z)]):
                self.wait(2)
                self.drive_on(f'v{vid}_go', 0, 'A', 3, 1200)
                self.drive_on(f'v{vid}_stop', 0, 'X', 1)
                print(f'{self.frame} PLACE {vid} off: {self.dismount(vid)}; {self.tell(0)}', flush=True)
        for name, x, z, px, pz in (('left', 12, -400, -1, 0), ('right', 238, -400, 1, 0), ('far', 95, -580, 0, -1), ('near', 95, 64, 0, 1)):
            if self.ended():
                break
            ok = self.goto(x + dx, z, tol=6, sec=30, run=True, quiet=True)
            self.push(px, pz, 2.5)
            print(f'{self.frame} PLACE wall {name}: there {ok}; {self.tell(0)}', flush=True)
            self.shot('wall_' + name)

    def ride_onoff(self):
        """NB27, a build with dcf756f1 and 54a3492b (exe_m18): on from the right and from the left, sits 250 updates, the second time steered both ways, off.
        The steps of his head: jump6.py in sym-rooms' notes"""
        for vid, r in ((101, 17), (103, 17), (44, 10)):
            for side in (1, -1):
                x, z = self.parked(vid)
                if self.ended() or not self.mount(vid, [(x + side * r, z + 1)]):
                    print(f'{self.frame} RIDE {vid} from {"right" if side > 0 else "left"}: NOT TAKEN; {self.tell(0)}', flush=True)
                    continue
                self.wait(6)
                if side < 0:
                    self.drive_on(f'v{vid}_left', -1, 'A', 2)
                    self.drive_on(f'v{vid}_right', 1, 'A', 2)
                self.drive_on(f'v{vid}_stop', 0, 'X', 2)
                n0 = self.frame
                off = self.dismount(vid)
                self.wait(1.5)
                print(f'{self.frame} RIDE {vid} from {"right" if side > 0 else "left"}: off {off} from update {n0}; {self.tell(0)}', flush=True)
        self.over_notes()

    def ride_wall(self):
        """NB31, a build with 854af7ae (exe_m18): each vehicle driven beside the wall on the side he gets off to (the bike's left, x 5; a car's right, x 240; read
        in m16p_bikeoff), turned along it, off with RB; he stands 100 updates, then walks away"""
        for vid, tx, tz in ((44, 17, -400), (101, 240, -440), (103, 240, -520)):   # (m19_bikewall: 222 left a car 6 short of holding him)
            if self.ended() or not self.remount(vid):
                print(f'{self.frame} RIDE {vid} wall: NOT TAKEN; {self.tell(0)}', flush=True)
                continue
            for go in range(3):                                    # (m22_bikewall2: the bike stopped 30 from its wall, car 101 far from it: again then)
                self.steer(f'v{vid}_to_wall', tx, tz, 14, near=12 if vid == 44 else 16)   # (a car's side meets the wall 14 from its middle)
                for k in range(16):                                    # (his way along the wall again: yaw 0 looks along -z)
                    yaw = self.me()['yaw']
                    yaw = math.atan2(math.sin(yaw), math.cos(yaw))
                    if abs(yaw) < 0.15:
                        break
                    self.send(f'stick L {-32767 if yaw > 0 else 32767} 0 150 A')
                    self.wait(0.2)
                off = self.me()['pos'][0] - 5 if vid == 44 else 245 - self.me()['pos'][0]
                if self.ended() or off < (17 if vid == 44 else 24):
                    break
                tz += 60 if tz < -300 else -60
            print(f'{self.frame} RIDE {vid}: {off:.1f} from its wall{"" if off < 24 else " NOT ASKED"}', flush=True)
            self.drive_on(f'v{vid}_wall_stop', 0, 'X', 2)
            n0, m = self.frame, self.me()
            print(f'{self.frame} RIDE {vid} beside the wall at ({m["pos"][0]:.1f} {m["pos"][2]:.1f}), yaw {m["yaw"]}', flush=True)
            self.press('RB')
            for k in range(4):
                self.wait(0.35)
                self.shot(f'v{vid}_wall_off{k}')
            free = self.until(f'vehicle {vid}: free at', 3)
            self.wait(1.7)
            self.shot(f'v{vid}_wall_after')
            self.say_steps(f'{vid} off beside the wall, free {free}, stands at {self.parked(vid)}', n0)
            n0, q = self.frame, self.me()['pos']
            back = self.parked(vid)[1] + (24 if vid == 44 else 40)      # (along the wall behind the vehicle first: it stands between him and the room)
            for _ in range(12):
                if self.ended() or self.me()['pos'][2] > back:
                    break
                self.push(0, 1, 0.5, '-')
            nav = self.nav(self.me()['room'])
            nav.things = self.vehicle_balls()
            away = self.goto(125, back + 10, tol=4, sec=15, quiet=True)
            nav.things = ()
            self.say_steps(f'{vid} walks away: {away}, from ({q[0]:.0f} {q[2]:.0f})', n0)
        self.over_notes()

    def say_steps(self, what, n0):
        """the largest way of his body in one update since n0, and how far out he came to the sides"""
        ps = [(f, h.get('body') or h['pos']) for f, h in self.path(n0)]
        far = max(((math.hypot(b[0] - a[0], b[2] - a[2]), g) for (f, a), (g, b) in zip(ps, ps[1:]) if g - f == 1), default=(0, 0))
        xs = [p[0] for f, p in ps] or [0]
        print(f'{self.frame} RIDE {what}: largest step {far[0]:.2f} at {far[1]}, his x {min(xs):.1f} to {max(xs):.1f}; {self.tell(0)}', flush=True)

    def ride_deep(self):
        """(SYM Main, 27 Dec) a picture of the bike's DEEPEST moment. deepest() is too late for it (it looks every half second: its pictures were ten updates behind,
        he was out again), so: run at it in the middle of the road, seven pictures a second; deepshot.py finds by the time stamps which one it is"""
        for k, (dx, dz) in enumerate(((-1, 0), (1, 0), (-1, 0), (1, 0))):
            if self.ended():
                return
            x, z, _ = self.stands_at(44)
            nav = self.nav(self.me()['room'])
            nav.things = self.vehicle_balls()
            self.goto(x + 34 * dx, z + 9, tol=4, sec=12, quiet=True)
            nav.things = ()
            self.wait(0.3)
            t0, j = time.time(), 0
            while time.time() - t0 < 3.2 and not self.ended():
                if j % 3 == 0:
                    x, z, _ = self.stands_at(44)
                p = self.me()['pos']
                d = math.hypot(x - p[0], z + 9 - p[2]) or 1        # (towards its end: he is deepest as he slides round it)
                self.stick((x - p[0]) / d, (z + 9 - p[2]) / d, 130, 'LB')   # (not push(): its pause after each would stop him running)
                self.wait(0.14)
                if d < 24:
                    self.shot(f'burst{k}_{j}')
                j += 1
        print(f'{self.frame} THRU bursts done; {self.tell(0)}', flush=True)

    def ride_push(self):
        """NB43, a build with c676166d: by foot against the bike and car 101 from the side, the front and a corner, five seconds each; then each of them driven
        slowly into the opponent, who is not held (IDLE1=2), and on to the wall with him. The log's own lines say how deep and how far"""
        for vid, dx, dz, how in ((v, x, z, h) for v in (44, 101) for x, z, h in ((1, 0, 'side'), (0, -1, 'front'), (0.7, -0.7, 'corner'))):
            if self.ended():
                break
            x, z = self.parked(vid)
            far = 20 if vid == 44 else 28 if how == 'side' else 46
            nav = self.nav(self.me()['room'])
            nav.things = self.vehicle_balls()
            there = self.goto(x + far * dx, z + far * dz, tol=3, sec=15, quiet=True)
            nav.things = ()
            self.wait(0.5)
            n0 = self.frame
            for k in range(10):
                self.push(-dx, -dz, 0.5, '-')
                if k in (3, 6, 9):
                    self.shot(f'v{vid}_{how}{k}')
            self.wait(1)
            self.say_steps(f'{vid} by foot from the {how}, at his start {there}', n0)
        for vid in (44, 101):
            if self.ended() or not self.remount(vid):
                print(f'{self.frame} RIDE {vid} push: NOT TAKEN; {self.tell(0)}', flush=True)
                continue
            q, n0 = self.com()['pos'], self.frame
            self.steer(f'v{vid}_man', q[0], q[2], 20, near=16 if vid == 44 else 36)
            self.drive_on(f'v{vid}_still', 0, 'X', 1)
            for k in range(16):                    # (short presses: slowly)
                self.send('press A 150')
                self.wait(0.4)
                if k % 4 == 3:
                    self.shot(f'v{vid}_push{k}')
            print(f'{self.frame} RIDE {vid} slowly at the man, he stood at {q}: his acts {[a[1:] for a in self.acts(n0, 1, 12)]}; {self.tell(1)}', flush=True)
            self.drive_on(f'v{vid}_on', 0, 'A', 4, 900)
            print(f'{self.frame} RIDE {vid} on to the wall with him: {self.tell(0)} | {self.tell(1)}', flush=True)
            self.drive_on(f'v{vid}_stop', 0, 'X', 1)
            self.dismount(vid)
        self.poll()
        t = open(self.ulog, encoding='utf-8', errors='replace').read()
        for w in (' meets fighter', ': apart after', 'a wall stops vehicle'):
            ls = [l for l in t.splitlines() if w in l]
            print(f'RIDE lines "{w}": {len(ls)}', *(l[:200] for l in ls[:12]), sep='\n     ', flush=True)
        self.ride_log()

    def stands_at(self, vid):
        """where a vehicle stands now and its yaw: the last line that says so (a shoved one: 'vehicle V at', else 'meets', of the new pushing)"""
        self.poll()
        if not hasattr(self, 'spots'):                             # (from the set: Plaza B stands 400 further in x from mods_13 on)
            self.spots = {44: (125.0, -267.0), 101: (185.0, -267.0), 103: (65.0, -267.0)}
            for f in glob.glob(str(self.mod) + '/hctp.txt'):
                for m in re.finditer(r'(?m)^symspot (?:bike|car_(\d+)) (\S+) \S+ (\S+)', open(f, encoding='utf-8').read()):
                    self.spots[int(m[1] or 44)] = (float(m[2]), float(m[3]))
        x, z = self.spots[vid]
        yaw = left = getattr(self, 'yaws', {}).get(vid, 0.0)       # ('free at' doesn't say how it stands: dismount() keeps the driver's)
        t = open(self.ulog, encoding='utf-8', errors='replace').read()
        num = r'(-?[\d.]+)'
        for m in re.finditer(rf'vehicle {vid}: free at \({num} {num}\)|vehicle {vid} at \({num} {num}\) yaw {num}|vehicle {vid} meets fighter .*? it at \({num} {num}\)', t):
            g = m.groups()
            if g[2]:
                x, z, yaw = map(float, g[2:5])
            else:
                x, z = map(float, g[:2] if g[0] else g[5:7])
                yaw = left if g[0] else yaw
        for m in re.finditer(rf'vehicle (\d+) (?:meets|and) vehicle (\d+)[:,].*? at \({num} {num}\) and \({num} {num}\)', t):      # (another one pushed it)
            if str(vid) in m.groups()[:2] and f'vehicle {vid} at (' not in t[m.end():]:
                x, z = map(float, m.groups()[2:4] if m[1] == str(vid) else m.groups()[4:6])
        return x, z, yaw

    def deepest(self, name):
        """a picture whenever the game's own line says somebody stands 0.3 deeper in a vehicle than ever before in this game (Main: it goes to the user)"""
        gs = [float(g) for g in re.findall(r'(-?[\d.]+) off its outline', ''.join(self.new_lines('off its outline')))]
        if gs and min(gs) < getattr(self, 'deep', 0.0) - 0.3:
            self.deep = min(gs)
            self.shot(f'deep{-self.deep:.1f}_{name}')
            print(f'{self.frame} THRU deepest so far: {-self.deep:.2f} inside, {name}', flush=True)

    def against(self, vid, name, dx, dz, how, sec=10):
        """from (dx, dz) of the vehicle at its middle for so many seconds, aimed again every half second, so he neither slips by nor misses a shoved one"""
        x, z, yaw = self.stands_at(vid)
        far = 26 if vid == 44 else 28 + 20 * abs(dx * math.sin(yaw) + dz * math.cos(yaw))      # (a car's end balls: 18 + 14)
        far += 25 if how == 'LB' else 0                                                        # (room to run)
        nav = self.nav(self.me()['room'])
        nav.things = self.vehicle_balls()
        there = self.goto(x + far * dx, z + far * dz, tol=4, sec=15, quiet=True)
        nav.things = ()
        self.wait(0.4)
        n0, p0 = self.frame, self.me()['pos']
        for k in range(int(sec * 2)):
            if self.ended():
                return
            x, z, _ = self.stands_at(vid)
            p = self.me()['pos']
            d = math.hypot(x - p[0], z - p[2]) or 1
            self.push((x - p[0]) / d, (z - p[2]) / d, 0.5, how)
            self.deepest(name)
            if k in (2, 10, 19):
                self.shot(f'{name}{k}')
        q = self.stands_at(vid)
        self.wait(0.7)
        print(f'{self.frame} THRU {name}: at his start {there} ({p0[0]:.0f} {p0[2]:.0f}), updates {n0} to {self.frame}, it stands at ({q[0]:.1f} {q[1]:.1f}) yaw {q[2]:.2f}; {self.tell(0)}', flush=True)

    def ride_thru2(self):
        """(SYM Main, 27 Dec) what bike138thru left open: the bike's deepest moment with nothing before it (it stands in the middle of the road; run against
        from all four sides by turns, so it stays about there), and car 103's front and corner"""
        for k, (dx, dz) in enumerate(((1, 0), (-1, 0), (0, -1), (0, 1), (1, 0), (-1, 0))):
            if not self.ended():
                self.against(44, f'v44_free{k}', dx, dz, 'LB', 4)
        for dx, dz, side in ((0, -1, 'front'), (0.7, -0.7, 'corner')):
            for how in ('-', 'LB'):
                if not self.ended():
                    self.against(103, f'v103_{side}_{"run" if how == "LB" else "walk"}', dx, dz, how)
        self.over_notes()

    def ride_thru(self):
        """NB43's own rule, Main 27 Dec: NOBODY GETS THROUGH. Each vehicle walked and run against for ten seconds from the side, the front and a corner; then
        (bike138thrucorner) the same with it driven into a corner of the room, where it can't be shoved on. Judged by through.py"""
        corner = self.plan == 'bike138thrucorner'
        for vid, cx, cz in ((44, 5, 72), (101, 245, -588), (103, 5, -588)):
            if self.ended():
                break
            if corner:
                self.yaws = getattr(self, 'yaws', {})
                if not self.remount(vid):
                    print(f'{self.frame} THRU {vid}: NOT TAKEN; {self.tell(0)}', flush=True)
                    continue
                ix, iz = (1 if cx < 100 else -1), (1 if cz < 0 else -1)          # (into the room)
                self.steer(f'v{vid}_near', cx + 45 * ix, cz + 60 * iz, 25, near=20)
                self.steer(f'v{vid}_in', cx + 12 * ix, cz + 12 * iz, 10, near=22)
                self.drive_on(f'v{vid}_stop', 0, 'X', 2)
                self.yaws[vid] = self.me()['yaw']                                # (the driver's is the vehicle's; 'free at' doesn't say it)
                self.dismount(vid)
                self.wait(1)
                sides = ((ix, 0, 'x'), (0, iz, 'z'), (0.7 * ix, 0.7 * iz, 'diag'))
            else:
                sides = ((1, 0, 'side'), (0, -1, 'front'), (0.7, -0.7, 'corner'))
            for dx, dz, side in sides:
                for how in ('-', 'LB'):
                    if self.ended():
                        break
                    self.against(vid, f'v{vid}_{side}_{"run" if how == "LB" else "walk"}', dx, dz, how)
        self.over_notes()

    def whip_way(self, vid, v, q):
        """2011 whips in eight ways only (m22_thruwhip). -> the way from q in which the vehicle stands within 90 and he'd run into it, True; else the one after
        which (he runs about 100, or to a wall) it does, False"""
        c, s = math.cos(v[2]), math.sin(v[2])
        lo, hi, back, front = (-6, 7, -12, 17) if vid == 44 else (-12, 12, -30, 29)
        ways = [(math.cos(k * math.pi / 4), math.sin(k * math.pi / 4)) for k in range(8)]

        def meets(x, z):
            """how near its middle his way leads, of the ways that lead into it"""
            best = (99.0, None)
            for w in ways:
                for d in range(22, 90, 3):
                    a, b = x + w[0] * d - v[0], z + w[1] * d - v[1]
                    if lo < a * c - b * s < hi and back < a * s + b * c < front:
                        off = abs((v[0] - x) * w[1] - (v[1] - z) * w[0])
                        best = min(best, (off, w), key=lambda t: t[0])
                        break
            return best
        off, w = meets(q[0], q[2])
        if w:
            return *w, True
        ends = [(meets(min(238, max(12, q[0] + 100 * w[0])), min(65, max(-580, q[2] + 100 * w[1])))[0], random.random(), w) for w in ways]
        return *min(ends)[2], False

    def ride_thruwhip(self):
        """NB43: the opponent, not held (IDLE1=2), whipped at each vehicle's middle, twice. (m21_thruwhip: he drifts to a wall far from them, one whip of six
        came off: so each vehicle is driven to him first and left 45 before him, on the room's side)"""
        for vid in (101, 44, 103):
            if self.ended() or not self.remount(vid):
                print(f'{self.frame} THRU {vid} whip: NOT TAKEN; {self.tell(0)}', flush=True)
                continue
            q = self.com()['pos']
            d = math.hypot(125 - q[0], -267 - q[2]) or 1
            far = 40 if vid == 44 else 52
            self.steer(f'v{vid}_before_him', q[0] + far * (125 - q[0]) / d, q[2] + far * (-267 - q[2]) / d, 25, near=14)
            self.drive_on(f'v{vid}_stop', 0, 'X', 2)
            self.dismount(vid)
            self.wait(1)
            hits = 0
            for k in range(9):
                if self.ended() or hits >= 2:
                    break
                v, q = self.stands_at(vid), self.com()['pos']
                dx, dz, now = self.whip_way(vid, v, q)
                nav = self.nav(self.me()['room'])
                nav.things = self.vehicle_balls()
                self.new_lines()
                n = self.whip(q[0] + 50 * dx, q[2] + 50 * dz, 25)
                nav.things = ()
                for j in range(3):
                    self.wait(0.35)
                    if now:
                        self.shot(f'v{vid}_whip{k}_{j}')
                    self.deepest(f'v{vid}_whip{k}')
                self.wait(2.2)
                self.poll()
                t = [l for l in open(self.ulog, encoding='utf-8', errors='replace').read().splitlines() if f'vehicle {vid} meets fighter 1' in l]
                ran = [f for f, i, h in self.hist if i == 1 and h.get('pose') == 'whiprun' and n and f >= n]
                hit = [u for u in (int(re.search(r'note (\d+)', l)[1]) for l in t) if ran and ran[0] <= u <= ran[-1] + 12]
                hits += bool(hit)
                print(f'{self.frame} THRU {vid} whip {k}: {"whipped at update %d" % n if n else "NO WHIP"}, {"at it" if now else "to a better place"}, '
                      f'{"RUNS INTO IT at %s" % hit if hit else "not into it"}; {self.tell(1)}', flush=True)
            print(f'{self.frame} THRU {vid}: {hits} whips into it{"" if hits else " NOT ASKED"}', flush=True)
        self.over_notes()

    def ride_thruwall(self):
        """NB43: a man with a wall behind him and car 101, then the bike, pushed at him: it stops at him. (m21_thruwall, m22_thruwall: driven at him he walked off or
        knocked the driver off it. Left to himself he drifts to a wall and stands there: so it is left 65 before him and our man pushes it on by foot; IDLE1=2 lands
        no hit on a man on his feet)"""
        lo, hi, back, front = 5, 245, -588, 72                    # (Plaza B's walls)

        def wall(q):
            return min((q[0] - lo, 1, 0), (hi - q[0], -1, 0), (q[2] - back, 0, 1), (front - q[2], 0, -1))
        self.ride_deep()
        for vid in (101, 44):
            done = 0
            for go in range(3):
                if self.ended() or done:
                    break
                t0 = time.time()
                while wall(self.com()['pos'])[0] > 9 and time.time() - t0 < 45 and not self.ended():
                    self.wait(1)
                if not self.remount(vid):
                    print(f'{self.frame} THRU {vid} at the wall: NOT TAKEN; {self.tell(0)}', flush=True)
                    continue
                q = self.com()['pos']
                gap, nx, nz = wall(q)
                self.steer(f'v{vid}_{go}_before', q[0] + 65 * nx, q[2] + 65 * nz, 25, near=16)
                self.drive_on(f'v{vid}_{go}_stop', 0, 'X', 1)
                self.dismount(vid)
                self.wait(1)
                n0, r = self.frame, 30 if vid == 44 else 46
                for _ in range(2):                                 # (behind it, as the man at the wall sees it)
                    (x, z, _y), q = self.stands_at(vid), self.com()['pos']
                    d = math.hypot(x - q[0], z - q[2]) or 1
                    nav = self.nav(self.me()['room'])
                    nav.things = self.vehicle_balls()
                    self.goto(x + r * (x - q[0]) / d, z + r * (z - q[2]) / d, tol=5, sec=12, quiet=True)
                    nav.things = ()
                still, was = 0, None
                for k in range(60):
                    if self.ended():
                        break
                    (x, z, _y), q, p = self.stands_at(vid), self.com()['pos'], self.me()['pos']
                    d = math.hypot(x - p[0], z - p[2]) or 1
                    # (a little to the side the line leaves: so it stays in line with him)
                    a = ((q[0] - x), (q[2] - z))
                    e = math.hypot(*a) or 1
                    tx, tz = x - 0.35 * r * a[0] / e, z - 0.35 * r * a[1] / e
                    e = math.hypot(tx - p[0], tz - p[2]) or 1
                    self.push((tx - p[0]) / e, (tz - p[2]) / e, 0.5, '-')
                    self.deepest(f'v{vid}_held')
                    near = math.dist((q[0], q[2]), (x, z)) < (26 if vid == 44 else 42) and wall(q)[0] < 9
                    still = still + 1 if near and was and math.dist(was, (x, z)) < 1.5 else 0
                    was = (x, z)
                    if still in (1, 5):
                        self.shot(f'v{vid}_{go}_held{still}')
                    if still >= 8:
                        done = 1
                        break
                print(f'{self.frame} THRU {vid} at the man by the wall {go}: {"HE STOOD BETWEEN IT AND THE WALL for four seconds" if done else "NOT BETWEEN THEM"}, he {wall(self.com()["pos"])[0]:.1f} from it, '
                      f'the vehicle at {self.stands_at(vid)}, updates {n0} to {self.frame}; {self.tell(0)} | {self.tell(1)}', flush=True)
            print(f'{self.frame} THRU {vid}: {"" if done else "NOT ASKED, "}{done} times between it and the wall', flush=True)
        self.over_notes()

    def over_notes(self):
        """the new build's lines, each kind counted, the first ones whole"""
        self.poll()
        t = open(self.ulog, encoding='utf-8', errors='replace').read() + open(self.log, encoding='utf-8', errors='replace').read()
        for w in ('he goes over from', 'held off a wall', 'gives way with fighter', ': free at'):
            ls = [l for l in t.splitlines() if w in l]
            print(f'RIDE lines "{w}": {len(ls)}', *(l[-130:] for l in ls[:8]), sep='\n     ', flush=True)
        self.ride_log()

    def ride_hurt(self):
        """m12: the opponent free. Our man only sits on the bike, then in a car: the other is to come for him and knock him off; he gets up and takes it again, until the
        match is over (a loss is what is wanted). Which weapon or blow it was: the log's 'hits the rider' lines"""
        n = 0
        while not self.ended() and n < 9:
            vid = (44, 101, 103)[n % 3]
            if not self.remount(vid):
                if self.ended():
                    break
                n += 1
                continue
            n0 = self.frame
            self.drive_on(f'hurt{n}_go', 0, 'A', 1)
            self.drive_on(f'hurt{n}_stop', 0, 'X', 2)
            hit = self.until(f'vehicle {vid}: free at', 45)
            self.shot(f'hurt{n}_off')
            for k in range(5):                                     # (NB43: how he gets out of it, by the push alone)
                self.wait(0.8)
                self.shot(f'hurt{n}_out{k}')
            self.shot(f'hurt{n}_later')
            print(f'{self.frame} RIDE {vid} sat {n}: {"off it" if hit else "NOBODY TOUCHED HIM in 45 s"}; his acts {[a[1:3] for a in self.acts(n0, 0, 10)]}; '
                  f'the opponent {[a[1:3] for a in self.acts(n0, 1, 14)]}; {self.tell(0)} | {self.tell(1)}', flush=True)
            if not hit and not self.dismount(vid):
                break
            n += 1
            if self.pads_after(f'hurt{n}'):
                break
        self.ride_log()

    def pads_after(self, name):
        """once the match is decided: the pads are tried for 1.5 s, long before any menu, then nothing more is pressed. Right (5a4f34ff): neither man starts anything by them;
        with a winner on a vehicle the results come 245 updates after the decision ('match end: the winner is in act ..'), a loss goes 2011's way"""
        # (m15_bikewin: ended() is true only when the results are up; the blind A then took EXIT and ended at the question whether to save. So the pads are tried
        # at a test's own decision ('person N loses', LOSE) and never once 'match end: step' is there)
        over = lambda: 'match end: step' in open(self.log, encoding='utf-8', errors='replace').read()[max(self.born, 0):]  # noqa: E731
        early = self.plan == 'bike138win' and self.until('test - person 1 loses', 0.2)
        if not early and not self.ended():
            return False
        n0, p0, tried = self.frame, self.me()['pos'], ''
        self.new_lines()
        self.shot(f'{name}_decided')
        for b in ('A', 'X', 'RB') if early else ():
            if over():
                break
            self.press(b)
            tried += b + ' '
            self.wait(0.4)
        self.poll()
        print(f'{self.frame} RIDE decided at {n0}: pads tried: {tried or "none, the results are up"}; our man moved {math.dist(p0[::2], self.me()["pos"][::2]):.1f}; his acts {[a[:3] for a in self.acts(n0, 0, 8)]}; '
              f'the other {[a[:3] for a in self.acts(n0, 1, 8)]}', flush=True)
        self.shot(f'{name}_pads')
        self.wait(3)
        self.shot(f'{name}_wait')
        self.wait(6)
        self.shot(f'{name}_results')
        for ln in self.new_lines('match end', 'gets on', 'free at', 'drives')[:12]:
            print('RIDE decided log:', ln[:220], flush=True)
        return True

    def ride_win(self):
        """m13: our man sits on the bike when the match is decided for him (SVR2011_TEST_LOSE=1,<s>: a man on a vehicle can win by a knock-out or a disqualification only)"""
        t0 = time.time()
        while time.time() - t0 < 150:
            if self.pads_after('win'):
                for k in range(3):                             # (core, 26 Dec, c5ffe266: the results stay up 20 s; the winner's act must not run out nor he fall off)
                    self.wait(6)
                    self.shot(f'win_results{k}')
                print(f'{self.frame} RIDE win: the results left up; {self.tell(0)}', flush=True)
                for ln in self.new_lines('time limit', 'free at', 'ran out'):
                    print('RIDE win, under the results:', ln[:220], flush=True)
                break
            if not str(self.me().get('act')).startswith('1294') and not self.remount(44):
                continue
            self.wait(0.5)
        else:
            print(f'{self.frame} RIDE win: the match was not decided within 150 s', flush=True)
        self.ride_log()

    def ride_seat(self):
        """the computer sits on the bike (SVR2011_TEST_HCTP_RIDER=44, 04d0344a, put on again ten seconds after he is off): a weapon thrown at him from straight before
        him, three times, then a blow by hand, and last a throw while he gets on (act 12943, exe_m15: b397b6b3)"""
        # (m12_bikeseat: the aid's rider sits 216 updates only, then his act's time limit takes him off. So our man stands ready, armed, before he is put on)
        arms, x, z = {w[0]: w for w in self.arms()}, *self.parked(44)
        sat = lambda: self.seated(44, 30)  # noqa: E731
        more = next((n for n in arms if n not in ('hctp_extinguisher', 'hctp_pipe', 'hctp_can')), 'hctp_can')
        for name, on in (('hctp_extinguisher', 0), ('hctp_pipe', 0), ('hctp_can', 0), ('by hand', 0), (more, 1)):
            if self.ended():
                break
            w = arms.get(name)
            if on:
                w = next((v for v in self.arms() if v[0] == name), None)                   # (the room's lid: not thrown yet. Getting on takes 82 updates: throw at once)
                if not w:
                    print(f'{self.frame} RIDE seat, getting on: no weapon left to throw', flush=True)
                    break
            if w:
                for k in range(3):
                    self.goto(w[1], w[3], tol=2.5, sec=15, quiet=True)
                    self.press('A')
                    self.wait(1.5, self.held)
                    if self.held():
                        break
                if on:                                         # (m15_bikeseat: he was put on while our man fetched the lid, so nobody got on any more. Off with him first, the lid stays in hand)
                    for k in range(4):
                        if not str(self.com().get('act')).startswith('1294'):
                            break
                        self.goto(x + 12, z, tol=2.5, sec=15, quiet=True)
                        self.face(x, z)
                        self.press('X')
                        self.until('vehicle 44: free at', 2)
                self.goto(x, z - 30, tol=3, sec=15, quiet=True)
            else:
                self.goto(x + 12, z, tol=2.5, sec=15, quiet=True)
            self.face(x, z)
            up = self.fresh('act 12943', 30) if on else sat()
            name = 'getting_on_' + name if on else name
            self.new_lines()
            n0, had = self.frame, self.held()
            self.shot(f'seat_{name}_before')
            self.press('B' if w else 'X')
            for j in range(5):
                self.shot(f'seat_{name}{j}')
                self.wait(0.25)
            off = self.until('vehicle 44: free at', 3)
            self.wait(2)
            self.shot(f'seat_{name}_after')
            print(f'{self.frame} RIDE seat, {name}: he sat {bool(up)}, in our hand {had}; {"HE IS OFF" if off else "he stays on"}; his acts {[a[1:3] for a in self.acts(n0, 1, 8)]}; '
                  f'{self.tell(0)} | {self.tell(1)}', flush=True)
        self.ride_log()

    def ride_grapple(self):
        """NB30: the computer sits on the bike or in car 101 (SVR2011_TEST_HCTP_RIDER); our man, his hands empty, walks up from the front, the side and behind and grapples.
        Told for each: the log's line, both men's longest step and change of height in one update (sym-code: about 12 is the most), and what they play"""
        vid = 101 if self.plan.endswith('car') else 44
        far, near = (46, 30) if vid == 101 else (26, 20)
        sides = [('front', 0.0, far), ('side', math.pi / 2, near), ('behind', math.pi, far)] if vid == 44 else \
            [('front', 0.0, far), ('side', math.pi / 2, near), ('behind', math.pi, far), ('other_side', -math.pi / 2, near)] * 2
        for name, turn, r in sides:
            if self.ended():
                break
            (x, z), yaw = self.parked(vid), 0.0                # (he sits 216 updates only, see ride_seat: our man stands at it before. Nobody has driven it: it looks along its place's way)
            to = lambda a, d: (x - math.sin(yaw + a) * d, z - math.cos(yaw + a) * d)  # noqa: E731
            if name == 'behind':
                self.goto(*to(math.pi / 2, near + 14), tol=4, sec=10, quiet=True)      # (round it, not over it)
            self.goto(*to(turn, r), tol=3, sec=12, quiet=True)
            self.stick(x - self.me()['pos'][0], z - self.me()['pos'][2], 700)          # (till the vehicle holds him off)
            self.wait(0.8)
            self.face(x, z)
            if not self.seated(vid, 35):
                print(f'{self.frame} RIDE grapple {name}: the computer does not sit; {self.tell(1)}', flush=True)
                continue
            for k in range(3):
                if k:
                    self.stick(x - self.me()['pos'][0], z - self.me()['pos'][2], 200)
                    self.wait(0.25)
                self.new_lines()
                n0 = self.frame
                self.shot(f'grap_{name}{k}_before')
                self.send('stick R 0 32767 90')
                for j in range(4):
                    self.shot(f'grap_{name}{k}_{j}')
                    self.wait(0.12)
                self.until('grapples the rider 1', 1)
                if any(str(a[1]) in ('100', '101', '102', '103') for a in self.acts(n0, 1, 8)):      # (taken, by our code or by 2011 itself; else up to three tries)
                    break
            self.wait(1)
            self.shot(f'grap_{name}_later')
            self.wait(6)
            self.shot(f'grap_{name}_after')
            for i in (0, 1):
                ps = [(f, d['pos'], d.get('act')) for f, m, d in self.hist if m == i and n0 - 2 <= f <= n0 + 400 and d.get('pos')]
                st = [(b[0], round(math.dist(a[1][::2], b[1][::2]), 1), round(b[1][1] - a[1][1], 1), b[2]) for a, b in zip(ps, ps[1:]) if b[0] - a[0] == 1]
                print(f'{self.frame} RIDE grapple {name}: fighter {i}: longest steps (update, step, height, act) {sorted(st, key=lambda v: -v[1])[:4]}; '
                      f'heights {sorted(st, key=lambda v: -abs(v[2]))[:2]}; acts {[a[:3] for a in self.acts(n0, i, 8)]}', flush=True)
            print(f'{self.frame} RIDE grapple {name}: tries {k + 1}; it stands at {self.parked(vid)}; {self.tell(0)} | {self.tell(1)}', flush=True)
        if not self.ended() and self.remount(vid):              # (free for our man after it)
            self.drive_on('grap_ours', 0, 'A', 2)
            self.dismount(vid)
        self.ride_log()

    def ride_grab(self):
        """NB30 at the car, from 128711d1 on: SYM has no standing hold at a car's driver. From his own side it is a blow without damage that takes him off; from elsewhere 'too far', he drives on.
        One try each, from the passenger's side, the front and behind with the stick at rest and held towards the car, then from the driver's side (after that he is off and is put on again).
        'sticks lx ly rx ry ms' holds both sticks in one step (a build whose script input doesn't know it does nothing for these tries: said so)"""
        for name, turn, r, walk in [('other', math.pi / 2, 30, 0), ('other', math.pi / 2, 30, 1), ('front', 0.0, 46, 0), ('front', 0.0, 46, 1), ('behind', math.pi, 46, 0), ('behind', math.pi, 46, 1),
                                    ('driver', -math.pi / 2, 30, 0), ('driver', -math.pi / 2, 30, 1), ('driver', -math.pi / 2, 30, 0)]:
            if self.ended():
                break
            (x, z), name = self.parked(101), name + ('_walking' if walk else '')
            to = lambda a, d: (x - math.sin(a) * d, z - math.cos(a) * d)  # noqa: E731
            if turn == math.pi:
                self.goto(*to(-math.pi / 2, 44), tol=4, sec=10, quiet=True)            # (round it, not over it)
            self.goto(*to(turn, r), tol=3, sec=12, quiet=True)
            if not self.seated(101, 35):
                print(f'{self.frame} RIDE grab {name}: the computer does not sit; {self.tell(1)}', flush=True)
                continue
            self.stick(x - self.me()['pos'][0], z - self.me()['pos'][2], 700)          # (till the car holds him off)
            self.wait(0.8)
            self.face(x, z)
            self.new_lines()
            n0, hp, me = self.frame, self.com().get('hp'), self.me()['pos']
            self.shot(f'grab_{name}_before')
            if walk:
                go = math.atan2(x - me[0], z - me[2]) - self.turn - self.heading()
                self.send(f'stick L {int(-math.sin(go) * 32767)} {int(-math.cos(go) * 32767)} 150', f'sticks {int(-math.sin(go) * 32767)} {int(-math.cos(go) * 32767)} 0 32767 120')
            else:
                self.send('stick R 0 32767 90')
            for j in range(4):
                self.shot(f'grab_{name}{j}')
                self.wait(0.12)
            self.wait(2)
            self.shot(f'grab_{name}_after')
            lines = self.new_lines('grabs at', 'blow without', 'free at', 'grapples the rider', 'eases fighter', 'takes ')
            for ln in lines[:12]:
                print('RIDE grab log:', ln[:220], flush=True)
            # (counts only with the log's own word for the try: 'nothing happened' would also be true without one, sym-code 27 Dec)
            tries, off = [ln for ln in lines if 'grabs at the driver' in ln], any('free at' in ln for ln in lines)
            if any('grapples the rider' in ln for ln in lines):
                word = 'FAIL, a hold at a car'
            elif not any((', walking' in ln) == bool(walk) for ln in tries):
                word = f'NOT TRIED, so it does not count: no {"walking " if walk else ""}try in the log (known step: {"unknown command" not in open(self.log, encoding="utf-8", errors="replace").read()}); our man plays {[a[:3] for a in self.acts(n0, 0, 6)]}'
            else:
                far, want = 'too far' in tries[-1], name.startswith(('front', 'behind')) or name == 'other'
                word = 'as SYM' if far == want and off != want else 'NOT as SYM'
            print(f'{self.frame} RIDE grab {name}: {word}', flush=True)
            print(f'{self.frame} RIDE grab {name}: from ({me[0]:.1f} {me[2]:.1f}); his health {hp} -> {self.com().get("hp")}; his acts {[a[:3] for a in self.acts(n0, 1, 8)]}; '
                  f'{self.tell(0)} | {self.tell(1)}', flush=True)
        self.ride_log()

    def ride_runner(self):
        """NB29: the free opponent runs after the rider; the bike stands and spins as he comes. The log's 'the spin hits' line with SYM's 350 or 420 is a runner's"""
        away = ((125, -200), (125, -520))       # (first away from where he begins)
        for k in range(8):
            if self.ended():
                break
            if not str(self.me().get('act')).startswith('1294') and not self.remount(44):    # (12940 to 12948: he rides)
                continue
            self.steer(f'run{k}_away', *away[k % 2], 9, near=30)
            self.drive_on(f'run{k}_stop', 0, 'X', 2)
            self.new_lines()
            n0, ran = self.frame, None
            t0 = time.time()
            while time.time() - t0 < 12 and not self.ended():
                self.poll()
                c, m = self.com(), self.me()
                d = math.dist(c['pos'][::2], m['pos'][::2])
                if 'run' in str(c.get('pose')) and d < 48:
                    ran = d
                    break
                time.sleep(0.02)
            if ran is None:
                print(f'{self.frame} RIDE runner {k}: he did not run up; acts {[a[1:3] for a in self.acts(n0, 1, 8)]}; {self.tell(1)}', flush=True)
                continue
            self.send(f'stick L {(-1, 1)[k % 2] * 32767} 0 250 B')
            for j in range(6):
                self.shot(f'run{k}_{j}')
                self.wait(0.15)
            hit = self.until('vehicle 44: the spin hits', 1.5)
            self.wait(1)
            print(f'{self.frame} RIDE runner {k}: running, {ran:.0f} away as the spin was pressed; {"HIT" if hit else "not hit"}; his acts {[a[1:3] for a in self.acts(n0, 1, 14)]}; '
                  f'{self.tell(0)} | {self.tell(1)}', flush=True)
        self.ride_log()

    def ride_spin(self):
        """m12: the spin at a held man from several sides: which of his balls it touches and which act he plays (the log's 'the spin hits' lines)"""
        for k in range(3):                                      # (the spin takes what the RIDER's last attack took, 04d0344a: one blow before he gets on)
            q, n0 = self.com()['pos'], self.frame
            self.goto(q[0], q[2], tol=6, sec=10, quiet=True)
            self.face(q[0], q[2])
            self.press('X')
            self.wait(1.5)
            did = [a[1:3] for a in self.acts(n0, 1, 6)]
            print(f'{self.frame} RIDE blow {k} before the spins: his acts {did}; {self.tell(1)}', flush=True)
            if len(did) > 1:
                break
        if not self.mount(44, ((135, -266), (115, -266))):
            return self.ride_log()
        for k in range(8):
            if self.ended():
                break
            q = self.com()['pos']
            if k:                                               # (the first at once: he begins where a spin to the left from the bike's own place passes, 'start')
                self.steer(f'spin{k}_to', q[0], q[2], 12, near=(45, 36, 28)[k % 3])     # (m15_bikespin: braked from 15 on it rolled 24 to 40 past him, no spin came near)
                self.drive_on(f'spin{k}_stop', 0, 'X', 2)
            if math.dist(self.me()['pos'][::2], self.com()['pos'][::2]) > 40:
                print(f'{self.frame} RIDE spin {k}: too far from him, not spun; {self.tell(0)} | {self.tell(1)}', flush=True)
                continue
            n0, at, his = self.frame, self.me(), self.com()
            self.new_lines()
            self.send(f'stick L {(-1, 1)[k % 2] * 32767} 0 {(250, 1500)[k // 4 % 2]} B')      # (from the fifth on the stick stays held: does it turn or drive off as it ends)
            for j in range(8):
                self.shot(f'spin{k}_{j}')
                self.wait(0.2)
            self.until('vehicle 44: the spin ends', 4)
            self.shot(f'spin{k}_end')
            d = math.dist(at['pos'][::2], his['pos'][::2])
            print(f'{self.frame} RIDE spin {k}: he {d:.1f} away, bike yaw {at["yaw"]:.2f}, his yaw {his["yaw"]:.2f}; his acts {[a[1:3] for a in self.acts(n0, 1, 6)]}; {self.tell(1)}', flush=True)
            self.drive_on(f'spin{k}_away', (-1, 1)[k // 2 % 2], 'A', 3)
        self.ride_log()

    def ride_back(self):
        """m12: the walls by the vehicles' own balls, front first and backwards, one of the three a turn as RB lets him out"""
        for vid in (44, 101):
            if self.ended() or not self.remount(vid):
                continue
            for name, btn in (('front', 'A'), ('rear', 'Y')):
                stood, t0, p = 0, time.time(), self.me()['pos']
                while stood < 3 and time.time() - t0 < 25:
                    self.press(btn, 700)
                    self.wait(0.7)
                    q = self.me()['pos']
                    stood, p = (stood + 1 if math.dist(p, q) < 0.6 else 0), q
                self.shot(f'v{vid}_{name}')
                ps = [h['pos'] for f, h in self.path(self.frame - 120)]
                shake = max((math.dist(a, b) for a, b in zip(ps, ps[1:])), default=0)
                print(f'{self.frame} RIDE {vid} {name} at the wall: {"stands" if stood >= 3 else "STILL MOVES"} at {p}, longest step in the last 120 updates {shake:.2f}', flush=True)
            self.drive_on(f'v{vid}_free', 0, 'A', 2)
            self.drive_on(f'v{vid}_stop', 0, 'X', 2)
            self.dismount(vid)
        self.ride_log()

    def ride_ends(self):
        """pause and RESTART MATCH from the saddle; then the bike left elsewhere, the match won (aid before the cover) and REMATCH: where do bike and men stand"""
        self.shot('parked')
        for what in ('saddle', 'parked'):
            if not self.mount(44, ((135, -266), (115, -266))):
                break
            self.drive_on(what + '_go', 0, 'A', 4)
            if what == 'parked':
                self.drive_on(what + '_stop', 0, 'X', 2)
                self.dismount(44)
                break
            self.press('START', 150)
            time.sleep(1.5)
            self.shot('pause')
            f0 = self.frame
            time.sleep(3)
            self.poll()
            print(f'{self.frame} RIDE pause: {self.frame - f0} updates went by in 3 s; {self.tell(0)}', flush=True)
            self.press('A', 150)                       # (RETURN TO GAME, the mark is on it)
            time.sleep(1)
            self.drive_on('resumed', 0, 'A', 2)
            self.press('START', 150)
            time.sleep(1.5)
            for b in ('DOWN', 'A', 'LEFT', 'A'):       # (RESTART MATCH, then YES as at QUIT MATCH: NO has the mark)
                self.press(b, 150)
                time.sleep(1.2)
                self.shot('restart_' + b)
            ok = self.until('replay recorder recording', 60)
            self.wait(3)
            self.shot('restarted')
            print(f'{self.frame} RIDE restart from the saddle: {"ok" if ok else "NOT SHOWN"}; {self.tell(0)} | {self.tell(1)}', flush=True)
            if not ok:
                break
        self.real()
        how = self.fight(200)
        print(f'{self.frame} RIDE the match: {how}; {self.tell(0)} | {self.tell(1)}', flush=True)
        if how:
            ok = self.rematch('bike_won')
            print(f'{self.frame} RIDE rematch: {"ok" if ok else "NOT SHOWN"}; {self.tell(0)} | {self.tell(1)}', flush=True)
            if ok and self.mount(44, ((135, -266), (115, -266))):       # (is it at its own place again, and can it be ridden)
                self.drive_on('again', 0, 'A', 3)
                self.dismount(44)
        self.ride_log()

    def path(self, since):
        """our man's places the update log gave from an update on, as poll() kept them"""
        return [(f, d) for f, i, d in self.hist if i == 0 and f >= since and d.get('pos')]

    def dismount(self, vid):
        self.yaws = getattr(self, 'yaws', {})
        self.yaws[vid] = self.me()['yaw']          # (the driver's is the vehicle's)
        for b in ('RB', 'LB', 'RT', 'LT'):         # (SYM's R1, bit 0x08. m11_bike138: RB doesn't do it; the bike is free 80 updates later, a car 50)
            self.press(b)
            if self.until(f'vehicle {vid}: free at', 2.5):
                self.shot(f'v{vid}_off')
                print(f'{self.frame} RIDE {vid}: off with {b}; {self.tell(0)}', flush=True)
                return True
        print(f'{self.frame} RIDE {vid}: NO BUTTON GETS HIM OFF; {self.tell(0)}', flush=True)
        return False

    def t_hold(self):
        """NB7: CHRIS JERICHO's signature from the front, Walls of Jericho 21010 (the meter is filled by an aid), then grapples at a man who
        lies, for an ordinary hold. Right: 'the moment that hurts, power 16', then 'power 6'"""
        self.new_lines()
        for k in range(10):
            if self.ended():
                break
            if k < 4:
                if self.downed(1) or not self.close(8, 12):
                    self.wait(3)
                q = self.com()['pos']
                self.face(q[0], q[2])
                self.press('Y')
            else:
                t0 = time.time()
                while not self.downed(1) and time.time() - t0 < 25 and not self.ended():
                    self.beat(3)
                self.close(7, 4, up=False)
                x, y = ((0, 32767), (32767, 0), (0, -32768), (-32768, 0))[k % 4]
                self.send(f'stick R {x} {y} 200')
            for i in range(5):
                self.wait(1.5)
                self.shot('h%d_%d' % (k, i))
            self.wait(4)
            print(f'{self.frame} HOLD {k} {"signature" if k < 4 else "grapple at a lying man"}: {self.new_lines("hold: ")[-6:]}', flush=True)

    def t_dive(self):
        """NB4: up on car 102, the strike button at the CPU below, six times; what the CPU does in the 6 s after a missed one"""
        for k in range(6):
            self.climb(198, -338, 0, -1)
            self.wait(1.5)
            for _ in range(20):                                # (a dive goes at a man at least 8 lower and near enough)
                if 12 < math.dist(self.me()['pos'][::2], self.com()['pos'][::2]) < 32:
                    break
                self.wait(0.4)
            n0 = self.frame
            self.press('X')
            self.shot('dive%d' % k)
            self.wait(1.5)
            self.shot('lands%d' % k)
            self.wait(6)
            print(f'{self.frame} DIVE {k}: his acts {[a[1:3] for a in self.acts(n0, 0, 14)]}; the CPU\'s {[a[1:3] for a in self.acts(n0, 1, 14)]}', flush=True)

    def t_tour(self):
        """no aid: every room of the world once, a fight of 20 s in each, by the gates; a weapon of the first room if there is one; REMATCH when it ends.
        The TOUR lines say what was seen; pictures <room>_<n>, gate<door>_<n>, weapon, train"""
        import pathcheck
        doors, first = pathcheck.doors(self.mod)
        first = first or int(re.search(r'(\d+)/?$', self.mod)[1])   # (a set of one room has no gate to tell it)
        room = lambda: self.me().get('room') or first  # noqa: E731
        self.real()
        seen, tries, route = [], {}, ROUTE.get(self.plan)
        left = set(route) if route else {d[0] for d in doors.values()} or {first}
        arms = [w for w in self.arms() if w[0].startswith('hctp_')]
        idle = self.plan.endswith('idle')                      # (every gate too, not only every room; Main, 25 Dec. From 1000 on: a second spot of a gate)
        gates = {n for n, d in doors.items() if n < 1000 and d[1] in doors} if idle else set()
        took, shut = [], set()
        back = list(route[max(route.index(r) for r in route) + 1:]) if route else []      # (the way home, once the last new room is seen: 120-122-126-122-120 has two gates to go)
        while left or gates - set(took) - shut or back:
            r = room()
            if r in left and not seen and self.plan in SOFT:   # (no fight before the first gate: it comes in the second room, and here at the end)
                left.discard(r)
                seen.append(r)
                continue
            if r in left and not seen and arms:                # (the nearest of the room's weapons: his strikes are the weapon's from now on)
                p = self.me()['pos']
                w = min(arms, key=lambda w: math.dist((w[1], w[3]), p[::2]))
                self.goto(w[1], w[3], w[2], tol=2.5, sec=20, quiet=True)
                self.press('A')
                self.wait(2, self.held)
                print(f'{self.frame} TOUR weapon {w[0]}: {"in his hand" if self.held() else "NOT PICKED UP"}', flush=True)
                self.wait(0.8)
                self.shot('weapon')
            over = not (self.plan in SOFT and len(seen) == 1 and r == seen[0] or idle and r in seen) and \
                self.brawl((10 if self.plan.endswith('idle') else 20) if r in left else 4, str(r) if r in left else f'again{r}')
            if r in left and room() == r:
                left.discard(r)
                seen.append(r)
                print(f'{self.frame} TOUR room {r}: fought; {self.tell(0)} | {self.tell(1)}; still to see {sorted(left)}', flush=True)
                if r == 123 and not over:                      # (E21, sym-effects: the sheet and the lid where they lie, 8 units before him)
                    for name, x, z in (('sheet', 153, -409), ('lid', 117, -450)):
                        print(f'{self.frame} TOUR beside the {name}: {self.goto(x, z, -10, tol=3, sec=8, quiet=True)}; {self.tell(0)}', flush=True)
                        self.shot('floor_' + name)
                if r == 123 and not over and self.until("the train's doors are open", 40):
                    self.shot('train')
                    self.brawl(6, 'train')
            if over or self.ended():
                print(f'{self.frame} TOUR the match ended; REMATCH', flush=True)
                if not self.rematch('over%d' % len(seen)):
                    print('TOUR: no rematch, the end', flush=True)
                    break
                continue
            # the gate toward the nearest room not seen yet (a gate that failed twice counts as shut)
            way, todo = {room(): None}, [room()]
            goal = None
            while todo and goal is None:
                a = todo.pop(0)
                for n, d in doors.items():
                    if d[0] == a and d[1] in doors and tries.get(n, 0) < 2 and doors[d[1]][0] not in way:
                        b = doors[d[1]][0]
                        way[b] = way[a] or n
                        todo.append(b)
                        if b in left:
                            goal = b
                            break
            if idle:                                           # (a gate of this room not tried yet, else toward the nearest room that has one)
                want = gates - set(took) - shut
                way, todo, n = {room(): None}, [room()], None
                while todo and n is None:
                    b = todo.pop(0)
                    if any(doors[k][0] == b for k in want):
                        n = way[b] or min(k for k in want if doors[k][0] == b)
                    for k, d in doors.items():
                        if d[0] == b and k in gates - shut and doors[d[1]][0] not in way:
                            way[doors[d[1]][0]] = way[b] or k
                            todo.append(doors[d[1]][0])
                if n is None:
                    break
            elif goal is None and back:                        # (a short tour goes back by the gates it came through)
                if room() == back[0]:
                    back.pop(0)
                    if not back:
                        break
                n = next((k for k, d in doors.items() if d[0] == room() and d[1] in doors and doors[d[1]][0] == back[0]), None)
                if n is None or tries.get(n, 0) > 1:
                    print(f'{self.frame} TOUR no way home: from {room()} to {back}', flush=True)
                    break
            elif goal is None:
                break
            else:
                n = way[goal]
            (x, _, z), a = doors[n][2], doors[n][3]
            d = math.hypot(x - a[0], z - a[1]) or 1
            dx, dz = (x - a[0]) / d, (z - a[1]) / d
            if self.plan not in SOFT:
                self.goto(x - 8 * dx, z - 8 * dz, tol=4, sec=25, quiet=True)
            self.shot(f'gate{n}_before')
            ok = self.board() if n == 900 else self.gate(x, z, dx, dz, 30 if idle else 100)
            tries[n] = 0 if ok else tries.get(n, 0) + 1
            if ok:
                took.append(n)
            elif tries[n] > 1:
                shut.add(n)
            self.shot(f'gate{n}_behind')
            print(f'{self.frame} TOUR gate {n}: {"through" if ok else "NOT TAKEN"}; {self.tell(0)} | {self.tell(1)}', flush=True)
            self.wait(1.5)
        if idle:
            print(f'TOUR gates taken {sorted(set(took))}; REFUSED {sorted(shut)}; not tried {sorted(gates - set(took) - shut)}', flush=True)
        print(f'TOUR seen {seen}; not seen {sorted(left)}; he is in {room()}', flush=True)
        if route and not self.over():
            print(f'{self.frame} TOUR last fight: {self.fight(120)}; {self.tell(0)} | {self.tell(1)}', flush=True)
            self.menu('end')

    def poll(self):
        # (its end is seen at once: room.ps1 moves the log a moment later, nobody may hold it then)
        if self.proc and ctypes.windll.kernel32.WaitForSingleObject(self.proc, 0) == 0:
            raise SystemExit(f'the game is over, last update {self.frame}')
        # (played.py gives up when the match clock stands for 12 s. After a match it does: the replay, the menu, the loading for a rematch)
        # (a rematch starts the log anew, in the same file: read it from its head - m4_tour2 stood still through the whole second match)
        size = os.path.getsize(self.ulog)
        if size < getattr(self, 'size', 0):
            self.f.seek(0)
            self.tail, self.hist, self.notes, self.frame, self.said, self.noted = '', [], [], 0, None, 0      # (self.s: the last known, until the first new line)
            print('the update log starts anew', flush=True)
        self.size = size
        if self.frame != getattr(self, 'went', None):
            self.went, self.went_at = self.frame, time.time()
        if time.time() - self.went_at < 90 and not self.listed():
            self.moved = time.time()
        return super().poll()

    def match(self, plan):
        k = 0
        while True:
            name, x, z, y, do = PLANS[plan][k % len(PLANS[plan])]
            k += 1
            down = self.beat(14)
            print(f'{self.frame} fight: the opponent {"is down" if down else "stands"}; {self.tell(0)} | {self.tell(1)}', flush=True)
            if down:
                for _ in range(2):
                    self.cover(3)
                    self.wait(1.0)
            ok = self.goto(x, z, y, tol=5, sec=9, run=k % 2 == 0, quiet=True)
            print(f'{self.frame} {name}: {"there" if ok else "not reached"}; {self.tell(0)}', flush=True)
            self.shot(f'{k:02d}_{name.replace(" ", "")}')
            if do == 'whip':
                n = self.whip(x, z, 10)
                print(f'{self.frame} whip: {"yes" if n else "no"}', flush=True)
                self.wait(2.5)
            elif do == 'press':
                self.press(USE)
                self.wait(1.5)
            elif do == 'climb':                    # (runs at the car, then stays up there with the opponent about)
                self.push(*((0, -1) if name == 'side' else (1, 0)), 1.2, 'LB')
                self.wait(5)
            elif do == 'train':
                if any('doors are open' in l for l in open(self.log, encoding='utf-8', errors='replace').readlines()[-400:]):
                    self.push(-1, 0, 1.5)
                self.wait(3)
            else:                                  # (he stands: what does the opponent do by himself?)
                self.wait(5)
            self.shot(f'{k:02d}_{name.replace(" ", "")}_after')


def route(t):
    if t.get('settings'):
        SOFT.add(t['name'])
    m = re.search(r'route ([-0-9]+)', t['what'])
    if m:
        ROUTE[t['name']] = [int(v) for v in m[1].split('-')]


def script(plan):
    """a test's name -> the method that plays it"""
    return 't_' + re.sub(r'^(gate|soak|arms|tour|cover|moves|dive|rank|hold|back(?=fin|sig)|walk(?=1)|furn|slide|look|user|specials|bike|shutin|nowhere|hands|lets|throw|glass).*', r'\1', plan)


def drive(name, mod, plan, gone):
    run = None
    while not run and not gone.is_set():
        run = (sorted(glob.glob(f'{MAIN}/*_{name}')) or [None])[-1]
        time.sleep(0.5)
    while not gone.is_set():
        try:
            # (the script's own "until replay recorder recording" is in the log long before; the per-update log opens late too)
            if 'frame rate: replay recorder recording' in open(run + '/game.log', encoding='utf-8', errors='replace').read() \
                    and os.path.exists(f'{RUNS}/{name}.hctp_updates.log'):
                break
        except OSError:
            pass
        time.sleep(0.5)
    if gone.is_set():
        return
    time.sleep(2)
    q = subprocess.run(['powershell', '-NoProfile', '-Command', "Get-CimInstance Win32_Process -Filter \"Name like 'svr2011%'\" | "
                        f"? {{ $_.CommandLine -like '*_{name}*' }} | % {{ $_.ProcessId }}"], capture_output=True, text=True).stdout.split()
    g = None
    try:
        g = Man(name, mod, run.replace('\\', '/'), int(q[0]) if q else 0)
        g.secs, g.plan = SECS.get(plan, 0), plan
        g.wait(10, lambda: 0 in g.s and 1 in g.s)
        print(f'plays from update {g.frame}, PID {g.pid}', flush=True)
        played_on.set()
        threading.Thread(target=shrink, args=(run, gone, time.time() + g.secs - 25), daemon=True).start()
        (g.match(plan) if plan in PLANS else getattr(g, script(plan))())
        print('the errand is done', flush=True)
    except SystemExit as e:
        print('player:', e, flush=True)
    except Exception as e:                         # (the run goes on without him: say so, and no next game)
        played_on.clear()
        print(f'player STOPPED: {type(e).__name__}: {e}', flush=True)
    finally:
        if g:
            g.f.close()


def shrink(folder, gone, till):
    """the run's pictures (4320 x 2700, 14 MB each) made 1920 x 1200 while it plays; stops well before the game ends, whose script moves them"""
    from PIL import Image
    while not gone.is_set() and time.time() < till:
        for f in glob.glob(folder + '/**/shot_*.png', recursive=True):
            try:
                if gone.is_set() or time.time() > till or os.path.getsize(f) < 7e6 or time.time() - os.path.getmtime(f) < 4:
                    continue
                with Image.open(f) as im:
                    small = im.convert('RGB').resize((1920, 1200), Image.LANCZOS)
                small.save(f + '.tmp', 'PNG', compress_level=6)
                os.replace(f + '.tmp', f)
            except (OSError, SyntaxError) as e:                # (being written, or moved: it stays as it is)
                if os.path.exists(f + '.tmp'):
                    os.remove(f + '.tmp')
                print('shrink:', os.path.basename(f), e, flush=True)
            time.sleep(0.2)
        time.sleep(2)


CARS = ('1100', '1102', '1103', '1105', '1106', '1107')    # (Parking's; their boxes in hctp.txt)


def vec(ln, k):
    m = re.search(r'\b%s=(-?[0-9.]+),(-?[0-9.]+),(-?[0-9.]+)' % k, ln)
    return m and [float(v) for v in m.groups()]


def odd(run, props=None):
    """things that look wrong whatever the test was about -> printed lines"""
    out, last, since, still, inside, apart = [], {}, {}, {}, {}, {}
    cars = [(w[1], [float(v) for v in re.search(r'box=(\S+)', ' '.join(w))[1].split(',')]) for w in
            (l.split() for l in (open(props) if props else ())) if w[:1] == ['prop'] and w[2] in CARS and 'symoff' not in w]
    acts = {0: set(), 1: set()}
    n = 0
    for ln in open(run + '/hctp_updates.log', encoding='utf-8', errors='replace'):
        if not ln.startswith('u '):
            continue
        u = ulog.parse_u(ln)
        d = u if isinstance(u, dict) else u[-1] if u else None
        m = re.match(r'u (\d+) i=(\d)', ln)
        if not d or not m or not d.get('pos') or int(m[2]) > 1:
            continue
        f, i, p = int(m[1]), int(m[2]), vec(ln, 'body') or d['pos']    # (the body: the root stays behind in many moves)
        feet = [v for v in (vec(ln, 'lfoot'), vec(ln, 'rfoot')) if v]
        for name, b in cars:           # (a foot low in the middle of a car: sunk in it)
            deep = d.get('room') == 126 and any(b[0] + 3 < v[0] < b[1] - 3 and b[4] + 3 < v[2] < b[5] - 3 and v[1] > -5 for v in feet)
            t = inside.get((i, name))
            if deep and not t:
                inside[i, name] = f
            elif t and not deep:
                if f - t > 10:
                    out.append(f'update {t}: man {i} has a foot down in {name} for {f - t} updates, act {d.get("act")}')
                del inside[i, name]
        # (his place and his body apart as he walks: a push moved the one without the other, he creeps into the thing: K9)
        h, w, t = vec(ln, 'head'), math.dist(vec(ln, 'head')[::2], d['pos'][::2]) if vec(ln, 'head') else 0, apart.get(i)
        if w > 6 and d.get('act') in (20500, 20400):
            apart[i] = (t[0], max(t[1], w), t[2] if t[1] >= w else h) if t else (f, w, h)
        elif t:
            if f - t[0] > 8:
                out.append(f'update {t[0]}: man {i} has his head up to {t[1]:.0f} from his place for {f - t[0]} updates, at ({t[2][0]:.0f} {t[2][2]:.0f}), room {d.get("room")}')
            del apart[i]
        n += 1
        acts[i].add(d.get('act'))
        if i in last:
            f0, q, room = last[i]
            step = math.dist(p, q)
            if f0 > 5 and step > 8 and room == d.get('room') and f - f0 < 3:
                out.append(f'update {f}: man {i} jumps {step:.0f} units, ({q[0]:.0f} {q[1]:.0f} {q[2]:.0f}) -> ({p[0]:.0f} {p[1]:.0f} {p[2]:.0f}), act {d.get("act")}')
        last[i] = (f, p, d.get('room'))
        a = since.setdefault(i, [d.get('act'), f, p])
        if a[0] != d.get('act'):
            if f - a[1] > 480 and a[0] not in (20500, 20400):
                out.append(f'update {a[1]}: man {i} in act {a[0]} for {(f - a[1]) / 60:.0f} s at ({a[2][0]:.0f} {a[2][1]:.0f} {a[2][2]:.0f})')
            since[i] = [d.get('act'), f, p]
        s = still.setdefault(i, [p, f])
        if math.dist(p, s[0]) > 4:
            if f - s[1] > 900:
                out.append(f'update {s[1]}: man {i} on one spot for {(f - s[1]) / 60:.0f} s, ({s[0][0]:.0f} {s[0][1]:.0f} {s[0][2]:.0f})')
            still[i] = [p, f]
    for i in since:
        for what, t0 in (('act %s' % since[i][0], since[i][1]), ('one spot', still[i][1])):
            if last[i][0] - t0 > 900 and what != 'act 20500':
                out.append(f'update {t0} to the end: man {i} in {what}, {(last[i][0] - t0) / 60:.0f} s')
    log = open(run + '/game.log', encoding='utf-8', errors='replace').read()
    fps = [float(v) for v in re.findall(r'\] fps: ([0-9.]+) avg', log.split('replay recorder recording', 1)[-1])]
    print(f'odd: {n // 2} updates; different acts {len(acts[0])} and {len(acts[1])}; '
          f'fps {min(fps, default=0):.0f} to {max(fps, default=0):.0f}')
    mem = [int(v) for v in re.findall(r'memory: RAM \d+ MB \(private (\d+)\)', log)]
    if mem:
        print(f'odd: memory: private {mem[0]} MB first, {max(mem)} most, {mem[-1]} last')
    # (the log's own complaints during the match, numbers taken out so that the same one counts together)
    bad = collections.Counter(re.sub(r'[-0-9.]+', '#', l)[:150] for l in re.findall(r'\[(?:error|critical|warning)\] (.*)', log.split('replay recorder recording', 1)[-1]))
    bad = collections.Counter({w: c for w, c in bad.items() if 'NtCreateFile' not in w and 'not offered for' not in w})   # (always there)
    for w, c in bad.most_common(8):
        print(f'odd: {c} x {w}')
    for l in out[:40]:
        print('odd:', l)
    if len(out) > 40:
        print(f'odd: and {len(out) - 40} more')


def waits(path):
    """how long the train stood for somebody or something in its way (a man knocked out there holds it: SYM's own rule, no fault)"""
    at, out = None, []
    for l in open(path, encoding='utf-8', errors='replace'):
        m = re.match(r'\[\S+ (\d+):(\d+):([0-9.]+)\]', l)
        if m and 'sym: the train brakes: its way is taken' in l:
            at = at or int(m[1]) * 3600 + int(m[2]) * 60 + float(m[3])
        elif m and at and 'sym: the train rolls on' in l:
            out.append(int(m[1]) * 3600 + int(m[2]) * 60 + float(m[3]) - at)
            at = None
        if 'the train is seen through' in l or 'the train is solid again' in l:
            print('odd: TRAIN', l.strip()[-90:])
    if out or at:
        print('odd: TRAIN stood for its way being taken:', ', '.join('%.1f s' % s for s in out), '(and once to the end)' if at else '')


def taken(path):
    """a man grabbed while he holds a weapon: does 2011 take it off him (SYM: act 15490, the grabber takes it)? Only what the log shows"""
    last, n, stuck = {}, 0, collections.Counter()
    for l in open(path, encoding='utf-8', errors='replace'):
        m = re.match(r'u (\d+) i=(\d) .*?act=(\d+).*? weapon=(-?\d+) pose=(\w+)', l)
        if not m:
            continue
        i, act, w = m[2], m[3], int(m[4])
        if act != last.get(i, ('',))[0] and (act == '12100' or 12200 <= int(act) <= 12231):
            stuck[act] += 1                                    # (stuck to an object, or the room's throw 12225: no SYM room should start them)
        old = last.get(i)
        if old and (act == '15490' != old[0] or (old[1] >= 0 > w and m[5] in ('pairdriven', 'pairdrive', 'hit'))):
            n += 1
            if n <= 20:
                print(f'odd: WEAPON u {m[1]}: man {i} act {old[0]} -> {act} ({m[5]}), his weapon {old[1]} -> {w}; the others {[(k, v) for k, v in last.items() if k != i]}')
        last[i] = (act, w)
    print('odd: STUCK acts (12100, 12200-12231):', f'FLAG, tell SYM Main: {dict(stuck)}' if stuck else 'none')
    print(f'odd: WEAPON: {n} times a weapon left a man hit or grabbed, or act 15490')


def specials(path):
    """NB11 (1d7d8db0, the build after m4): when the computer's man may use his special, and whether 2011 takes it up. Counted from the update log only"""
    may, does, stock, near, men, first = [], [], {}, collections.Counter(), {}, None
    for l in open(path, encoding='utf-8', errors='replace'):
        w = l.split(' ', 2)
        if w[0] == 'u':
            m = re.match(r'u (\d+) i=(\d) .*?act=(\d+).*? pos=([-0-9.]+),[-0-9.]+,([-0-9.]+) .*? pose=(\w+)', l)
            if m:
                first = int(m[1]) if first is None else first
                i = int(m[2])
                men[i] = (float(m[4]), float(m[5]), m[6])
                if stock.get(i) and any(k != i and math.dist(o[:2], men[i][:2]) < 20 and o[2] in ('stance', 'idle', 'walk') for k, o in men.items()):
                    near[i] += 1                                       # (one in stock, a man on his feet beside him)
        elif w[0] == 'note' and len(w) > 2:
            m = re.match(r'sym: fighter (\d) may use his special: (\d+) in stock, fighter (\d) worn (\d) of 2, in act (\d+), ([0-9.]+) away', w[2])
            if m:
                may.append((int(w[1]), int(m[1]), int(m[5]), float(m[6])))
            m = re.match(r'meter: fighter (\d) does a special in act (\d+)', w[2])
            if m:
                does.append((int(w[1]), int(m[1]), int(m[2])))
            m = re.match(r'meter: fighter (\d).*?(\d+)(?: left)? in stock', w[2])
            if m:
                stock[int(m[1])] = int(m[2])
    if not may and not does and not near:
        return
    com = {i for _, i, _, _ in may}
    took = [(f, i) for f, i, _, _ in may if any(i == k and 0 <= g - f <= 75 for g, k, _ in does)]
    print(f'odd: SPECIAL: {len(may)} x may use, {len(took)} followed by a special within 75 updates; specials in all: {does}')
    print(f'odd: SPECIAL: updates with one in stock beside a man on his feet: {dict(near)} (by fighter; the computer may use none of them)')
    for f, i, act, away in may[:30]:
        old = [g for g, k, _ in does if k == i and g < f]
        early = ' EARLIER THAN 1500 updates' if f - first < 1500 else ''
        print(f'odd: SPECIAL u {f} ({f - first} from the start): fighter {i}, the other in act {act}, {away} away' + (f', {f - old[-1]} after his last special' if old else '') + early)
    for g, k, act in does:
        if k in com and not any(k == i and 0 <= g - f <= 75 for f, i, _, _ in may):
            print(f'odd: SPECIAL u {g}: fighter {k} does one (act {act}) without a "may use" in the 75 updates before: FAULT')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('test', nargs='?')
    ap.add_argument('name', nargs='?')
    ap.add_argument('--mods')
    ap.add_argument('--exe')
    ap.add_argument('--odd')
    ap.add_argument('--tests', default='realmatch.txt')
    a = ap.parse_args()
    if a.odd:
        return odd(a.odd)
    tests = os.path.join(HERE, 'tests', a.tests)
    import symtest
    t, _ = symtest.load(tests, a.test)
    # (Main, 26 Dec: 'win and its ending shown, aid before the cover' is a kind of its own; it is said in every result. On exe_m9 and older the aid never lets go)
    worn = re.fullmatch(r'(gate|bike)\d+worn', a.test) and re.fullmatch(re.escape(EASY) + r';SVR2011_TEST_SYM_HURT=1,\d+', t['env']) and not t['park']
    if worn:
        print('AID BEFORE THE COVER (SVR2011_TEST_SYM_HURT=1,<seconds>: the opponent kept at no health till then): a win here is never an unaided win', flush=True)
    assert a.test not in PLANS and not re.match('gate|soak|tour|cover|moves|dive', a.test) or a.test.endswith('idle') or worn or t['env'] in ('', None, [], {}, EASY) and not t['park'], 'a real match has no aid'
    if a.test.endswith('idle'):
        print('AID ONLY: the opponent is held (SVR2011_TEST_HCTP_IDLE1), this shows rooms and ways, no match')
    SECS[a.test] = t['secs']
    if re.match('gate|soak|tour', a.test):
        os.environ.setdefault('SYM_STATE_EVERY', '1200')
    route(t)
    if a.test.startswith('tour'):
        os.environ['SYM_SHOT_EVERY'] = '60'                    # (it takes its own)
    os.environ['SYM_PLAYER'] = '1'                             # (watchdog.py: this script's man has to move)
    gone = threading.Event()
    threading.Thread(target=drive, args=(a.name, os.path.join(a.mods, t['room']).replace('\\', '/'), a.test, gone), daemon=True).start()
    code = subprocess.run([sys.executable, os.path.join(HERE, 'symtest.py'), tests, a.test, a.name, '--mods', a.mods, '--exe', a.exe]).returncode
    gone.set()
    if not played_on.is_set():
        print('NO PLAYER: he never played, the game shows nothing of the test')
        code = code or 6
    if a.test.startswith('gate'):       # (symtest.py's PASS only says that the game ran)
        left = [k for k in ('loss', 'rematch', 'win', 'quit') if k not in gate_ok and not (k == 'loss' and a.test in SOFT)]
        print(f'==== {a.name}: the gate: ' + ('PASS' if not left else 'NOT PASSED, not shown: ' + ', '.join(left)))
    if os.path.exists(f'{RUNS}/{a.name}/hctp_updates.log'):
        taken(f'{RUNS}/{a.name}/hctp_updates.log')
        specials(f'{RUNS}/{a.name}/hctp_updates.log')
        waits(f'{RUNS}/{a.name}/game.log')
        props = os.path.join(a.mods, t['room'], 'hctp.txt')
        odd(f'{RUNS}/{a.name}', props if t['room'] in ('sym126', 'symkcar') else None)
    return code


if __name__ == '__main__':
    sys.exit(main())
