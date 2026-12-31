"""trip_ride.py <run> - the rows E1 to E8 of docs/BACKSTAGE_ACCESS.md: a ring match with a trip into SYM's nine rooms; realmatch.py's man walks the rooms by the pad.
Started by hctp-baseline's ba.ps1 (-Drive), which has the game and the test switches. The run's name says what he does: tm22_e2.., e3.., e4.., e6.., e8..
Times from the arrival on, exe_m22: Plaza about 1000 to 1300 updates, Station 3700 to 4000 (he runs past corners and turns back), aboard not before 5400: BACK 7000 or more.
The trip begins in the Corridor (120) and the set has nine rooms: no Times Square (the train brings back whom it took along) and no Plaza B (E5 can't be played)."""
import glob
import math
import os
import re
import subprocess
import sys
import time

sys.path[:0] = [os.path.dirname(os.path.abspath(__file__))]
os.environ.setdefault('SYM_USE', 'A')      # (doors and things: tm22_e2b stood at the door with Y)
import realmatch as R  # noqa: E402
import pathcheck  # noqa: E402
from wholelog import open  # noqa: E402,A004

WINTER = 'winter' in ''.join(sys.argv[1:2])     # (SYM WINTER, NB66: it begins in the Winter Plaza 134, the train goes to 136; no 122, no 124)
FIRST, SQUARE = (134, 136) if WINTER else (120, 124)
SET = os.environ.get('SYM_TRIP_SET', 'E:/SvR2011 Work/sym/mods_12').rstrip('/') + '/'


