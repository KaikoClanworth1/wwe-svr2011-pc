"""played.py - drives a match started by played_start.ps1 with the pad only: what a player's hands do.

It reads where the wrestlers are from the per-update log (passive) and writes stick / button steps into the run's
input.txt. It never places, parks, whips by a test switch or changes the game: a result got here is a PLAYED result.
  import played; g = played.Game(); g.goto(x, z); g.face(yaw); g.press('Y'); g.whip_to(x, z) ...
  python played.py where | log [n] | press Y | goto x z [y] | shot name | quit
Stick: right = world -x, up = world -z (state.cpp's 8 ways); yaw y faces (-sin y, -cos y).
"""
import heapq
import json
import math
import os
import re
import ctypes
import subprocess
import sys
import time

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import roomdata as R  # noqa: E402
import ulog  # noqa: E402

WORK = 'E:/SvR2011 Work/hctp'
FEET = {'stance', 'idle', 'walk', 'run'}   # (and 220, the step back into the stance: 'unknown')


class Nav:
    """paths over the room's own collision: cells of STEP with every floor height, no wall within MARGIN"""
    STEP, MARGIN, RISE = 2.0, 4.6, 3.2

    def __init__(self, mod, room):
        m = R.load_mod(mod)
        self.m, self.room = m, room
        mask = R.room_tris(m, room if len(m.rooms) > 1 else None) & np.asarray(m.valid)
        T, N = m.tris[mask], m.normals[mask]
        w = np.abs(N[:, 1]) < 0.5
        self.walls, self.floors = T[w], T[~w]
        self.fmin, self.fmax = self.floors.min(1), self.floors.max(1)
        self.wmin, self.wmax = self.walls.min(1), self.walls.max(1)
        self._h, self._b = {}, {}

    def heights(self, cx, cz):
        k = (cx, cz)
        if k in self._h:
            return self._h[k]
        x, z = cx * self.STEP, cz * self.STEP
        near = (self.fmin[:, 0] <= x) & (self.fmax[:, 0] >= x) & (self.fmin[:, 2] <= z) & (self.fmax[:, 2] >= z)
        out = []
        for t in self.floors[near]:
            (x0, y0, z0), (x1, y1, z1), (x2, y2, z2) = t
            d = (z1 - z2) * (x0 - x2) + (x2 - x1) * (z0 - z2)
            if abs(d) < 1e-9:
                continue
            a = ((z1 - z2) * (x - x2) + (x2 - x1) * (z - z2)) / d
            b = ((z2 - z0) * (x - x2) + (x0 - x2) * (z - z2)) / d
            if a >= -1e-6 and b >= -1e-6 and a + b <= 1 + 1e-6:
                out.append(a * y0 + b * y1 + (1 - a - b) * y2)
        out = sorted(set(round(h, 1) for h in out))
        if not out:
            out = [0.0] if self.room in (30, 31, 32, 33, 34, 35, 36) else []   # (the world floor)
        elif max(out) < -3:
            out.append(0.0)
        self._h[k] = out
        return out

    def blocked(self, cx, cz, h):
        k = (cx, cz, round(h))
        if k in self._b:
            return self._b[k]
        x, z, M = cx * self.STEP, cz * self.STEP, self.MARGIN
        near = ((self.wmin[:, 0] <= x + M) & (self.wmax[:, 0] >= x - M) & (self.wmin[:, 2] <= z + M) &
                (self.wmax[:, 2] >= z - M) & (self.wmin[:, 1] <= h - 3.5) & (self.wmax[:, 1] >= h - 14))
        hit = False
        for t in self.walls[near]:
            for i in range(3):
                a, b = t[i][[0, 2]], t[(i + 1) % 3][[0, 2]]
                d = b - a
                L = float(d @ d)
                s = 0.0 if L < 1e-9 else min(1.0, max(0.0, float((np.array([x, z]) - a) @ d) / L))
                if np.hypot(*(a + s * d - (x, z))) < M:
                    hit = True
                    break
            if hit:
                break
        self._b[k] = hit
        return hit

    def path(self, p, q, tol=3.0):
        """p, q = (x, y, z); -> way points, or None; the end is the reachable cell nearest q (within tol first)"""
        S = self.STEP
        s = (round(p[0] / S), round(p[2] / S))
        hs = self.heights(*s)
        h0 = min(hs, key=lambda h: abs(h - p[1])) if hs else p[1]
        start = (s[0], s[1], round(h0, 1))
        best = (1e9, start)
        dist, prev, heap = {start: 0.0}, {}, [(0.0, start)]
        while heap:
            _, c = heapq.heappop(heap)
            g = dist[c]
            d = math.hypot(c[0] * S - q[0], c[1] * S - q[2]) + 3 * max(0.0, abs(c[2] - q[1]) - 2)
            if d < best[0] - 1e-6:
                best = (d, c)
            if d <= S * 0.75 or len(dist) > 60000:
                break
            for ax in (-1, 0, 1):
                for az in (-1, 0, 1):
                    if not (ax or az):
                        continue
                    n2 = (c[0] + ax, c[1] + az)
                    for h in self.heights(*n2):
                        if abs(h - c[2]) > self.RISE:
                            continue
                        n = (n2[0], n2[1], h)
                        out = abs(n2[0] - s[0]) > 2 or abs(n2[1] - s[1]) > 2
                        if out and self.blocked(n2[0], n2[1], h):
                            continue
                        ng = g + math.hypot(ax, az)
                        if ng < dist.get(n, 1e18):
                            dist[n], prev[n] = ng, c
                            heapq.heappush(heap, (ng + math.hypot(n[0] * S - q[0], n[1] * S - q[2]) / S, n))
        out, c = [], best[1]
        while c in prev:
            out.append((c[0] * S, c[2], c[1] * S))
            c = prev[c]
        return out[::-1], best[0]


