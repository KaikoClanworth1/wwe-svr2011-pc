"""sound_check.py - does every sound a room must have play, and is it not silent? (tests are muted: by the log; made for SYM, reads HCTP's sets too)

    py sound_check.py list <set folder> <out.tsv>        the sounds each room must have, from its hctp.txt files, with each file's own level
    py sound_check.py <list.tsv> <game.log> [<game.log> ...] [--brief]
    py sound_check.py same <before.log> <after.log>      an HCTP room before and after SYM's patches: HCTP's rules, and each file as loud as before
    py sound_check.py cheer <game.log>                   the winner's sound: starts, fades only in the scene, SYM's crowd cut at full level (a win, played on)

The list holds numbers measured from the disc's sounds: it never goes into the repo (F:\\SvR2011 Work\\sym). No default, always a path.

The set folder holds <mod>/hctp.txt (or rows/<mod>/hctp.txt: an unpacked package). A line of the list, tab separated:
    room  kind  sound  files  average dB  peak dB  seconds  what plays it
room 0 = the match's songs. kind: always (song, bed, street layer) | act | weapon | code | floor | spare (floor 0 of a sound that has floor 1 too, with
only acts to play it: judged only when called. SYM's patch gives an object's act floor 0; without it no game can show one).

In the log, two things together prove a sound:
    hctp: se <se>.<floor> room <r> .. handle <0 or more> | hctp: amb start <r> <file> handle .. | hctp: music start|next|restart <file> handle ..
    sound level: start|end <mod>/<folder>/<file> volume .. average .. peak ..     (only with SVR2011_TEST_SOUND_LEVELS=1, a build from exe_m34 on)
    hctp: winner: .. cheer handle <0 or more>        (kind winner: the crowd of the winner's scene, only after a win)
SYM's five points (the patches in sym-sound-audio) are judged by themselves when the log's `se` lines name their file, as that patch makes them: the song and its
loop, distance, versions, open gateways, floors (and the Boiler Room's stairs). There "not seen" is no fault: the game didn't do it.
A handle alone is only a free player: whether the file opened, the level shows. The level is of the file in that game, not of the one call: a sound two
rooms share is proven for both when each has its call. Answers: ok | no level (called, nothing recorded) | FAULT | not called (the game didn't do it: open).
Exit 0: no fault; 1: a fault; 2: no room of the list in the log. Nothing here says how it sounds."""
import quiet  # noqa: F401  (ends here while hctp-baseline measures)
import collections
import glob
import math
import os
import re
import subprocess
import sys

NEAR_ZERO = -60.0   # (a peak under this, as decoded, is silence)
WEAKER = 10.0       # (dB: a sound given whole may not be weaker than its file by more)
CODE = {188: 'the train rolls (loop)', 189: 'the train', 190: 'the train', 191: 'the train', 194: 'the sprinkler (loop)', 195: 'the alarm (loop)',
        99: 'the sprinkler', 106: 'a vehicle', 107: 'a vehicle', 162: "the bike's engine (loop)", 167: 'a vehicle', 203: 'a vehicle'}   # (SYM's rooms)
FEET = {1: 'a light step', 2: 'a step, a run', 3: 'a stamp, a landing', 33: 'a fall'}

SE = re.compile(r'hctp: se (\d+)\.(\d+) room (\d+) at .* handle (-?\d+)')
AMB = re.compile(r'hctp: amb start (\d+) (\S+) handle (-?\d+)')
SONG = re.compile(r'hctp: music (?:start|next|restart) (\S+) handle (-?\d+)')
WINNER = re.compile(r"hctp: winner: superstar .*?cheer handle (-?\d+)(?!.*no 'amb 0' line)")
LEVEL = re.compile(r'sound level: (start|end) (.+?) volume ([\d.]+)(?: \(highest ([\d.]+)\))?, (?:its first ([\d.]+) s: )?average (-?[\d.]+) dB, '
                   r'peak (-?[\d.]+) dB(?:, at its volume (-?[\d.]+) dB, ([\d.]+) s given, ([\d.]+) s played)?')
WARN = re.compile(r'sound level: (SILENT|NOT PLAYED) (.+?): |user music: (cannot open|cannot decode|cannot read|no voice for) (.+?)\s*$|hctp: amb \d+: (.+?) (missing)')


