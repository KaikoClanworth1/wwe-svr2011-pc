"""match.txt beside a package's manifest: what in the rooms decides a match, as hashes. Two players' rooms are offered online when theirs are equal.

    py match_file.py <package folder or .svrmod> [<another>]      prints it, or the lines two packages differ in
    py match_file.py --sample <empty folder>                      a small made-up package with its match.txt, to test the game's own reckoning

    match 1                              the form of this file
    room <row> <value> <content> <disc> <2011>
                                         ONE value for all that decides a match that starts in this row: its manifest, its world's folder and all their
                                         weapons (the deciding lines below, sorted, hashed). Then why two may differ: CONTENT of the
                                         converter that made the row, a stamp of the PS2 disc's files and one of what came from the player's 2011 files
    row <row> <part> <hash>              the part of one row; a row with world= has only its manifest here, its world's folder the rest
    weapon <folder> <part> <hash>
    file <path> <bytes> [<fnv>]          the package's own files, to see that they are the ones the hashes were made from

part, deciding: stage (collision, move points, model flags), props (objects, their skeletons, collision and numbers), motions, text (hctp.txt),
walk (armed_walk.ymb: how men stand and walk with a weapon), stance (stances.ymb: the men's own stances), manifest, a weapon's body (model, bones, hit spheres). Only looks as far as we know: models (what is drawn of the stage), effects (their numbers; by
reading, the game's particles don't draw from the match's random numbers). Left out: pictures, lights, sounds, music, names. The room, row and weapon lines are the same on every PC for equal discs and tools; the file
lines are not (another ffmpeg gives other sounds) and are not to be compared between players.
The game's lobby reads the room lines: "match 1" and the order of their fields stay as they are; anything new goes to the end of a line, where an older game
ignores it. Only <value> is compared, the fields behind it just say why two values differ.

THE RECIPE (the game does the same, src/hctp; both must agree byte for byte). H(x) = the first 16 bytes of SHA-256(x), as 32 small hex digits.
 1. A pac is taken apart: "BPE " data is unpacked (once at each level), then EPAC: each entry's path is TAG "/" NAME, the tag without spaces at its ends;
    PACH: the path so far "/" the entry's number in decimal; anything else is a leaf. An EPAC entry's length is its table's (256 bytes x n), padding included.
    weapon.pac is a bare PACH: its paths start with "/". The three ..._part functions say which part a path is, or that it is left out. A leaf that starts with
    "JBOY" in the stage is 'models'.
 2. A part's hash: its leaves sorted by path bytes, those of one path by their bytes; for each: path, a zero byte, the length in decimal, a zero byte, the bytes. H of all.
 3. manifest.txt, hctp.txt: every CR is dropped, split at LF, each line's words (split at spaces and tabs) joined with one space; out go empty lines, those that start
    with "#", and those whose first word (up to a space or "=") is in NAMES / LOOKS. The rest joined with LF, no LF at the end, is one leaf with an empty path.
 3b. armed_walk.ymb and stances.ymb, in whatever folder of rows/ or weapons/ it lies (the game loads only a world's): the whole file as it is, nothing unpacked, is one leaf with an
    empty path; part 'walk' for the first, 'stance' for the second. An empty file is a file; no file, no line.
 4. A row's value: H of these lines, sorted by bytes, joined with LF: "row <part> <hash>" for each deciding part of its own folder, "world <part> <hash>" for each of its world's
    (world=, else itself), "weapon <folder> <part> <hash>" for each weapon named in either manifest (load_weapons=, weapons=) or in the world's hctp.txt (weapon, spawn).
    A key given twice: the last one counts. A weapon that isn't in the package: the value is "-", and the room is not offered online.
Everything that is hashed as text is plain ASCII, or the packer stops. fnv: FNV-1a, 64 bit, over the whole file, for the small text files.
"""
import hashlib
import os
import re
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.dirname(HERE)]
import svrfmt  # noqa: E402

