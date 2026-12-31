"""iquit_play.py <run name> yes|nono|com - SYM's I QUIT played from the menu (BACKSTAGE, SYM I QUIT, SYM BACKSTAGE: played_start.ps1), pad only; the rows iquit_*.sh of the queue.
yes: he takes the microphone, fells the other with it (B, the grapple), asks him; the test's answer is yes: the end, the results menu, REMATCH, and once more.
nono: the same, nobody fixes the answer: the other man is fresh until the test aid empties him (SVR2011_TEST_HURT), so first NO, later I QUIT.
com: the pad does nothing, his man is worn (SVR2011_TEST_SYM_HURT=0); the computer has to fetch the microphone and ask by itself; the game's own answers.
It says what the log showed. The last line begins with IQ RESULT."""
import json
import math
import os
import re
import sys
import time

sys.path[:0] = [os.path.dirname(os.path.abspath(__file__))]
import trip_ride as T  # noqa: E402
from wholelog import open  # noqa: E402,A004


class Man(T.Tripper):
    since = 0                                   # (where in game.log this match begins)

    def mine(self):
        return [l.rstrip() for l in self.text()[self.since:].splitlines() if re.search(r'i quit:', l, re.I)]

    def told(self):
        """the match's own I QUIT lines that are new"""
        ls = self.mine()
        for l in ls[getattr(self, 'n', 0):]:
            print(f'{self.frame} LOG {l[12:23]} {l[l.lower().find("i quit:"):]}', flush=True)
        self.n = len(ls)
        return ls

    def answers(self):
        return ['yes' if 'I QUIT, he has lost' in l else 'NO' for l in self.mine() if re.search(r'fighter \d says ', l)]

    def asked(self, who):
        return sum(f'fighter {who} asks fighter' in l for l in self.mine())

    def mic(self):
        """where it is now: the last line of the update log about model 142, else the log's own place -> (x, y, z, holder's number)"""
        w = [l for l in open(self.ulog, encoding='utf-8', errors='replace') if l.startswith('w ') and ' model=142 ' in l]
        if w and (m := re.search(r' pos=([-\d.]+),([-\d.]+),([-\d.]+) .* by=(-?\d+) ', w[-1])):
            return float(m[1]), float(m[2]), float(m[3]), int(m[4])
        m = re.findall(r'the microphone at \((-?\d+) (-?\d+) (-?\d+)\)', '\n'.join(self.mine()))
        return (*map(float, m[-1]), -1) if m else None

    def far(self):
        return math.dist(self.me()['pos'][::2], self.com()['pos'][::2])

    def ask_once(self, sec):
        """from wherever he is to the other man's answer -> 'yes', 'NO', or None: not in that time"""
        t0, n = time.time(), len(self.answers())
        while time.time() - t0 < sec and not self.over():
            self.poll()
            self.told()
            if not self.feet(0):
                self.wait(0.3)
                continue
            if not self.held():
                m = self.mic()
                if m and m[3] < 0:
                    self.goto(m[0], m[2], None, tol=2.5, sec=8, quiet=True)
                    self.press('A')
                    self.wait(1.2, self.held)
                else:
                    self.beat(4)                        # (the other man has it)
                continue
            q = self.com()['pos']
            if self.downed(1):
                if self.far() > 13:
                    self.goto(q[0], q[2], q[1], tol=11, sec=2, quiet=True)
                a = self.asked(0)
                self.press('B')
                if not self.wait(0.8, lambda: self.asked(0) > a or any('turns fighter' in l for l in self.mine()[self.n:])):
                    continue
                k = len(self.answers())
                print(f'{self.frame} IQ ask {k}: he lies {self.com().get("pose")}, {self.far():.1f} apart; {self.tell(0)} | {self.tell(1)}', flush=True)
                for i in range(12):
                    if i < (6 if k < 1 else 3):
                        self.shot(f'm{self.match}_ask{k}_{i}')
                    if len(self.answers()) > n or self.over():
                        break
                    self.wait(0.7)
                self.shot(f'm{self.match}_answer{k}')
                self.told()
                if len(self.answers()) > n:
                    if not self.over() and self.answers()[-1] == 'NO':
                        self.wait(5, lambda: any('at the end' in l for l in self.mine()[self.n:]))
                        self.shot(f'm{self.match}_goes_on{k}')
                        print(f'{self.frame} IQ goes on, the microphone {"held" if self.held() else "NOT in his hand"}; {self.tell(0)} | {self.tell(1)}', flush=True)
                    return self.answers()[-1]
                print(f'{self.frame} IQ ask {k}: BROKEN OFF, no answer', flush=True)
                continue
            if self.far() > 9:
                self.goto(q[0], q[2], q[1], tol=8, sec=3, quiet=True)
            q = self.com()['pos']
            if self.far() > 11 or not self.feet(1):
                self.wait(0.1)
                continue
            self.face(q[0], q[2])
            self.wait(0.1)
            self.press('B')
            self.wait(1.2, lambda: self.me().get('act') in (15250, 15251))
            self.wait(7, lambda: self.downed(1) and self.feet(0) or self.feet(0) and self.feet(1))
        return None

    def the_end(self, name):
        """after a yes: the word, the menu, REMATCH -> has the next match begun as I QUIT?"""
        for i in range(4):
            time.sleep(0.8)
            self.shot(f'{name}_word{i}')
        self.wait_over(25)
        self.told()
        e = re.findall(r'.*(?:match end|match over|the match is decided).*', self.text()[self.since:])
        print('  END ' + ' | '.join(l[12:170] for l in e[-4:]), flush=True)
        at = len(self.text())
        ok = self.over() and self.rematch(name)
        self.since, self.n, self.match = at, 0, self.match + 1
        if ok:
            self.wait(6, lambda: any('the microphone at' in l for l in self.mine()))
        self.told()
        again = any('the microphone at' in l for l in self.mine())
        print(f'IQ REMATCH: begun {bool(ok)}, I QUIT again with its microphone {again}', flush=True)
        self.shot(f'{name}_rematch')
        return bool(ok), again

    def wait_over(self, sec):
        t0 = time.time()
        while time.time() - t0 < sec and not self.over():
            time.sleep(0.5)


