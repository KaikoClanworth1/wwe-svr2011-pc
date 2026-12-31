"""Legs after every gate, and the camera on the train, read from an update log (.log or .log.gz):
    py arrivals.py <hctp_updates.log> [more ..]
For each arrival and each man: how far the lower and the higher foot are above his place on updates 1 to 12 of his new pose, when that pose began, and the update of
'walk pose .. let go'. Right (Main, 25 Dec): let go on the first update, the feet about 1 from then on. exe_m4 and m5: 8 to 11, down to 1 by update 11.
For a ride (gates between 123 and 124): the camera's lines, how often each man was in the picture.
The numbers go into a row beside a picture, never alone. The log's places are the room's, y goes down."""
import collections, gzip, re, sys

N = 12
for path in sys.argv[1:]:
    p = path.replace('\\', '/').split('/')
    print('==', p[-2] if p[-1].startswith('hctp_updates') else p[-1])
    room, came, open_, last, notes, cams = {}, [], {}, 0, collections.defaultdict(list), []
    with (gzip.open if path.endswith('.gz') else open)(path, 'rt', encoding='utf-8', errors='replace') as f:
        for l in f:
            if l.startswith('u '):
                m = re.match(r'u (\d+) i=(\d+) room=(\d+) act=(\d+)', l)
                g = re.search(r' pos=([^,]+),([^,]+),(\S+).*lfoot=([^,]+),([^,]+),(\S+) rfoot=[^,]+,([^,]+),', l)
                if not m or not g:
                    continue
                now, i, r = int(m[1]), int(m[2]), int(m[3])
                if now < last:                                  # (a rematch counts from 0 again)
                    room, open_ = {}, {}
                last = now
                if room.get(i, r) != r:
                    open_[i] = dict(at=now, i=i, a=room[i], b=r, first=None, feet=[], acts=set())
                    came.append(open_[i])
                room[i] = r
                c = open_.get(i)
                if c and len(c['feet']) < N:
                    x, y, z, lx, ly, lz, ry = (float(v) for v in g.groups())
                    if c['first'] is None and abs(lx - x) + abs(lz - z) > 40:
                        continue                                # (still the pose of the place he came from: he isn't posed anew yet)
                    c['first'] = c['first'] or now
                    c['feet'].append((min(y - ly, y - ry), max(y - ly, y - ry)))
                    c['acts'].add(m[4])
            elif 'walk pose' in l:
                m = re.search(r'fighter (\d+)', l)
                if m:
                    notes[int(m[1])].append((last, 'KEPT' if 'KEPT' in l else 'let go'))
            elif l.startswith('note') and ' camera: eye' in l:
                m = re.match(r'note (\d+)', l)
                cams.append((int(m[1]), 'door shot' in l, re.findall(r'fighter (\d+) at \([^)]*\) (in|out)', l)))
    bad = 0
    for c in came:
        said = [(n, t) for n, t in notes[c['i']] if c['at'] - 3 <= n <= (c['first'] or c['at']) + N]
        worst = max((h for _, h in c['feet'][1:]), default=0)   # (update 1 may still hold the old height)
        bad += worst > 3
        print(f"{c['at']} man {c['i']} {c['a']} to {c['b']}: posed anew after {(c['first'] or c['at']) - c['at']} updates; feet " + ' '.join('%.1f/%.1f' % v for v in c['feet']) +
              f" | acts {sorted(c['acts'])} | " + (', '.join('%s on update %d' % (t, n - c['at'] + 1) for n, t in said) or 'NO walk pose line') + (' | FEET UP' if worst > 3 else ''))
    print(f'{len(came)} arrivals, {bad} with a foot more than 3 above his place after the first update')
    for c in came:
        if c['i'] == 0 and {c['a'], c['b']} == {123, 124}:
            for name, lo, hi in (('before', c['at'] - 400, c['at']), ('after', c['at'], c['at'] + 700)):
                got = [k for k in cams if lo <= k[0] < hi and k[1]]
                print(f"ride {c['a']} to {c['b']} at {c['at']}, {name}: {len(got)} camera lines of the scene" + ''.join(
                    f'; man {w} in the picture in {sum((w, "in") in k[2] for k in got)}' for w in '01') + (f'; from {got[0][0]} to {got[-1][0]}' if got else ''))
