"""more_men.py <run name> <men> [clock|scene|watch] - the rows M1, M2, MM1, NB3: a match with 3, 4 or 6 men in SYM BACKSTAGE, picked from the menu (played_start.ps1 -Menu), no aid.
Who stands where at the start, a minute of fight, gate 119 to the Outside Corridor and back, everybody along each time, the fight goes on; the memory lines.
Every point ends in one line:  MEN <what>: right / wrong / not seen. After the gates he fights to the end and picks REMATCH.
scene: the winner's scene (SVR2011_TEST_HCTP_VICTORY=2 until it is on by default): fought to a win, ten seconds of it behind the results menu, REMATCH with a
picture every half second for 5 s (sym-audio: when is it black?), then sound_check.py cheer on the log.
clock (NB69): no gates and no covers, the ten minutes run out: a draw, the menu, REMATCH. The runner (men35.sh) starts and ends the game."""
import json
import math
import os
import re
import sys
import time

sys.path[:0] = [os.path.dirname(os.path.abspath(__file__))]
import trip_ride as T  # noqa: E402

START = json.load(open('E:/SvR2011 Work/hctp/tmp/played.json', encoding='utf-8-sig'))
BAD = r'XMemAlloc .* failed|has no room|render command queue.*(?:full|LOST)|world update stuck|access violation|unhandled exception|not held|placed again|let out of act'


class Foes(dict):
    """the men by number, but [1], the one the test man fights, is his first opponent: in SYM's 2-2-2 number 1 is his partner (pairs 1+2, 3+4, 5+6, eca557ff, m37)"""
    foe = int(os.environ.get('SYM_FOE') or 1)

    def __getitem__(self, k):
        return dict.__getitem__(self, self.foe if k == 1 else k)


def say(g, what, ok, why=''):
    print(f'{g.frame} MEN {what}: {"right" if ok else "not seen" if ok is None else "wrong"}{"; " + why if why else ""}', flush=True)


def there(g, men, room, what):
    """all of them in this room, nobody inside another one, nobody below or above the floor by more than a step"""
    who = {i: dict.__getitem__(g.s, i) for i in range(men) if i in g.s}
    out = [i for i, m in who.items() if m.get('room') != room]
    near = [(i, k, round(math.dist(who[i]['pos'], who[k]['pos']), 1)) for i in who for k in who if i < k and math.dist(who[i]['pos'], who[k]['pos']) < 2.5]
    high = [(i, round(m['pos'][1], 1)) for i, m in who.items() if not -30 < m['pos'][1] < 3]
    say(g, what, len(who) == men and not out and not high, f'{len(who)} of {men} men, elsewhere {out}, off the floor {high}, closer than 2.5 {near}; ' +
        ' '.join('%d(%.0f %.0f %.0f)' % (i, *m['pos']) for i, m in who.items()))


def breakups(g):
    """NB71 (m37): a free computer man goes for the man who covers. Every cover of the match from the update log (acts 1300 to 1399): how long, who came how near,
    what ended it - a blow, the kick-out, the three; how many stood at it. Asked before a REMATCH: that empties the records"""
    if getattr(g, 'told', 0) and g.told > len(g.hist):
        g.told = 0
    if getattr(g, 'told', 0) == len(g.hist):
        return
    g.told = len(g.hist)
    asked = [(f, *map(int, m.groups()[:3]), t) for f, t in list(g.notes) if (m := re.search(r'breaking up a cover: fighter (\d) takes fighter (\d), who covers fighter (\d)', t))]
    way = {}
    for f, i, h in g.hist:
        way.setdefault(i, []).append((f, h))
    covers = []
    for i, w in way.items():
        k = 0
        while k < len(w):
            n = k
            while n < len(w) and 1300 <= int(w[n][1].get('act') or 0) < 1400:
                n += 1
            if n > k:
                covers.append((w[k][0], w[n - 1][0], i, w[k][1]['pos']))
            k = n + 1
    covers.sort()
    ends, broken, three, crowd, near_late = [f for f, t in g.notes if re.search('match over|match end|eliminated|out of the match', t)], 0, 0, 0, 0
    for f0, f1, b, at in covers:
        if any(c != (f0, f1, b, at) and c[0] <= f0 <= c[1] and math.dist(c[3], at) < 6 and c[2] < b for c in covers):
            continue                                                # (the man underneath has an act of the cover too)
        men = [x for x in asked if f0 - 5 <= x[0] <= f1 + 5]
        hits = [t for f, t in g.notes if f1 - 12 <= f <= f1 + 12 and re.search(rf'hits fighter {b}\b|hits fighter {b},', t)]
        by = 'the three' if f1 - f0 > 170 and (any(f1 - 5 <= e <= f1 + 90 for e in ends) or g.over() and f1 > g.frame - 300) else 'a blow' if hits else 'kick-out or let go'
        here = [i for i, w in way.items() if i != b and any(abs(f - f1) < 3 and math.dist(h['pos'], at) < 9 for f, h in w[-4000:] if abs(f - f1) < 3)]
        broken, three, crowd = broken + (by == 'a blow'), three + (by == 'the three'), crowd + (len(here) > 2)
        near_late += bool(men) and by == 'the three' and any(float((re.search(r'(\d+(?:\.\d+)?) away', x[4]) or [0, 999])[1]) < 40 for x in men)
        print(f'  COVER {f0}: by {b}, {f1 - f0} updates, ended by {by}; at it then {here}; asked: ' +
              ('; '.join(re.sub(r'.*cover: ', '', x[4])[:90] for x in men) or 'nobody') + (f'; {hits[0][:90]}' if hits else ''), flush=True)
    print(f'  COVERS: {len(covers)} records, {broken} ended by a blow, {three} by the three, {crowd} with more than two others at them; near and still too late {near_late}; '
          f'{len(asked)} lines "breaking up a cover"', flush=True)
    if asked:
        say(g, 'covers broken up in time', True if broken else None if not covers else False, f'{broken} of {len(covers)}')


