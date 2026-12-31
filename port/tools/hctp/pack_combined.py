"""HCTP's and SYM's rows -> one .svrmod (docs/hctp_modding/95_svrmod_package.md section 9). The sets are only read.

    py pack_combined.py <HCTP mods or -> <SYM mods or -> <output folder outside git> [--rows hctpworld,...] [--version 1.0] [--needs 2.3.0]

rows/<row>/, weapons/<folder>/ (one copy each), music/<game>/, sounds/<game>/ (a set's _<game>_sounds, and each sound that several rooms have), and a manifest whose rows= is the menu's order.
Without --rows: the release's rows (ROWS), all of them, and then every other room folder of the sets. Stops when a row has no folder, and when a folder
has no row: a room nobody could choose. A world whose own first room another row stands for (SYM's symworld, by sym120) needs none. With --rows a part is
enough; what is left out is said.
Stops when two rows share a gimmick= or a room number. A weapon folder both games have (the chair, the bat ...) is HCTP's, whole.
A row with world=<folder> starts in a room of that folder's world: it has its manifest and vs/ only, the world's folder comes along as
rows/<folder>, and the rows of one world have its gimmick=.
One game's set is enough (a maker's own test); the release's package has both.
"""
import argparse
import hashlib
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.dirname(HERE)]
import pack_svrmod as P  # noqa: E402
import hctp_fx  # noqa: E402
import match_file  # noqa: E402
import svrfmt  # noqa: E402

# the release's rows, in the menu's order: HCTP's as hctp/convert.py's ROWS, SYM's as sym_tables.ROWS
ROWS = tuple(('hctpworld hctpworld31 hctpworld32 hctpworld33 hctpworld34 hctpfountain hctp36 '
              'sym133 sym129 sym120 sym128 sym126 sym122 sym138 sym123 sym127 sym124 sym132 sym125 sym134 sym136').split())
MENU, MENU24, IDS = 48, 24, 42      # (rows a game holds, all mods together: 48 from 2b038a0e, the build after m4; 24 from 239aada5 on; weapon ids for mods, the
                                    # player's own included)
NOTES = {'actsrc.txt'}
LAYOUT = 1                          # (the package's form: docs/hctp_modding/95_svrmod_package.md 9.5; a program that knows only a lower one refuses it)
SHARED = 'shared_sounds/'           # (pack_svrmod.contents: the files a row names in ../_<game>_sounds/)
SOUND_LINES = ('amb', 'se', 'sound')  # (the lines of hctp.txt that name files; all in match_file.LOOKS)
EFFECTS = 793596                    # (unpacked bytes of effects in a row: the most seen to load, HCTP's mods_b45, one on one: six men may leave less; mods_b47's 862368 crashed at the load,
                                    # 2011 has 4 MB for all packs of a match)


TITLES = {('hctp',): 'Backstage: HCTP', ('sym',): 'Backstage: SYM', ('hctp', 'sym'): 'Backstage: HCTP and SYM'}


def game_of(row):
    return 'sym' if row.startswith('sym') else 'hctp'


def keys(data):
    return dict(l.split('=', 1) for l in P.lines_of(data) if '=' in l)


def add(files, more, game, weapons):
    """more files into a package's; game = whose they are. weapons = {folder: whose it is}: of one both games have, HCTP's stays, whole"""
    new = {}
    for n, d in more.items():
        if n.startswith('weapons/'):
            new.setdefault(n.split('/')[1], {})[n] = d
        elif files.setdefault(n, d) != d:
            P.stop('%s is there twice and not the same' % n)
    for w, got in new.items():
        if w in weapons and weapons[w] == game:
            if any(files.get(n) != d for n, d in got.items()):
                P.stop('weapon %s is there twice and not the same' % w)
            continue
        if weapons.get(w) == 'hctp':
            continue
        for n in [n for n in files if n.startswith('weapons/%s/' % w)]:
            del files[n]
        files.update(got)
        weapons[w] = game


def finish(files, rows, version, needs):
    """the package's own manifest, and what two rows must not share"""
    codes, rooms = {}, {}
    if len(rows) > MENU or len(set(rows)) != len(rows):
        P.stop('%d rows, or one twice; the menu shows %d' % (len(rows), MENU))
    for row in rows:
        k = keys(files['rows/%s/manifest.txt' % row])
        world = k.get('world') or row
        if codes.setdefault(k['gimmick'], world) != world:
            P.stop('%s and %s both use gimmick=%s' % (codes[k['gimmick']], row, k['gimmick']))
        for l in P.lines_of(files['rows/%s/hctp.txt' % world]):
            w = l.split()
            if w[:1] == ['room'] and rooms.setdefault(w[1], game_of(row)) != game_of(row):
                P.stop('room %s is in rows of both games' % w[1])
    weapons = {n.split('/')[1] for n in files if n.startswith('weapons/')}
    if len(weapons) > IDS:
        P.stop('%d weapons, there are ids for %d' % (len(weapons), IDS))
    games = tuple(g for g in ('hctp', 'sym') if any(game_of(r) == g for r in rows))
    files['manifest.txt'] = ('type=backstage\nid=backstage_classics\nname=%s\nversion=%s\nneeds=%s\nmade_with=Port tools\nlayout=%d\nrows=%s\n' % (
        TITLES[games], version, needs, LAYOUT, ','.join(rows))).encode()
    files[match_file.NAME] = match_file.make(files)


