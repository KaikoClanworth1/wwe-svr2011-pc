"""lan_drive.py <name of the svrtest lan run> <L5|L7|L10|L11|L14> [--set <mods folder>] - both men of a PC to PC match in a SYM room, driven by pad.
The kit (tools/dev/svrtest_lan.ps1) starts the two games; this script reads each side's own logs and writes only that side's pad file (host.input.txt,
join.input.txt), as two players would: no aid. Start it beside the kit; it waits for the match. What the kit needs:
    --pad1 and --pad2 <a file with the one line "wait 100">      (else the kit presses its own buttons)
    --host-env SVR2011_TEST_HCTP_LOG=<folder>/host.updates.log   --join-env SVR2011_TEST_HCTP_LOG=<folder>/join.updates.log   (and --updates <folder> here)
    the entry: L5, L7, L10 "SYM New York"; L11 "Plaza B (SYM)"; L14 "SYM Backstage"; --play 300s
    lan_drive.py --judge <the run's folder>      afterwards: are the "sym:" lines the same on both sides, in number and order (sym-code's rule, re/sym_online.md)
Who does it: the host; the joiner walks the same way after him and stands. NOT TRIED in a game yet."""
import argparse
import glob
import math
import os
import re
import sys
import threading
import time

sys.path[:0] = [os.path.dirname(os.path.abspath(__file__))]
os.environ.setdefault('SYM_USE', 'A')
import realmatch as R  # noqa: E402
import trip_ride  # noqa: E402

KIT = 'D:/Xbox Games Ports/WWE Smackdown Vs Raw 2011/port/runs/svrtest'
PLANS = {'L5': 'symcity', 'L7': 'symcity', 'L10': 'symcity', 'L11': 'sym138', 'L14': 'symworld'}
SHOTS = 10          # (pictures a side: VERY little disk space)


class Side(trip_ride.Tripper):
    """one side's man. Everything below him asks for person 0 as 'me': on the joiner's side the two are read the other way round"""
    def __init__(self, side, folder, updates, mod):
        self.side, self.flip, self.left, self.menus, self.begin = side, side == 'join', SHOTS, False, None
        self.run, self.run_, self.name, self.mod, self.pid = folder, folder, 'lan_' + side, mod, 0
        self.ulog, self.inp, self.log = f'{updates}/{side}.updates.log', f'{folder}/{side}.input.txt', f'{folder}/{side}.log'
        self.f, self.proc = open(self.ulog, encoding='utf-8', errors='replace'), 0
        self.moved, self.tail, self.s, self.frame, self.notes, self.navs, self.hist = time.time(), '', {}, 0, [], {}, []
        self.born = self.read = len(self.text())
        self.plan, self.secs = 'lan', 0
        self.poll()

    def poll(self):
        keep, self.hist = self.hist, []
        if self.flip and self.s:
            self.s = {1 - i if i < 2 else i: d for i, d in self.s.items()}
        try:
            super().poll()
        finally:
            if self.flip:
                self.s = {1 - i if i < 2 else i: d for i, d in self.s.items()}
                self.hist = [(f, 1 - i if i < 2 else i, d) for f, i, d in self.hist]
            self.hist = keep + self.hist
        return self.s

    def shot(self, name):
        if self.left > 0:
            self.left -= 1
            super().shot(name)

    def over(self):
        return 'match end: step 1' in self.text()[self.born:]

    def say(self, what):
        print(f'{self.frame} {self.side.upper()} {what}; {self.tell(0)} | {self.tell(1)}', flush=True)


def near(g, x, z, sec=20):
    return g.goto(x, z, tol=4, sec=sec, quiet=True)


