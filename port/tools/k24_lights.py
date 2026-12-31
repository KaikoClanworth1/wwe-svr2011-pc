"""WWE 2K24 light shows -> SvR 2011 arena light keys (first step: ONE scene on 2011's own moving lights).

    py tools/k24_lights.py find <2K24 game folder>                 scenes with a swing and a colour change, and a chase using each
    py tools/k24_lights.py show <2K24 game folder> <scene number>
    py tools/k24_lights.py bake <2K24 game folder> <chase number> <scene number> <in arena.pac> <out arena.pac> [--lit]

Measured (docs/K24_SUPPORT_PLAN.md 9.10, 9.11): a chase (LightShow/Chases/ChaseNNNN.jsfb) says which lights
play which scene and holds four palettes of 46 colours; a scene (LightShow/Scenes/lightshowscenes.jsfb) is a
list of steps of four small tables A B C D and a colour slot. 2011 (measured in stock RAW): the moving
lights are channels 50-59 of light set 20 in the arena's entry 0x7530, a 25-byte key a frame (u8 frames to
the next key - 0 when the next frame has one -, three floats = where the light falls x 100, three s16 turns, three u16 colour x 4096), the
last key behind a 3-byte event 82 01 00; stock tracks are 241 frames and move only the place and the colour.

GUESSES, marked so in the code and to be settled by one look in the game: a step's length is A.1 in frames
at 60 a second and A.2 its fade; field 6 picks the palette slot; C is a swing (C.1 / C.2 degrees each way,
C.3 frames a round, C.0 its shape); D the aim. 2011's moving lights have a place on the floor, not an
angle: a swing of `a` degrees is drawn as a path of REACH * tan(a) about the stock track's middle.
"""
import math
import struct
import sys
import os

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, 'hctp'))

SET, CHANNELS = 20, range(50, 60)
REACH = 150.0              # 2011 units: a guess (stock paths run about 140 units end to end)
MAX_FRAMES = 960
END_EVENT = bytes([0x82, 0x01, 0x00])


class Bad(Exception):
    pass


def _fields(fb, o):
    return {n: (at, size) for n, at, size in fb.table(o)}


def _num(fb, f, n, default=None, kind='<i'):
    if n not in f:
        return default
    at, size = f[n]
    if size < 4:
        return fb.d[at]
    return struct.unpack_from(kind, fb.d, at)[0]


def _tables(fb, at):
    k = fb.kind(at)
    if not k or k[0] != 'vector':
        return []
    what, items = fb.vector(k[1], k[2])
    return items if what == 'tables' else []


def scenes(G):
    """-> {scene number: [step]}; a step: {'A': (flag, length, fade), 'B': (...), 'C': (shape, x, y, round),
    'D': (d1, d2, d3), 'f4', 'f5', 'slot'} with None where the file leaves a field at its default"""
    import k24_jsfb
    fb = k24_jsfb.Fb(G.get('lightshow/scenes/lightshowscenes.jsfb'))
    out = {}
    for t in _tables(fb, _fields(fb, fb.root)[0][0]):
        f = _fields(fb, t)
        steps = []
        for s in _tables(fb, f[1][0]) if 1 in f else []:
            g = _fields(fb, s)
            sub = [_fields(fb, fb.kind(g[i][0])[1]) if i in g and fb.kind(g[i][0]) else {} for i in range(4)]
            steps.append({'A': (_num(fb, sub[0], 0), _num(fb, sub[0], 1), _num(fb, sub[0], 2)),
                          'B': (_num(fb, sub[1], 0), _num(fb, sub[1], 1), _num(fb, sub[1], 2, kind='<f')),
                          'C': (_num(fb, sub[2], 0), _num(fb, sub[2], 1), _num(fb, sub[2], 2), _num(fb, sub[2], 3)),
                          'D': (_num(fb, sub[3], 1), _num(fb, sub[3], 2), _num(fb, sub[3], 3)),
                          'f4': _num(fb, g, 4), 'f5': _num(fb, g, 5, kind='<f'), 'slot': _num(fb, g, 6)})
        out[_num(fb, f, 0, 0)] = steps
    return out