def base(p):
    return re.split(r'[/\\]', p)[-1].strip()


# ---------------------------------------------------------------------------------------------------------------------------------- the list

def level(p, known={}):
    """-> (average dB, peak dB, seconds) of a sound file"""
    k = os.path.basename(p), os.path.getsize(p)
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
            sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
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
        d, ses, acts, weps = os.path.dirname(t), {}, collections.defaultdict(set), collections.defaultdict(list)
        for l in open(t, encoding='utf-8', errors='replace'):
            w = l.split('#')[0].split()
            if w and w[0] in ('se', 'amb'):
                lost.update(f for f in (os.path.join(d, x) for x in (w[4:] if w[0] == 'se' else w[2:3])) if not os.path.exists(f))
                if len(held[t]) > 1 and int(w[1]) in own:
                    continue
            if len(w) > 1 and w[0] == 'music':
                for f in glob.glob(os.path.join(glob.escape(os.path.join(d, w[1])), 'bgm*.mp3')):
                    out.setdefault((0, os.path.basename(f)), ['always', [f], {'the match song'}])
            elif len(w) > 2 and w[0] == 'amb' and w[1] == '0':
                out.setdefault((0, base(w[2])), ['winner', [os.path.join(d, w[2])], {"the crowd in the winner's scene"}])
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
        for (room, se, floor), files in ses.items():
            r = out.setdefault((room, '%d.%d' % (se, floor)), ['', files, set()])
            what, plain = r[2], not floor
            if se in FEET and ((room, se, 1) not in ses or not plain):
                what.add('floor|' + FEET[se])
            if room > 100 and se in CODE and plain:
                what.add('code|' + CODE[se])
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
            elif (m := SONG.search(l)):
                k, h = (0, base(m[1])), int(m[2])
            elif (m := WINNER.search(l)):
                k, h = (0, 'winner_cheer.wav'), int(m[1])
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


def at_once(table, logs):
    """How many place sounds play at once, and how loud all is together: by the calls' times, volumes and the files' own lengths and levels. The song
    and the beds of the room are added (2011's own sounds and voices are not: another mix). -> [(log, most at once, when, mean, highest)], in parts of
    full level: mean = the sum of the mean powers; highest = if all their highest places fell together, which they hardly do"""
    known = {(int(r[0]), r[2]): r for r in table}
    out = []
    for p in logs:
        played, under = [], {}
        for l in open(p, encoding='utf-8', errors='replace'):
            if not (t := re.match(r'\[\d+-\d+-\d+ (\d+):(\d+):([\d.]+)\]', l)):
                continue
            t = int(t[1]) * 3600 + int(t[2]) * 60 + float(t[3])
            if (m := re.search(r'hctp: se (\d+)\.(\d+) room (\d+) at .* vol ([\d.]+)(.*?) handle (\d+)(?: file (\S+))?', l)):
                row = known.get((int(m[3]), m[1] + '.' + m[2])) or known.get((int(m[3]), m[1] + '.0'))
                if not row or ' loop' in m[5]:
                    continue
                f = row[3].split()
                i = f.index(m[7]) if m[7] in f else 0
                played.append((t, t + float(row[6].split()[i]), float(m[4]) * 10 ** (float(row[4].split()[i]) / 20),
                               float(m[4]) * 10 ** (float(row[5].split()[i]) / 20), dict(under)))
            elif (m := re.search(r'hctp: (?:music (?:start|next|restart)|amb start (\d+)) (\S+) handle \d+ vol ([\d.]+)', l)):
                if m[1] and '(layer)' not in l:
                    under = {k: v for k, v in under.items() if k == 'song'}
                if (row := known.get((int(m[1] or 0), base(m[2])))):
                    under[base(m[2]) if m[1] else 'song'] = float(m[3]) * 10 ** (float(row[4]) / 20), float(m[3]) * 10 ** (float(row[5]) / 20)
        best = (0, 0, 0.0, 0.0)
        for t, _, _, _, low in played:
            now = [x for x in played if x[0] <= t < x[1]]
            mean = math.sqrt(sum(x[2] ** 2 for x in now) + sum(v[0] ** 2 for v in low.values()))
            best = (max(best[0], len(now)), t if len(now) > best[0] else best[1], max(best[2], mean),
                    max(best[3], sum(x[3] for x in now) + sum(v[1] for v in low.values())))
        if played:
            out.append((p, *best))
    return out


