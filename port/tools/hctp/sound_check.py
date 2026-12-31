"""sound_check.py - does every sound an HCTP room must have play, and is it not silent? (tests are muted: by the log)
A copy of tools/sym/test/sound_check.py (sym-audio, d651d174) with HCTP's own cases: what the room code plays, the songs' echoes, a weapon's break sound.

    py sound_check.py list <set folder> <out.tsv>        the sounds each room must have, from its hctp.txt files, with each file's own level
    py sound_check.py <list.tsv> <game.log> [<game.log> ...] [--brief]

The set folder holds <mod>/hctp.txt (or rows/<mod>/hctp.txt: an unpacked package). A line of the list, tab separated:
    room  kind  sound  files  average dB  peak dB  seconds  what plays it
room 0 = the match's songs and their echoes. kind: always (song, bed, water layer) | echo | act | weapon | code | floor | spare (floor 0 of a sound that has floor 1 too, with
only acts to play it: the core always gives a man's or an object's act a floor from 1 on, so no game can show it).

In the log, two things together prove a sound:
    hctp: se <se>.<floor> room <r> .. handle <0 or more> | hctp: amb start <r> <file> handle .. | hctp: music start|next|restart <file> handle ..
    sound level: start|end <mod>/<folder>/<file> volume .. average .. peak ..     (only with SVR2011_TEST_SOUND_LEVELS=1, a build from exe_m34 on)
A handle alone is only a free player: whether the file opened, the level shows. The level is of the file in that game, not of the one call: a sound two
rooms share is proven for both when each has its call. Answers: ok | no level (called, nothing recorded) | FAULT | not called (the game didn't do it: open).
Exit 0: no fault; 1: a fault; 2: no room of the list in the log; 7: QUIET.flag. Nothing here says how it sounds."""
import collections
import glob
import math
import os
import re
import subprocess
import sys

if os.path.exists('E:/SvR2011 Work/hctp/QUIET.flag'):
    print('sound_check: QUIET.flag is there (hctp-baseline measures): not now')
    sys.exit(7)

NEAR_ZERO = -60.0   # (a peak under this, as decoded, is silence; the quietest file of the rooms peaks at -38)
WEAKER = 10.0       # (dB: a sound given whole may not be weaker than its file by more)
CODE = {(30, '162.0'): 'the steam jet', (31, '33.5'): 'a man hits a car', (31, '111.0'): 'a car is crushed', (31, '148.0'): "the bike's engine (loop)",
        (31, '150.0'): "the forklift's engine (loop)", (32, '138.0'): 'the sandbag', (32, '140.0'): 'the wall breaks', (33, '109.0'): 'the taxi blows up',
        (33, '110.0'): 'run over by a taxi', (33, '154.0'): 'the shop window', (33, '159.0'): 'the helicopter (loop)', (34, '157.0'): 'the extinguisher sprays'}
FEET = {1: 'a light step', 2: 'a step, a run', 3: 'a stamp, a landing', 33: 'a fall'}

SE = re.compile(r'hctp: se (\d+)\.(\d+) room (\d+) at .* handle (-?\d+)')
AMB = re.compile(r'hctp: amb start (\d+) (\S+) handle (-?\d+)')
ECHO = re.compile(r'hctp: music echo (\S+/bgm\d+\.mp3) handle (-?\d+)')
SONG = re.compile(r'hctp: music (?:start|next|restart) (\S+) handle (-?\d+)')
LEVEL = re.compile(r'sound level: (start|end) (.+?) volume ([\d.]+)(?: \(highest ([\d.]+)\))?, (?:its first ([\d.]+) s: )?average (-?[\d.]+) dB, '
                   r'peak (-?[\d.]+) dB(?:, at its volume (-?[\d.]+) dB, ([\d.]+) s given, ([\d.]+) s played)?')
WARN = re.compile(r'sound level: (SILENT|NOT PLAYED) (.+?): |user music: (cannot open|cannot decode|cannot read|no voice for) (.+?)\s*$|hctp: amb \d+: (.+?) (missing)')


def base(p):
    """a file's name; a song's echo has the song's own: that one with its folder"""
    p = re.split(r'[/\\]', p.strip())
    return '/'.join(p[-2:] if len(p) > 1 and p[-2].startswith('echo_') else p[-1:])


# ---------------------------------------------------------------------------------------------------------------------------------- the list

