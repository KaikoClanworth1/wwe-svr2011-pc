"""An arena's lights from the maker's own disc or game folder, as looks for the arena editor's "Lights from a disc...".

    py tools/light_looks.py <disc image or folder> [--svrmod <svrmod.exe>] [--text]

--text (the Mod Maker's): one line a look, tab-separated: name, note, the match's 30 numbers, the hall's 30, the
accents' 15 or "-". Else it prints one JSON line a look: {"game", "name", "match": [30 numbers], "hall": [30 numbers], "accents": [15 numbers] or
null, "note"}. A look's 30 numbers are the editor's (svrfmt LightLook): the fill colour from below, the fill from above,
then four lamps, each the direction from the centre to the lamp (2011's axes: y down, the stage on +z) and its colour.
accents: the stands' two fills (2011's set 108), then the entrance spotlight on the stage, on the ramp, at ringside.

Read, never kept: nothing of a disc goes into the repository or a release (the looks a maker takes are written into their
own mod, as any ported arena carries its lights).

PlayStation 2 (SmackDown! Here Comes the Pain; Shut Your Mouth): M.PAC, the stage light tracks 15000 + 10 x stage + 0..7
(hctp/hctp_light.py lights_in: 0-2 the men's lamps, 3 their ambient, 4-6 the scenery's lamps, 7 its ambient). Those games
have one ambient colour (both fills here), draw texture x light x 2 (every colour doubled here; for the men the 2 is the
HCTP chats' reading by eye), and give a lamp as the way its light travels (turned round here). No stands or spotlight.
Xbox 360 (WWE '12 - 2K17, SvR 2008 - 2010): every arena's entry 0x7530, 2011's own format: set 10 the wrestlers, 100 the
hall, 108 the stands, 200-202 the entrance. WWE '12 and later light the match far darker than 2011 does with the same
numbers (svrfmt DarkLightSets): there the entrance's set 200 is taken for the wrestlers, and the note says so.
WWE 2K24 (its game folder): it has no lamps a look could be read from - a hall is lit by hundreds of fixtures - but an
arena's ambient light is in its environment pictures (k24_env.py: five to seven cubes an arena, each the colour that
arrives from above and from below; no level, colours only). Such a line is a TINT, not a look: --text writes
name, note, the word "tint", the hall's cube number, the ring's, then every cube's six numbers (above r g b, below
r g b) joined by ";". The editor colours the arena's own fills with it and keeps its lamps; which cube is the hall
and which the ring is k24_env's guess, so the editor lets the maker switch.
"""
import json
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, 'hctp'), os.path.join(HERE, 'hctp', 'mot')]
import discfs  # noqa: E402

CH = (0, 1, 10, 11, 12, 13)


def bank_sets(raw, ids):
    """0x7530 bytes -> {set: {channel: (direction or None, colour)}}: each channel's first key"""
    p = 16 if raw[:4] in (b'YMKs', b'YMBs') else 0
    if len(raw) < p + 0x104:
        return {}
    n = struct.unpack_from('<I', raw, p + 0x100)[0]
    d0 = p + 0x104
    base = d0 + 16 * n
    if n > 4096 or base > len(raw):
        return {}
    out = {}
    for i in range(n):
        y, _, sid, off, frames, _ = struct.unpack_from('<BBHIII', raw, d0 + 16 * i)
        if sid not in ids or y not in CH or y in out.get(sid, {}):
            continue
        q, f = base + off, 0
        while q < len(raw) and f < max(1, frames):
            b = raw[q]
            if b < 0x60:
                f += b or 1
                q += 1
                continue
            if b == 0x60:
                sz = struct.unpack_from('<H', raw, q + 1)[0]
                q += 3
            else:
                sz = b - 0x60
                q += 1
            r, rs = q, sz
            if rs and raw[r] & 0x80:
                ev = min(1 + (raw[r] & 0x7f), rs)
                r += ev
                rs -= ev
            if rs >= 25 and r + 25 <= len(raw):
                pos = struct.unpack_from('<3f', raw, r + 1)
                col = [c / 4096.0 for c in struct.unpack_from('<3H', raw, r + 19)]
                ln = sum(v * v for v in pos) ** 0.5
                out.setdefault(sid, {})[y] = ([v / ln for v in pos] if ln > 1e-3 else None, col)
                break
            q += sz
            f += 1
    return out


