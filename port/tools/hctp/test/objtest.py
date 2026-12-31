"""objtest.py - scripted object tests (tests/room<N>.txt): walk up to each HCTP object, do what HCTP asks, check what
must happen in the game's log.

    py objtest.py tests/room30.txt [--only <name>[,<name>]] [--dry] [--report <md>] [--mods <folder>] [--prefix r3_]

For each test: the steps become a script_input file, room.ps1 runs it (-Mode script, or ai) with the test's start
places, then every `expect` regex must match a "hctp: " log line and no `never` regex may. A table of PASS / FAIL with
the run folders goes to --report (default E:/SvR2011 Work/hctp/runs/objtest_<file>.md) and stdout. --dry prints the
room.ps1 command lines and script files without starting a game. One game at a time (room.ps1 takes the lock).
"""
import argparse
import json
import math
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
WORK = 'E:/SvR2011 Work/hctp'


def parse(path):
    tests, room = [], None
    cur = None
    for raw in open(path, encoding='utf-8'):
        line = raw.split('#', 1)[0].rstrip() if not raw.lstrip().startswith(('expect', 'never')) else raw.rstrip()
        s = line.strip()
        if not s:
            continue
        m = re.match(r'^\[([^:\]]+):?\s*(.*)\]$', s)
        if m:
            cur = dict(name=m.group(1).strip(), what=m.group(2).strip(), room=room, start='', park='', mode='script',
                       env='', secs=25, steps=[], expect=[], never=[])
            tests.append(cur)
            continue
        word, _, rest = s.partition(' ')
        rest = rest.strip()
        if cur is None:
            if word == 'room':
                room = rest
            continue
        if word in ('room', 'start', 'park', 'mode', 'env'):
            cur[word] = rest
        elif word == 'secs':
            cur['secs'] = int(rest)
        elif word == 'expect':
            cur['expect'].append(rest)
        elif word == 'never':
            cur['never'].append(rest)
        else:
            cur['steps'].append(s)
    return tests


def stick(deg):
    """world direction deg (0 = +z, 90 = +x) -> left stick (right = -x, up = -z)"""
    r = math.radians(deg)
    return int(round(-math.sin(r) * 32767)), int(round(-math.cos(r) * 32767))


def script_lines(steps):
    out = []   # (room.ps1 puts 'until replay recorder recording' and 'wait 1500' first)
    for s in steps:
        w = s.split()
        if w[0] in ('walk', 'run'):
            sx, sy = stick(float(w[1]))
            buttons = w[3] if len(w) > 3 else '-'
            # (run = LB held: 17 Dec calibration r2_calib - LB 0.78 a update, RT 0.28 = walking 0.3)
            if w[0] == 'run':
                buttons = 'LB' if buttons == '-' else 'LB+' + buttons
            out.append('stick L %d %d %d %s 0' % (sx, sy, int(w[2]), buttons))
        elif w[0] == 'press':
            n = int(w[2]) if len(w) > 2 else 1
            gap = int(w[3]) if len(w) > 3 else 150
            for _ in range(n):
                out += ['press %s 100' % w[1], 'wait %d' % max(0, gap - 220)]
        elif w[0] == 'wait':
            out.append('wait %s' % w[1])
        elif w[0] == 'raw':
            out.append(s[4:])
        else:
            raise SystemExit('objtest: unknown step %r' % s)
    out.append('wait 500')
    return out


def start_places(spec):
    """the test's "x,z,deg[,y]" (deg: the way he faces, 0 = +z, 90 = +x) -> the manifest's start= (its facing is the
    fighter yaw in degrees, and a fighter at yaw y faces (-sin y, -cos y): 17 Dec r2_calib - start facing 0 gave yaw 0
    and he faced -z; his strike turned him to yaw 1.92 toward the opponent at (-52, +18), atan2(52, -18) = 1.90)"""
    out = []
    for p in spec.split(';'):
        v = p.split(',')
        v[2] = '%g' % ((float(v[2]) + 180) % 360)
        out.append(','.join(v))
    return ';'.join(out)