def level(p, known={}):
    """-> (average dB, peak dB, seconds) of a sound file"""
    k = base(p), os.path.getsize(p)
    if k not in known:
        def db(v):
            return 20 * math.log10(max(v, 1e-6))
        if p.lower().endswith('.wav'):
            import wave
            import numpy as np
            with wave.open(p) as w:
                x = np.frombuffer(w.readframes(w.getnframes()), '<i2').astype('f4') / 32768
                s = w.getnframes() / w.getframerate()
            known[k] = (db(float(np.sqrt((x * x).mean()))), db(float(abs(x).max())), s) if len(x) else (-120.0, -120.0, 0.0)
        else:
            sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
            import svr10_superstar
            e = subprocess.run([svr10_superstar.ffmpeg(), '-hide_banner', '-i', p, '-af', 'volumedetect', '-f', 'null', '-'], capture_output=True,
                               text=True, encoding='utf-8', errors='replace').stderr
            h, m, s = re.search(r'Duration: (\d+):(\d+):([\d.]+)', e).groups()
            v = [max(float(re.search(n + r'_volume: (\S+)', e)[1]), -120.0) for n in ('mean', 'max')]
            known[k] = v[0], v[1], int(h) * 3600 + int(m) * 60 + float(s)
    return known[k]


def rows(folder):
    """-> {(room, sound): [kind, [paths], {what}]} of a set, and the files no folder has. A room that has a folder of its own is taken from there
    alone: a world's acts are those of all its rooms, and which room can play one is not said"""
    out, lost, own = {}, set(), set()
    texts = sorted(glob.glob(os.path.join(glob.escape(folder), '*', 'hctp.txt')) + glob.glob(os.path.join(glob.escape(folder), 'rows', '*', 'hctp.txt')))
    if not texts:
        raise SystemExit('sound_check: no hctp.txt in ' + folder)
    held = {t: {int(l.split()[1]) for l in open(t, encoding='utf-8', errors='replace') if re.match(r'(se|amb) [1-9]', l)} for t in texts}
    for t in sorted(texts, key=lambda t: (len(held[t]), t)):
        if len(held[t]) == 1:
            own |= held[t]
        songs = ''
        d, ses, acts, weps = os.path.dirname(t), {}, collections.defaultdict(set), collections.defaultdict(list)
        for l in open(t, encoding='utf-8', errors='replace'):
            w = l.split('#')[0].split()
            if w and w[0] in ('se', 'amb'):
                lost.update(f for f in (os.path.join(d, x) for x in (w[4:] if w[0] == 'se' else w[2:3])) if not os.path.exists(f))
                if w[0] == 'amb' and w[1] == '0':  # (the winner's scene's cheer: only after a win, 'hctp: winner:' in the log)
                    continue
                if len(held[t]) > 1 and int(w[1]) in own:
                    continue
            if len(w) > 1 and w[0] == 'music':
                for f in glob.glob(os.path.join(glob.escape(os.path.join(d, w[1])), 'bgm*.mp3')):
                    out.setdefault((0, os.path.basename(f)), ['always', [f], {'the match song'}])
                    songs = os.path.dirname(f)
            elif len(w) > 2 and w[0] == 'musicecho':
                for f in glob.glob(os.path.join(glob.escape(os.path.join(songs, w[2])), 'bgm*.mp3')):
                    out.setdefault((0, base(f)), ['echo', [f], {"the song's echo"}])
                if not os.path.exists(os.path.join(songs, w[2], 'chip.txt')):
                    lost.add(os.path.join(songs, w[2], 'chip.txt'))
            elif len(w) > 2 and w[0] == 'amb':
                bed = not any(k[0] == int(w[1]) and v[2] == {'the bed'} and k[1] != base(w[2]) for k, v in out.items())
                out.setdefault((int(w[1]), base(w[2])), ['always', [os.path.join(d, w[2])], {'the bed' if bed else 'a layer over the bed'}])
            elif len(w) > 4 and w[0] == 'se':
                ses[int(w[1]), int(w[2]), int(w[3])] = [os.path.join(d, f) for f in w[4:]]
            elif len(w) > 4 and w[0] == 'actse':
                acts[int(w[3])].add(int(w[1]))
            elif len(w) > 3 and w[0] == 'wepse':
                weps[int(w[2])].append(w[1] + ' hit')
                weps[int(w[3])].append(w[1] + ' drop')
                if len(w) > 4 and w[4].isdigit() and int(w[4]):
                    weps[int(w[4])].append(w[1] + ' break')
        for (room, se, floor), files in ses.items():
            r = out.setdefault((room, '%d.%d' % (se, floor)), ['', files, set()])
            what, plain = r[2], not floor
            if se in FEET and ((room, se, 1) not in ses or not plain):
                what.add('floor|' + FEET[se])
            if (room, '%d.%d' % (se, floor)) in CODE:
                what.add('code|' + CODE[room, '%d.%d' % (se, floor)])
            if plain:
                what.update('weapon|' + n for n in weps[se])
            if acts[se] and (not plain or (room, se, 1) not in ses):
                what.update('act|%d' % a for a in acts[se])
    for r in out.values():
        if not r[0]:
            by = collections.defaultdict(list)
            for x in sorted(r[2]):
                by[x.split('|')[0]].append(x.split('|')[1])
            r[0] = next((k for k in ('code', 'weapon', 'floor', 'act') if k in by), 'spare')
            r[2] = {'; '.join((k + ' ' if k == 'act' else '') + ' '.join(v) if k == 'act' else ', '.join(v) for k, v in by.items())} if by else {'-'}
    return out, lost


