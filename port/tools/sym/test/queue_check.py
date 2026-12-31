"""queue_check.py - did the game's buffer for draw commands run full? (asked for by Limit Breaking, 24 Dec; walk.ps1 and
play_test.ps1 run it after every game)

    py queue_check.py <run folder or game.log> ...

(1) "render command queue <address> full (...": one drawing thread's part ran out, the game then writes to address 0.
(2) "render command queue N% full in a match", N 40 or more: a warning sign only.
A hit is told with the room, how many people, where they stand and the camera: the crash report's eye, else the nearest picture
(the camera's place is in the log only after a crash). Exit 1 on a hit, 2 when a log cannot be read."""
import glob
import json
import os
import re
import sys

FULL = re.compile(r'render command queue [0-9A-Fa-f]{8} full \(')
PART = re.compile(r'render command queue (\d+)% full in a match')
WARN = 40


def check(path):
    """-> (the hits' lines, the most % seen)"""
    log = os.path.join(path, 'game.log') if os.path.isdir(path) else path
    run = os.path.dirname(log)
    lines = open(log, encoding='utf-8', errors='replace').read().splitlines()
    room, state, people, shot, most, out = '?', '', '?', '', 0, []
    eye = next((m.group(1) for l in reversed(lines) for m in [re.search(r'box:\s+camera: (.*eye.*)', l)] if m), '')
    for k, l in enumerate(lines):
        if m := re.search(r'SVRDBG: state (\S+) \((\d+) people\)', l):
            state, people = m.groups()
        elif m := re.search(r'SVRDBG: shot (\S+)', l):
            shot = m.group(1)
        elif m := re.search(r'\broom[ =](\d{2,3})\b', l):
            room = m.group(1)
        p = PART.search(l)
        most = max(most, int(p.group(1))) if p else most
        if not (FULL.search(l) or p and int(p.group(1)) >= WARN):
            continue
        after = next((m.group(1) for q in lines[k:] for m in [re.search(r'SVRDBG: shot (\S+)', q)] if m), '')
        out.append('%s %s' % ('QUEUE FULL' if FULL.search(l) else 'QUEUE WARNING', l[:200]))
        out.append('    run %s, room %s (the last one the log names), %s people, pictures before / after: %s / %s, camera: %s' % (
            os.path.basename(os.path.abspath(run)), room, people, shot or '-', after or '-', eye or 'not in the log, see the pictures'))
        f = os.path.join(run, state)
        if state and os.path.exists(f):
            for q in json.load(open(f, encoding='utf-8')).get('people', []):
                out.append('    %s at %s' % (q.get('name'), q.get('position')))
        out.append('    log: ' + os.path.abspath(log))
    return out, most


def main():
    code = 0
    for a in (f for p in sys.argv[1:] for f in (sorted(glob.glob(p)) or [p])):
        try:
            out, most = check(a)
        except OSError as e:
            print('render command queue: NOT CHECKED, %s' % e)
            code = max(code, 2)
            continue
        print('\n'.join(out) if out else 'render command queue: %s in a match (%s)' % (
            'at most %d%%' % most if most else 'no 10% step', os.path.basename(a)) + ', no hit')
        code = 1 if out else code
    return code


if __name__ == '__main__':
    sys.exit(main())