def awake(manifest):
    """why the game would not switch this row on, '' when it would (src/backstage_rows.h, BackstageRowAwake: the row's OWN manifest,
    a line given twice: the last one counts)"""
    k = dict(l.rstrip(' \r').split('=', 1) for l in manifest.decode('utf-8').split('\n') if '=' in l)
    num = lambda t: int((re.match(r'\s*(\d+)', t) or [0, 0])[1])  # noqa: E731
    v = re.match(r' *(\d+)(?:\.(\d+))?(?:\.(\d+))?', k.get('needs', ''))
    return ', '.join(w for w, ok in (
        ('type= is not backstage', k.get('type') == 'backstage'), ('no row=', k.get('row')), ('hctp= is not above 0', num(k.get('hctp', '')) > 0),
        ('needs= is below 2.3.0', v and tuple(int(n or 0) for n in v.groups()) >= (2, 3, 0))) if not ok)


def effects(pac, gimmick):
    """(number, unpacked bytes) of the effects a row brings"""
    e = {i: b for i, b in hctp_fx._entry1(pac, gimmick).items() if i != 16000}
    return len(e), sum(len(svrfmt.unbpe(b)) if b[:4] == b'BPE ' else len(b) for b in e.values())


def world_of(folder):
    """the folder a row shares the files of (world=, the last one counts), '' for a row with its own"""
    return dict(l.split('=', 1) for l in P.lines_of(P.read(os.path.join(folder, 'manifest.txt'))) if '=' in l).get('world', '')


def folders(sets):
    """{room folder of the sets: its manifest}"""
    out = {}
    for g, root in sets.items():
        for n in sorted(os.listdir(root)):
            man = os.path.join(root, n, 'manifest.txt')
            if n[:1] != '_' and os.path.isfile(man):
                if game_of(n) != g:
                    P.stop('%s is in the set of the other game' % n)
                out[n] = keys(P.read(man))
    return out


def no_row(have, rows):
    """the folders nobody could choose with these rows: not one of them, and not a world whose own first room one of its rows stands for"""
    stands = {(have[r].get('world'), have[r].get('hctp')) for r in rows if r in have and have[r].get('world')}
    return [n for n, k in have.items() if n not in rows and (n, k.get('hctp')) not in stands]


def rows_for(sets, some=None):
    """the rows of a package from these sets: `some` as named, else the release's and every other folder that needs one"""
    if some:
        return [r for r in some if game_of(r) in sets]
    rows = [r for r in ROWS if game_of(r) in sets]
    return rows + no_row(folders(sets), rows)


def check(sets, rows, part=False):
    have = folders(sets)
    gone = [r for r in rows if r not in have]
    if gone:
        P.stop('no folder in the sets for %s: %s' % ('this row' if len(gone) == 1 else 'these rows', ', '.join(gone)))
    left = no_row(have, rows)
    if left and not part:
        P.stop('room folders of the sets without a row, nobody could choose them: %s' % ', '.join(left))
    return left


def made_from(folder):
    """the converter's stamps of the disc and of the player's 2011 files, as a manifest line (hctp/convert.py; a set without them: none)"""
    p = os.path.join(folder, 'made_from.txt')
    return b'made_from=%s\n' % P.read(p).strip() if os.path.isfile(p) else b''


def note(rows, starts, shared=()):
    few = [r for r in rows if starts[r] < 15]
    return ('%d backstage rows of the %d a game can hold, all mods together%s.\n' % (len(rows), MENU, '; builds up to m4 hold %d and leave the rest out' % MENU24 if len(rows) > MENU24 else '') +
            ('Files of another row or folder: %s.\n' % ', '.join(shared) if shared else '') +
            ('One on one only (fewer than 15 start places): %s.\n' % ', '.join(few) if few else ''))