NAME = 'match.txt'
WHOLE = {'armed_walk.ymb': 'walk', 'stances.ymb': 'stance'}      # (hashed as the file lies there, file -> part)
# One higher whenever a converter's change alters a deciding part of a released room: players with the older one can't meet the newer one online then, and
# the comparison says why. pack_combined.py writes it into each new row's manifest (content=); rows kept from an earlier package keep theirs
CONTENT = {'hctp': 1, 'sym': 1}
ONLY_LOOKS = {'models', 'effects'}
# the lines of hctp.txt that only steer looks and sound. Every other first word decides the match, one we don't know too: a steam line is where a
# man is burnt, and a man's walking direction is made from the stick and the camera
LOOKS = {'actse', 'amb', 'doorse', 'fx', 'lamp', 'light', 'music', 'musicecho', 'se', 'sound', 'stagefade', 'symflash', 'symlight', 'symstep', 'titlemark',
         'weapon_shadow', 'wepse'}
NAMES = {'name', 'author', 'row', 'made_with', 'version', 'picture', 'description', 'id', 'content', 'made_from'}     # (of a manifest)
_seen = {}


def fnv(data):
    h = 0xCBF29CE484222325
    for b in data:
        h = (h ^ b) * 0x100000001B3 & 0xFFFFFFFFFFFFFFFF
    return '%016x' % h


class NotPlain(ValueError):
    pass


def plain(data):
    """bytes -> text; only printable ASCII and tabs, so that no other program can read it in another way"""
    if any(b != 9 and not 32 <= b < 127 for b in data):
        raise NotPlain('match.txt: not plain ASCII: %r' % bytes(data[:80]))
    return data.decode('ascii')


def leaves(data, skip, path=''):
    """-> (path, bytes) of every entry, unpacked; skip(path) is asked before anything of it is unpacked"""
    data = svrfmt.unbpe(data)
    if data[:4] == b'EPAC':
        for tag, entries in svrfmt.epac_read(data)[1]:
            for name, blob in entries:
                p = '%s/%s' % (plain(tag).strip(' '), plain(name))
                if not skip(p):
                    yield from leaves(blob, skip, p)
    elif data[:4] == b'PACH':
        for i, blob in svrfmt.pach_read(data):
            p = '%s/%d' % (path, i)
            if not skip(p):
                yield from leaves(blob, skip, p)
    else:
        yield path, data


def stage_part(p):
    m = re.fullmatch(r'STG/0\w{3}/(\d+)', p)
    if m:
        return None if int(m[1]) in (400, 401, 33100) else 'stage'     # (pictures, lights)
    return None if p.startswith('STG/T') else ''


def gimmick_part(p):
    m = re.match(r'GMGB/\w+/(\d+)(?:/(\d+))?(?:/(\d+))?', p)
    if not m or m[2] is None:
        return ''
    if m[1] == '1':                                                     # (an effect: its numbers, its pictures)
        return 'effects' if m[3] == '0' or m[2] == '16000' else None if m[3] else ''
    if m[2] == '4' and m[3] == '0':                                     # (pictures)
        return None
    return 'motions' if m[2] == '5' else 'props'


def weapon_part(p):
    return None if p in ('/10', '/40', '/41') else 'body'               # (pictures)


def parts(data, part_of):
    """{part: hash} of a pac"""
    k = hashlib.sha256(data).digest(), part_of
    if k not in _seen:
        got = {}
        for p, d in leaves(data, lambda p: part_of(p) is None):
            part = part_of(p) or 'other'
            got.setdefault('models' if d[:4] == b'JBOY' and part == 'stage' else part, []).append((p, d))
        _seen[k] = {part: hashed(e) for part, e in got.items()}
    return _seen[k]


def hashed(entries):
    h = hashlib.sha256()
    for p, d in sorted(entries):
        h.update(b'%s\0%d\0' % (p.encode(), len(d)) + d)
    return h.hexdigest()[:32]


