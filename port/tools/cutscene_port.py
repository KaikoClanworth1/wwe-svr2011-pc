"""Story Designer scenes from other games -> a SvR 2011 cutscene mod (type=cutscene, docs/CUTSCENE_PORTING.md).

  python cutscene_port.py games
  python cutscene_port.py list    --game <id> --src <disc image or folder> [--svrmod exe]
  python cutscene_port.py convert --game <id> --src <...> --scenes 5206,5601 --out <mod folder> [--name <mod name>]
                                  [--game-pac <2011 pac folder>] [--svrmod exe]

JSON on stdout, "progress <pct> <text>" on stderr, exit 0 / 2 (bad input) / 3 (failed) - as entrance_port.py.

Sources: WWE '13, WWE 2K14 and WWE 2K15 (Xbox 360). Their Story Designer banks (WSD*.pac, Universe*.pac) hold 2011's own
198 scenes again - left out - and new ones: WWE '13's Story Designer additions and the 106 scenes of its WWE Universe,
made for any superstars. Left out: scenes of a backstage room of that game (the APA office), scenes with a choice
(BRANCHING: their answers need 2011's answer table), show intros (their movies aren't here) and scenes with a prop 2011
doesn't have. Story-mode scenes (Attitude Era, 30 Years of WrestleMania, 2K Showcase) aren't offered.

The body, camera, ropes and props go through wwe13_entrance.py (scene=...). WWE '13's and 2K14's own faces come
along (w13_face.py), 2K15's too; 2011's talking scenes lend one where a scene has none. Not converted: sound; a scene has no speech,
the player types its captions.

scenes.txt (src/cutscene_mods.cpp reads it), a line a scene, tabs between:
  scene <key> <wanted number> <evp> <evt> <category> <people> <flags> <name> <description>
key: <game>/<number there>. The wanted number is the same everywhere for one key, so stories fit between PCs.
"""
import json
import os
import re
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import entrance_port as ep  # noqa: E402
import svr08_entrance as S  # noqa: E402
import svrfmt  # noqa: E402
import w13_face  # noqa: E402
import wwe13_entrance as W  # noqa: E402
import ymks  # noqa: E402

InputError = ep.InputError
# first: the wanted number of the game's first scene (room for the 250 its banks add)
GAMES = {'wwe13': dict(name="WWE '13", disc_hint='5451087F', first=4400, banks=r'(?i)(wsd|universe)0\d\.pac$'),
         'wwe2k14': dict(name='WWE 2K14', disc_hint='545408B2', first=4600, banks=r'(?i)(wsd|universe)0\d\.pac$'),
         'wwe2k15': dict(name='WWE 2K15', disc_hint='545408B6', first=4800, banks=r'(?i)universe0\d\.pac$')}
CATEGORIES = ['ATTACK', 'BRANCHING', 'CAGE', 'COMMENTARY', 'DIVA', 'ENCOUNTER', 'FOUND', 'GM', 'INTERVIEW', 'MID-MATCH', 'OUTSIDE',
              'POST-MATCH', 'PRE-MATCH', 'PROMO', 'PROP', 'SHOW-INTRO', 'UNION']
# The PRE-MATCH and POST-MATCH scenes where somebody is attacked go to ATTACK: players look for "[WWE13] ASSAULT WITH CHAIR 1"
# there (user, 15 Dec 2026), the source has them by when they play. By number, the same for the three games (their own
# fighting marks differ for some): WWE '13's fighting ones but 4168 ENTRANCE MESSAGE WARNING (two people are only distracted) and 5649
# REBIRTH TAG TEAM 1 (stays beside 2), and 5624 RESCUED FROM DANGER 1 (a chair attack, not marked) with its 2 and 3.
# MID-MATCH's stay: a story has them there.
ATTACKS = {4123, *range(5000, 5006), 5007, *range(5009, 5017), 5019, 5020, *range(5209, 5213), 5608,               # PRE-MATCH
           4125, 4165, 4166, 4167, 4281, 4284, *range(5600, 5604), 5609, 5614, 5616, *range(5618, 5623), 5624,    # POST-MATCH
           *range(5628, 5635), 5645, 5646, 5647, 5655, 5656, 5657, 5658, 5661}
RING = 1                               # (a menu row's places, +10: 1 the ring, 0x10 outside, 0x90 the APA office)
MAX_PEOPLE = 6                         # (a moment's cast)
MAX_PAGES = 8                          # (2011's own scenes: slots 0, 5 .. 35)
# 2011's scenes the faces come from: 8 pages, two or three people who talk; angry ones, friendly ones
FACES = {'angry': (4032, 4059), 'friendly': (4031, 4065)}