def write_list(folder, path):
    out = ['room\tkind\tsound\tfiles\taverage dB\tpeak dB\tseconds\twhat plays it']
    table, lost = rows(folder)
    faults = len(lost)
    for f in sorted(lost):
        print('MISSING', f)
    for (room, sound), (kind, files, what) in sorted(table.items(), key=lambda r: (r[0][0], [int(x) if x.isdigit() else x for x in
                                                                                                 re.split(r'(\d+)', r[0][1])])):
        there = [f for f in files if os.path.exists(f)]
        v = [level(f) for f in there]
        for f, x in zip(there, v):
            if x[1] < NEAR_ZERO:
                faults += 1
                print('SILENT FILE', room, sound, f)
        out.append('\t'.join([str(room), kind, sound, ' '.join(base(f) for f in files), *(' '.join(p % x[i] for x in v) for i, p in enumerate(
            ('%.1f', '%.1f', '%.2f'))), ', '.join(sorted(what))]))
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(out) + '\n')
    print('%d sounds, %d fault(s): %s' % (len(out) - 1, faults, path))
    return 1 if faults else 0


# ----------------------------------------------------------------------------------------------------------------------------- the comparison

def read_logs(paths):
    calls, levels, warns, rooms = collections.defaultdict(lambda: [0, 0]), collections.defaultdict(list), collections.defaultdict(set), set()
    for p in paths:
        for l in open(p, encoding='utf-8', errors='replace'):
            if (m := SE.search(l)):
                k, h = (int(m[3]), '%s.%s' % (m[1], m[2])), int(m[4])
            elif (m := AMB.search(l)):
                k, h = (int(m[1]), base(m[2])), int(m[3])
            elif (m := ECHO.search(l)):
                k, h = (0, m[1]), int(m[2])
            elif (m := SONG.search(l)):
                k, h = (0, base(m[1])), int(m[2])
            else:
                if (m := LEVEL.search(l)):
                    levels[base(m[2])].append(dict(end=m[1] == 'end', volume=float(m[4] or m[3]), average=float(m[6]), peak=float(m[7]),
                                                   given=float(m[9] or m[5] or 0), played=float(m[10]) if m[10] else None))
                elif (m := WARN.search(l)):
                    warns[base(m[2] or m[4] or m[5])].add(m[1] or m[3] or m[6])
                continue
            rooms.add(k[0])
            calls[k][0 if h >= 0 else 1] += 1
    return calls, levels, warns, rooms - {0}