def host(g, row, other):
    """the row itself; other: the joiner's Side, only to know where he is"""
    if row in ('L5', 'L7'):
        g.say(f'at the Station: {g.way(123)}')
        t0 = time.time()
        while row == 'L5' and other.me().get('room') != 123 and time.time() - t0 < 60:
            g.wait(0.5)
        g.say(f'aboard: {g.aboard(0)}')
        if row == 'L5':
            g.wait(12, lambda: g.com()['pos'][0] < 90 and math.dist(g.me()['pos'], g.com()['pos']) < 20)
            for k in range(3):
                p, q = g.me()['pos'], g.com()['pos']
                g.push(q[0] - p[0], q[2] - p[2], 0.2)
                g.send('stick R 0 32767 90', 'wait 500', f'stick R 0 {-32768 if k % 2 else 32767} 120')
                g.wait(5)
                g.say(f'throw {k}')
        g.until('the train leaves', 60)
        g.until("the train's doors are open", 90)
        g.wait(2)
        g.shot('after_the_ride')
        g.say('after the ride')
    elif row == 'L10':
        g.say(f'in Parking: {g.way(126)}')
        t0 = time.time()
        while other.me().get('room') != 126 and time.time() - t0 < 90:
            g.wait(0.5)
        for k in range(8):                                      # (four blows set a car on fire; a whip may miss it)
            if g.over() or 'thrown by fire' in g.text()[g.born:]:
                break
            g.say(f'whip {k} at car 102: {g.whip(205, -358, 20)}')
            g.wait(4)
        g.shot('car')
        g.say('burned: %s' % ('thrown by fire' in g.text()[g.born:]))
    elif row == 'L11':
        if g.mount(44, ()):
            g.drive_on('go', 0, 'A', 3)
            g.drive_on('curve', 1, 'A', 3)
            g.steer('wall', *(620, g.me()['pos'][2]), 8)
            g.drive_on('stop', 0, 'X', 1)
            g.say(f'off the bike: {g.dismount(44)}')
    elif row == 'L14':
        g.say(f'in the VIP Room: {g.way(132)}')
        at, balls = {}, {}
        for w in map(str.split, open(f'{trip_ride.SET}sym132/hctp.txt', encoding='utf-8')):
            if w[:1] == ['prop']:
                at[w[1]] = (float(w[5]), float(w[7]))
            elif w[:1] == ['solid']:
                n = [float(v) for v in w[2:]]
                balls[w[1]] = [(n[i], n[i + 2], n[i + 3]) for i in range(0, len(n), 4)]
        g.nav(132).things = [(at[n][0] + x, at[n][1] + z, q) for n in balls for x, z, q in balls[n]]
        for name, dx, dz, sec in (('165_4', -1, 0, 1.8), ('165_3', 1, 0, 4.0)):        # (t_slide's: along the back wall; then into the wall)
            back = max(q - (x * dx + z * dz) for x, z, q in balls[name]) + 4.5
            there = near(g, at[name][0] - back * dx, at[name][1] - back * dz)
            for _ in range(int(sec / 0.5)):
                g.push(dx, dz, 0.5)
            g.wait(1.5)
            g.shot(name)
            g.say(f'sofa {name}, side reached {there}')


def joiner(g, row, other):
    """after the host through the same gates; then he stands"""
    if row == 'L7':
        return g.say('stands, the host rides alone')
    room = {'L5': 123, 'L10': 126, 'L14': 132}.get(row)
    if room:
        g.wait(6)
        g.say(f'after him to {room}: {g.way(room)}')
    if row == 'L5':
        g.say(f'aboard: {g.aboard(0)}')
    elif row == 'L10':
        near(g, 165, -352)                                      # (in the open before the car)


def lines(path):
    return [m[1].rstrip() for l in open(path, encoding='utf-8', errors='replace') if (m := re.search(r'\] ((?:sym|hctp): .*)', l))]


OWN = re.compile(r"camera|windows and doors set again|blown by a car|sprays from|the spray hits|room's light|panes are drawn|symlight|symflash")   # (each PC's own, sym-code 29 Dec: looks, loading)
WEAPON = re.compile(r'(leaves|takes) weapon -?\d+')              # (a weapon's number may be a PC's own: a note, no fault)