class Tripper(R.Man):
    def text(self):
        return open(self.log, encoding='utf-8', errors='replace').read()

    def back_at_ring(self):
        return 'men back on the stage' in self.text()[self.born:]

    def over(self):
        return self.back_at_ring() or super().over()

    def gate(self, x, z, dx, dz, sec=60, y=None):
        """realmatch's, but by the room he is in: the log's line comes later than 1.5 s when he has to walk to the door (tm22_e4 lost a minute)"""
        r, t0 = self.me().get('room'), time.time()
        while time.time() - t0 < sec and not self.over():
            if self.goto(x - 8 * dx, z - 8 * dz, y, tol=4, sec=15, run=True, quiet=True):
                self.stick(dx, dz, 120, '-', 0.6)
                self.press(R.USE)
                if self.wait(2.5, lambda: self.me().get('room') != r or str(self.me().get('act')).startswith('129')):
                    self.wait(8, lambda: self.me().get('room') != r)
                    self.wait(2.5)
            if self.me().get('room') != r:
                return True
        return False

    def way(self, *rooms):
        """from the room he is in to the next ones, by the gates"""
        doors = pathcheck.doors(self.mod)[0]
        for b in rooms:
            r = self.me().get('room')
            n = next((k for k, d in sorted(doors.items()) if k < 1000 and d[0] == r and d[1] in doors and doors[d[1]][0] == b), None)
            if n is None:
                print(f'{self.frame} TRIP no gate from {r} to {b}', flush=True)
                return False
            if r == 123:
                self.off_train()
            (x, y, z), a = doors[n][2:4]
            d = math.hypot(x - a[0], z - a[1]) or 1
            ok = self.gate(x, z, (x - a[0]) / d, (z - a[1]) / d, 70, y)
            self.wait(1.5)
            self.shot(f'in{b}')
            print(f'{self.frame} TRIP gate {n} to {b}: {ok}; {self.tell(0)} | {self.tell(1)}', flush=True)
            if self.me().get('room') != b:
                return False
        return True

    def off_train(self, sec=60):
        """out of the train he came in: tm23_e7citypinned2 walked for the gate, was still in the doorway when it left and rode back to 124"""
        t0 = time.time()
        while self.me().get('room') == 123 and self.me()['pos'][0] < 100 and time.time() - t0 < sec and not self.over():
            p = self.me()['pos']
            if p[0] < 88 and abs(p[2] + 403) > 3:                   # (first to the door at z -403: tm24_e7citypinned pushed 23 s against the wagon's wall at z -417 to -447)
                self.push(0, -403 - p[2], min(0.8, abs(p[2] + 403) / 18 + 0.1))
            else:
                self.push(1, 0, 0.6)
            self.wait(0.1)
        if time.time() - t0 > 1:
            print(f'{self.frame} TRIP off the train after {time.time() - t0:.0f} s; {self.tell(0)} | {self.tell(1)}', flush=True)

    def take(self, room, names):
        """the first of these weapons he gets hold of -> its name. (The places from the world's own file: a single room's folder may be a light row, a manifest alone)"""
        arms, r = [], 0
        for w in (l.split() for l in open(self.mod + '/hctp.txt', encoding='utf-8')):
            r = int(w[1]) if w[:1] == ['room'] else r
            if w[:1] == ['spawn'] and r == room:
                arms.append((w[1], *map(float, w[2:5])))
        for name, x, y, z, *_ in () if self.over() else sorted((w for w in arms if not names or w[0] in names), key=lambda w: math.dist((w[1], w[3]), self.me()['pos'][::2])):
            self.goto(x, z, y, tol=2.5, sec=15, quiet=True)
            self.press('A')
            self.wait(2, self.held)
            print(f'{self.frame} TRIP weapon {name}: {"in his hand" if self.held() else "NOT PICKED UP"}; {self.tell(0)}', flush=True)
            if self.held():
                self.shot('has_' + name)
                return name
        return None

    def e2(self):
        """the Locker Room's table: picked up, set up, the other man whipped at it"""
        if not self.way(133):
            return
        if 'off' in self.name:
            self.wait(3)
            return self.shot('no_table')
        if 'lets' in self.name or 'wall' in self.name:
            return self.lets()
        if not self.take(133, ('5',)):                              # (the table; 88 is the kendo stick: tm22_e2c)
            return self.shot('table_not_taken')
        for k, b in enumerate(('B', 'A', 'X')):
            self.press(b)
            for i in range(3):
                self.wait(0.6)
                self.shot(f'table_{b}{i}')
            print(f'{self.frame} TRIP table, {b}: {self.tell(0)}', flush=True)
            if not self.held():
                break
        self.beat(15)
        self.shot('after')
        self.wait(20, self.over)
        self.shot('later')

    def lets(self):
        """NB47: the Locker Room's table let go with B (e2lets: on the open floor, twice; e2wall: close to the wall behind him); its deepest y afterwards"""
        for k in range(2):
            if not self.take(133, ('5',)):
                return self.shot('table_not_taken')
            slot = int(self.me()['weapon'])
            if 'wall' in self.name:
                self.goto(160, -440, 0, tol=3, sec=15, quiet=True)
                self.push(0, -1, 1.2)
            n0 = self.frame
            self.press('B')
            for i in range(4):
                self.wait(0.6)
                self.shot(f'let{k}_{i}')
            self.wait(3)
            t = [l for l in open(self.ulog, encoding='utf-8', errors='replace') if l.startswith('w ') and f' slot={slot} ' in l and int(l.split()[1]) > n0 and ' holder=-1 ' in l]
            y = [tuple(map(float, re.search(r' body=([-\d.]+),([-\d.]+),([-\d.]+)', l).groups())) for l in t]
            print(f'{self.frame} TRIP table let go {k}, slot {slot}: ' + (f'deepest y {max(q[1] for q in y):.1f}, now at {y[-1]}' if y else f'held {self.held()}, never loose in the log'), flush=True)
            if not y or max(q[1] for q in y) > 5 or 'wall' in self.name:
                break
        self.wait(20, self.over)
        self.shot('later')

    def armed_run(self, room, what, slow=False):
        """NB50: with the weapon in his hands at the stage front of 125 (from z -385 toward -z; slow: at walking pace, 12501 on m23) or the side of car 102 in 126 (from (198, -330)): 15180 and up, or not"""
        x, z, y = (125, -385, 0) if room == 125 else (198, -328, 0)
        for k in range(2):
            self.goto(x, z, y, tol=2, sec=25, quiet=True)
            self.wait(0.6)
            n0 = self.frame
            self.push(0, -1, 2.5 if slow else 1.2, '-' if slow else 'LB')
            self.wait(0.4)
            self.shot(f'{what}_up{k}')
            self.wait(2.5)
            self.shot(f'{what}_top{k}')
            t = [l.strip() for l in open(self.ulog, encoding='utf-8', errors='replace') if l.startswith('note ') and int(l.split()[1]) >= n0 and re.search(r'fighter 0', l) and re.search(r'climb|15180|12501|goes up with', l)]
            print(f'{self.frame} TRIP armed run {what} {k}: held {self.held()}; {self.tell(0)}\n      ' + '\n      '.join(t[:6]), flush=True)
            if any(('12501' if slow else '15180') in l for l in t):
                self.press('X')
                self.wait(0.4)
                self.shot(f'{what}_blow{k}')
                return True
        return False

    def restart_match(self):
        """at the ring after the trip: RESTART MATCH from the pause menu (realmatch's presses), then who stands where for 40 s"""
        n0 = len(self.text())
        self.press('START', 150)
        time.sleep(1.5)
        self.shot('pause')
        for b in ('DOWN', 'A', 'LEFT', 'A'):
            self.press(b, 150)
            time.sleep(1.2)
        self.shot('restart_asked')
        t0 = time.time()
        while time.time() - t0 < 60 and 'replay recorder recording' not in self.text()[n0:]:
            time.sleep(0.5)
        ok = 'replay recorder recording' in self.text()[n0:]
        print(f'RESTART {"begun" if ok else "NOT SHOWN"} after {time.time() - t0:.0f} s', flush=True)
        for i in range(5):
            time.sleep(8)
            self.shot(f'anew{i}')

    def station(self):
        return self.way(123) if WINTER else self.way(122, 123)

    def aboard(self, k):
        self.goto(118, -403, -9.8, tol=4, sec=15, quiet=True)         # (clear of the edge: tm22_e4e stood in its way)
        self.read = len(self.text())                                    # (doors that open from now on, not those of the train before)
        if not self.until("the train's doors are open", 90):
            return False
        for _ in range(8):                                              # (with somebody in the doorway he needs more than one push)
            if self.me()['pos'][0] > 96:
                self.goto(104, -403, -9.8, tol=3, sec=3, quiet=True)
            self.push(-1, 0, 1.0)
            if self.me()['pos'][0] < 84:                            # (nearer the door he holds it open: tm23_e7citypinned stood at 88.6 for 76 s)
                break
        self.shot(f'aboard{k}')
        print(f'{self.frame} TRIP {"ABOARD" if self.me()["pos"][0] < 86 else "NOT ABOARD"} {k}; {self.tell(0)} | {self.tell(1)}', flush=True)
        return self.me()['pos'][0] < 86

    def e3(self):
        """two weapons: one left lying in the train, one carried aboard and put down there; then out and picked up again"""
        if not self.station():
            return
        for k in range(2):
            w = self.take(123, ())
            if not w or not self.aboard(k):
                break
            if k == 0:                                             # (put down in the train, he gets out again)
                self.press('A')
                self.wait(1)
                self.goto(78, -403, -9.8, tol=1.5, sec=2, quiet=True)
                self.push(1, 0, 1.5)
                print(f'{self.frame} TRIP weapon 0 left aboard; {self.tell(0)}', flush=True)
                self.until('the train leaves', 40)
                self.wait(1.5)
                self.shot('left_alone')
                self.until('the train comes again', 60)
                self.wait(5)
                self.shot('came_back')
            else:
                self.until('the train leaves', 40)
                self.press('A')
                for i in range(4):
                    self.wait(1.2)
                    self.shot(f'ride{i}')
        self.until("the train's doors are open", 90)
        self.shot('end')
        print(f'{self.frame} TRIP end: {self.tell(0)} | {self.tell(1)}', flush=True)

    def e5(self):
        """the user's fault 14 (28 Dec, m25): "people teleport inside it": throws aboard while the train stands, shuts and rides; the update log has both men's
        places, a picture every half second of the first two throws only. FREE=1: the other has to come aboard by himself"""
        if not self.station():
            return
        done = 0
        for k in range(3):
            t0 = time.time()                                       # (both by the doors before he goes in, else he rides alone)
            while time.time() - t0 < 25 and not self.over() and math.dist(self.me()['pos'], self.s[1]['pos']) > 25:
                self.wait(0.5)
            if self.over() or not self.aboard(k):
                break
            t0 = time.time()
            while time.time() - t0 < 60 and not self.over() and self.me().get('room') == 123:
                p, q = self.me()['pos'], self.s[1]['pos']
                d = math.dist(p, q)
                if q[0] < 90 and d < 14:
                    x, y = ((0, 32767), (32767, 0), (0, -32768), (-32768, 0))[done % 4]
                    self.push(q[0] - p[0], q[2] - p[2], 0.1)
                    self.send('stick R 0 32767 90', 'wait 500', f'stick R {x} {y} 120')
                    done += 1
                    print(f'{self.frame} TRAIN MOVE {done}: {self.tell(0)} | {self.tell(1)}', flush=True)
                    for i in range(6 if done <= 2 else 0):
                        self.wait(0.5)
                        self.shot(f'move{done}_{i}')
                    self.wait(3)
                elif q[0] < 90:
                    self.push(q[0] - p[0], q[2] - p[2], 0.15)
                else:
                    self.wait(0.3)
                if 'the train stands, its doors open' in self.text()[self.read:]:
                    self.read = len(self.text())
                    if time.time() - t0 > 15:
                        break
            self.off_train()
        print(f'{self.frame} TRAIN MOVES asked for: {done}; {self.tell(0)} | {self.tell(1)}', flush=True)

    def e4(self):
        """shut in on the train again and again, a weapon with him, until the test switch asks for the way back while he is; the second trip follows by GO's gate"""
        if not self.station():
            return
        self.take(123, ())
        for k in range(4):
            if self.over():
                break
            if not self.aboard(k):
                continue
            self.until('the train leaves', 40)
            self.wait(1)
            self.shot(f'away{k}')
            t0 = time.time()
            while time.time() - t0 < 50 and not self.back_at_ring() and self.me().get('room') == 123 and 'the train stands, its doors open' not in self.text()[self.read:]:
                self.wait(0.5)
            print(f'{self.frame} TRIP ride {k} over: {"AT THE RING" if self.back_at_ring() else "in room " + str(self.me().get("room"))}; {self.tell(0)}', flush=True)
            if not self.back_at_ring() and self.me().get('room') == 124:       # (the New York world: the train goes on to Times Square)
                self.wait(3)
                self.shot('times_square')
                break

    e1 = e4

    def rematch_match(self):
        """after the match's end at the ring: REMATCH from the menu (HIGHLIGHTS / REMATCH / EXIT, the mark on EXIT), out of the ring, a second trip by his own Y"""
        n0 = len(self.text())
        time.sleep(9)
        self.shot('menu')
        for b in ('UP', 'A'):
            self.press(b, 150)
            time.sleep(1.2)
        self.shot('rematch_asked')
        t0 = time.time()
        while time.time() - t0 < 90 and 'replay recorder recording' not in self.text()[n0:]:
            time.sleep(0.5)
        ok = 'replay recorder recording' in self.text()[n0:]
        print(f'REMATCH {"begun" if ok else "NOT SHOWN"} after {time.time() - t0:.0f} s', flush=True)
        if not ok:
            return
        self.born = len(self.text())
        time.sleep(6)
        self.shot('anew')
        for k in range(8):                                          # (out on the ramp's side: LB at the ropes, as ring_pin's RING OUT)
            p = self.ring_place()
            if p and p[1] > -10.5:
                break
            super(R.Man, self).stick(0, 1, 1600)                     # (at a first bell the camera looks along +z, as in second_trip)
            time.sleep(0.9)
            for _ in range(3):
                self.press('LB')
                time.sleep(0.25)
            time.sleep(1.5)
        print(f'REMATCH out of the ring: {self.ring_place()}', flush=True)
        if self.second_trip(120, FIRST):
            self.wait(3)
            print(f'REMATCH second trip: {self.tell(0)} | {self.tell(1)}', flush=True)

    def ring_place(self):
        m = re.findall(r'pos: person 0 motion \d+ \+\d+ base \((\S+), (\S+), (\S+)\)', self.text()[-60000:])
        return tuple(map(float, m[-1])) if m else None

    def second_trip(self, sec=100, room=FIRST, down=0):
        """through the gate at the top of the stage (0, 287; 10 around it) with Y. His place comes from the game's log (SVR2011_TEST_POS_LOG=1000000,
        SVR2011_LOG_DIRECT=1: the update log sleeps at the ring); the ring's camera looks along +z up the ramp (tm23_e4b: learning the turn from his way failed, the blows moved him)"""
        def at():
            m = re.findall(r'pos: person 0 motion \d+ \+\d+ base \((\S+), \S+, (\S+)\)', self.text()[-60000:])
            return (float(m[-1][0]), float(m[-1][1])) if m else None
        n0, turn, t0, y = len(self.text()), math.pi, time.time(), 0
        time.sleep(5)                                              # (the gate asks again 300 updates after an arrival)
        while time.time() - t0 < sec:
            if (k := self.text().find(f'men to room {room}', n0)) >= 0:
                time.sleep(4)
                self.moved, self.born = time.time(), len(self.text())
                self.shot('second_trip')
                print(f'SECOND TRIP after {time.time() - t0:.0f} s: {self.text()[k - 40:k + 120].splitlines()[0]}', flush=True)
                return True
            self.moved = time.time()                               # (the update log stands still here: no 'match over')
            p = at()
            if not p:
                return print('SECOND TRIP: no "pos:" line in the log, SVR2011_TEST_POS_LOG missing', flush=True)
            if down and (p[1] < down + 6 or time.time() - t0 > 20):  # (first a way down the ramp, so that he comes up it by foot)
                print(f'SECOND TRIP: down the ramp to {p}, now up', flush=True)
                down = 0
            if not down and abs(p[0]) < 8 and abs(p[1] - 287) < 8.5:
                y += 1
                self.press('Y')
                time.sleep(0.8)
                continue
            want = math.atan2(0 - p[0], (down or 286) - p[1])
            a = want - turn
            far = math.hypot(p[0], (down or 286) - p[1]) > 15
            super(R.Man, self).stick(math.sin(a), math.cos(a), 250, 'LB' if far else '-', 1.0 if far else 0.6)
            time.sleep(0.35)
        print(f'SECOND TRIP: not taken in {sec} s, {y} times Y, he is at {at()}', flush=True)
        self.shot('no_second_trip')
        return False

    def ring_pin(self, sec=170):
        """NB48's end (a name with 'pin'): from the stage down the ramp and into the ring; 'pinned' in the name: there he does nothing more, the
        computer beats him and covers him (tm23_e7citypin: 14 strikes in 170 s felled nobody), else blows until the other lies, B on him.
        Places and motions from the "pos:" lines (both men); the pictures and the match's end say whether anybody counts"""
        def at(n):
            m = re.findall(rf'pos: person {n} motion (\d+) \+\d+ base \((\S+), (\S+), (\S+)\)', self.text()[-90000:])
            return (int(m[-1][0]), *map(float, m[-1][1:])) if m else None
        def push(dx, dz, ms, btn='-', mag=1.0):                     # (by the camera of the last second: it goes round to the ring's left side, tm23_e7citypinned)
            look = math.pi
            for t in sorted(glob.glob(self.run + '/matches/*/trail.txt'), key=os.path.getmtime)[-1:]:
                m = re.findall(r'\| 0 (\S+) \S+ (\S+) \d+ .*\| cam .* eye (\S+) \S+ (\S+)', open(t, encoding='utf-8', errors='replace').read())
                if m:
                    x, z, ex, ez = map(float, m[-1])
                    look = math.pi + (math.atan2(x - ex, z - ez) if math.hypot(x - ex, z - ez) > 15 else 0)
            a = math.atan2(dx, dz) - look
            super(R.Man, self).stick(math.sin(a), math.cos(a), ms, btn, mag)
        t0, tries, covers, said = time.time(), 0, 0, None
        self.count_shots = 0
        ins, outs, was_out = 0, 0, False
        hold, count = 'hold' in self.name, 'count' in self.name     # (hold: a submission hold, RS, on the man his finisher felled - with SVR2011_TEST_MOMENTUM=255;
        #                                                              count: he stays outside at the ramp's foot until he is counted out)
        while time.time() - t0 < sec and 'match end: step' not in self.text()[-200000:]:
            self.moved = time.time()
            p, q = at(0), at(1)
            if not p or not q:
                return print('RING PIN: no "pos:" lines, SVR2011_TEST_POS_LOG missing', flush=True)
            inside = [abs(m[1]) < 36 and abs(m[3]) < 36 and m[2] < -10.5 for m in (p, q)]
            if inside != said:
                said = inside
                print(f'RING PIN {time.time() - t0:.0f} s: in the ring {inside}, he {p}, the other {q}', flush=True)
            if count and p[3] <= 80 and not inside[0]:
                covers += 1
                if covers % 4 == 1 and covers < 200:
                    self.shot(f'outside{covers // 4}')
                    print(f'RING COUNT {time.time() - t0:.0f} s: he {p}, the other {q}', flush=True)
                time.sleep(1)
                continue
            if not inside[0]:
                if p[3] > 62:                                       # (down the ramp's middle)
                    push(-p[1] if abs(p[1]) > 4 else 0, -20, 350, 'LB' if p[3] > 100 else '-')
                    time.sleep(0.38)
                else:                                               # (at the apron)
                    # LB takes him in (716, 164), but only close to the apron and with the stick held toward the ring
                    # (four games, within 41 of the middle: held 2 of 5, let go 0 of 12); A reaches for a weapon under the ring (15471, tm24_e7citypinned:
                    # two LB at z 47 and 45, then A, and he was counted out)
                    tries += 1
                    push(-p[1] if abs(p[1]) > 20 else 0, -20, 1300)
                    time.sleep(0.45)
                    for _ in range(3):
                        self.press('LB')
                        time.sleep(0.25)
                    p = at(0) or p
                    print(f'RING PIN {time.time() - t0:.0f} s: LB at the apron, he {p}', flush=True)
                    time.sleep(1.4)
                continue
            if outs < 6 and ins < 3 and 'pinned' in self.name and '_e0' in self.name:       # (the short match: in and out again, up to three times, then he waits for the cover)
                if not outs or was_out:
                    ins, was_out = ins + 1, False
                    print(f'RING IN {ins} after {time.time() - t0:.0f} s, {tries} tries so far; he {p}', flush=True)
                    self.shot(f'in{ins}')
                    if ins == 3:
                        continue
                outs += 1
                push(0, 20, 1600)
                time.sleep(0.9)
                for _ in range(3):
                    self.press('LB')
                    time.sleep(0.25)
                time.sleep(1.5)
                q = at(0)
                was_out = bool(q) and q[2] > -10.5
                print(f'RING OUT {outs}: {was_out}; he {q}', flush=True)
                continue
            if p[0] in range(1300, 1400) and 'pinned' not in self.name and self.count_shots < 40:   # (a cover, the computer's too: tm24_e7citypinfin was
                self.count_shots += 1                               #  won by one, and there is no picture of it)
                self.shot(f'count{self.count_shots}')
                time.sleep(0.7)
                continue
            if 'pinned' in self.name:                               # (a picture every second he lies)
                if 400 <= p[0] < 500 or p[0] in range(1300, 1400) or p[0] in range(21000, 21500):
                    covers += 1
                    if covers <= 60:
                        self.shot(f'lies{covers}')
                        print(f'RING PIN {time.time() - t0:.0f} s: he {p}, the other {q}', flush=True)
                    time.sleep(0.8)
                time.sleep(0.2)
                continue
            d = math.hypot(q[1] - p[1], q[3] - p[3])
            lies = 440 <= q[0] < 485
            if not inside[1]:
                push(-p[1], -p[3], 200, '-', 0.6)
                time.sleep(0.5)
            elif d > (6 if lies else 8):
                push(q[1] - p[1], q[3] - p[3], 180)
                time.sleep(0.2)
            elif lies:
                covers += 1
                self.press('RS' if hold else 'B')
                time.sleep(0.8)
                self.shot(f'cover{covers}')
                print(f'RING PIN: {"RS" if hold else "B"} on him, {covers}; he {at(0)}, the other {at(1)}', flush=True)
                time.sleep(2.2)
                self.shot(f'cover{covers}b')
            else:
                push(q[1] - p[1], q[3] - p[3], 90)
                tries += 1
                if 'fin' in self.name and tries % 3 != 1:           # (an ordinary throw does for a cover: lock-up with the right stick, then a direction - realmatch's way;
                    #                                                 the computer itself took holds instead of covers, tm24_e0pinned, tm24_e7citypinned4)
                    x, y = ((0, 32767), (32767, 0), (0, -32768), (-32768, 0))[tries // 3 % 4]
                    self.send('stick R 0 32767 90', 'wait 500', f'stick R {x} {y} 120')
                    time.sleep(1.6)
                    continue
                self.press('Y' if hold and tries % 3 == 0 or 'fin' in self.name else 'X')
                time.sleep(0.45)
        ended = 'match end: step' in self.text()[-200000:]
        acts = re.findall(r'(\d\d:\d\d:\d\d)\S* .*motion: person 6 -> (\d+) ', self.text()[self.born:])
        print('RING PIN: the referee\'s acts at the end: ' + ' '.join(f'{t} {n}' for t, n in acts[-40:]), flush=True)
        print(f'RING PIN over: {covers} covers, {"the match ended" if ended else "the match goes on"}', flush=True)
        self.shot('pin_end')

    def stay(self, room, sec=12, arm=True):
        """a weapon in his hand, some blows, then at least sec seconds there; the weapon stays in the room"""
        t0 = time.time()
        if arm and self.take(room, ()):
            for _ in range(3):
                self.press('X')
                self.wait(1.2)
            for _ in range(4):                                      # (tm23_e7citypin: A came in the middle of his third blow, 15121, and the game doesn't take it there)
                if not self.held():
                    break
                self.wait(4, lambda: self.me().get('act') in (20400, 20500))
                self.wait(0.4)
                self.press('A')
                self.wait(1.2)
            print(f'{self.frame} TRIP weapon put down: {not self.held()}; {self.tell(0)}', flush=True)
        self.wait(max(3, sec - (time.time() - t0)))
        self.shot(f'stay{room}')
        print(f'{self.frame} TRIP stayed {time.time() - t0:.0f} s in {room}; {self.tell(0)}', flush=True)

    def e7(self):
        """the New York world (a name with 'city'): Corridor, Plaza, Station, by train to Times Square, The World, and all the way back"""
        if not self.station():
            return
        for k in range(3):
            if self.aboard(k) and self.wait(75, lambda: self.me().get('room') == SQUARE or self.over()):
                break
        self.wait(3)
        self.shot('times_square')
        print(f'{self.frame} TRIP by train to {self.me().get("room")}; {self.tell(0)} | {self.tell(1)}', flush=True)
        if self.me().get('room') == SQUARE:
            back = (SQUARE, 123, 134) if WINTER else (124, 123, 122, 120)
            if 'arun' in self.name:
                ok = self.way(125)
                if ok and self.take(125, ('hctp_chair',)):
                    self.armed_run(125, 'chair')
                    if self.held():
                        self.press('A')                             # (put down, wherever he is)
                        self.wait(2)
                if ok and self.take(125, ('hctp_bat',)):
                    self.armed_run(125, 'bat', slow=True)
                if ok and self.me()['pos'][1] > -6:                 # (still on the floor: up with empty hands, the gate back is on the stage)
                    if self.held():
                        self.press('A')
                        self.wait(2)
                    self.goto(125, -385, 0, tol=3, sec=20, quiet=True)
                    self.push(0, -1, 1.2, 'LB')
                    self.wait(3)
                    print(f'{self.frame} TRIP up with empty hands: {self.me()["pos"][1] < -6}; {self.tell(0)}', flush=True)
                ok = ok and self.way(124, 123, 122, 120)
            elif re.search('mem|pin|hold|count', self.name):             # (the "perf:" line every 5 s has the memory: a while in both rooms, a weapon used)
                self.stay(SQUARE)
                ok = self.way(125)
                if ok:
                    self.stay(125, arm=False)                       # (tm23_e7citypin: the bat lies down on the floor, he found no way up again)
                ok = ok and self.way(*back)
            elif 'winterall' in self.name:                          # (the two rooms the round leaves out: Parking and the Corridor)
                ok = self.way(125, SQUARE, 120, SQUARE, 123, 134, 126, 134)
            else:
                ok = self.way(125, *back)
            print(f'{self.frame} TRIP round: {ok}; {self.tell(0)} | {self.tell(1)}', flush=True)

    def e6(self):
        """the Stock Room's alarm box struck; the way back by the test switch while it rings"""
        if 'stick' in self.name:                                    # (NB50: the kendo stick of 133 carried to Parking, at car 102's side)
            if self.way(133) and self.take(133, ('88',)) and self.way(120, 122, 126):
                self.armed_run(126, 'kendo')
            return
        if not self.way(128, 127):
            return
        back = int(os.environ.get('SVR2011_TEST_BACKSTAGE_BACK', 0))
        for k in range(8):
            if self.over():
                break
            self.goto(138, -448.5, tol=2, sec=8, quiet=True)       # (the box g257_17 at (138, -456))
            if k == 0:
                self.wait(200, lambda: self.over() or self.frame > back + 97 - 420)     # (tm23_e6: 180 before was too late, the arrival is at frame 97)
            self.face(138, -456)
            self.press('X')
            self.wait(1.2)
            if 'the alarm goes' in self.text()[self.born:] or 'the alarm goes' in open(self.ulog, encoding='utf-8', errors='replace').read():
                break
        print(f'{self.frame} TRIP alarm, {self.frame - self.came} updates after the arrival; {self.tell(0)}', flush=True)
        self.shot('alarm')

    def e0(self):
        """nothing in the Corridor: the way into the ring and the match's end alone, 3 minutes (BACK 400; e0pinned, e0hold).
        e0floor: NB51 and NB46, the floor under each bystander and the men's shadows on it, 16 units from each, on the side of the room's middle;
        the picture 'arrived' is the view from the ring side"""
        if 'floor' not in self.name:
            return
        room, seen = 0, 0
        for w in (l.split() for l in open(self.mod + '/hctp.txt', encoding='utf-8')):
            room = int(w[1]) if w[:1] == ['room'] else room
            if room != 120 or w[:1] != ['prop'] or w[3] != 'person' or self.over():
                continue
            x, z = float(w[5]), float(w[7])
            d = math.hypot(125 - x, -390 - z) or 1
            self.goto(x + 16 * (125 - x) / d, z + 16 * (-390 - z) / d, 0, tol=4, sec=20, run=True, quiet=True)
            self.wait(1.2)                                          # (the camera comes after him)
            self.shot('floor_' + w[1])
            far = math.hypot(self.me()['pos'][0] - x, self.me()['pos'][2] - z)
            seen += far < 26
            print(f'{self.frame} FLOOR {w[1]}: he is {far:.0f} from it; {self.tell(0)}', flush=True)
        print(f'{self.frame} FLOOR: beside {seen} of 7 bystanders, LOOK at the pictures', flush=True)

    def e9(self):
        """the way back in the middle of a fight, the computer free (FREE=1): e9a from the Corridor, e9b the Locker Room, e9c the Station, e9d the Stock Room"""
        ways = {'a': (), 'b': (133,), 'c': (122, 123), 'd': (128, 127)}
        self.way(*ways[re.search(r'_e9(\w)', self.name)[1]])
        t0 = time.time()
        while time.time() - t0 < 150 and not self.over():
            q = self.com()['pos']
            if self.me().get('room') == self.com().get('room') and not self.close(12, 5):
                self.goto(q[0], q[2], q[1], tol=9, sec=2, quiet=True)
            self.press('X')
            self.wait(0.6)
        print(f'{self.frame} TRIP the way back came; {self.tell(0)} | {self.tell(1)}', flush=True)

    def plaza(self):
        """doors' P1: SYM PLAZA (CARS) from the ring. The whole road by foot, the near end first (z 0 is the ring's height, he must stay a man of the room there),
        each vehicle taken, driven and left, then back by Y at the kerb. The opponent held (IDLE1=2)"""
        x0 = self.parked(44)[0]
        for name, z, way in (('near', 64, 1), ('far', -580, -1)):
            for k in range(3):
                if self.over() or self.goto(x0 + (30 if way > 0 else -30), z, tol=6, sec=30, run=True, quiet=True):
                    break
            self.push(0, way, 2)
            print(f'{self.frame} PLAZA {name} end: {self.tell(0)}', flush=True)
            self.shot(name)
        for vid in (44, 101, 103):
            if self.over():
                break
            if self.mount(vid, ()):
                self.wait(1.5)
                self.drive_on(f'v{vid}_go', 0, 'A', 2, 1200)
                self.drive_on(f'v{vid}_stop', 0, 'X', 1)
                print(f'{self.frame} PLAZA {vid} off: {self.dismount(vid)}; {self.tell(0)}', flush=True)
                self.wait(1.5)
        self.kerb()

    def armed(self):
        """NB63 and the short trip in one (SYM Main, 29 Dec): Plaza B with a computer man who walks by himself (FREE=1). The can taken, walked and run with across the
        road (the camera looks along it: from the side), let go; the bike; back by Y at the kerb. The computer man's way is read from the update log afterwards (com_way.py)"""
        x, y, z = next(a[1:4] for a in self.arms() if a[0] == 'hctp_can')
        done = set()
        for go in range(5):
            if self.over() or len(done) == 2:
                break
            if not self.held():
                self.goto(x, z, y, tol=2.5, sec=20, quiet=True)
                for _ in range(4):
                    self.press('A')
                    if self.wait(1.5, self.held) or self.held():
                        break
                    self.stick(x - self.me()['pos'][0], z - self.me()['pos'][2], 90, '-', 0.5)
                if not self.held():
                    print(f'{self.frame} ARMED try {go}: the can NOT PICKED UP; {self.tell(0)}', flush=True)
                    continue
                self.wait(1)
            for word, btn, n, ms in (('walk', '-', 6, 260), ('run', 'LB', 6, 260)):
                if word in done or not self.held():
                    continue
                p = self.me()['pos']
                way = 1 if p[0] < 505 else -1                      # (towards the wider side of the road)
                f0 = self.frame
                self.stick(way, 0, 700, btn)
                for k in range(n):
                    self.stick(way, 0, ms, btn)
                    self.shot(f'{word}{go}_{k}')
                q = self.me()['pos']
                far, held = math.hypot(q[0] - p[0], q[2] - p[2]), self.held()
                print(f'{self.frame} ARMED {word}, try {go}, from update {f0}: went {far:.1f}, still in the hand {held}; {self.tell(0)}', flush=True)
                if held and far > 12:
                    done.add(word)
                self.wait(0.6)
        print(f'{self.frame} ARMED shown: {sorted(done) or "NOTHING"}', flush=True)
        if self.held():
            self.press('B')
            self.wait(1.5)
        if not self.over() and self.mount(44, ()):
            self.wait(1)
            self.drive_on('v44_go', 0, 'A', 1, 1200)
            self.drive_on('v44_stop', 0, 'X', 1)
            print(f'{self.frame} PLAZA 44 off: {self.dismount(44)}; {self.tell(0)}', flush=True)
            self.wait(1)
        self.kerb()

    def walk(self):
        """the computer man's halts (Main, 29 Dec): 150 s of about() in Plaza B, the same steps as before in the ring; then back by Y"""
        about(self.run_, self.send, 150, self.over)
        print(f'{self.frame} WALK over; {self.tell(0)} | {self.tell(1)}', flush=True)
        if not self.over():
            self.kerb()

    def kerb(self):
        """back by Y at the kerb (412, -468). In short steps: tm28_plaza's running man circled the spot, pressed Y 38 off it, and the test's timer took them back"""
        for k in range(4):
            t0 = time.time()
            while not self.over() and time.time() - t0 < 25:
                q = self.me()['pos']
                dx, dz = 412 - q[0], -468 - q[2]
                d = math.hypot(dx, dz)
                if d < 9:
                    break
                self.stick(dx, dz, 700 if d > 40 else 300 if d > 20 else 150, '-', 1.0 if d > 40 else 0.6)
                self.wait(0.25)
            self.wait(1)
            if not k:
                self.shot('kerb')
            q = self.me()['pos']
            print(f'{self.frame} PLAZA at the kerb, {math.hypot(412 - q[0], -468 - q[2]):.1f} from the spot, Y: {self.tell(0)}', flush=True)
            self.press('Y')
            if self.wait(6, self.back_at_ring):
                break
        said = re.findall(r'backstage access: (fighter -?\d+: BACK TO THE RING.*)', self.text()[self.born:])
        print(f'{self.frame} PLAZA back by Y: {bool(said) and "(test)" not in said[-1]}; the log: {said[-1:]}', flush=True)

    def e8(self):
        """the Corridor: big moves on the fixed cameras' places, pictures all through; then a door scene"""
        n0, k = len(self.text()), 0
        t0 = time.time()
        while time.time() - t0 < 70 and not self.over():
            self.beat(5)
            q = self.com()['pos']
            if self.close(9, 4):
                self.press('RB' if k % 2 else 'A', 200)
                for i in range(5):
                    self.wait(0.6)
                    self.shot(f'move{k}_{i}')
            k += 1
        print(f'{self.frame} TRIP fixed cameras: {len(re.findall("fixcam|fixed camera", self.text()[n0:]))} lines', flush=True)
        self.way(133)


def about(run, send, sec, stop):
    """the player walks about: right, up, left, down, a short stand between, never a blow and nothing picked up. The same in the ring and in a room, by the stick alone.
    Only in a cover (acts 1300-1399) A is held, to get out of it"""
    t0, k, covers, stuck = time.time(), 0, 0, 0
    while time.time() - t0 < sec and not stop():
        with open(run + '/game.log', 'rb') as f:
            f.seek(max(0, os.path.getsize(run + '/game.log') - 40000))
            m = re.findall(rb'pos: person 0 motion (\d+) ', f.read())
        if m and 1300 <= int(m[-1]) < 1400:
            send('press A 500')
            covers += 1
            time.sleep(0.6)
            continue
        if len(m) >= 25 and len(set(m[-25:])) == 1 and not 20400 <= int(m[-1]) < 20600 and not 60 <= int(m[-1]) < 80:
            # (one act for 1.5 s and more: held or down. All four face buttons, fast: a slow A and X, pressed in his own moves too, made a fight of the
            # walk and left him in one hold for over 60 s, 21450, tm32_plazawalkcard, second go)
            send(*[x for b in 'ABXYABXY' for x in (f'press {b} 35', 'wait 20')])
            stuck += 1
            time.sleep(0.45)
            continue
        if m and not 20400 <= int(m[-1]) < 20600 and not 60 <= int(m[-1]) < 80:
            time.sleep(0.2)                                    # (in a move: nothing is pressed)
            continue
        x, y = ((32000, 0), (0, 32000), (-32000, 0), (0, -32000))[k % 4]
        send(f'stick L {x} {y} 900 -')
        k += 1
        time.sleep(1.4)
    print(f'ABOUT: {time.time() - t0:.0f} s, {k} ways, A held in a cover {covers} times, all four buttons {stuck} times', flush=True)


def alone(run):
    """the match's trail (once a second: 'second | person x y z act ..'): a man of ours who stays in one act and on one spot 5 s or more after the way back,
    while no other one is in that act (tm22_e2c: 102). Standing, lying and the waiting partner's acts don't count"""
    t = sorted(glob.glob(run + '/matches/*/trail.txt'))
    rows = [[p.split() for p in l.split(' | ')] for l in open(t[-1], encoding='utf-8', errors='replace') if l[:1].isdigit()] if t else []
    rows = [{int(p[0]): p[1:5] for p in r[1:] if len(p) == 5 and p[0].isdigit()} for r in rows]
    away = [k for k, r in enumerate(rows) if 0 in r and float(r[0][2]) < -150]        # (every room lies past z -150 where the ways lead)
    if not away:
        return print('ALONE: no trip in the trail, not judged', flush=True)
    back, runs = rows[away[-1] + 1:], []
    for i in (0, 1):
        k = 0
        while k < len(back):
            n = k
            while n + 1 < len(back) and i in back[n + 1] and i in back[k] and back[n + 1][i] == back[k][i]:
                n += 1
            act = int(back[k][i][3]) if i in back[k] else 0
            if n - k >= 5 and act not in (20500, 20400, 0) and not any(j != i and v[3] == str(act) for j, v in back[k].items()):
                runs.append(f'person {i} act {act} for {n - k} s from second {away[-1] + 1 + k}')
            k = n + 1
    print(f'ALONE: {len(back)} s after the way back: ' + ('; '.join(runs) + ' - LOOK AT IT' if runs else 'nobody alone in a hold'), flush=True)


def main():
    name = sys.argv[1]
    run = sorted(glob.glob(f'{R.MAIN}/*_{name}'))[-1].replace('\\', '/')
    plan = 'plaza' if 'plaza' in name and not WINTER else re.search(r'_(e\d)', name)[1]
    t0 = time.time()
    said = lambda t: t in open(run + '/game.log', encoding='utf-8', errors='replace').read()  # noqa: E731
    while not said('men to room 138' if plan == 'plaza' else f'men to room {FIRST}'):
        if time.time() - t0 > 700 or said('match end: step 1') or said('they stay at the ring - ') or said('chosen, but not in this match'):         # (GO asks once only: a man in a hold just then, and no trip comes any more)
            return print('never in the room', flush=True)
        time.sleep(0.3)
    time.sleep(3)
    q = subprocess.run(['powershell', '-NoProfile', '-Command', "Get-CimInstance Win32_Process -Filter \"Name='svr2011_dbg.exe'\" | "
                        f"? {{ $_.CommandLine -like '*_{name}\\*' }} | % {{ $_.ProcessId }}"], capture_output=True, text=True).stdout.split()
    g = Tripper(name, SET + ('sym138' if plan == 'plaza' else 'symwinter' if WINTER else 'symcity' if 'city' in name else 'symworld'), run, int(q[0]) if q else 0)
    g.plan, g.secs, g.run_ = plan, 0, run
    try:
        g.wait(10, lambda: 0 in g.s and 1 in g.s)
        g.came, g.read = g.frame, g.born
        print(f'TRIP in room {g.me().get("room")}; {g.tell(0)} | {g.tell(1)}', flush=True)
        g.shot('arrived')
        getattr(g, 'kerb' if 'plazakerb' in name else 'armed' if 'plazaarmed' in name else 'walk' if 'plazawalk' in name else plan)()
        for i, sec in enumerate((0, 2, 6)):                        # (the way back, if it is still to come)
            t0 = time.time()
            while not g.back_at_ring() and time.time() - t0 < 150 and i == 0:
                g.wait(0.5)
            time.sleep(sec + 1)
            g.shot(f'ring{i}')
        print(f'TRIP back at the ring: {g.back_at_ring()}', flush=True)
        t0 = time.time()                                           # (a second trip, where the switches give one)
        time.sleep(15 if plan == 'e9' else 3)
        if name.split('_')[1].startswith('e4b') and g.second_trip():     # (E4's second half: the train starts anew, the weapons at their places)
            g.wait(4)
            g.station()
            print(f'TRIP second time at the Station; {g.tell(0)}', flush=True)
            g.until('the train stands, its doors open', 60)
            g.shot('station_again')
        if 'card' in name and 'walk' not in name:                                         # (Main, 29 Dec: the way in by his own Y at the top of the stage, in a match picked on the card)
            if g.second_trip(150, 138, 225):
                g.wait(3)
                print(f'TRIP in by his own Y: room {g.me().get("room")}; {g.tell(0)} | {g.tell(1)}', flush=True)
                g.kerb()
            else:
                print('TRIP in by his own Y: NOT TAKEN', flush=True)
        if 'restart' in name:
            g.restart_match()
        if re.search('pin|hold|count', name):
            g.ring_pin(300)
        if 'rematch' in name:
            g.rematch_match()
        alone(run)
    except SystemExit as e:
        print('player:', e, flush=True)


if __name__ == '__main__':
    main()