def combine(sets, rows, version, needs, part=False):
    """sets = {'hctp': folder, 'sym': folder} -> ({name in the package: bytes}, a line for each row). part: rows may leave rooms of the sets out"""
    out, gimmicks, rooms, owner, told, arms = {}, {}, {}, {}, [], {}
    if len(set(rows)) != len(rows):
        P.stop('a row is named twice')
    left = check(sets, rows, part)
    worlds = {r: world_of(os.path.join(sets[game_of(r)], r)) for r in rows}
    if len(rows) > MENU:
        P.stop('%d rows, a game holds %d' % (len(rows), MENU))
    # (a world no row of its own stands for comes along too, but not into rows=)
    for row in rows + sorted({w for w in worlds.values() if w} - set(rows)):
        game = game_of(row)
        P.MUSIC, P.SOUNDS, P.MADE_WITH = '_%s_music' % game, '_%s_sounds' % game, 'Port tools (%s converter)' % game.upper()
        P.WEAPONS = '_sym_weapons' if game == 'sym' and os.path.isdir(os.path.join(sets[game], '_sym_weapons')) else '_hctp_weapons'
        files, man = P.contents(sets[game], row, version, needs, True)
        files['manifest.txt'] = files['manifest.txt'].rstrip(b'\n') + b'\ncontent=%d\n' % match_file.CONTENT[game] + made_from(sets[game])
        add(out, {n: d for n, d in files.items() if n.startswith('weapons/')}, game, arms)
        files = {n: d for n, d in files.items() if not n.startswith('weapons/')}
        if awake(files['manifest.txt']):
            P.stop('%s: the game would leave this row off: %s' % (row, awake(files['manifest.txt'])))
        was = dict(l.split('=', 1) for l in P.lines_of(P.read(os.path.join(sets[game], row, 'manifest.txt'))) if '=' in l).get('needs')
        world = man.get('world') or row             # (rows of one world: one file, one name)
        if gimmicks.setdefault(man['gimmick'], world) != world:
            P.stop('%s and %s both use gimmick=%s' % (gimmicks[man['gimmick']], row, man['gimmick']))
        if world != row:
            if game_of(world) != game or world_of(os.path.join(sets[game], world)):
                P.stop('%s: world=%s is a folder of the other game or has a world= itself' % (row, world))
            code = dict(l.split('=', 1) for l in P.lines_of(P.read(os.path.join(sets[game], world, 'manifest.txt'))) if '=' in l).get('gimmick')
            if man['gimmick'] != code:              # (the name stands inside the world's gimmick.pac)
                P.stop('%s: gimmick=%s, but its world %s has %s' % (row, man['gimmick'], world, code))
            for n, d in files.items():
                if n in NOTES:
                    continue
                to = 'rows/%s/%s' % (row, n)
                if out.setdefault(to, d) != d:
                    P.stop('%s: %s is not the same as in %s' % (row, to, owner[to]))
                owner.setdefault(to, row)
            told.append('  %-13s shares %s, starts in room %s  "%s"' % (row, world, man['hctp'], man['row']))
            continue
        fx = effects(os.path.join(sets[game], row, 'gimmick.pac'), man['gimmick'])
        if fx[1] > EFFECTS:
            P.stop('%s: %d effects, %d bytes unpacked; more than %d has crashed the game as a match loads' % ((row,) + fx + (EFFECTS,)))
        lines = P.lines_of(files['hctp.txt'])
        for l in lines:                             # (one game's worlds share rooms; two games must not)
            w = l.split()
            if w[:1] == ['room'] and rooms.setdefault(w[1], game) != game:
                P.stop('room %s is in rows of both games' % w[1])
        files['hctp.txt'] = ('\n'.join('music ../../music/%s%s' % (game, l[len('music music'):])
                                       if l.startswith('music music') else
                                       ' '.join('../../sounds/%s/%s' % (game, w[len(SHARED):]) if w.startswith(SHARED) else w for w in l.split(' '))
                                       for l in lines) + '\n').encode()
        # (the songs' echo lies in folders of its own: those the row's musicecho lines name, no others)
        echo = {l.split()[2] for l in lines if l.startswith('musicecho ')}
        for e in echo:
            if not any(n.startswith('music/%s/' % e) for n in files):
                P.stop('%s: musicecho names %s, which is not beside the songs' % (row, e))
        files = {n: d for n, d in files.items() if not (n.startswith('music/') and n.count('/') > 1 and n.split('/')[1] not in echo)}
        size = 0
        for n, d in files.items():
            top = n.split('/')[0]
            if n in NOTES:
                continue
            to = 'music/%s/%s' % (game, n[6:]) if top == 'music' else (
                'sounds/%s/%s' % (game, n[len(SHARED):])) if n.startswith(SHARED) else 'rows/%s/%s' % (row, n)
            if out.setdefault(to, d) != d:
                P.stop('%s: %s is not the same as in %s' % (row, to, owner[to]))
            owner.setdefault(to, row)
            size += len(d) if to.startswith('rows/') else 0
        songs = os.path.join(sets[game], P.MUSIC, 'music.txt')
        if os.path.exists(songs):
            out['music/%s/music.txt' % game] = P.read(songs)
        told.append('  %-13s %6.1f MB  %3d effects, %3d KB  "%s"%s' % (row, size / 1e6, fx[0], fx[1] >> 10, man['row'], ('' if was == needs else '  (needs=%s in its set)' % was) + ('' if row in rows else '  (files only, no row of its own)')))
    if left:
        told.append('  LEFT OUT, no row named: %s' % ', '.join(left))
    saved = sum(once(out, g) for g in sorted({game_of(r) for r in rows}))
    finish(out, rows, version, needs)
    weapons = {n.split('/')[1] for n in out if n.startswith('weapons/')}
    songs = [n.count('/') for n in out if n.endswith('.mp3') and n.startswith('music/')]
    told.append('  %d weapons, %d songs, %d echo files, %d shared sounds' % (len(weapons), songs.count(2), songs.count(3), sum(n.startswith('sounds/') for n in out)))
    told.append('  sounds that several rooms use, stored once: %.1f MB less' % (saved / 1e6))
    return out, told


