"""card_trip.py <run>: BACKSTAGE ACCESS as a player picks it - on the match card with RB, no test variable for the choice (Main, 29 Dec).
Started by ba.ps1 -Steps ..\\..\\sym\\out\\card.steps (route normal: up to the select screen) -Drive.

<run> with 'card3' in its name: only the card of a match with three men (card3.steps), a picture of what it says, then the choice put back.
Otherwise: A up to the card, RB until SYM PLAZA (CARS), the match, then trip_ride.py: the first way in by the switch (aid: SVR2011_TEST_BACKSTAGE_GO=76), its
errand, back by Y at the kerb, and in again by his own Y at the top of the stage (second_trip, as in tm23_e4b). Nobody is put beside the ramp any more:
SVR2011_TEST_PLACE's first put is undone as the match begins (tm29_plazakerbcard, tm19_bc19).
SYM_CARD_BACK=<label>: the choice that stood in the settings before; the card is stepped back to it at the end of a card3 run."""
import glob
import os
import re
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import realmatch as R  # noqa: E402

name = sys.argv[1]
run = sorted(glob.glob(f'{R.MAIN}/*_{name}'))[-1].replace('\\', '/')
WANT = 'SYM PLAZA (CARS)'


def text():
    return open(run + '/game.log', encoding='utf-8', errors='replace').read()


def send(*steps):
    with open(run + '/input.txt', 'a', newline='\n') as f:
        f.write('\n'.join(steps) + '\n')


def until(what, sec, since=0):
    t0 = time.time()
    while time.time() - t0 < sec:
        if what in text()[since:]:
            return True
        time.sleep(0.2)
    return False


def still(t, now, seen, sec=60):
    """baseline, 29 Dec: a walk game ends itself when the match is over or nothing happens for 60 s. t the log since the match began, seen what this keeps.
    Nothing: neither man further than 3 from where he was (a hold that never ends: tm32_plazawalkcard, 107 s), or no new place in the log. -> why, or ''"""
    if 'match end: step 1' in t:
        return 'the match is over'
    at = [(re.findall(rf'pos: person {i} .*? base \(([-\d.]+), [-\d.]+, ([-\d.]+)\)', t[-60000:]) or [None])[-1] for i in (0, 1)]
    at = [a and (float(a[0]), float(a[1])) for a in at]
    was = seen.get('at')
    if not was or any(a and (not b or abs(a[0] - b[0]) + abs(a[1] - b[1]) > 3) for a, b in zip(at, was)):
        seen.update(at=at, since=now)
    return f'nobody has moved for {sec} s' if now - seen['since'] >= sec else ''


def watch(n):
    seen = {}
    while True:
        time.sleep(2)
        if why := still(text()[n:], time.time(), seen):
            time.sleep(3)
            print(f'WALK ENDS ITSELF: {why}', flush=True)
            os._exit(0)                                    # (ba.ps1 then stops this run's game, by its PID)


def chosen():
    return re.findall(r'backstage access: (.+) chosen on the match card', text())


def step_to(label, btn='RB'):
    for _ in range(6):
        if chosen()[-1:] == [label]:
            return True
        n = len(chosen())
        send(f'press {btn} 100')
        t0 = time.time()
        while len(chosen()) == n and time.time() - t0 < 3:
            time.sleep(0.1)
        time.sleep(1.5)                                    # (the picture with the text: SVR2011_TEST_HUD_SHOT)
    return chosen()[-1:] == [label]


def card():
    """A by A up to the card, five seconds between: one A too many starts the match"""
    if not until('script input: where:', 300):
        return print('CARD: the menus were never through', flush=True)
    up = 'row BACKSTAGE ACCESS'                             # (the picture aid's line: the row is drawn. An RB before that is lost - tm29_plazakerbcard, first go)
    for k in range(14):
        if until(up, 5):
            time.sleep(1)
            print(f'CARD: it is up after {k} times A', flush=True)
            return True
        send('press A 100')
    send('shot nocard')
    time.sleep(1)
    print('CARD: NOT REACHED', flush=True)


def main():
    if not card():
        return
    back = os.environ.get('SYM_CARD_BACK', '')
    ok = step_to(WANT)
    print(f'CARD: {WANT} on the card: {ok}; the steps: {chosen()}', flush=True)
    time.sleep(2)
    if 'card3' in name:
        send('shot card3')
        time.sleep(2)
        if back:
            print(f'CARD: put back to {back}: {step_to(back, "LB")}', flush=True)
        return
    if not ok:
        return
    send('shot card')
    n = len(text())
    send('pressuntil A match: rule')
    print(f'CARD: the match loads {until("for this match", 120, n)}', flush=True)
    import trip_ride                                       # (it waits for the first way in, the switch's)
    if 'walk' in name:                                     # (the ring's part of the halts: from the first place logged to the switch's trip)
        until('replay recorder recording', 90, n)          # (the match goes; 'match end: step 0' is written as it loads: tm32_plazawalkcard, not a step walked)
        threading.Thread(target=watch, args=(n,), daemon=True).start()
        away = lambda: any(x in text()[n:] for x in ('men to room 138', 'match end: step 1', 'they stay at the ring - '))  # noqa: E731
        trip_ride.about(run, send, 320, away)
    trip_ride.main()


if __name__ == '__main__':
    try:
        main()
    finally:
        for ln in re.findall(r'(?:backstage access|hud shot): [^\n]*', text())[-40:]:
            print('  log', ln[:230], flush=True)