def progress(pct, text):
    sys.stderr.write('progress %d %s\n' % (pct, text))
    sys.stderr.flush()


def stock_scenes(game_pac):
    """2011's own Story Designer scenes: {number: EVT bytes or None} (only the faces' are read)"""
    want = {str(n) for v in FACES.values() for n in v}
    out = {}
    for i in range(4):
        d = open(os.path.join(game_pac, 'evt', 'RSC%d.pac' % i), 'rb').read()
        for (g, n), v in ep.pac_entries(d, lambda g, n: 1 if g.startswith('EVT') and n in want else 2).items():
            if n.isdigit() and n != '65535':
                if g.startswith('EVT') and n in want:
                    out[int(n)] = v
                else:
                    out.setdefault(int(n), None)
    return out


def unpack(x):
    """a string table as stored: '13's and 2K14's ZLIB entry (u32 packed, u32 unpacked size; equal: stored), else BPE"""
    if x[:4] != b'ZLIB':
        return svrfmt.unbpe(x)
    packed, size = struct.unpack_from('<II', x, 8)
    if packed == size:
        return x[16:16 + size]
    return zlib.decompressobj().decompress(x[16:16 + packed])


def menu_rows(src, svrmod):
    """the source's own scene menu (pac/menu/sas.pac SASE/DATA, 40-byte rows; pac/string.pac's English tables) ->
    {number: (category, flags 12 bytes, name, description)}; {} when the game has no Story Designer (2K15)"""
    try:
        pacs = {f.lower(): f for f in src.listdir('pac/menu')}
        data = W.epk8_entries(W.xdec(src.read('pac/menu/' + pacs['sas.pac']), svrmod))[('SASE', 'DATA')]
        strs = W.epk8_entries(W.xdec(src.read('pac/string.pac'), svrmod))
    except (KeyError, FileNotFoundError, OSError):
        return {}
    text = {}
    for (g, n), v in strs.items():
        if not g.startswith('SDB') or not n.endswith('00') or v[:4] != b'PACH':
            continue
        for _, x in svrfmt.pach_read(v):
            u = unpack(x)
            cnt = struct.unpack_from('<I', u, 4)[0] if len(u) >= 24 else 0
            for st in (16, 12):
                if not 0 < cnt < 40000 or 8 + st * cnt > len(u):
                    continue
                recs = [struct.unpack_from('<3I', u, 8 + st * k) for k in range(cnt)]
                if all(st * cnt <= o and o + l <= len(u) for o, l, s in recs):
                    for o, l, s in recs:
                        text.setdefault(s, u[o:o + l].split(b'\0')[0].decode('utf-8', 'replace'))
                    break
    q = svrfmt.pach_read(data)[0][1]
    groups = struct.unpack_from('<I', q)[0]
    counts, o = [], 4
    out = {}
    for size in (40, 24):                 # (2011 and '12: 24; '13 on: 40)
        out, o, ok = {}, 4, True
        for _ in range(groups):
            if o + 12 > len(q):
                ok = False
                break
            idx, n = struct.unpack_from('<HH', q, o)
            o += 12
            if o + size * n > len(q):
                ok = False
                break
            for _ in range(n):
                r = q[o:o + size]
                o += size
                num = struct.unpack_from('<H', r, 12)[0]
                nm, ds = struct.unpack_from('<II', r, size - 8)
                out[num] = (idx, r[:12], text.get(nm, ''), text.get(ds, ''))
        if ok and o == len(q):
            return out
    return {}


def own_categories(rows):
    """the rows with SvR 2011's category numbers: the later games have one more, ENTRANCE (their Create an Entrance's) -
    the last in '13 and 2K15, in FOUND's place in 2K14. KNOCKED OUT (4219, in all of them) is in FOUND."""
    found = CATEGORIES.index('FOUND')
    if rows.get(4219, (found,))[0] != found + 1:
        return rows
    place = lambda c: c if c < found else len(CATEGORIES) if c == found else c - 1
    return {n: (place(r[0]),) + r[1:] for n, r in rows.items()}


_banks = {}


def read_banks(src, game, svrmod):
    """-> ({number: EVP}, {number: EVZ}) of the source's scene banks"""
    key = (id(src), game)
    if key not in _banks:
        evp, evz = {}, {}
        for f in sorted(src.listdir('pac/evt')):
            if not re.match(GAMES[game]['banks'], f):
                continue
            for (g, n), b in W.epk8_entries(W.xdec(src.read('pac/evt/' + f), svrmod)).items():
                if n.isdigit():
                    if g.startswith('EVP'):
                        evp[int(n)] = W.evp_788_to_212(b) if W.GAMES[game].get('slot788') else b
                    elif g.startswith('EVZ'):
                        evz[int(n)] = b
        if not evp:
            raise InputError('no Story Designer scenes in pac/evt (a %s disc or folder?)' % GAMES[game]['name'])
        _banks[key] = evp, evz
    return _banks[key]