def once(files, game):
    """a sound that lies in more than one room folder of a game (or twice in one) goes to sounds/<game>/, one copy, and the hctp.txt lines name it there.
    Nothing that decides a match changes: match_file leaves sounds and these lines out. Files no line names stay. -> bytes saved"""
    at, saved = {}, 0
    for n in sorted(files):
        top = n.split('/')
        if top[0] == 'rows' and len(top) > 3 and game_of(top[1]) == game and n.lower().endswith(('.wav', '.mp3')):
            at.setdefault(files[n], []).append(n)
    named = {}                                      # {row: the words of its sound lines}
    for n in files:
        if n.startswith('rows/') and n.endswith('/hctp.txt') and game_of(n.split('/')[1]) == game:
            named[n.split('/')[1]] = {w for l in P.lines_of(files[n]) if l.split()[:1] and l.split()[0] in SOUND_LINES for w in l.split()[1:]}
    moved = {}                                      # {row: {the name there: the new one}}
    for data, all_ in at.items():
        got = [(n.split('/')[1], n.split('/', 2)[2], n) for n in all_]
        got = [g for g in got if g[1] in named.get(g[0], ())]
        if len(got) < 2:
            continue
        to = 'sounds/%s/%s' % (game, got[0][1].split('/')[-1])
        if files.get(to, data) != data:             # (another sound of that name is there: its own hash into the name)
            stem, end = os.path.splitext(to)
            to = '%s_%s%s' % (stem, hashlib.sha256(data).hexdigest()[:8], end)
        saved += len(data) * (len(got) - (to not in files))
        files[to] = data
        for row, name, n in got:
            del files[n]
            moved.setdefault(row, {})[name] = '../../' + to
    for row, names in moved.items():
        n = 'rows/%s/hctp.txt' % row
        files[n] = ('\n'.join(' '.join(names.get(w, w) for w in l.split(' ')) if l.split()[:1] and l.split()[0] in SOUND_LINES else l
                              for l in P.lines_of(files[n])) + '\n').encode()
    return saved


def main(argv):
    ap = argparse.ArgumentParser(prog='pack_combined.py')
    ap.add_argument('hctp')
    ap.add_argument('sym')
    ap.add_argument('out')
    ap.add_argument('--rows', default='', help='only these, by comma; default: every room of the sets')
    ap.add_argument('--version', default='1.0')
    ap.add_argument('--needs', default='2.3.0')
    a = ap.parse_args(argv)
    if P.in_git(a.out):
        P.stop('%s is inside a git working tree: converted data stays out of it' % a.out)
    rows = [r.strip() for r in a.rows.split(',') if r.strip()]
    sets = {g: p for g, p in (('hctp', a.hctp), ('sym', a.sym)) if p != '-'}
    some, rows = rows, rows_for(sets, rows)
    files, told = combine(sets, rows, a.version, a.needs, part=bool(some))
    os.makedirs(a.out, exist_ok=True)
    path = os.path.join(a.out, 'backstage_classics.svrmod')
    P.write(path, files)
    text = 'from %s\nand  %s\n%s  %.1f MB  %d files  sha256 %s\n%s\n' % (
        a.hctp, a.sym, os.path.basename(path), os.path.getsize(path) / 1e6, len(files),
        hashlib.sha256(P.read(path)).hexdigest(), '\n'.join(told))
    shared = [r for r in rows if re.search(r'^world=.', files['rows/%s/manifest.txt' % r].decode(), re.M)]
    text += note(rows, {r: len(re.findall(r'^start=(.*)', files['rows/%s/manifest.txt' % r].decode(), re.M)[0].split(';')) for r in rows}, shared)
    with open(os.path.join(a.out, 'COMBINED.txt'), 'w', encoding='utf-8') as f:
        f.write(text)
    print(text, end='')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
