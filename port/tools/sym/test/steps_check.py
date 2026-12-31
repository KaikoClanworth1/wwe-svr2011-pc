"""steps_check.py - do steps and falls sound twice? (row S3; the tests are muted, so by the log; a build from e8b558e1 on)

    py steps_check.py <game.log> <hctp_updates.log>

game.log has a line for every sound that started ("hctp: se <se>.<floor> room .. at (x y z) .. handle <h>"), the update log
says which of them 2011's own steps and falls started ("note <frame> floor sound <se>.<floor> fighter <n> act <a> .. handle <h>").
A started 1, 2, 3 or 33 without such a note is an act's own. Doubled: a floor sound and an act's, or two of one man, of the same kind
(step or fall) closer than 250 ms (100 running) and 10 units. A game with several matches begins the update log anew for each and keeps the
older ones beside the run folder (<run>.hctp_updates_match<n>.log): game.log is cut there and each part read with its own (sym-audio, 25 Dec:
m6_tour2's first match read with the second's log gave 6 false doubles). Exit 1 when there is one, 2 when there is nothing to judge."""
import quiet  # noqa: F401  (ends here while hctp-baseline measures)
import collections
import glob
import os
import re
import sys

SE = re.compile(r'^\[\S+ (\d+):(\d+):([\d.]+)\].*hctp: se (\d+)\.(\d+) room (\d+) at \((-?\d+) (-?\d+) (-?\d+)\) .*handle (-?\d+)')
NOTE = re.compile(r'floor sound (\d+)\.(\d+) fighter (\d+) act (\d+)( running)? handle (-?\d+)')
KEYS = (1, 2, 3, 33)


def parts(game, updates):
    """-> [(the lines of game.log, their update log)], one for each time that log was begun"""
    cut = [[]]
    for l in open(game, encoding='utf-8', errors='replace'):
        if 'hctp: per-update log ' in l and l.rstrip().endswith(': open'):
            cut.append([])
        cut[-1].append(l)
    run = os.path.dirname(os.path.abspath(game))
    old = sorted(glob.glob(glob.escape(run) + '.hctp_updates_match*.log'), key=lambda f: int(re.search(r'match(\d+)\.log$', f)[1]))
    if len(cut) < 3:
        return [(sum(cut, []), updates)]
    if len(old) != len(cut) - 2:
        raise SystemExit('steps: the update log was begun %d times, but %d older ones are there: NOT JUDGED' % (len(cut) - 1, len(old)))
    return list(zip(cut[1:], old + [updates]))


def read(game, updates):
    """-> ([(ms, se, floor, room, x, z, who, act, running)] of the sounds that started, notes in all, notes without a voice)"""
    notes, n, mute = collections.defaultdict(collections.deque), 0, 0
    for l in open(updates, encoding='utf-8', errors='replace'):
        m = NOTE.search(l)
        if m:
            n += 1
            mute += m[6] == '-1'
            notes[m[1], m[2], m[6]].append((int(m[3]), int(m[4]), bool(m[5])))
    out = []
    for l in game:
        m = SE.match(l)
        if m and int(m[4]) in KEYS and m[10] != '-1':
            ms = (int(m[1]) * 3600 + int(m[2]) * 60 + float(m[3])) * 1000
            own = notes[m[4], m[5], m[10]]
            who = own.popleft() if own else (None, None, False)
            out.append((ms, int(m[4]), int(m[5]), int(m[6]), int(m[7]), int(m[9])) + who)
    return out, n, mute


def doubles(sounds):
    out = []
    for i, a in enumerate(sounds):
        for b in sounds[i + 1:]:
            if b[0] - a[0] >= 250:
                break
            if (a[1] == 33) != (b[1] == 33) or abs(a[4] - b[4]) > 10 or abs(a[5] - b[5]) > 10:
                continue
            if a[6] is None and b[6] is None or None not in (a[6], b[6]) and a[6] != b[6]:
                continue                        # (two acts' own sounds are their maker's; two men are two men)
            if b[0] - a[0] < (100 if a[8] or b[8] else 250):
                out.append((a, b))
    return out


def main():
    sounds, n, mute, twice = [], 0, 0, []
    for lines, log in parts(sys.argv[1], sys.argv[2]):
        a, b, c = read(lines, log)
        sounds, n, mute, twice = sounds + a, n + b, mute + c, twice + doubles(a)
    if not n:
        print('steps: no floor sound noted (a build before e8b558e1, SVR2011_TEST_HCTP_LOG not set, or floorse=off)')
        return 2
    kinds = collections.Counter((s[1], s[2], 'floor' if s[6] is not None else 'act') for s in sounds)
    print('steps: %d floor sounds noted, %d of them without a voice' % (n, mute))
    for (se, floor, by), c in sorted(kinds.items()):
        print('  %4d x %d.%d from %s' % (c, se, floor, 'the floor' if by == 'floor' else 'an act'))
    walk = [s for s in sounds if s[6] is not None and s[1] in (1, 2, 3) and 70 <= s[7] <= 77]
    print('  walking (acts 70-77, silent in SYM with empty hands): %d' % len(walk))
    name = lambda s: '%d.%d %s' % (s[1], s[2], 'act sound' if s[6] is None else 'fighter %d act %d' % (s[6], s[7]))  # noqa: E731
    for a, b in twice[:20]:
        t = a[0] / 1000
        print('  DOUBLED %02d:%02d:%06.3f room %d: %s, %d ms later %s' % (t // 3600, t // 60 % 60, t % 60, a[3], name(a), b[0] - a[0], name(b)))
    print('  doubled: %d' % len(twice))
    return 1 if twice else 0


if __name__ == '__main__':
    sys.exit(main())
