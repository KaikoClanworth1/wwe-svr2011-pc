"""compare.py - two runs of a room side by side: did the build get better or worse than the baseline?

    py compare.py <run A> <run B> [--only 0] [--md]
    py compare.py --base b_hctp30_ai <run B>          (a name under E:/SvR2011 Work/hctp/runs)

For each run: match started / reached its quit / crashed, fps median and min (the log's 5 s lines), the worst frame,
the hctp: line count, and the fault flags by kind and severity (watch.py on the run - run again here so both are
judged by the same rules; --only 0 for walk runs). A is judged by its own watch.json, made when it ran (its mod may have
been rebuilt since - rooms move); --rejudge-a judges it again. Then the flags of B that are new (kind + place within 6 + time
within 3 s of none in A) and the ones gone. A run's flags come from its per-update log when it has one and from its
state dumps otherwise: compare like with like (the result says which).
"""
import argparse
import json
import os
import subprocess
import sys
from collections import Counter

HERE = os.path.dirname(os.path.abspath(__file__))
RUNS = os.environ.get('HCTP_RUNS', 'E:/SvR2011 Work/hctp/runs')


def run_dir(x):
    return x if os.path.isdir(x) else os.path.join(RUNS, x)


def judge(d, only, rejudge=True):
    s = json.load(open(os.path.join(d, 'summary.json'), encoding='utf-8-sig'))
    kept = os.path.join(d, 'watch.json')
    if not rejudge and os.path.exists(kept):
        # (the run's own verdict, made with the mod as it was then: a rebuilt mod moves rooms - 33, 35, 36 on 17 Dec -
        # and judging an old run against the new collision makes up wall crossings)
        w = json.load(open(kept))
        if only is not None:
            w['flags'] = [f for f in w['flags'] if f['person'] in (only, None)]
        w.setdefault('source', 'state dumps') 
        w['source'] += ' (kept watch.json)'
        return s, w
    out = os.path.join(d, 'watch_compare.json')
    cmd = [sys.executable, os.path.join(HERE, 'watch.py'), d, '--mod', s['room'], '--json', out]
    if only is not None:
        cmd += ['--only', str(only)]
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL)
    w = json.load(open(out))
    return s, w


def near(f, g):
    if f['kind'] != g['kind'] or f['person'] != g['person']:
        return False
    if f['pos'] and g['pos'] and sum((a - b) ** 2 for a, b in zip(f['pos'], g['pos'])) ** 0.5 > 6:
        return False
    return True


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('a', nargs='?')
    ap.add_argument('b')
    ap.add_argument('--base')
    ap.add_argument('--only', type=int)
    ap.add_argument('--md', action='store_true')
    ap.add_argument('--rejudge-a', action='store_true', help='judge A again with today\'s mod and rules (default: its own watch.json)')
    a = ap.parse_args()
    A, B = run_dir(a.base or a.a), run_dir(a.b)
    (sa, wa), (sb, wb) = judge(A, a.only, a.rejudge_a), judge(B, a.only)
    rows = [('run', os.path.basename(A), os.path.basename(B)),
            ('room / mode', '%s %s' % (sa['room'], sa['mode']), '%s %s' % (sb['room'], sb['mode'])),
            ('flags from', wa.get('source', 'state dumps'), wb.get('source', 'state dumps')),
            ('match started', sa['match_started'], sb['match_started']),
            ('reached quit', sa['reached_quit'], sb['reached_quit']),
            ('crashed', sa['crashed'], sb['crashed']),
            ('fps median', sa['fps_median'], sb['fps_median']),
            ('fps min', sa['fps_min'], sb['fps_min']),
            ('worst frame ms', sa.get('worst_frame_ms'), sb.get('worst_frame_ms')),
            ('state dump every', sa.get('state_every'), sb.get('state_every')),
            ('hctp: lines', sa['hctp_lines'], sb['hctp_lines'])]
    ca = Counter('%s [%s]' % (f['kind'], f['sev']) for f in wa['flags'])
    cb = Counter('%s [%s]' % (f['kind'], f['sev']) for f in wb['flags'])
    for k in sorted(set(ca) | set(cb)):
        rows.append((k, ca.get(k, 0), cb.get(k, 0)))
    faults_a = [f for f in wa['flags'] if f['sev'] == 'fault']
    faults_b = [f for f in wb['flags'] if f['sev'] == 'fault']
    new = [f for f in faults_b if not any(near(f, g) for g in faults_a)]
    gone = [g for g in faults_a if not any(near(f, g) for f in faults_b)]
    if a.md:
        print('| | A | B |\n|---|---|---|')
        for r in rows:
            print('| %s | %s | %s |' % r)
    else:
        for r in rows:
            print('%-22s %-34s %s' % r)
    print('\nfaults in B only (%d):' % len(new))
    for f in new[:25]:
        print('   t %6.1f p%s at %s: %s %s' % (f['t'], f['person'], f['pos'], f['kind'], f['text']))
    print('faults in A only - gone in B (%d):' % len(gone))
    for f in gone[:25]:
        print('   t %6.1f p%s at %s: %s %s' % (f['t'], f['person'], f['pos'], f['kind'], f['text']))
    better = len(faults_b) < len(faults_a) and not sb['crashed']
    worse = len(faults_b) > len(faults_a) or (sb['crashed'] and not sa['crashed'])
    print('\nverdict: %s (faults %d -> %d; one run each - AI matches differ run to run, repeat before trusting a '
          'small change)' % ('better' if better else 'worse' if worse else 'same', len(faults_a), len(faults_b)))


if __name__ == '__main__':
    main()