def judge(row, calls, levels, warns, rooms, heard_levels):
    room, kind, sound, files, average, _, seconds, _ = row
    files = files.split()
    good, refused = calls.get((int(room), sound), (0, 0))
    said = {w for f in files for w in warns.get(f, ())}
    if refused and not good:
        return 'FAULT', 'called %d times, no player free' % refused
    if not good:
        if kind == 'echo' and calls.get((0, sound.split('/')[1]), (0, 0))[0] and not any(  # (which echo: the room's world has one kind)
                k[0] == 0 and k[1].endswith('/' + sound.split('/')[1]) for k in calls):
            return 'FAULT', 'its song was played, the echo not'
        if kind == 'always' and int(room) in rooms:
            return 'FAULT', 'the room was played, this never started'
        return 'not called', ''
    if said:
        return 'FAULT', ', '.join(sorted(said))
    got = [(f, x) for f in files for x in levels.get(f, ())]
    if not got:
        return ('FAULT', 'called, but no level line for its file, though others have one') if heard_levels else ('no level', '')
    f, x = max(got, key=lambda g: (g[1]['peak'] > NEAR_ZERO, g[1]['volume'] > 0, g[1]['end'], g[1]['peak']))
    i = files.index(f)
    full, length = float(average.split()[i]), float(seconds.split()[i])
    text = 'average %.1f dB, peak %.1f dB, volume %.3f%s' % (x['average'], x['peak'], x['volume'],
                                                             '' if x['played'] is None else ', %.2f s played' % x['played'])
    if x['peak'] <= NEAR_ZERO:
        if kind == 'always' and length > x['given'] + 0.5:
            return 'no level', 'stopped or still going before its sound came (%.0f of %.0f s)' % (x['given'], length)
        return 'FAULT', 'silent: ' + text
    if x['volume'] <= 0 and not x['end']:
        return 'no level', 'started at volume 0 (a far loop does), its end is not in the log'
    if x['volume'] <= 0:
        return 'FAULT', 'its volume was never above 0: ' + text
    if x['end'] and x['given'] >= 0.95 * length and x['average'] < full - WEAKER:
        return 'FAULT', 'weaker than its file (%.1f dB): %s' % (full, text)
    if x['end'] and not x['played']:
        return 'FAULT', 'nothing of it was played: ' + text
    return 'ok', text


def compare(path, logs, brief):
    table = [l.rstrip('\n').split('\t') for l in open(path, encoding='utf-8')][1:]
    calls, levels, warns, rooms = read_logs(logs)
    known = {(int(r[0]), r[2]) for r in table}
    for (room, sound), n in list(calls.items()):   # (the log names the floor asked for; a room without it plays floor 0's file)
        plain = room, sound.split('.')[0] + '.0'
        if (room, sound) not in known and plain in known and re.fullmatch(r'\d+\.\d+', sound):
            calls[plain] = [x + y for x, y in zip(calls.pop((room, sound)), calls.get(plain, (0, 0)))]
    if not rooms & {int(r[0]) for r in table}:
        print('sound_check: no room of the list in the log: NOT JUDGED')
        return 2
    if not levels:
        print('(no level lines: SVR2011_TEST_SOUND_LEVELS=1 was not set, or the build is older than exe_m34. Only the calls are judged)')
    total, by_room = collections.Counter(), collections.defaultdict(list)
    for r in table:
        if r[1] != 'spare' and (int(r[0]) in rooms or r[0] == '0'):
            by_room[int(r[0])].append((r, *judge(r, calls, levels, warns, rooms, bool(levels))))
    songs = by_room.pop(0, [])
    if songs and not any(s in ('ok', 'no level') for _, s, _ in songs):
        songs = songs + [(['0', 'always', 'song', '', '', '', '', 'any song'], 'FAULT', 'no song started')]
    for room, found in [(0, songs)] + sorted(by_room.items()):
        n = collections.Counter(s for _, s, _ in found)
        total += n
        print('\n%s: %s' % ('songs' if not room else 'room %d' % room, ', '.join('%d %s' % (v, k) for k, v in sorted(n.items()))))
        for r, state, text in found:
            if state == 'FAULT' or (not brief and state != 'not called'):
                print('  %-9s %-20s %s%s' % (state, r[2], r[7][:60], '  | ' + text if text else ''))
        if (still := [r[2] for r, s, _ in found if s == 'not called']) and not brief:
            print('  not called: ' + ' '.join(still))
    if (extra := sorted(k for k in calls if k not in known and k[0])):
        print('\nplayed, not in the list: ' + ' '.join('%d:%s' % k for k in extra))
    print('\n' + ', '.join('%d %s' % (v, k) for k, v in sorted(total.items())))
    return 1 if total['FAULT'] else 0


if __name__ == '__main__':
    a = [x for x in sys.argv[1:] if x != '--brief']
    if len(a) == 3 and a[0] == 'list':
        sys.exit(write_list(a[1], a[2]))
    if len(a) < 2:
        sys.exit(__doc__)
    sys.exit(compare(a[0], a[1:], '--brief' in sys.argv))