def chase(G, number):
    """-> (scene numbers it names, [4 palettes of (r, g, b)])"""
    import k24_jsfb
    k = 'lightshow/chases/chase%04d.jsfb' % int(number)
    if not G.has(k):
        raise Bad('2K24 has no chase %d' % int(number))
    fb = k24_jsfb.Fb(G.get(k))
    r = _fields(fb, fb.root)
    used = []
    for lst in _tables(fb, r[0][0]) if 0 in r else []:
        for e in _tables(fb, _fields(fb, lst)[0][0]) if 0 in _fields(fb, lst) else []:
            f = _fields(fb, e)
            for h in _tables(fb, f[3][0]) if 3 in f else []:
                used.append(_num(fb, _fields(fb, h), 0, 0))
    pals = []
    for p in _tables(fb, r[1][0]) if 1 in r else []:
        f = _fields(fb, p)
        pals.append([tuple(_num(fb, _fields(fb, c), i, 0) for i in range(3)) for c in _tables(fb, f[0][0])] if 0 in f else [])
    return used, pals


def good(steps):
    """a scene with a clear swing and colour change: 3 to 12 steps, a swing in every step, 3 slots or more"""
    return (3 <= len(steps) <= 12 and all(s['C'][1] and s['C'][3] for s in steps)
            and len({s['slot'] for s in steps}) >= 3 and all(s['A'][1] for s in steps))


def track(steps, palette, centre, phase=0.0):
    """-> (keys [(place, colour)], one a frame, the first again at the end)"""
    length = [max(1, s['A'][1] or 1) for s in steps]        # GUESS: A.1 = frames
    fade = [min(s['A'][2] or 0, n) for s, n in zip(steps, length)]   # GUESS: A.2 = fade into the step
    total = sum(length)
    rnd = max(1, steps[0]['C'][3] or 240)                   # GUESS: C.3 = frames a round
    n = total * rnd // math.gcd(total, rnd)
    while n > MAX_FRAMES:
        n -= total
    n = max(n, total)

    def colour(s):
        slot = s['slot'] or 0                               # GUESS: field 6 = the palette slot
        r, g, b = palette[slot] if slot < len(palette) else (255, 255, 255)
        return (r / 255.0, g / 255.0, b / 255.0)
    keys = []
    for f in range(n + 1):
        t = f % total
        i = 0
        while t >= length[i]:
            t -= length[i]
            i += 1
        s, c1 = steps[i], colour(steps[i])
        if t < fade[i]:
            c0 = colour(steps[i - 1])
            u = t / fade[i]
            c1 = tuple(a + (b - a) * u for a, b in zip(c0, c1))
        ax = REACH * math.tan(math.radians(min(abs(s['C'][1] or 0), 60)))   # GUESS: C.1, C.2 = degrees each way
        az = REACH * math.tan(math.radians(min(abs(s['C'][2] or 0), 60)))
        w = 2 * math.pi * (f % rnd) / rnd + phase
        if (s['C'][0] or 1) == 2:                           # GUESS: shape 2 = to and fro on one line
            dx, dz = ax * math.sin(w), az * math.sin(w)
        else:                                               # GUESS: shape 1 = round
            dx, dz = ax * math.sin(w), az * math.cos(w)
        keys.append(((centre[0] + dx, centre[1], centre[2] + dz), c1))
    return keys


STEP = 4                   # a key every 4 frames (the game runs between keys, as stock set 107 does), so a
                           # track is no bigger than a stock one: the stage's memory is nearly full


def records(keys):
    """-> [(frame, record)]: a key every STEP frames, and one either side of every sudden colour change"""
    n = len(keys) - 1
    take = set(range(0, n + 1, STEP)) | {n}
    for f in range(1, n + 1):
        if max(abs(x - y) for x, y in zip(keys[f][1], keys[f - 1][1])) > 0.05:
            take |= {f - 1, f}
    take = sorted(take)
    out = []
    for i, f in enumerate(take):
        p, c = keys[f]
        gap = (take[i + 1] - f - 1) if i + 1 < len(take) else 0     # (u8: frames run through to the next key)
        r = struct.pack('<B3f3h3H', gap, p[0] * 100.0, p[1] * 100.0, p[2] * 100.0, -16384, 0, -16384,
                        *(min(65535, int(round(v * 4096))) for v in c))
        out.append((f, (END_EVENT if f == n else b'') + r))
    return out


