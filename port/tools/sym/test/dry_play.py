"""dry_play.py - plays realmatch.py's errands against a small fake game, to find the script's own errors before a game is spent on them.

    SYM_USE=A py dry_play.py <set folder> <update log of a real run, for the form of its lines> <test> [<test> ..]

symtest.py --dry looks at the test's text only; it did not see that a method had taken the name of a value (m2_tour2, 25 Dec: the run was lost).
Here the clock is false (a sleep costs nothing), the men go where the pad sends them, blows fell the opponent now and then, the use button at a gate
opens it mostly (since 25 Dec, bfa71aff: before that no errand had ever got through one here). What it says about the errand's success means nothing: only 'ERROR' counts, and what the errand never got to is listed as not proved.
"""
import quiet  # noqa: F401  (ends here while hctp-baseline measures)
import copy
import math
import os
import random
import re
import sys
import tempfile
import traceback

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import realmatch as R  # noqa: E402
import symtest  # noqa: E402
import ulog  # noqa: E402

LONG = 900      # (false seconds an errand may take)


class Clock:
    now = 1000.0

    def time(self):
        return self.now

    def sleep(self, s):
        self.now += max(s, 0.001)

    def __getattr__(self, n):
        return getattr(sys.modules['time'], n)


clock = Clock()
R.time = R.played.time = clock


class Fake(R.Man):
    rooms, form, end = [], {}, 0.0
    look = 180.0        # (SYM's camera: the way it looks, in degrees; the stick follows it, the log says it)

    def poll(self):
        dt, self.last = clock.now - getattr(self, 'last', clock.now), clock.now
        clock.now += 0.002
        if clock.now > self.end:
            raise SystemExit('the false time is over')
        n = self.frame + max(1, int(dt * 60))
        if not self.s:
            self.s = copy.deepcopy(self.form)
            self.down = 0
        self.down = max(0, self.down - (n - self.frame))
        for i in (0, 1):
            d = dict(self.s[i])
            if i:
                d['act'], d['pose'] = (20500, self.lying) if self.down else (0, self.form[0]['pose'])
            self.s[i] = d
            self.hist.append((n, i, d))
        self.frame = n
        self.hist = self.hist[-4000:]
        self.notes = self.notes[-300:] + [(n, f"sym camera (frame {n}): room {self.s[0].get('room')} turns eye (0, 0, 0), heading {self.look} deg, down 5")]
        return self.s

    def listed(self):
        return False

    # (what only the game's log can say: now yes, now no, so that both ways are walked)
    def until(self, text, sec):
        if text == 'the train leaves':
            self.gates()
        got = super().until(text, random.uniform(0.2, 2))
        return got or not text.startswith(('goes through door', 'arrival')) and random.random() < 0.7

    def gates(self):
        """at a gate the use button opens it mostly, with the game's own lines; both men stand behind it then"""
        import pathcheck
        doors, first = pathcheck.doors(self.mod)
        me = self.s[0]
        for n, d in doors.items():
            if d[0] == (me.get('room') or first) and d[1] in doors and math.dist(me['pos'][::2], d[2][::2]) < 14 and random.random() < 0.8:
                r, _, (_, y, _), (x, z) = doors[d[1]][:4]
                for i in (0, 1):
                    self.s[i] = dict(self.s[i], room=r, pos=type(me['pos'])([x + 18 * i, y, z]))
                with open(self.log, 'a') as f:
                    f.write(f'hctp: fighter 0 goes through door {n}\nhctp: arrival: held after 5 updates\n')
                return True

    def take_cart(self, *a, **k):
        super().take_cart(*a, **k)
        return random.random() < 0.8

    def send(self, *lines):
        super().send(*lines)
        for ln in lines:
            w = ln.split()
            d = self.s[0] = dict(self.s[0])
            if w[0] == 'stick' and (w[1] == 'R' or w[-1] == 'X') and not self.down and random.random() < 0.15 \
                    and math.dist(d['pos'][::2], self.s[1]['pos'][::2]) < 12:        # (a hold or a strike fells him, and throws him a way off)
                self.down, a, b = 200, random.uniform(0, 6.3), random.uniform(4, 22)
                self.s[1] = dict(self.s[1], pos=type(d['pos'])([d['pos'][0] + b * math.sin(a), d['pos'][1], d['pos'][2] + b * math.cos(a)]))
            if w[0] == 'stick' and w[1] == 'L':
                way = min(float(w[4]) / 1000 * 18, 8.0)
                p = list(d['pos'])
                x, z, t = -float(w[2]) / 32767 * way, -float(w[3]) / 32767 * way, math.radians(self.look - 180)
                p[0], p[2] = p[0] + x * math.cos(t) + z * math.sin(t), p[2] - x * math.sin(t) + z * math.cos(t)
                d['pos'] = type(d['pos'])(p)
                if random.random() < 0.1 and not self.down:       # (the opponent comes after him)
                    self.s[1] = dict(self.s[1], pos=type(d['pos'])([p[0] + 5, p[1], p[2]]), room=d.get('room'))
            elif w[0] in ('press', 'hold'):
                if w[1] in ('A', 'B') and random.random() < 0.6:            # (a weapon comes into his hand and leaves it)
                    self.s[0] = dict(self.s[0], weapon=3 if w[1] == 'A' else -1)
                if w[1] == 'B' and self.down and math.dist(d['pos'][::2], self.s[1]['pos'][::2]) < 8:
                    self.notes.append((self.frame, 'cover: fighter 1 by 0: 85 left'))
                    if random.random() < 0.3:      # (it wins: before 25 Dec no match ever ended here, and what a gate game does after a REMATCH was never walked)
                        with open(self.log, 'a') as f:
                            f.write('match end: step 1\n')
                if w[1] == R.USE and self.gates():
                    pass
                elif random.random() < 0.2:
                    self.down = 240


