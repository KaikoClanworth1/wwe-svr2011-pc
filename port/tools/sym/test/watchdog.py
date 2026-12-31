"""watchdog.py - ends a test game that stands still through a fault of the TEST (SYM Main, 25 Dec: three games of 6 to 8 minutes lost that way).

symtest.py starts it beside every game, so it covers realmatch.py's too. Counted from the match's start (the replay recorder's line), it ends the run with
end_run.ps1 (only this run's game, by PID; the list ends too) and says why in one line:
  1. the per-update log that the scripts read is not there, or has not grown for LOG seconds while a match is on (not after "match end", not in a pause test);
  2. our man has not left his start place and the script has not pressed anything for STEP seconds (a script that does press: STILL seconds).
The run is then no result: its line has "NOT RUN", so the same list plays it again. Look at the cause first.
"""
import os
import re
import subprocess
import threading
import time

import cores

LOG, STEP, STILL, AWAY = 15, 20, 45, 4.0
HERE = os.path.dirname(os.path.abspath(__file__))
RUNS = 'E:/SvR2011 Work/hctp/runs'
MAIN = 'D:/Xbox Games Ports/WWE Smackdown Vs Raw 2011/port/runs/svrtest'
FROZEN = 'G:/My Programs/Port Control/frozen.txt'
BEGIN, END = 'frame rate: replay recorder recording', 'match end: step'
PLACE = re.compile(r'^u \d+ i=0 .*?\bpos=(-?[\d.]+),(-?[\d.]+),(-?[\d.]+)', re.M)


def new(path, at):
    """what was written after the place at -> (text, the new place, was there anything new); a file that was cut begins again"""
    try:
        with open(path, 'rb') as f:
            size = f.seek(0, 2)
            if size == at:
                return '', at, False
            f.seek(at if size > at else 0)
            return f.read().decode('utf-8', 'replace'), size, True
    except OSError:
        return '', at, False


class Dog:
    """looks once a second; look() -> why the game has to end, or None"""
    def __init__(self, run, ulog, pause=False, scripted=False):
        self.game, self.keys, self.ulog, self.pause, self.scripted = run + '/game.log', run + '/input.txt', ulog, pause, scripted
        self.at, self.on, self.first, self.left, self.t0, self.grown, self.step, self.said = {}, False, None, False, None, 0, None, ''

    def read(self, path):
        text, self.at[path], more = new(path, self.at.get(path, 0))
        return text, more

    def look(self, now, frozen=False):
        text, _ = self.read(self.game)
        text = self.said + text                                    # (a line may come in two halves)
        self.said = text[-60:]
        b, e = text.rfind(BEGIN), text.rfind(END)
        if max(b, e) >= 0:
            on = b > e
            if on and not self.on:
                self.grown = now
                self.t0 = self.t0 or now
            self.on = on
        ulog, more = self.read(self.ulog)
        keys, _ = self.read(self.keys)
        if self.t0 is None:
            return None
        if more or frozen or not self.on:
            self.grown = now
        if frozen:
            self.t0 += 1
        if now - self.t0 > 1 and any(l.strip() and not l.startswith(('shot', 'wait', 'until', '#')) for l in keys.splitlines()):
            self.step = now
        for m in PLACE.finditer(ulog):
            p = float(m[1]), float(m[3])
            if self.first is None and now - self.t0 >= 2:          # (the first 2 s: put on his place, pushed out of a thing)
                self.first = p
            if self.first and abs(p[0] - self.first[0]) + abs(p[1] - self.first[1]) > AWAY:
                self.left = True
        if self.on and not self.pause and now - self.grown > LOG:
            return f'the log the script reads has not grown for {LOG} s: {self.ulog}' + ('' if os.path.exists(self.ulog) else ' (it is not there)')
        if self.on and not self.left and not self.scripted:
            if self.step is None and now - self.t0 > STEP:
                return f'our man stands on his start place and the script has pressed nothing for {STEP} s'
            if now - self.t0 > STILL:
                return f'our man has not left his start place in {STILL} s'
        return None


def held():
    try:
        return 'svr2011' in open(FROZEN, encoding='utf-8', errors='replace').read()
    except OSError:
        return False


def watch(name, test, scripted, done, told):
    """the thread: told gets the reason"""
    import glob
    since, run = time.time() - 5, None
    while not run and not done.wait(1):
        run = next((r for r in sorted(glob.glob(f'{MAIN}/*_{name}'), reverse=True) if os.path.getctime(r) > since), None)
    if done.is_set():
        return
    dog = Dog(run, f'{RUNS}/{name}.hctp_updates.log', bool(re.search('pause|quitgate|session', test)), scripted)
    core = cores.Cores(since)
    while not done.wait(1):
        line = core.look(time.time())
        if line:
            print(line, flush=True)
        why = dog.look(time.time(), held())
        if why:
            told.append(why)
            print(f'WATCHDOG: {why}; the game is ended', flush=True)
            subprocess.run(['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', os.path.join(HERE, 'end_run.ps1'), '-Name', name])
            return


def start(name, test, scripted):
    done, told = threading.Event(), []
    threading.Thread(target=watch, args=(name, test, scripted, done, told), daemon=True).start()
    return done, told


if __name__ == '__main__':                                          # (its own test, no game)
    import tempfile

    def play(what, secs=70):
        d = tempfile.mkdtemp()
        u, g, k = d + '/u.log', d + '/game.log', d + '/input.txt'
        add = lambda f, s: open(f, 'a').write(s)  # noqa: E731
        add(g, END + ' 0\n'), add(k, 'press A 40\n')
        dog = Dog(d, d + '/none.log' if what == 'other log' else u, what == 'pause')
        for t in range(secs):
            if t == 3:
                add(g, BEGIN + '\n')
            if not (what in ('stops', 'pause') and t > 30) and not (what == 'after the end' and t > 40):
                x = 100 + (t if what not in ('stands', 'presses') else 0)
                add(u, f'u {t} i=0 room=132 act=1 pos={x}.00,-0.63,-400.00 body=1\n')
            if what not in ('stands',) and t > 5:
                add(k, 'stick L 0 1 90\n')
            if what == 'stands' and t > 5:
                add(k, 'shot x\n')
            if what == 'after the end' and t == 40:
                add(g, END + ' 0\n')
            why = dog.look(1000 + t, what == 'frozen')
            if why:
                return t - 3, why
        return None
    for what, right in (('plays', None), ('stands', 21), ('presses', 46), ('other log', 16), ('stops', 43), ('after the end', None), ('pause', None)):
        got = play(what)
        print('ok ' if (got and got[0]) == right else 'BAD', what, got)