def bake(game, chase_no, scene_no, src, out, lit=False):
    import k24_arena
    import arena_port as ap
    import ps2_arena as pa
    import svrfmt
    import ymks
    G = k24_arena.Game(game)
    sc = scenes(G)
    scene_no = int(scene_no)
    if scene_no not in sc:
        raise Bad('2K24 has no scene %d' % scene_no)
    steps = sc[scene_no]
    used, pals = chase(G, chase_no)
    if scene_no not in used:
        raise Bad('chase %d does not use scene %d' % (int(chase_no), scene_no))
    if not pals or not pals[0]:
        raise Bad('chase %d has no palette' % int(chase_no))
    hb, gb, tb = svrfmt.epac_read(open(src, 'rb').read())
    ents = dict(svrfmt.pach_read(gb[0][1][0][1]))
    if 0x7530 not in ents:
        raise Bad('the arena has no light bank')
    raw = pa.unp(ents[0x7530])
    bank = ap.light_bank(raw)
    if ymks.write_bank(bank) != (raw if raw[:4] in (b'YMKs', b'YMBs') else b'YMKs' + struct.pack('<I', 0x100) + bytes(8) + raw):
        raise Bad("the arena's light bank does not write back as it was read")
    notes, done = [], 0
    for e in bank.entries:
        if e['id'] != SET or e['y'] not in CHANNELS:
            continue
        old = [struct.unpack_from('<3f', r[1 + (r[0] & 0x7f):] if r[0] & 0x80 else r, 1)
               for _, r in ymks.parse_stream(e['data']).records() if len(r) >= 25]
        centre = tuple(sum(p[i] for p in old) / len(old) * 0.01 for i in range(3)) if old else (0.0, 0.0, 0.0)
        keys = track(steps, pals[0], centre, phase=done * math.pi / 3)
        e['data'] = ymks.build_stream(ymks.make_stream(records(keys), len(keys)))
        e['frames'], e['share'] = len(keys), False
        e.pop('tail_off', None)
        notes.append('channel %d: %d frames about (%.0f, %.0f, %.0f)' % (e['y'], len(keys), *centre))
        done += 1
    if not done:
        raise Bad('the arena has no moving lights (set %d, channels 50-59)' % SET)
    ents[0x7530] = ap.bpe(ymks.write_bank(bank))
    if lit:
        # GUESS (first game run, 28 Dec: nothing of the six lights showed in a match): 2011's moving lights are in
        # set 20 only, the set its own crowd is lit by, and a model is lit by the set its flag line names (none: set
        # 100). So the arena's own models (ids under 900) that name no set are given l(20): they then take set 20's
        # fill and its moving lights. One kit to look at, not a default: set 20's fill is darker than set 100's.
        txt = pa.unp(ents[0xC351]).decode('latin-1')
        outl, n = [], 0
        for ln in txt.splitlines():
            f = ln.strip().split()
            if f and f[0].isdigit() and int(f[0]) < 900 and not any(x.startswith('l(') for x in f[1:]) and 'p' not in f[1:]:
                ln = ln.rstrip() + ' l(%d)' % SET
                n += 1
            outl.append(ln)
        ents[0xC351] = ap.bpe(('\r\n'.join(outl) + '\r\n').encode('latin-1'))
        notes.append('%d models lit by set %d (flag l(%d)): a guess' % (n, SET, SET))
    g = [(gb[0][0], [(gb[0][1][0][0], svrfmt.pach_write(sorted(ents.items())))])] + list(gb[1:])
    data = svrfmt.epac_write(hb, g, tb)
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, 'wb') as f:
        f.write(data)
    notes.append('scene %d of chase %d: %d steps on %d moving lights, palette 0; file %d bytes'
                 % (scene_no, int(chase_no), len(steps), done, len(data)))
    return notes


def show(steps):
    for i, s in enumerate(steps):
        print('  step %d: A %s  B %s  C %s  D %s  field 4 %s  field 5 %s  colour slot %s'
              % (i, s['A'], s['B'], s['C'], s['D'], s['f4'], s['f5'], s['slot']))


def main(a):
    try:
        import k24_arena
        if len(a) == 2 and a[0] == 'find':
            G = k24_arena.Game(a[1])
            sc = scenes(G)
            want = {n for n, st in sc.items() if good(st)}
            print('%d scenes of %d have a swing in every step and three colours or more' % (len(want), len(sc)))
            seen = {}
            for k in G.under('lightshow/chases'):
                num = int(k[-9:-5])
                used, pals = chase(G, num)
                for n in used:
                    if n in want and n not in seen and pals and any(any(c) for c in pals[0]):
                        seen[n] = num
            for n, num in sorted(seen.items(), key=lambda kv: kv[1])[:12]:
                print('scene %d (chase %d), %d steps' % (n, num, len(sc[n])))
                show(sc[n])
            return 0
        if len(a) == 3 and a[0] == 'show':
            sc = scenes(k24_arena.Game(a[1]))
            show(sc[int(a[2])])
            return 0
        if len(a) == 7 and a[0] == 'bake' and a[6] == '--lit':
            for n in bake(*a[1:6], lit=True):
                print(n)
            return 0
        if len(a) == 6 and a[0] == 'bake':
            for n in bake(*a[1:]):
                print(n)
            return 0
    except Bad as e:
        print('error: %s' % e)
        return 1
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