class Game:
    def __init__(self, mod=None):
        j = json.load(open(WORK + '/tmp/played.json'))
        self.pid, self.run, self.ulog, self.name = j['pid'], j['run'], j['ulog'], j['name']
        self.mod = mod or {'HCTP BACKSTAGE': 'hctpworld', 'HCTP FOUNTAIN SQUARE': 'hctpfountain'}.get(j['row'], 'hctp36')
        self.inp, self.log = self.run + '/input.txt', self.run + '/game.log'
        self.f = open(self.ulog, encoding='utf-8', errors='replace')
        self.f.seek(max(0, os.path.getsize(self.ulog) - 20000))
        self.f.readline()
        self.moved = time.time()    # (the last time the match clock went on)
        self.tail, self.s, self.frame, self.notes, self.navs = '', {}, 0, [], {}
        self.hist = []      # (frame, slot, state) since the driver began
        self.poll()

    # ---- reading
    def poll(self):
        if os.path.getsize(self.ulog) < self.f.tell():   # (a REMATCH starts the update log anew: from its top, the old match's records gone)
            self.f.close()
            self.f = open(self.ulog, encoding='utf-8', errors='replace')
            self.tail = ''
            self.hist.clear()
            self.notes.clear()
            self.moved = time.time()
        text = self.tail + self.f.read()
        lines = text.split('\n')
        self.tail = lines.pop()
        for ln in lines:
            if ln.startswith('u '):
                u = ulog.parse_u(ln)
                if not u:
                    continue
                d = u if isinstance(u, dict) else u[-1]
                m = re.match(r'u (\d+) i=(\d)', ln)
                i = int(m[2])
                if int(m[1]) != self.frame:
                    self.moved = time.time()
                self.frame = int(m[1])
                self.s[i] = d
                self.hist.append((self.frame, i, d))
            elif ln.startswith('note '):
                w = ln.split(' ', 2)
                self.notes.append((int(w[1]), w[2]))
        if time.time() - self.moved > 12 and self.listed():
            while self.listed():
                time.sleep(5)
            raise SystemExit('played: NOT RUN - Port Control held the game mid-match: repeat it')
        if time.time() - self.moved > 12:
            raise SystemExit(f'played: the match clock stands at {self.frame} - match over, paused or frozen: no more presses')
        return self.s

    def listed(self):
        """Port Control (the user's app) holds this game frozen: wait, never stop or resume it"""
        try:
            return any(l.split('|')[0] == str(self.pid) for l in open('G:/My Programs/Port Control/frozen.txt'))
        except OSError:
            return False

    def me(self):
        self.poll()
        return self.s[0]

    def com(self):
        self.poll()
        return self.s[1]

    def wait(self, sec, cond=None):
        t = time.time()
        while time.time() - t < sec:
            self.poll()
            if cond and cond():
                return True
            time.sleep(0.04)
        return False

    def feet(self, i=0):
        s = self.s[i]
        return s.get('pose') in FEET or s.get('act') in (220, 221, 20400, 53)   # (stepping back into the stance)

    def alive(self):
        # (asked of Windows directly: tasklist searched all programs through WMI at every call, half a core during a match - 26 Dec)
        k = ctypes.WinDLL('kernel32')
        k.OpenProcess.restype = ctypes.c_void_p
        h = k.OpenProcess(0x100000, False, int(self.pid))   # SYNCHRONIZE
        if not h:
            return False
        gone = k.WaitForSingleObject(ctypes.c_void_p(h), 0) == 0
        k.CloseHandle(ctypes.c_void_p(h))
        return not gone

    # ---- the pad
    def send(self, *lines):
        # (the game plays the steps one after another: never more than a moment ahead of it)
        now = time.time()
        self.qend = max(getattr(self, 'qend', 0), now)
        if self.qend - now > 0.12:
            self.wait(self.qend - now - 0.06)
        for ln in lines:
            w = ln.split()
            self.qend += {'press': lambda: float(w[2]) + 120, 'hold': lambda: float(w[2]) + 120, 'stick': lambda: float(w[4]),
                          'trigger': lambda: float(w[3]), 'wait': lambda: float(w[1]), 'shot': lambda: 300}.get(w[0], lambda: 0)() / 1000 + 0.017
        with open(self.inp, 'a', newline='\n') as f:
            f.write('\n'.join(lines) + '\n')

    def stick(self, dx, dz, ms, btn='-', mag=1.0):
        n = math.hypot(dx, dz) or 1.0
        x, y = int(-dx / n * 32767 * mag), int(-dz / n * 32767 * mag)
        self.send(f'stick L {x} {y} {int(ms)} {btn}')

    def press(self, b, ms=120):
        self.send(f'press {b} {ms}')

    def shot(self, name):
        self.send(f'shot {name}')
        print(f'   shot {name} @{self.frame}')

    # ---- moving
    def nav(self, room):
        if room not in self.navs:
            self.navs[room] = Nav(self.mod, room)
        return self.navs[room]

    def goto(self, x, z, y=None, tol=2.5, sec=25, run=False, quiet=False):
        t0, last, path, at = time.time(), None, [], 0.0
        while time.time() - t0 < sec:
            me = self.me()
            p = me['pos']
            if math.hypot(p[0] - x, p[2] - z) <= tol and (y is None or abs(p[1] - y) < 4):
                return True
            if not self.feet():
                time.sleep(0.1)
                last = None
                continue
            if last is None or time.time() - last > 1.5:
                path, off = self.nav(me['room']).path(p, (x, p[1] if y is None else y, z))
                last = time.time()
            while len(path) > 1 and math.hypot(path[0][0] - p[0], path[0][2] - p[2]) < 5.0:
                path.pop(0)
            tx, tz = (path[0][0], path[0][2]) if len(path) > 1 else (x, z)
            d = math.hypot(tx - p[0], tz - p[2])
            self.stick(tx - p[0], tz - p[2], 200 if d > 6 else 110, 'LB' if run else '-', 1.0 if d > 6 or run else 0.7)
            time.sleep(0.16 if d > 6 else 0.22)
        p = self.me()['pos']
        if not quiet:
            print(f'   goto ({x:.0f},{z:.0f}) not reached in {sec}s: at ({p[0]:.1f} {p[1]:.1f} {p[2]:.1f}) pose {self.s[0].get("pose")}')
        return False

    def push(self, dx, dz, sec, btn='-'):
        self.stick(dx, dz, sec * 1000, btn)
        self.wait(sec + 0.15)

    def face(self, x, z):
        p = self.me()['pos']
        self.stick(x - p[0], z - p[2], 90, '-', 0.6)
        self.wait(0.3)

    # ---- the opponent
    def close(self, reach=7.0, sec=15, up=True):
        """walks up to the COM; True once within reach (up: both on their feet, neither in a move)"""
        t0 = time.time()
        while time.time() - t0 < sec:
            me, c = self.me(), self.com()
            p, q = me['pos'], c['pos']
            d = math.hypot(q[0] - p[0], q[2] - p[2])
            if not self.feet(0):
                if me.get('pose') in ('lyingup', 'lyingdown', 'down', 'pairdriven', 'hit'):
                    self.press('A', 60)     # (mashing up; RT alone reverses)
                    self.send('trigger R 255 60')
                time.sleep(0.15)
                continue
            if d <= reach and abs(p[1] - q[1]) < 5 and (not up or self.feet(1)):
                return True
            if abs(p[1] - q[1]) >= 5:
                return False
            if d > 14:
                self.goto(q[0], q[2], sec=2, tol=8, quiet=True)
            elif d > reach * 0.8:
                self.stick(q[0] - p[0], q[2] - p[2], 130)
            time.sleep(0.1)
        return False

    def downed(self, i=1):
        return self.s[i].get('pose') in ('lyingup', 'lyingdown', 'down')

    def beat(self, sec=40, down_for=0):
        """mashes strikes, a grapple now and then and the reversal between them until the COM lies on the floor"""
        t0, k = time.time(), 0
        while time.time() - t0 < sec:
            self.poll()
            p, q, pose = self.s[0]['pos'], self.s[1]['pos'], self.s[0].get('pose')
            d, dx, dz = math.dist(p, q), q[0] - p[0], q[2] - p[2]
            if self.downed(1) and self.feet(0):
                return True
            k += 1
            if pose in ('pairdriven', 'hit', 'lyingup', 'lyingdown', 'down', 'gettingup'):
                self.send('trigger R 255 50', 'wait 40', 'press ' + 'AX'[k % 2] + ' 40')
            elif d > 16:
                self.goto(q[0], q[2], sec=1.5, tol=12, quiet=True)
            elif k % 4 == 0 and d < 11:
                self.send('stick R 0 32767 90', 'wait 50')
            else:
                self.stick(dx, dz, 70, 'X')
                self.stick(dx, dz, 60, '-')
        return False

    def whip(self, x, z, sec=25):
        """walks to the COM and whips him toward (x, z): B with the stick that way. -> the frame, or None"""
        t0 = time.time()
        while time.time() - t0 < sec:
            if not self.close(10, 6):
                continue
            q, n0, k0 = self.s[1]['pos'], self.frame, len(self.hist)
            self.stick(x - q[0], z - q[2], 300, 'B')
            if self.wait(2.2, lambda: any(i == 1 and h.get('pose') == 'whiprun' for f, i, h in self.hist[k0:])):
                return n0
        return None

    def acts(self, n, i=1, m=20):
        """his acts since frame n, each once in turn: (frame, act, pose, place)"""
        out = []
        for f, k, h in self.hist:
            if k == i and f >= n and (not out or out[-1][1] != h['act']):
                out.append((f, h['act'], h.get('pose'), tuple(round(v) for v in h['pos'])))
        return out[:m]

    def try_buttons(self, name, x, z, y=None, look=None, buttons='XYA', tries=3, tol=2.5):
        """walks to (x, z), looks at `look`, presses each button once on his feet there; prints what each did"""
        for b in buttons:
            for k in range(tries):
                if not self.goto(x, z, y, tol=tol, sec=30, quiet=True):
                    p = self.s[0]['pos']
                    print(f'{name} {b}: NOT REACHED - at ({p[0]:.1f} {p[1]:.1f} {p[2]:.1f}) {self.s[0].get("pose")}')
                    if k == tries - 1:
                        return
                    continue
                if look:
                    self.face(*look)
                self.wait(0.15)
                if not self.feet(0):
                    continue
                n, p, yaw = self.frame, self.s[0]['pos'], self.s[0].get('yaw')
                q = self.s[1]['pos']
                self.press(b)
                self.wait(1.1)
                acts = [a for a in self.acts(n, 0)][1:6]
                got = [t for f, t in self.since(n) if 'free place' not in t and 'tested from' not in t][:4]
                hit = any(a[2] in ('pairdriven', 'hit') for a in acts)
                print(f'{name} {b}: at ({p[0]:.1f} {p[1]:.1f} {p[2]:.1f}) yaw {yaw:.2f}, COM {math.dist(p, q):.0f} off -> '
                      f'{[(a[1], a[2]) for a in acts]} {got}')
                self.wait(0.8)
                if not hit:
                    break

    # ---- telling
    def since(self, frame):
        return [(f, t[:170]) for f, t in self.notes if f >= frame and not t.startswith('camera')]

    def tell(self, i=0):
        s = self.s[i]
        p = s['pos']
        return (f"{'P' if i == 0 else 'COM'} room {s.get('room')} ({p[0]:.1f} {p[1]:.1f} {p[2]:.1f}) act {s.get('act')} {s.get('pose')} "
                f"yaw {s.get('yaw')} att {s.get('att')}")


if __name__ == '__main__':
    a = sys.argv[1:]
    if a and a[0] == 'quit':
        j = json.load(open(WORK + '/tmp/played.json'))
        subprocess.run(['taskkill', '/f', '/pid', str(j['pid'])])
        sys.exit()
    g = Game()
    g.wait(0.3)
    if a and a[0] == 'press':
        n = g.frame
        g.press(a[1])
        g.wait(2)
        print(g.since(n))
    elif a and a[0] == 'goto':
        print(g.goto(float(a[1]), float(a[2]), float(a[3]) if len(a) > 3 else None))
    elif a and a[0] == 'shot':
        g.shot(a[1])
    elif a and a[0] == 'log':
        print('\n'.join(f'{f} {t}' for f, t in g.notes[-int(a[1] if len(a) > 1 else 20):]))
    print(g.frame, g.tell(0), '|', g.tell(1))