def describe(evp, props11):
    """a script -> (people [script object], pages [slot], missing props)"""
    e = W.parse_evp13(evp)
    people, pages, missing = [], set(), set()
    for i, o in enumerate(e['objs']):
        on = [k for k, s in enumerate(o['slots']) if s[2]]
        slots = [struct.unpack_from('>H', o['slots'][k], 0)[0] for k in on]
        k = W.kind(o)
        if k == 'char' and on:
            people.append(i)
            pages.update(slots)
        elif k == 'prop' and on and o['model'] and o['model'] not in props11 and o['model'] not in S.PROP_MAP:
            missing.add(o['model'])
    return people, sorted(pages), sorted(missing), W.evp_name(e)


def scene_list(src, game, svrmod, game_pac):
    """the scenes offered: [dict], in the source's order (the wanted numbers follow the number there)"""
    evp, evz = read_banks(src, game, svrmod)
    have = set(stock_scenes(game_pac))
    _, props11 = W.stock_2011(game_pac)
    rows = own_categories(menu_rows(src, svrmod))
    out = []
    new = [n for n in sorted(evp) if n in evz and n not in have and (4000 <= n < 5000 or 5000 <= n < 6000)]
    for place, n in enumerate(new):
        try:
            people, pages, missing, script = describe(evp[n], props11)
        except Exception as x:
            ep.log('scene %d: not readable (%s)' % (n, x))
            continue
        cat, flags, name, text = rows.get(n, (None, None, '', ''))
        if cat is None:                   # (2K15 has no menu: by the number, the script's name)
            cat = 12 if 5000 <= n < 5300 else 9 if 5400 <= n < 5500 else 11
            flags = bytes([cat, 0, 0, 0, 0, 1, 0, 0, 0, 0, RING, 2])
            if n < 5000:
                flags = None
        why = ''
        if not flags or cat >= len(CATEGORIES) or cat == 15 or not people:
            why = 'a show intro or no scene of its own'
        elif cat == 1:
            why = 'a scene with a choice'
        elif not flags[10] & RING:
            why = 'a backstage room of %s' % GAMES[game]['name']
        elif missing:
            why = 'props SvR 2011 does not have: %s' % ', '.join(map(str, missing))
        elif len(people) > MAX_PEOPLE or len(pages) > MAX_PAGES:
            why = 'too many people or pages'
        if why:
            ep.log('scene %d %s: left out (%s)' % (n, name or script, why))
            continue
        if n in ATTACKS:
            cat = CATEGORIES.index('ATTACK')
        f = bytearray(flags)
        f[0] = cat
        f[8] = 0x1F if f[8] else 0        # (2011's value for "more than the ring": its arenas are five)
        f[10], f[11] = RING, 1
        out.append(dict(number=n, key='%s/%d' % (game, n), wanted=GAMES[game]['first'] + place, category=cat,
                        category_name=CATEGORIES[cat], name=(name or script).strip().upper(),
                        text=text.strip() or 'CAST:%d' % len(people), people=people, pages=len(pages), flags=f.hex()))
    return out


def tidy(s):
    return re.sub(r'[\t\r\n]+', ' ', s)


def read_scenes_txt(path):
    if not os.path.exists(path):
        return []
    return [l for l in open(path, encoding='utf-8').read().replace('\r', '').split('\n') if l.startswith('scene\t')]