def scene(g, men):
    """after a win: the scene begins, runs behind the results menu, is left by REMATCH; nobody stuck, the next match starts as a first one"""
    n0, t0 = len(g.text()), time.time()
    began = lambda: re.search(r"the winner's scene plays in room \d+", g.text())  # noqa: E731
    while time.time() - t0 < 90 and not began():
        time.sleep(0.5)
    picked = re.findall(r"the winner's scene is picked.*", g.text())
    say(g, "the winner's scene begins", bool(began()), f'{time.time() - t0:.0f} s after the end; ' + (picked[-1][:120] if picked else 'no line that it is picked'))
    if not began():
        return
    for k in range(4):
        g.shot(f'scene{k}')
        time.sleep(2.5)
    g.menus = True
    g.shot('results')
    g.press('UP', 150)
    time.sleep(1.2)
    print(f'  A on REMATCH at {time.strftime("%H:%M:%S")}.{int(time.time() * 1000) % 1000:03d}', flush=True)
    g.press('A', 150)
    for k in range(10):
        g.shot(f'left{k}')                                          # (the names count half seconds from the press)
        time.sleep(0.5)
    ok = g.until('replay recorder recording', 90)
    g.menus = False
    t = g.text()[n0:]
    left = re.findall(r"the winner's scene (?:is left|ends) after \d+ updates|winner: (?:sound|the wipe|the cheer)[^\n]*", t)
    say(g, 'REMATCH out of the scene', ok, 'LOOK left0 to left9; ' + ' | '.join(l[:70] for l in left[:6]))
    if ok:
        g.wait(3)
        there(g, men, 120, 'start of the match after the scene')
        g.wait(5)
        say(g, 'they fight again, the match camera is back', None, f'LOOK after; {g.tell(0)} | {g.tell(1)}')
        g.shot('after')
        cams = [l[-140:] for l in open(g.ulog, encoding='utf-8', errors='replace') if 'sym: fixed camera' in l][-3:]
        print('  fixed cameras, the last lines: ' + (' | '.join(c.strip() for c in cams) or 'none'), flush=True)


def finish(g, men, clock):
    """to the match's end, then REMATCH: everybody at the start places again"""
    t0 = time.time()
    if clock:
        while time.time() - t0 < 720 and not g.over():
            g.beat(8)
        how = 'the clock' if g.ended() else None
    else:
        how = g.fight(300)
    sec, n0 = time.time() - t0, len(g.text())
    if 'scene' in sys.argv[3:]:
        say(g, 'a win', how == 'win' or None, f'{how} after {sec:.0f} s; {g.tell(0)}')
        return scene(g, men) if how else None
    g.shot('end')
    ends = [l[12:200] for l in g.text().splitlines() if re.search(r'match end|time (?:is )?up|time limit|\bdraw\b|wins', l, re.I)][-5:]
    say(g, 'the end' + (' by the clock, a draw' if clock else ''), True if how else None, f'{how} after {sec:.0f} s, LOOK end, over; ' + ' | '.join(ends))
    if not how:
        return
    breakups(g)
    ok = g.rematch('over')
    say(g, 'REMATCH', ok, '')
    if ok:
        g.wait(2)
        there(g, men, 120, 'start of the rematch')
    print(f'  since the end: {len(g.text()) - n0} characters of log', flush=True)


def main():
    clock = 'clock' in sys.argv[3:]
    name, men = sys.argv[1], int(sys.argv[2])
    assert START['name'] == name, 'played.json is of another run: ' + START['name']
    g = T.Tripper(name, T.SET + 'symworld', START['run'].replace('\\', '/'), START['pid'])
    try:
        g.wait(20, lambda: 0 in g.s and 1 in g.s)
        g.wait(1, lambda: Foes.foe in g.s)
        g.s = Foes(g.s)
        g.wait(1)
        g.real()
        for line in re.findall(r'.*(?:start places? |start place \d|backstage row|match: rule).*', g.text())[-6:]:
            print('  ' + line[12:260], flush=True)
        g.shot('start')
        there(g, men, 120, 'start')
        if 'watch' in sys.argv[3:]:                                 # (our man only walks about, the others fight: the computer men's own covers)
            T.about(g.run, g.send, 240, g.over)
            g.shot('watched')
            breakups(g)
            return
        g.beat(60)
        g.shot('fight')
        say(g, 'a minute of fight', True if not g.over() else None, g.tell(0))
        for room in () if clock or 'scene' in sys.argv[3:] else (128, 120):
            if g.over():
                say(g, f'gate to {room}', None, 'the match was over')
                break
            if not g.way(room):
                say(g, f'gate to {room}', None, 'he never got through')
                break
            g.wait(4)
            g.shot(f'men_in_{room}')
            there(g, men, room, f'all along to {room}')
            g.beat(30)
        finish(g, men, clock)
        breakups(g)
        t = g.text()
        bad = re.findall('.*(?:' + BAD + ').*', t)
        say(g, 'no lost memory, no full queue, nobody stuck', not bad, ' | '.join(b[12:200] for b in bad[:4]))
        for w in ('model memory', 'memory:', 'heap'):
            ls = [l for l in t.splitlines() if w in l]
            print(f'  {w}: ' + (ls[-1][12:300] if ls else 'no line'), flush=True)
    except SystemExit as e:
        print('player:', e, flush=True)


if __name__ == '__main__':
    main()
