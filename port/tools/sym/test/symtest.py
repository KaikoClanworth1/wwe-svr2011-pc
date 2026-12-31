"""symtest.py - scripted SYM room tests (tests/*.txt) through walk.ps1, checked against the game's log.

    py symtest.py tests/first.txt <test> <run name> --mods <folder> --exe <svr2011_dbg.exe> [--dry]

The steps are those of HCTP's objtest.py (its parser is used). expect / never: regular expressions over the "hctp: " and
"sym: " lines, they decide PASS or FAIL; note: wanted lines, reported only. NOT RUN: the match never started or walk.ps1
gave up. One game at a time, and only in one's turn: walk.ps1 waits for memory and for other games, not for the turn.
"""
import argparse
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..', 'hctp', 'test'))
import objtest  # noqa: E402
sys.path.insert(0, HERE)
from wholelog import open  # noqa: E402,A004
import watchdog  # noqa: E402

RUNS = 'E:/SvR2011 Work/hctp/runs'


def load(path, name):
    """-> (the test, its notes; 'arena N' = room.ps1's -Arena, wants SYM_KIT = a kit folder that has it)"""
    import tempfile
    notes, arena, men, more, cur, plain = {}, {}, {}, {}, None, []
    for l in open(path, encoding='utf-8'):
        m = re.match(r'\[([^:\]]+)', l)
        cur = m.group(1).strip() if m else cur
        if l.startswith('note '):
            notes.setdefault(cur, []).append(l[5:].strip())
        elif l.startswith('arena '):
            arena[cur] = l.split()[1]
        elif l.startswith('settings '):              # (the game's own settings, --name=value ..: room.ps1's -GameArg)
            more[cur] = l.split()[1:]
        elif re.match('p[12] ', l):                  # (who plays: room.ps1's -P1, -P2)
            men.setdefault(cur, {})[l[:2].upper()] = l[3:].strip()
        else:
            # (gates and things: Y up to exe_s8, A in a build with HCTP merged in: SYM_USE=A)
            plain.append(re.sub(r'\bpress Y\b', 'press ' + os.environ.get('SYM_USE', 'Y'), l))
    fd, tmp = tempfile.mkstemp()
    with os.fdopen(fd, 'w', encoding='utf-8') as f:
        f.writelines(plain)
    tests = objtest.parse(tmp)
    os.remove(tmp)
    return dict(next(t for t in tests if t['name'] == name), arena=arena.get(name), men=men.get(name, {}), settings=more.get(name, [])), notes.get(name, [])