def five_points(table, logs):
    """SYM's five points and the stairs, by the lines of SYM's sound patches -> [(point, state, text)], [] for a build without it"""
    known = {(int(r[0]), r[2]): r[3].split() for r in table}
    full, far, files, floors, gates, stairs = 0.0, [], collections.defaultdict(collections.Counter), set(), 0, 0
    songs, wrong, again, loops, named = collections.Counter(), [], 0, 0, False
    for p in logs:
        song, peak, seen = None, 0.0, []
        for l in open(p, encoding='utf-8', errors='replace'):
            if (m := re.search(r'hctp: music (start|next|restart|loop) (\S+)', l)):
                if m[1] == 'start':
                    songs[m[2]] += 1
                elif m[2] != song:
                    wrong.append('%s after %s' % (m[2], song))
                elif m[1] == 'next':
                    again += 1
                loops += m[1] == 'loop' and '(active true)' in l
                song = m[2]
            elif 'in a room change with no leaf' in l:
                gates += 1
            elif (m := re.search(r'hctp: se (\d+)\.(\d+) room (\d+) at .* d (\d+) vol ([\d.]+)(.*?) handle -?\d+(?: file (\S+))?', l)):
                se, floor, room = m[1], int(m[2]), int(m[3])
                if room <= 100:
                    continue
                peak = max(peak, float(m[5]))
                seen.append((int(m[4]), float(m[5]), '%s.%d' % (se, floor)))
                stairs += room == 129 and floor == 9 and se == '2'
                if m[7]:
                    named = True
                    have = (room, '%s.%d' % (se, floor)) if (room, '%s.%d' % (se, floor)) in known else (room, se + '.0')
                    files[have][m[7]] += 1
                    if floor and have[1] == se + '.0':
                        floors.add('%d:%s.%d' % (room, se, floor))
        full = max(full, peak)
        far += [(d, v, n, peak) for d, v, n in seen if d > 300]
    if not named:
        return []
    out = [('song', 'FAULT' if wrong else 'ok' if loops or again else 'not seen', ', '.join(wrong[:3]) or 'opened with %s; its loop %d times, again after the test cut '
            '%d times' % (' '.join('%s x%d' % x for x in sorted(songs.items())) or 'none', loops, again))]
    weak = sorted({n for d, v, n, peak in far if v < peak - 0.02})
    out.append(('distance', 'FAULT' if weak else 'ok' if far else 'not seen',
                'weaker from afar: ' + ' '.join(weak) if weak else '%d sounds from over 300 away, all at full level' % len(far)))
    several = {k: n for k, n in files.items() if len(known.get(k, ())) > 1}
    odd = sorted({f for k, n in files.items() for f in n if k in known and f not in {base(x) for x in known[k]}})
    stuck = ['%d:%s' % k for k, n in sorted(several.items()) if sum(n.values()) >= 10 and len(n) == 1]   # (by chance: once in 1000)
    varied = ['%d:%s %s' % (*k, '/'.join(str(n[f]) for f in known[k])) for k, n in sorted(several.items()) if len(n) > 1]
    out.append(('versions', 'FAULT' if stuck or odd else 'ok' if varied else 'not seen',
                'always the same one: ' + ' '.join(stuck) if stuck else 'files of another sound: ' + ' '.join(odd) if odd else ', '.join(varied[:6])))
    out.append(('gateways', 'ok' if gates else 'not seen', '%d sounds asked for in a room change with no leaf' % gates))
    out.append(('floors', 'FAULT' if floors else 'ok', 'on a floor the set has no sound for: ' + ' '.join(sorted(floors)) if floors else
                'no sound on a floor the set has none for'))
    out.append(('stairs', 'ok' if stairs else 'not seen', '%d steps on metal in room 129' % stairs))
    return out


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
        if (r[1] != 'spare' or (int(r[0]), r[2]) in calls) and (int(r[0]) in rooms or r[0] == '0'):
            by_room[int(r[0])].append((r, *judge(r, calls, levels, warns, rooms, bool(levels))))
    songs = by_room.pop(0, [])
    if songs and not any(s in ('ok', 'no level') for r, s, _ in songs if r[1] == 'always'):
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
    for p, most, when, mean, high in at_once(table, logs):
        print("\nat once, %s: %d place sounds at most (at %02d:%02d:%02d); with song and beds %.2f of full level on average, %.2f if all their highest places "
              "met%s" % (base(p), most, when // 3600, when // 60 % 60, when % 60, mean, high, ' | LOOK: 11 are all the players left' if most >= 11 else ''))
    if any(room > 100 for room in rooms):
        points = five_points(table, logs)
        print("\nSYM's points:" + ('' if points else ' not judged, this build is without 3-versions.patch'))
        for name, state, text in points:
            total[state] += state == 'FAULT'
            print('  %-9s %-10s %s' % (state, name, text))
    print('\n' + ', '.join('%d %s' % (v, k) for k, v in sorted(total.items()) if v))
    return 1 if total['FAULT'] else 0


def same(before, after):
    """HCTP's rooms keep their own rules (distance, 16 songs one after the other, no SYM lines), and a file both games played has the same level"""
    bad, got = [], []
    for path in (before, after):
        near, seen, song, songs, n, mark = 0.0, [], None, 0, 0, 0
        for l in open(path, encoding='utf-8', errors='replace'):
            if (m := re.search(r'hctp: se (\d+\.\d+) room (\d+) at .* d (\d+) vol ([\d.]+)(.*?) handle', l)) and int(m[2]) < 100:
                seen.append((m[1], int(m[3]), float(m[4]), 'everywhere' in m[5]))
                mark += ' file ' in l
            elif (m := re.search(r'hctp: music (start|next) (\S+)', l)):
                if m[1] == 'next' and m[2] == song:
                    bad.append('%s: the same song again, %s' % (base(path), song))
                song, songs = m[2], songs + 1
            mark += 'hctp: music loop' in l or 'in a room change with no leaf' in l
        near = max((v for _, d, v, e in seen if d <= 200 or e), default=0.0)
        for name, d, v, e in seen:
            want = near * (1.0 if e or d <= 200 else 0.0 if d >= 2000 else 1 - math.sin(d / 2000 * math.pi / 2))
            if abs(v - want) > 0.012:
                bad.append('%s: se %s at %d: volume %.2f, HCTP\'s rule gives %.2f' % (base(path), name, d, v, want))
            n += d > 300 and not e
        if mark:
            bad.append('%s: %d lines of SYM\'s patches in an HCTP room' % (base(path), mark))
        levels = {f: max((x['average'], x['peak']) for x in xs if x['end'] and x['given']) for f, xs in read_logs([path])[1].items()
                  if any(x['end'] and x['given'] for x in xs)}
        got.append((levels, len(seen), n, songs))
        print('%s: %d place sounds, %d of them from over 300 away, %d songs, %d files with a level' % (path, len(seen), n, songs, len(levels)))
    both = sorted(set(got[0][0]) & set(got[1][0]) - {f for f in got[0][0] if f.startswith(('amb', 'bgm'))})   # (a bed or song: by how long it was given)
    for f in both:
        a, b = got[0][0][f], got[1][0][f]
        if max(abs(a[0] - b[0]), abs(a[1] - b[1])) > 0.5:
            bad.append('%s: average %.1f, peak %.1f dB before, %.1f and %.1f after' % (f, *a, *b))
    print('%d files in both games' % len(both))
    for b in bad:
        print('  FAULT ' + b)
    if not got[1][1] or not both:
        print('NOT JUDGED: no place sound, or no level lines, in both')
        return 2
    print('FAULT' if bad else 'HCTP sounds as before')
    return 1 if bad else 0


def cheer(path):
    """The winner's sound from the match's end to the end of his scene: when it starts, when it fades, how it stops. SYM: the crowd at full level until
    the picture is black, then cut. The log doesn't know black: for that a picture from just before the stop is needed"""
    won, now = [], None
    for l in open(path, encoding='utf-8', errors='replace'):
        if not (t := re.match(r'\[\d+-\d+-\d+ (\d+):(\d+):([\d.]+)\]', l)):
            continue
        t = int(t[1]) * 3600 + int(t[2]) * 60 + float(t[3])
        if (m := WINNER.search(l)):
            now = dict(start=t, handle=int(m[1]))
            won.append(now)
        elif now is None:
            continue
        elif (m := re.search(r"hctp: the winner's scene plays in room (\d+)", l)):
            now.setdefault('scene', t)
            now['room'] = int(m[1])
        elif 'hctp: winner: sound fade' in l:
            now.setdefault('fade', t)
        elif (m := re.search(r'hctp: winner: sound stop \((.*)\)', l)):
            now.setdefault('stop', t)
            now.setdefault('why', m[1])
        elif (m := LEVEL.search(l)) and m[1] == 'end' and base(m[2]) == 'winner_cheer.wav':
            now['last'], now['cut'] = (float(m[3]), float(m[4] or m[3])), t   # (SYM's rooms: before the theme's own stop)
        elif 'hctp: winner: the cheer is cut' in l:   # (no "sound stop" follows when nothing else of ours plays: the game fades its own theme)
            now.setdefault('stop', t)
            now.setdefault('why', 'the picture is covered')
        elif (m := re.search(r'hctp: winner: the wipe (.*)', l)):
            print('  +%.1f s the wipe %s' % (t - now['start'], m[1].strip()))
        elif (m := re.search(r"hctp: the winner's scene ends after (.*)", l)):   # (the mark for the fade; "is left" may come later)
            now['left'] = t
            now['ends'] = True
            print('  +%.1f s the scene ends after %s' % (t - now['start'], m[1].strip()))
        elif "hctp: the winner's scene is left" in l or 'hctp: room unloaded' in l:
            if 'ends' in now:
                continue
            if 'stop' not in now:   # (left for the highlights too, and come back to: the last time counts)
                now['left'] = t
            now.setdefault('left', t)
    bad = 0
    for w in won:
        at = {k: '%+.1f s' % (w[k] - w['start']) for k in ('scene', 'left', 'fade', 'cut', 'stop') if k in w}
        print('winner: cheer handle %d; from its start: %s%s' % (w['handle'], ', '.join('%s %s' % x for x in at.items()), ' (%s)' % w['why'] if 'why' in w else ''))
        out = []
        out.append(('FAULT', 'no player for the cheer') if w['handle'] < 0 else ('ok', 'the cheer has a player'))
        if 'scene' not in w:
            out.append(('NOT JUDGED', 'no scene in this game'))
        elif 'fade' not in w:
            out.append(('NOT JUDGED', 'no fade: the game must go on until something is chosen in the results menu, and a few seconds more'))
        else:
            early = w['fade'] < w['scene']
            out.append(('FAULT' if early else 'ok', 'the fade starts %.1f s %s the scene does' % (abs(w['fade'] - w['scene']), 'BEFORE' if early else 'after')))
            if 'stop' not in w:
                out.append(('FAULT', 'the sound never stops'))
            else:
                if 'left' in w:
                    w['stop'] = w.get('cut', w['stop'])
                    out.append(('LOOK', 'the scene goes %.1f s %s the crowd%s' % (abs(w['left'] - w['stop']), 'before' if w['left'] < w['stop'] else 'after',
                                                                               ': the crowd is heard after it. Black at which of the two?'
                                                                               if w['left'] < w['stop'] else ': was the picture black at the stop?')))
                if 'last' not in w:
                    out.append(('NOT JUDGED', 'no level line of winner_cheer.wav at its end (SVR2011_TEST_SOUND_LEVELS=1)'))
                else:
                    full = w['last'][0] >= 0.95 * w['last'][1] > 0
                    sym = w.get('room', 0) > 100
                    out.append(('ok' if full == sym else 'FAULT', 'at its end the cheer is at %.2f of %.2f: %s' % (*w['last'], 'cut at full level, as SYM' if full else
                                                                                                             'faded, as HCTP')))
        for state, text in out:
            bad += state == 'FAULT'
            print('  %-10s %s' % (state, text))
    if not won:
        print("NOT JUDGED: no winner's sound in this log")
        return 2
    return 1 if bad else 0


if __name__ == '__main__':
    a = [x for x in sys.argv[1:] if x != '--brief']
    if len(a) == 3 and a[0] == 'list':
        sys.exit(write_list(a[1], a[2]))
    if len(a) == 3 and a[0] == 'same':
        sys.exit(same(a[1], a[2]))
    if len(a) == 2 and a[0] == 'cheer':
        sys.exit(cheer(a[1]))
    if len(a) < 2:
        sys.exit(__doc__)
    sys.exit(compare(a[0], a[1:], '--brief' in sys.argv))