def main():
    mods, log, tests = sys.argv[1], sys.argv[2], [a for a in sys.argv[3:] if not a.startswith('--')]
    form, lying = {}, 'lyingup'    # (it was looked for in the log till 25 Dec, and could be 'run': then nobody ever lay)
    for ln in open(log, encoding='utf-8', errors='replace'):
        m = re.match(r'u (\d+) i=([01])', ln)
        d = ulog.parse_u(ln) if m else None
        d = d if isinstance(d, dict) or not d else d[-1]
        if d and int(m[2]) not in form and any(d['pos']) and d.get('pose') not in ('lyingup', 'lyingdown', 'down'):   # (update 0 has them lying at 0, 0)
            form[int(m[2])] = d
        if len(form) == 2:
            break
    bad = 0
    for at in tests:
        f, t = at.split(':')
        test = symtest.load(os.path.join(HERE, 'tests', f + '.txt'), t)[0]
        mod = os.path.join(mods, test['room']).replace('\\', '/')
        text = open(mod + '/hctp.txt', encoding='utf-8', errors='replace').read()
        rooms = [int(x) for x in re.findall(r'(?m)^room (\d+)', text)] or [int(test['room'][3:])]
        for seed in range(1 if '--one' in sys.argv else 6):      # (--one: a long tour, only once)
            random.seed(seed)
            with tempfile.TemporaryDirectory() as tmp:
                run, out = tmp.replace('\\', '/'), sys.stdout
                for n in ('game.log', 'u.log', 'input.txt'):
                    open(run + '/' + n, 'w').close()
                open(run + '/game.log', 'w').write('match end: step 0\n')      # (as the loading of a real game writes it)
                R.RUNS = run
                os.replace(run + '/u.log', run + '/dry.hctp_updates.log')
                Fake.rooms, Fake.end, Fake.lying = rooms, clock.now + LONG, lying
                Fake.look = 180.0 + 35 * (seed % 3 - 1)
                Fake.form = {i: dict(form[i], room=rooms[0]) for i in (0, 1)}
                g, words, err = None, open(run + '/said.txt', 'w+', encoding='utf-8'), None
                sys.stdout = words
                try:
                    g = Fake('dry', mod, run, 0)
                    g.secs, g.plan = float(test['secs']), t
                    R.route(test)
                    g.match(t) if t in R.PLANS else getattr(g, R.script(t))()
                    how = 'to its end'
                except SystemExit as e:
                    how = 'stopped: %s' % e
                except Exception:
                    err, how = traceback.format_exc(), 'ERROR'
                finally:
                    sys.stdout = out
                    if g:
                        g.f.close()
                    words.seek(0)
                    said = words.readlines()
                    n = len(said)
                    words.close()
                c = [l.split('COVER: ')[1][:4] for l in said if 'COVER: ' in l and ('on, ' in l or 'none' in l)]
                print('%-10s %d: %s, %d lines said' % (t, seed, how, n) + (', covers %d of %d' % (c.count('on, '), len(c)) if c else ''))
                if '--said' in sys.argv and not seed:
                    print(''.join('    ' + l[:200].rstrip() + '\n' for l in said))
                if err:
                    print(err)
                    bad += 1
                    break
    print('ERRORS: %d' % bad)
    return bad


if __name__ == '__main__':
    sys.exit(main())
