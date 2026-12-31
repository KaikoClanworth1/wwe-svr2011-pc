"""trial_p126.py - the small trial set for exe_m10 (Main and SYM Main, 26 Dec): Parking (126), and the Outside Corridor (128), never a final set.

    py trial_p126.py <disc> <2011 pac folder> <work folder> <new mods folder> <mods folder with _sym_music>

For E19 (men's shadows on its floor: the letter p comes by itself, sym_stage.py) and for the seven shared weapons lying and held with their own motions.
Parking has four of the seven; the chair, the bat and the sledgehammer are laid beside them HERE ONLY, so its online value is no real one's.
128 is for 5145ebe8, the weapons' own light there (the line 'symlight weapons'): two cans, the lid ends (material 1.0 / 0.5) to +x and to -x, and
a lid, flat (1.0 / 0.5; the steel sheet is 0.5 / 0.75 and would show nothing). Of the room's own only 2011's kendo stick lies there: it must not change.
<mods>_noline is the same set without that one line (hard links but for hctp.txt), for the pair of pictures (sym-effects). If 128 fails it is left out, Parking stays (SYM Main).
SYM_HCTP_WEAPONS: HCTP's set of the same build. The songs are hard links: never edit them. Stops with 1 on a WARNING, on a weapon_shadow line, without p
"""
import os
import re
import runpy
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SYM = os.path.dirname(HERE)
sys.path[:0] = [SYM, os.path.dirname(SYM), os.path.join(os.path.dirname(SYM), 'hctp')]
import sym_tables as T  # noqa: E402

# (room: SYM's number, the place in 2011's room, SYM's turn; the manifest's turn is that + 180: at 180 the model's +x, the can's lid end, looks along +x)
MORE = {126: [(4, 144.9, -392.0, 35), (7, 124.9, -397.0, 35), (102, 104.9, -392.0, 35)],
        128: [(9, 94.0, -400.0, 180), (9, 156.0, -404.0, 0), (8, 126.0, -396.0, 0)]}
read = T.objects


def objects(stage):
    out = read(stage)
    name = os.path.basename(os.path.normpath(stage))
    more = MORE.get(int(name[4:]), []) if re.fullmatch(r'stg_\d{4}', name) else []
    if more:
        dx, dz = T.offset(stage)
        out += [dict(id=n, sub=0, pos=(dx - x, 0.0, dz - z), rot=(0.0, float(a), 0.0), act=0, flags='@w') for n, x, z, a in more]
    return out


class Tee:
    def __init__(self, to):
        self.to, self.text = to, ''

    def write(self, s):
        self.text += s
        return self.to.write(s)

    def flush(self):
        self.to.flush()


def run(script, *args):
    print('==', script, flush=True)
    sys.argv = [os.path.join(SYM, script), *args]
    try:
        runpy.run_path(sys.argv[0], run_name='__main__')
    except SystemExit as e:
        if e.code:
            raise


def look(room, mods):
    """-> what is wrong with a made room"""
    import svr08_stage as s8
    at = os.path.join(mods, 'sym%d' % room)
    text = s8.unpack(dict(s8.stage(os.path.join(at, 'arena.pac'))[4])[50001]).decode('latin-1')
    # (the room's own lines are one block, 0 and up; 2011's lines round it, for its empty models 20, 40 .., have a p of their own)
    own, last = [], -1
    for w in (l.split() for l in text.splitlines()[next(i for i, l in enumerate(text.splitlines()) if re.match(r'0\s', l)):]):
        if not w or not w[0].isdigit() or not last < int(w[0]) < 20:
            break
        own, last = own + [w], int(w[0])
    solid = [w for w in own if not {'s', 'k', 'a', 'e'} & set(w[1:])]
    p = [' '.join(w) for w in solid if 'p' in w] if solid and all('p' in w for w in solid) else []
    lines = open(os.path.join(at, 'hctp.txt'), encoding='utf-8').read().splitlines()
    print('TRIAL %d: models with p: %s; %s' % (room, p, [l for l in lines if l.startswith('symlight weapons')]))
    bad = [l for l in lines if l.startswith('weapon_shadow')] + ([] if p else ['no model with p'])
    return bad + (['no symlight weapons line'] if room == 128 and not any(l.startswith('symlight weapons ') for l in lines) else [])


def main():
    disc, pac11, work, mods, songs = sys.argv[1:6]
    if os.path.exists(mods):
        sys.exit('%s is there already' % mods)
    os.makedirs(mods)
    T.objects = objects
    sys.stdout, sys.stderr = tee, err = Tee(sys.stdout), Tee(sys.stderr)
    unpacked, failed = os.path.join(work, 'unpacked'), []
    warned = lambda since: re.findall(r'(?i).*warning.*', tee.text[since[0]:] + err.text[since[1]:])  # noqa: E731
    run('sym_weapons.py', unpacked, pac11, mods)
    os.makedirs(os.path.join(mods, '_sym_music'))
    for f in os.listdir(os.path.join(songs, '_sym_music')):
        os.link(os.path.join(songs, '_sym_music', f), os.path.join(mods, '_sym_music', f))
    bad = {0: warned((0, 0))}
    for room in MORE:
        since = len(tee.text), len(err.text)
        try:
            run('build_room.py', disc, pac11, work, mods, str(room))
            run('sym_sound.py', disc, os.path.join(mods, 'sym%d' % room), '--unpacked', unpacked)
            bad[room] = warned(since) + look(room, mods)
        except (Exception, SystemExit) as e:
            bad[room] = ['%s: %s' % (type(e).__name__, e)]
    size = sum(os.path.getsize(os.path.join(d, f)) for d, _, q in os.walk(mods) for f in q if '_sym_music' not in d) / 1e6
    with open(os.path.join(mods, 'TRIAL_ONLY.txt'), 'w') as f:
        f.write('Parking and the Outside Corridor for exe_m10: letter p, weapons from %s; 126: chair, bat and hammer, 128: two cans and a lid laid in for the test.\n'
                'Never a final set. Online value: made with the tools from before 9af5092b (symlight, symflash still count), as exe_m10 has it; a match.txt of\n'
                'this set must not be used.\n_sym_music: hard links.\n' % os.environ.get('SYM_HCTP_WEAPONS'))
    if not bad.get(128):
        other = mods + '_noline'
        for d, _, q in os.walk(mods):
            to = os.path.join(other, os.path.relpath(d, mods))
            if 'sym126' in d:
                continue
            os.makedirs(to)
            for f in q:
                if d.endswith('sym128') and f == 'hctp.txt':
                    with open(os.path.join(d, f), encoding='utf-8', newline='') as a, open(os.path.join(to, f), 'w', encoding='utf-8', newline='') as b:
                        b.writelines(l for l in a if not l.startswith('symlight weapons'))
                else:
                    os.link(os.path.join(d, f), os.path.join(to, f))
    for room, b in bad.items():
        print('TRIAL %s: %s' % (room or 'weapons', 'REFUSED: %s' % b if b else 'no warning'))
    print('TRIAL: %.1f MB and the songs as links' % size)
    sys.exit(1 if bad[0] or bad.get(126) else 3 if bad.get(128) else 0)      # (3: only 128 is not to be played)


main()