def convert(src, game, svrmod, game_pac, numbers, out, name):
    rep = dict(ok=True, game=game, out=out, scenes=[], failed=[], warnings=[], notes=[])
    progress(2, 'reading the source')
    offered = {s['number']: s for s in scene_list(src, game, svrmod, game_pac)}
    evp, evz = read_banks(src, game, svrmod)
    stock = stock_scenes(game_pac)
    faces = {k: [(n, ymks.read_bank(stock[n])) for n in v if stock.get(n)] for k, v in FACES.items()}
    lib = w13_face.library(src, svrmod) if game in w13_face.LIBRARY_GAMES else None
    wrong = [n for n in numbers if n not in offered]
    if wrong:
        raise InputError('not offered: %s (list shows the scenes that can be converted)' % ', '.join(map(str, wrong)))
    os.makedirs(os.path.join(out, 'scenes'), exist_ok=True)
    path = os.path.join(out, 'scenes.txt')
    lines = {l.split('\t')[1]: l for l in read_scenes_txt(path)}
    for k, n in enumerate(numbers):
        s = offered[n]
        progress(5 + 93 * k // len(numbers), '%s (%d of %d)' % (s['name'], k + 1, len(numbers)))
        mood = 'friendly' if s['category'] == 16 or not bytes.fromhex(s['flags'])[1] and \
            re.search(r'congrat|praise|friend|respect|partner|rebirth|handshake', s['name'], re.I) else 'angry'
        try:
            a, b, r = W.convert(evp[n], evz[n], s['wanted'], game_pac, s['name'][:29], game=game, scene=faces[mood],
                                face_lib=lib)
            S.parse_evp(a, '2011')
            ymks.read_bank(b)
        except Exception as x:
            rep['failed'].append(dict(number=n, name=s['name'], why=str(x)[:200]))
            continue
        stem = 'scenes/%s_%d' % (game, n)
        for ext, d in (('.evp', a), ('.evt', b)):
            with open(os.path.join(out, stem + ext), 'wb') as f:
                f.write(d)
        lines[s['key']] = '\t'.join(['scene', s['key'], str(s['wanted']), stem + '.evp', stem + '.evt', str(s['category']),
                                     ','.join(map(str, s['people'])), s['flags'], tidy(s['name']), tidy(s['text'])])
        rep['scenes'].append(dict(number=n, key=s['key'], name=s['name'], size=len(a) + len(b), dropped=r['dropped']))
        rep['warnings'] += ['%s: %s' % (s['name'], w) for w in r['warnings'] if 'character model' not in w]
    with open(path, 'w', encoding='utf-8', newline='\r\n') as f:
        f.write('# scene, key, wanted number, script, tracks, category, people, flags, name, description (tabs between)\n')
        f.write('\n'.join(lines.values()) + '\n')
    man = os.path.join(out, 'manifest.txt')
    if not os.path.exists(man):
        with open(man, 'w', encoding='utf-8', newline='\r\n') as f:
            f.write('type=cutscene\nname=%s\nversion=1.0\nmade_with=SvR 2011 cutscene converter\n' %
                    tidy(name or '%s cutscenes' % GAMES[game]['name']))
    rep['notes'].append('%s; not converted: the source\'s sound' %
                        ('faces: the source\'s own' if lib else 'faces: from SvR 2011\'s own scenes'))
    rep['ok'] = bool(rep['scenes'])
    progress(100, 'done')
    return rep


def main(a):
    try:
        cmd = a[0] if a else ''
        if cmd == 'games':
            print(json.dumps([dict(id=k, name=v['name'], platform='Xbox 360', disc_hint=v['disc_hint'], disc_hints=[v['disc_hint']])
                              for k, v in GAMES.items()]))
            return 0
        if cmd not in ('list', 'convert'):
            print(__doc__, file=sys.stderr)
            return 2
        game = ep.opt(a, '--game')
        if game not in GAMES:
            raise InputError('--game is one of %s' % ', '.join(GAMES))
        src = ep.open_source(ep.opt(a, '--src') or '')
        gp = ep.find_game_pac(ep.opt(a, '--game-pac'))
        if not gp:
            raise InputError('SvR 2011\'s pac folder was not found (--game-pac)')
        try:
            svrmod = W.find_svrmod(ep.opt(a, '--svrmod'))
        except W.ToolMissing as x:
            raise InputError(str(x))
        if cmd == 'list':
            print(json.dumps(dict(ok=True, game=game, name=GAMES[game]['name'], scenes=scene_list(src, game, svrmod, gp))))
            return 0
        out, want = ep.opt(a, '--out'), ep.opt(a, '--scenes', '')
        if not out or not re.fullmatch(r'\d+(,\d+)*|all', want):
            raise InputError('--out <folder> and --scenes <n,n,..> (or all) are needed')
        numbers = [s['number'] for s in scene_list(src, game, svrmod, gp)] if want == 'all' else [int(x) for x in want.split(',')]
        rep = convert(src, game, svrmod, gp, numbers, out, ep.opt(a, '--name'))
        print(json.dumps(rep))
        return 0 if rep['ok'] else 3
    except (InputError, FileNotFoundError) as x:
        print(json.dumps(dict(ok=False, error=str(x))))
        return 2
    except Exception as x:
        print(json.dumps(dict(ok=False, error='%s: %s' % (type(x).__name__, x))))
        return 3


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