def main():
    ap = argparse.ArgumentParser()
    for n in ('file', 'test', 'name'):
        ap.add_argument(n)
    ap.add_argument('--mods', required=True)
    ap.add_argument('--exe', required=True)
    ap.add_argument('--work', default='E:/SvR2011 Work/sym/out')
    ap.add_argument('--dry', action='store_true')
    a = ap.parse_args()
    t, notes = load(a.file, a.test)
    if os.environ.get('SYM_SMOKE'):         # (a smoke start: a script never started on the real game, some 30 s of it at the end of a slot; no result for any row)
        t['secs'] = min(int(t['secs']), int(os.environ['SYM_SMOKE']))
        print('SMOKE START of %s s: shows only that the script plays' % t['secs'])
    m = re.search(r'exe_m(\d+)', a.exe)
    if m and int(m[1]) >= 34 and 'SVR2011_TEST_BACKSTAGE_MODS' not in (t['env'] or ''):
        t['env'] = 'SVR2011_TEST_BACKSTAGE_MODS=' + (';' + t['env'] if t['env'] else '')     # (room.ps1 sets it; empty = taken away, as in a player's game)
    if os.environ.get('SYM_USE') == 'A' and 'SVR2011_TEST_BACKSTAGE_MODS=all' not in (t['env'] or ''):
        # (a build with HCTP merged in shows a row only by its own manifest: no game is spent on a row that is off)
        sys.path[:0] = [os.path.join(HERE, '../../hctp')]
        from pack_combined import awake
        off = awake(open(os.path.join(a.mods, t['room'], 'manifest.txt'), 'rb').read())
        if off:
            print('==== %s: NOT RUN %s: this build leaves the row off: %s' % (a.name, t['room'], off))
            return 3
    script = os.path.join(a.work, a.name + '_steps.txt').replace('/', '\\')
    open(script, 'w').write('\n'.join(objtest.script_lines(t['steps'])) + '\n')
    # (a state file costs a frame of about 100 ms: every 30 match frames made 60 fps read 52 in m4_tour1 and m4_tour2, 25 Dec)
    more = '-StateEvery ' + os.environ.get('SYM_STATE_EVERY', '30') + (' -Script "%s"' % script if t['mode'] == 'script' else '')
    for k, v in (('Start', t['start'] and objtest.start_places(t['start'])), ('Park', t['park']), ('Env', t['env'])):
        more += ' -%s "%s"' % (k, v) if v else ''
    for k, v in t['men'].items():
        more += ' -%s "%s"' % (k, v)
    if t['settings']:
        more += ' -GameArg "%s"' % ','.join(t['settings'])
    if t['arena']:
        assert '$Arena' in open(os.path.join(os.environ.get('SYM_KIT') or os.path.join(HERE, '../../hctp/test'), 'room.ps1'),
                                encoding='utf-8').read(), 'this test needs a room.ps1 with -Arena: set SYM_KIT'
        more += ' -Arena ' + t['arena']
    win = lambda p: p.replace('/', '\\')  # noqa: E731
    env = dict(os.environ, SYM_WALK_MORE=more)       # (quotes do not live through -File's arguments)
    cmd = ['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', os.path.join(HERE, 'walk.ps1'), '-Room',
           win(os.path.join(a.mods, t['room'])), '-Name', a.name, '-Secs', str(t['secs']), '-Mode', t['mode'], '-Exe', win(a.exe)]
    if a.dry:
        print(' '.join(cmd), '\n', more, '\n', open(script).read())
        return 0
    done, told = watchdog.start(a.name, a.test, not os.environ.get('SYM_PLAYER'))
    code = subprocess.run(cmd, env=env).returncode
    done.set()
    if told:                    # (no result: the list may play it again)
        print('==== %s: NOT RUN, ended by the watchdog: %s' % (a.name, told[0]))
        return 7
    run = os.path.join(RUNS, a.name)
    try:
        summ = json.load(open(os.path.join(run, 'summary.json'), encoding='utf-8-sig'))
    except (OSError, ValueError):
        summ = {}
    log = os.path.join(run, 'game.log')
    lines = [m.group(1) for m in (re.search(r'\] ((?:hctp|sym): .*)', l) for l in open(log, encoding='utf-8', errors='replace'))
             if m] if os.path.exists(log) else []
    has = lambda e: any(re.search(e, l) for l in lines)  # noqa: E731
    why = ['missing: ' + e for e in t['expect'] if not has(e)] + ['came: ' + e for e in t['never'] if has(e)]
    # (the log's own crash lines: room.ps1 looks for them in the last line only - its `foreach ($l in $L)` writes over $L)
    fell = os.path.exists(log) and re.search(r'(?i)\] (?:.*(?:access violation|unhandled exception|world update stuck))', open(log, encoding='utf-8', errors='replace').read())
    why += ['crashed'] if (summ.get('crashed') or fell) and code != 4 else []
    print('==== %s: %s %s' % (a.name, 'NOT RUN' if code or not summ.get('match_started') else 'FAIL' if why else 'PASS', '; '.join(why)))
    for e in notes:
        print('  %s %s' % ('yes' if has(e) else 'NO ', e))
    seen = {}
    for l in lines:
        if l.startswith('sym: ') or 'door ' in l or 'climb' in l:
            seen[l] = seen.get(l, 0) + 1
    for l, n in list(seen.items())[:60]:
        print('  %3d x %s' % (n, l[:200]))
    return code


if __name__ == '__main__':
    sys.exit(main())