def main():
    name, plan = sys.argv[1], sys.argv[2]
    start = json.load(open('E:/SvR2011 Work/hctp/tmp/played.json', encoding='utf-8-sig'))
    assert start['name'] == name, 'played.json is of another run: ' + start['name']
    g = Man(name, T.SET + 'symworld', start['run'].replace('\\', '/'), start['pid'])
    g.match, out, t0 = 1, {}, time.time()
    try:
        g.wait(20, lambda: 0 in g.s and 1 in g.s)
        g.wait(1)
        g.real()
        g.wait(8, lambda: any('the microphone at' in l for l in g.mine()))
        g.told()
        out['menu pick'] = 'sym-iquit' if re.search(r'menu select.*SYM I QUIT|menu SYM I QUIT|SYM I QUIT', g.text()) else 'NO'
        out['I QUIT match'] = "match types: SYM's I QUIT" in g.text()
        out['microphone'] = any('the microphone at' in l and 'NOT MADE' not in l for l in g.mine())
        g.shot('start')
        if plan == 'com':
            n = said = 0
            while time.time() - t0 < 300 and not g.over() and 'yes' not in g.answers():
                g.wait(0.2)
                g.told()
                if (a := g.asked(1)) > n:
                    n = a
                    print(f'{g.frame} IQ the computer asks ({n}): {g.tell(0)} | {g.tell(1)}', flush=True)
                    for i in range(7 if n < 3 else 3):
                        g.shot(f'com{n}_{i}')
                        g.wait(0.7)
                if len(g.answers()) > said:
                    said = len(g.answers())
                    g.shot(f'com_answer{said}')
            out['asked by the computer'] = g.asked(1)
        else:
            for _ in range(1 if plan == 'yes' else 14):
                left = 270 - (time.time() - t0)
                if left < 10 or g.over() or (a := g.ask_once(min(left, 180))) in ('yes', None):
                    break
        out['answers'] = ','.join(g.answers()) or 'none'
        if 'yes' in g.answers():
            out['rematch'], out['rematch is I QUIT'] = g.the_end('end')
            if plan == 'yes' and out['rematch']:
                g.ask_once(60)
                out['answers after REMATCH'] = ','.join(g.answers()) or 'none'
                g.wait_over(8)
                out['ended again'] = g.over()
    except SystemExit as e:
        print('player:', e, flush=True)
        out['stopped'] = str(e)[:80]
    except Exception as e:
        print(f'player STOPPED: {type(e).__name__}: {e}', flush=True)
        out['stopped'] = f'{type(e).__name__} {e}'[:80]
    print('IQ RESULT ' + ', '.join(f'{k}: {v}' for k, v in out.items()), flush=True)


if __name__ == '__main__':
    main()