def look_of(chans):
    """a set's channels -> the 30 numbers (a missing channel: black; a lamp without a place: from straight above)"""
    v = []
    for y in (0, 1):
        v += chans.get(y, (None, [0, 0, 0]))[1]
    for y in (10, 11, 12, 13):
        d, c = chans.get(y, (None, [0, 0, 0]))
        v += (d or [0.0, -1.0, 0.0]) + c
    return [round(x + 0.0, 3) for x in v]


def ps2_look(lights, ambient):
    v = [2 * x for x in ambient] * 2
    for L, C in lights:
        v += [-x for x in L] + [2 * x for x in C]
    v += [0.0, -1.0, 0.0, 0.0, 0.0, 0.0]
    return [round(float(x) + 0.0, 3) for x in v]


def ps2(disc, emit):
    import hbank
    import hctp_light
    import hctp_unpack as U
    head = U.dpac(disc.read('PAC/M.PAC', 0, 0x4000))
    if ('MOT', 'GAME') in head:
        game, bank = 'ps2_hctp', U.unbpe(dict(U.pac(U.entry(disc, 'PAC/M.PAC', 'MOT', 'GAME')))[7])
    elif ('MOT', 'STG ') in head:
        game, bank = 'ps2_sym', U.entry(disc, 'PAC/M.PAC', 'MOT', 'STG ')
    else:
        raise SystemExit('this PlayStation 2 game keeps its lights another way: not read yet')
    names = {}
    try:
        import ps2_arena
        names = {it['key']: it['name'] for it in ps2_arena.list_items(disc, game)}
    except Exception:  # noqa: BLE001 - names are a help only
        pass
    _, ents, _ = hbank.read(bank)
    ids = {(e[0] >> 16) & 0x3FFF for e in ents if not e[0] & 0xFFFF}
    label = 'HCTP' if game == 'ps2_hctp' else 'SYM'
    seen = set()
    for st in sorted({(i - 15000) // 10 for i in ids if 15000 <= i < 15500}):   # (stages from 50: effects)
        try:
            men, stage = hctp_light.lights_in(bank, st, 0), hctp_light.lights_in(bank, st, 4)
        except Exception:  # noqa: BLE001
            continue
        m, h = ps2_look(*men), ps2_look(*stage)
        if (tuple(m), tuple(h)) in seen:      # (many stages share one look)
            continue
        seen.add((tuple(m), tuple(h)))
        emit({'game': game, 'name': '%s: %s' % (label, names.get('%04d' % st) or 'stage %d' % st), 'match': m, 'hall': h,
              'accents': None, 'note': ''})


def x360(disc, emit, svrmod):
    import arena_names as AN
    import arena_port as AP
    import moves_port
    import svrfmt
    try:
        st = AN.strings(disc, svrmod)
    except Exception:  # noqa: BLE001
        st = None
    seen = set()
    for it in AP.bg_list(disc):
        try:
            raw = disc.read('pac/bg/%s.pac' % it['key'])
            if raw[:4] == AN.XCOMPRESS:
                raw = AN._xdec(raw, svrmod)
            if raw[:4] not in (b'EPAC', b'EPK8'):
                continue
            stage = next((b for typ, ents in moves_port.read_pac(raw) if typ[:3] == b'STG' for _, b in ents if b[:4] == b'PACH'), None)
            e = dict(svrfmt.pach_read(stage))
            sets = bank_sets(AN._unz(e[0x7530]), (10, 100, 108, 200, 201, 202))
        except Exception:  # noqa: BLE001 - one arena that doesn't read is left out
            continue
        if 10 not in sets or 100 not in sets:
            continue
        note, match = '', sets[10]
        ground = sum(match.get(0, (None, [0, 0, 0]))[1]) / 3
        if ground < 0.4 and 200 in sets:
            match = {y: v for y, v in sets[200].items() if y != 12}
            note = "the wrestlers' light is this arena's entrance light: its match light is too dark for 2011"
        acc = None
        if 108 in sets and 0 in sets[108] and 1 in sets[108]:
            acc = sets[108][0][1] + sets[108][1][1]
            key = [sets.get(i, {}).get(12, (None, None))[1] for i in (200, 201, 202)]
            first = next((k for k in key if k), None)
            acc = [round(x, 3) for x in acc + sum(((k or first or [1, 1, 1]) for k in key), [])] if first else None
        m, h = look_of(match), look_of(sets[100])
        if (tuple(m), tuple(h), tuple(acc or ())) in seen:
            continue
        seen.add((tuple(m), tuple(h), tuple(acc or ())))
        name = None
        if st:
            try:
                name = AN.arena_name(st[0], st[1], it['arena'])
            except Exception:  # noqa: BLE001
                name = None
        emit({'game': 'x360', 'name': name or it['key'], 'match': m, 'hall': h, 'accents': acc, 'note': note})


def k24(folder, emit):
    import k24_arena
    import k24_env
    G = k24_arena.Game(folder)
    numbers = sorted(int(k[-10:-5]) for k in G.under('environment/arenadefs') if k.endswith('.jsfb') and 'arenadefinition_' in k)
    for n in numbers:
        try:
            if not G.has('arena/main/%05d/ibl/textures/prefltenv.tex' % n):
                continue
            G, F = k24_env.faces(G, n)
            cubes = k24_env.cubes_of(F)
            hall, ring = k24_env.pick(cubes)
            parts = k24_env.parts_of(G, n)
        except Exception:  # noqa: BLE001 - an arena that doesn't read is left out
            continue
        emit({'game': 'k24', 'kind': 'tint', 'name': 'WWE 2K24 arena %d%s' % (n, ': ' + ', '.join(parts[:2]) if parts else ''),
              'hall': hall, 'ring': ring, 'cubes': cubes, 'note': 'its ambient colours only: the lamps stay this arena\'s own'})


def is_k24(path):
    try:
        return os.path.isdir(path) and any(f.lower().startswith('wwe2k') and f.lower().endswith('.exe') for f in os.listdir(path))
    except OSError:
        return False


def main(argv):
    if not argv or argv[0] in ('-h', '--help'):
        print(__doc__)
        return 2
    svrmod = argv[argv.index('--svrmod') + 1] if '--svrmod' in argv else None
    count = [0]

    def emit(row):
        count[0] += 1
        if '--text' in argv and row.get('kind') == 'tint':
            cubes = ';'.join(' '.join('%.5f' % x for x in c['above'] + c['below']) for c in row['cubes'])
            print('\t'.join([row['name'].replace('\t', ' '), row['note'], 'tint', str(row['hall']), str(row['ring']), cubes]), flush=True)
        elif '--text' in argv:
            nums = lambda v: ' '.join('%.3f' % x for x in v) if v else '-'   # noqa: E731
            print('\t'.join([row['name'].replace('\t', ' '), row['note'], nums(row['match']), nums(row['hall']), nums(row['accents'])]), flush=True)
        else:
            print(json.dumps(row), flush=True)
    if is_k24(argv[0]):
        k24(argv[0], emit)
        if not count[0]:
            raise SystemExit('no arena of this game has the light pictures this reads')
        return 0
    with discfs.open(argv[0]) as disc:
        if disc.exists('PAC/M.PAC'):
            ps2(disc, emit)
        elif disc.isdir('pac/bg') if hasattr(disc, 'isdir') else disc.exists('pac/bg'):
            x360(disc, emit, svrmod)
        else:
            raise SystemExit('no arenas found here: not a disc or folder of a game this reads')
    if not count[0]:
        raise SystemExit('no light sets could be read from this game')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