def text(data, drop):
    """a text file without the lines that don't count, the rest in its order"""
    out = []
    for l in data.replace(b'\r', b'').split(b'\n'):
        l = b' '.join(w for w in re.split(b'[ \t]+', l) if w)
        if l and l[:1] != b'#' and re.split(b'[ =]', l)[0].decode('latin-1') not in drop:
            out.append(plain(l))
    return hashed([('', '\n'.join(out).encode())])


def make(files):
    """{name in the package: bytes} -> match.txt"""
    import pack_svrmod as P
    out, decide = [], {}
    for n in sorted(files):
        top = n.split('/')
        if len(top) != 3 or top[0] not in ('rows', 'weapons'):
            continue
        who = '%s %s' % (top[0][:-1], top[1])
        got = ({'manifest': text(files[n], NAMES)} if top[2] == 'manifest.txt' else {'text': text(files[n], LOOKS)} if top[2] == 'hctp.txt' else
               {WHOLE[top[2]]: hashed([('', files[n])])} if top[2] in WHOLE else
               parts(files[n], {'arena.pac': stage_part, 'gimmick.pac': gimmick_part, 'weapon.pac': weapon_part}[top[2]])
               if top[2] in ('arena.pac', 'gimmick.pac', 'weapon.pac') else {})
        out += ['%s %s %s' % (who, p, h) for p, h in sorted(got.items())]
        decide.setdefault(who, []).extend('%s %s' % (p, h) for p, h in got.items() if p not in ONLY_LOOKS)
    man = {n.split('/')[1]: [tuple(l.split('=', 1)) for l in P.lines_of(files[n]) if '=' in l]
           for n in files if n.startswith('rows/') and n.endswith('/manifest.txt') and n.count('/') == 2}
    rooms = []
    for row in sorted(man):
        k = dict(man[row])
        world = k.get('world') or row
        arms = P.weapon_names(man[row] + man.get(world, []), P.lines_of(files.get('rows/%s/hctp.txt' % world, b'')))
        # (its world's folder stands as 'world', whatever its name)
        lines = ['row ' + l for l in decide['row ' + row]] + ['world ' + l for l in decide.get('row ' + world, [])]
        lines += ['weapon %s %s' % (w, l) for w in arms for l in decide.get('weapon ' + w, [])]
        whole = all('weapon ' + w in decide for w in arms)
        rooms.append('room %s %s %s' % (row, hashlib.sha256('\n'.join(sorted(lines)).encode()).hexdigest()[:32] if whole else '-', k.get('content', '0')) + ' ' + k.get('made_from', '- -'))
    out = ['match 1'] + rooms + out
    out += ['file %s %d%s' % (n, len(files[n]), ' ' + fnv(files[n]) if n.endswith(('/manifest.txt', '/hctp.txt')) else '')
            for n in sorted(files) if n.startswith(('rows/', 'weapons/'))]
    return ('\n'.join(out) + '\n').encode()


def package(path):
    if os.path.isdir(path):
        got = {}
        for at, _, names in os.walk(path):
            for n in names:
                with open(os.path.join(at, n), 'rb') as f:
                    got[os.path.relpath(os.path.join(at, n), path).replace('\\', '/')] = f.read()
        return got
    with zipfile.ZipFile(path) as z:
        return {n: z.read(n) for n in z.namelist() if not n.endswith('/')}