def check(run_dir, t):
    log = os.path.join(run_dir, 'game.log')
    lines = []
    if os.path.exists(log):
        for l in open(log, encoding='utf-8', errors='replace'):
            if '] hctp: ' in l:
                lines.append(l.split('] hctp: ', 1)[1].rstrip())
    miss = [e for e in t['expect'] if not any(re.search(e, l) for l in lines)]
    bad = [n for n in t['never'] if any(re.search(n, l) for l in lines)]
    summ = {}
    try:
        summ = json.load(open(os.path.join(run_dir, 'summary.json'), encoding='utf-8-sig'))
    except (OSError, ValueError):
        pass
    ok = not miss and not bad and summ.get('match_started') and not summ.get('crashed')
    why = []
    if not summ.get('match_started'):
        why.append('match did not start')
    if summ.get('crashed'):
        why.append('crashed')
    why += ['missing: ' + e for e in miss] + ['came: ' + n for n in bad]
    return bool(ok), why


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('file')
    ap.add_argument('--only')
    ap.add_argument('--dry', action='store_true')
    ap.add_argument('--report')
    ap.add_argument('--shot-every', default='5', help='seconds between shots (0.5 for pictures of moving props)')
    ap.add_argument('--mods', help='the mods folder (default E:/SvR2011 Work/hctp/mods_b43)')
    ap.add_argument('--prefix', default='t_', help='run names <prefix><file>_<test> (t_ = the first round)')
    a = ap.parse_args()
    if a.mods:
        os.environ['HCTP_MODS'] = a.mods
    tests = parse(a.file)
    if a.only:
        keep = set(a.only.split(','))
        tests = [t for t in tests if t['name'] in keep]
    base = os.path.splitext(os.path.basename(a.file))[0]
    sdir = os.path.join(WORK, 'tests', base)
    os.makedirs(sdir, exist_ok=True)
    rows = []
    for t in tests:
        name = '%s%s_%s' % (a.prefix, base, re.sub(r'[^A-Za-z0-9_]', '_', t['name']))
        sf = os.path.join(sdir, t['name'] + '.txt')
        open(sf, 'w').write('\n'.join(script_lines(t['steps'])) + '\n')
        cmd = ['powershell', '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', os.path.join(HERE, 'room.ps1'),
               '-Room', os.path.join(a.mods, t['room']) if a.mods else t['room'], '-Mode', 'script' if t['mode'] == 'script' else t['mode'], '-Secs', str(t['secs']),
               '-ShotEvery', str(a.shot_every), '-StateEvery', '30', '-Name', name]
        if t['mode'] == 'script':
            cmd += ['-Script', sf]
        if t['start']:
            cmd += ['-Start', start_places(t['start'])]
        if t['park']:
            cmd += ['-Park', t['park']]
        if t['env']:
            cmd += ['-Env', t['env']]
        if a.dry:
            print('%s: %s\n  %s\n  script %s:\n    %s' % (t['name'], t['what'], ' '.join('"%s"' % c if ' ' in c else c for c in cmd), sf,
                                                  '\n    '.join(open(sf).read().splitlines())))
            continue
        print('==== %s' % t['name'], flush=True)
        subprocess.run(cmd)
        ok, why = check(os.path.join(WORK, 'runs', name), t)
        rows.append((t['name'], 'PASS' if ok else 'FAIL', '; '.join(why), name))
        print('  %s %s' % ('PASS' if ok else 'FAIL', '; '.join(why)), flush=True)
    if rows:
        rep = a.report or os.path.join(WORK, 'runs', 'objtest_%s%s.md' % (a.prefix, base))
        with open(rep, 'w', encoding='utf-8') as fh:
            fh.write('| test | result | why | run |\n|---|---|---|---|\n')
            for r in rows:
                fh.write('| %s | %s | %s | %s |\n' % r)
        print(open(rep, encoding='utf-8').read())


if __name__ == '__main__':
    main()