def judge(folder):
    """the sides' "sym:" lines one by one, without those that are each PC's own by design; places, updates and acts must be equal"""
    a, b = ([l for l in lines(f'{folder}/{s}.log') if l.startswith('sym: ') and not OWN.search(l)] for s in ('host', 'join'))
    for s, t in (('host', a), ('join', b)):
        for l in t:
            if re.search(r'(is held:.*\(|pushed by fighters )[0-9a-f]{6,}', l):
                print(f'JUDGE: {s}: an ADDRESS instead of a mask, tell sym-code: {l[:160]}')
    n = [(x, y) for x, y in zip(a, b) if x != y and WEAPON.sub(r'\1 weapon', x) == WEAPON.sub(r'\1 weapon', y)]
    print(f'JUDGE: note: {len(n)} lines differ in the weapon\'s number only' + ''.join(f'\n  {x[:120]} | {y[:120]}' for x, y in n[:3])) if n else None
    a, b = ([WEAPON.sub(r'\1 weapon', l) for l in t] for t in (a, b))
    out = [s for s in ('host', 'join') if re.search('out of step', open(f'{folder}/{s}.log', encoding='utf-8', errors='replace').read())]
    k = next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), min(len(a), len(b)))
    print(f'JUDGE: host {len(a)} "sym:" lines, joiner {len(b)}; ' + ('THE SAME, in number and order' if a == b else f'they part at line {k + 1}'))
    if a != b:
        for s, t in (('host', a), ('join', b)):
            print('\n'.join(f'  {s} {i + 1}: {t[i][:200]}' for i in range(max(0, k - 1), min(len(t), k + 3))))
    print('JUDGE: "out of step": ' + (', '.join(out) if out else 'in neither log'))
    return 0 if a and a == b and not out else 1


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('run')
    ap.add_argument('row', nargs='?', choices=sorted(PLANS))
    ap.add_argument('--judge', action='store_true')
    ap.add_argument('--updates')
    ap.add_argument('--set', default='E:/SvR2011 Work/sym/mods_13')
    ap.add_argument('--kit', default=KIT, help='the folder in which the kit makes its run folders')
    a = ap.parse_args()
    if a.judge:
        return judge(a.run)
    if not a.row or not a.updates:
        ap.error('a row and --updates are needed')
    trip_ride.SET = a.set.rstrip('/') + '/'
    mod, t0, folder = trip_ride.SET + PLANS[a.row], time.time(), None
    def ready(s):
        """both PCs agree on the match, and its clock runs there (the update log: 60 updates and more)"""
        log, up = f'{folder}/{s}.log', f'{a.updates}/{s}.updates.log'
        if not (os.path.exists(log) and os.path.exists(up)) or 'online: match setup the same' not in open(log, encoding='utf-8', errors='replace').read():
            return False
        return any(int(m) >= 60 for m in re.findall(r'^u (\d+) i=', open(up, encoding='utf-8', errors='replace').read(400000), re.M))

    while not (folder and ready('host') and ready('join')):
        if time.time() - t0 > 900:
            print('NOT RUN: no match on both sides within 15 minutes')
            return 6
        time.sleep(1)
        found = sorted(f for f in glob.glob(f'{a.kit}/*_{a.run}') if os.path.isdir(f))
        folder = found[-1].replace('\\', '/') if found else None
    time.sleep(3)
    g = {s: Side(s, folder, a.updates, mod) for s in ('host', 'join')}
    for s in g.values():
        s.wait(20, lambda s=s: 0 in s.s and 1 in s.s)
        s.say('begins')

    def play(what, me, other):
        try:
            what(me, a.row, other)
        except SystemExit as e:                                 # (the match clock stands: over or paused)
            print(f'{me.side.upper()} ends: {e}', flush=True)
        except Exception as e:
            print(f'{me.side.upper()} SCRIPT ERROR {type(e).__name__}: {e}', flush=True)
    # (each thread its own two readers: a Side is never read by two threads)
    seen = {s: Side(s, folder, a.updates, mod) for s in ('host', 'join')}
    ts = [threading.Thread(target=play, args=(host, g['host'], seen['join'])), threading.Thread(target=play, args=(joiner, g['join'], seen['host']))]
    for t in ts:
        t.start()
    for t in ts:
        t.join()
    print('LAN DRIVE over', flush=True)
    return 0


if __name__ == '__main__':
    sys.exit(main())