def sample():
    """{name: bytes} of a package made up from nothing: a world, a second row in it, two weapons, and every quiet corner of the recipe;
    test3 has no armed walk, test4 (in the world of test) and weapon test_b have one where the game loads none, that of test4 is empty;
    test has the stances, test3 and test4 have none"""
    pach, noise = svrfmt.pach_write, lambda n, k: bytes((i * k + i // 7) & 0x7F for i in range(n))
    pac = lambda groups: svrfmt.epac_write(b'EPAC' + bytes(0x7FC), groups)  # noqa: E731
    man = ('type=backstage\nid=%s\nname=Test\nneeds=2.3.0\nrow=Test\ngimmick=78T1\nhctp=%d\nload_weapons=test_a\nstart=1,2,3\n%scontent=1\n'
           'made_from=0123456789abcdef fedcba9876543210\n')
    stage = pach([(0, b'JBOY' + noise(300, 3)), (400, noise(500, 5)), (996, svrfmt.bpe_pack(b'HMD ' + noise(4000, 0))), (50001, b'2 n \r\n'), (7, b''),
                  (50001, b'1 a \r\n')])           # (one number twice; an empty entry)
    objects = pach([(0, pach([(0, noise(64, 9)), (1, b'GMPD'), (4, pach([(0, noise(90, 2)), (1000, b'JBOY' + noise(80, 4))])), (5, b'YMKs' + noise(700, 11))])),
                    (1, pach([(5, pach([(0, b'PRTC'), (1, noise(50, 6))])), (16000, b'\x01\x00')]))])
    walk = svrfmt.bpe_pack(b'YMBs\0' + bytes(900))       # (packed on purpose: the hash is over these bytes, not the unpacked ones)
    world3 = {'rows/test3/arena.pac': pac([(b'STG ', [(b'0078', stage)])]), 'rows/test3/gimmick.pac': pac([(b'GMGB', [(b'78T1', objects)])]),
              'rows/test3/manifest.txt': (man % ('test3', 212, '')).encode(), 'rows/test3/hctp.txt': b'room 212 1 2 3\n'}
    return {**world3, 'rows/test/armed_walk.ymb': walk, 'rows/test4/armed_walk.ymb': b'', 'rows/test/stances.ymb': b'YMBs\0' + bytes(range(200)), 'weapons/test_b/armed_walk.ymb': b'\0stray\0',
            'rows/test4/manifest.txt': (man % ('test4', 213, 'world=test\n')).encode(),
            'rows/test/manifest.txt': (man % ('test', 210, '')).encode(), 'rows/test2/manifest.txt': (man % ('test2', 211, 'world=test\n')).encode(),
            'rows/test/hctp.txt': b'# a note\r\nroom 210  1\t2 3 \r\n\r\nlight 210 0.5\r\nsteam 32 210 1.00 2.00\r\nfx 1 2\r\nsymlight 1 2 3 4\r\nsymflash 1 1 1\r\nweapon_shadow test_b 7.00 1 2 3 4 5 6\r\nspawn test_b 1 2 3\r\nunknown word\r\n',
            'rows/test/arena.pac': pac([(b'STG ', [(b'T178', noise(600, 7)), (b'0078', stage)])]), 'rows/test/gimmick.pac': pac([(b'GMGB', [(b'78T1', objects)])]),
            'weapons/test_a/manifest.txt': b'type=weapon\nname=A\nlike=4\n', 'weapons/test_a/weapon.pac': pach([(0, b'JBOY' + noise(200, 8)), (10, noise(99, 1))]),
            'weapons/test_b/manifest.txt': b'type=weapon\nname=B\nlike=10\n', 'weapons/test_b/weapon.pac': pach([(0, b'JBOY' + noise(210, 8)), (40, noise(77, 1))])}


def main(argv):
    if argv[:1] == ['--sample']:
        files = sample()
        files[NAME] = make(files)
        for n, d in files.items():
            os.makedirs(os.path.dirname(os.path.join(argv[1], n)), exist_ok=True)
            with open(os.path.join(argv[1], n), 'wb') as f:
                f.write(d)
        print(files[NAME].decode(), end='')
        return 0
    made = [make(package(p)).decode().split('\n') for p in argv]
    if len(made) == 1:
        print('\n'.join(made[0]), end='')
        return 0
    a, b = ({' '.join(l.split(' ')[:2 if l[:4] == 'room' else 3]): l for l in m if l.startswith(('room ', 'row ', 'weapon '))} for m in made)
    bad = [k for k in sorted(a.keys() | b.keys()) if a.get(k) != b.get(k)]
    print('\n'.join(bad) if bad else 'equal: %d parts' % len(a))
    return bool(bad)


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
