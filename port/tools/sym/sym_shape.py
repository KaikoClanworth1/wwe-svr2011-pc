"""Does a SYM disc that is not the one we converted (another release, or a changed one) hold what the rooms are made from?

What the converter has typed in are numbers of things in the disc's data: stages, models, objects, acts, sounds, songs. Each kind is read
here from the disc's archives, by its name there, and its numbers compared with those of SLES_512.83 - not where things lie, nor how they
look: other textures, songs or wrestlers do not matter. The four tables of the program are found by what they hold (sym_find.py).

    looks_like(disc)                is it SYM at all?
    check(disc) -> (state, [checks not passed]): 'original' (size and SHA-256 of every file read are those of the disc we converted),
                                    'changed' (its serial, other files: a modded disc), 'untried' (another release), 'unreadable'
    stamp(disc, state)              one short value of the files the rooms are made from, for match.txt
    py sym_shape.py <disc image>    prints every check's value (OURS below), then check()
"""
import hashlib
import os
import re
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path[:0] = [p for p in (HERE, TOOLS, os.path.join(TOOLS, 'hctp'), os.path.join(TOOLS, 'hctp', 'mot')) if p not in sys.path]
SERIALS = ('SLES_512.83',)          # (PAL: the one disc converted so far)
# every file read from the disc: (name, bytes, SHA-256's first 32 digits)
FILES = (('SLES_512.83', 4443356, '20f20d1c5a6a35f0f7cf28892ceaa6ae'),
         ('PAC/BG.PAC', 49231872, '74210e930dafe9a6f5bf58322a79cb92'),
         ('PAC/GM.PAC', 1607680, '5d4ecdc89d2fecb99b6a2285ef9b7887'),
         ('PAC/M.PAC', 13840384, 'aceb3ac01bfb742115496fa7f65ee2b7'),
         ('PAC/SE.PAC', 8843264, '525d64b7ab4f0a555eee4337450e60f5'),
         ('ADS/BGM0/BGM005.ADS', 10924456, 'ba05a6e24bcbf410d91716c651fc2911'),
         ('ADS/BGM0/BGM006.ADS', 10800808, '8c151d51ab96d5fb9866867b292885e2'),
         ('ADS/BGM0/BGM007.ADS', 9411432, '7335f13e3b3244aca3283fd02e7b49e0'),
         ('ADS/BGM0/BGM008.ADS', 9216168, '4dfccb4b665d2505577b32f7dc9ff4e2'),
         ('ADS/BGM0/BGM009.ADS', 9981544, 'cb84778d9b1ceeea68d1a352702c49bd'),
         ('ADS/BGM0/BGM010.ADS', 9277288, '30a057ae8bd9d99328e00f0921bf3283'))
# the first word of a check -> what to call it to a player
WORDS = {'room': 'the rooms', 'objects': 'the objects in the rooms', 'vehicles': 'the cars and the motorbike', 'records': 'the objects in the rooms',
         'acts': 'the backstage moves', 'lights': 'the lights', 'weapons': 'the weapons', 'sounds': 'the sounds', 'songs': 'the music',
         'gates': 'the doors and start places', 'blows': 'how much the punches and kicks take'}
OURS = {   # (as printed for SLES_512.83)
    'room 20': '1c4ae82cab29', 'objects 20': 'a6887c63e93f', 'room 22': '21d633557508', 'objects 22': 'e0ed032ca349',
    'room 23': '01d9d0ee696f', 'objects 23': 'd5177c152c3e', 'room 24': '6466784d9194', 'objects 24': 'deeaef5e1a63',
    'room 25': '088ff75e2038', 'objects 25': 'a463827092af', 'room 26': '306fc044a04f', 'objects 26': 'b467da23dc45',
    'room 27': 'a0efeab197c3', 'objects 27': 'cc5d034af60f', 'room 28': 'd46b05aba07c', 'objects 28': '28b1a7bf57ae',
    'room 29': '8a3eea6c9585', 'objects 29': '2d0dac5fb67a', 'room 32': 'b99f2739100b', 'objects 32': '0aab10494288',
    'room 33': '3eed7bae92c6', 'objects 33': '849a614b5dd0', 'room 34': 'dec5fee64f5e', 'objects 34': '86abaf420e4d',
    'room 36': 'c094504ffab3', 'objects 36': 'c80992b6d2e9', 'room 38': '878c6805feab', 'objects 38': 'cac0b9b96fd7',
    'vehicles': '4587216a223c', 'records': '9db192af0391', 'acts': 'f34020891278', 'acts of people': '3cf6ce862d7a',
    'lights': 'c285c70ce855', 'weapons': 'f9065fa73897', 'sounds': '1bb1ea87b5d7', 'songs': '88b33e4e12f7', 'gates': '88b33e4e12f7', 'blows': '88b33e4e12f7',
}


class Unreadable(Exception):
    """a part of the image is not there or cannot be read"""


class Whole:
    """the disc, but a read that comes back short raises"""

    def __init__(self, disc):
        self.disc = disc

    def __getattr__(self, name):
        return getattr(self.disc, name)

    def read(self, path, offset=0, length=None):
        try:
            n = max(0, self.disc.size(path) - offset)
            d = self.disc.read(path, offset, length)
        except FileNotFoundError:               # (a disc laid out otherwise, not a damaged one)
            raise KeyError(path)
        except OSError as e:
            raise Unreadable('%s: %r' % (path, e))
        if len(d) != (n if length is None else min(n, length)):
            raise Unreadable('%s ends too early' % path)
        return d


def serial(disc):
    m = re.search(rb'cdrom0:\\?([A-Z]{4}_\d{3}\.\d\d)', disc.read('SYSTEM.CNF')) if disc.exists('SYSTEM.CNF') else None
    return m and m[1].decode()


def checks(disc):
    """{what: a function that reads it from the disc}. 'gates' and 'starts' give True or raise: they hold their own checks"""
    import hctp_blows
    import hctp_unpack as U
    import sym_acts
    import sym_find
    import sym_motion
    import sym_sound
    import sym_tables as T
    import sym_unpack
    kept = {}

    def pac(*at):
        if at not in kept:
            kept[at] = U.entry(disc, *at)
        return kept[at]

    def ids(b, depth=0):
        out = []
        for i, d in U.pac(b):
            d = U.unbpe(d)
            kind = U.ext(d, i)
            out.append((i, kind, ids(d, depth + 1) if kind == 'pac' and depth < 4 else ()))
        return tuple(out)

    def stage(s):
        return pac('PAC/BG.PAC', 'STG', '%04d' % s)

    def bank(name):
        return {(e['id'], e['x'], e['y']): e['frames'] for e in sym_motion.entries(pac('PAC/M.PAC', 'MOT', name.ljust(4)))[1]}

    def people():
        """of the wrestlers' own moves only those the rooms use: others may be changed"""
        b = bank('APP')
        want = {(k[1], k[2]) for k in (*sym_acts.CORE, *sym_acts.OWN) if k[0] == 'APP'} | {(10700 + 10 * n + v, 0) for n in range(7) for v in (0, 1)}
        return tuple(sorted((k, f) for k, f in b.items() if k[:2] in want))

    def unpacked(tmp, s):
        """the stage's lists and its collision as files, for the readers the converter uses"""
        d = os.path.join(tmp, 'bg', 'stg_%04d' % (s + 100))
        os.makedirs(d)
        parts = dict(U.pac(stage(s)))
        for i, n in ((50000, '50000.txt'), (999, '00999.hmd')):
            with open(os.path.join(d, n), 'wb') as f:
                f.write(U.unbpe(parts[i]))
        return d

    def objects(s):
        with tempfile.TemporaryDirectory(prefix='sym_check_') as tmp:
            return tuple((o['id'], o['sub'], o['act'], o['flags']) for o in T.objects(unpacked(tmp, s)))

    def program():
        with tempfile.TemporaryDirectory(prefix='sym_check_') as tmp:
            for s in sym_find.ROOMS:
                unpacked(tmp, s)
            floors, doors = sym_find.rooms_of(tmp)
        tables, _ = sym_find.find(disc.read(serial(disc)), floors, doors)
        bad = sym_find.check(tables, floors, doors)
        if bad:
            raise ValueError('; '.join(bad))
        return True

    def sounds():
        s = sym_sound.Sounds(disc)
        for b in sorted({b for r in sym_find.ROOMS for b in sym_sound.BANKS.get(r, (0, 2, 11))}):
            s.bank(b)
        return tuple(r[:4] for r in s.rows)

    def songs():
        import sym_music
        for n in sym_music.SONGS:
            p = sym_music.song_path(disc, n)
            sym_music.ads_header(disc.read(p, 0, 0x4000))
            disc.read(p, disc.size(p) - 16, 16)
        return True

    out = {}
    for s in sym_find.ROOMS:
        out['room %d' % s] = lambda s=s: ids(stage(s))
        out['objects %d' % s] = lambda s=s: objects(s)
    out['vehicles'] = lambda: tuple(ids(pac('PAC/BG.PAC', 'SOBJ', '%04d' % n)) for n in sym_unpack.VEHICLES)
    out['records'] = lambda: tuple(ids(pac('PAC/GM.PAC', 'GMMC', n)) for n in ('STG0', 'ST00'))
    out['acts'] = lambda: tuple(sorted((k, f) for k, f in bank('TAG').items() if k[0] >= 15000 or 1600 <= k[0] < 2000))
    out['acts of people'] = people
    out['lights'] = lambda: tuple(sorted(bank('STG').items()))
    out['weapons'] = lambda: tuple(re.findall(r'^\s*(\d+)', U.unbpe(U.pac(pac('PAC/M.PAC', 'WPON', 'PROP'))[0][1]).decode('cp932', 'replace'), re.M))
    out['sounds'] = sounds
    out['songs'] = songs
    out['gates'] = program
    out['blows'] = lambda: bool(hctp_blows.lines(disc, 'sym'))     # (as HCTP's: only a disc without them is refused; other amounts make it 'changed')
    return out


def _short(v):
    return hashlib.sha1(repr(v).encode()).hexdigest()[:12]


def differs(disc):
    bad = []
    try:
        for what, get in checks(disc).items():
            try:
                ok = _short(get()) == OURS[what]
            except Unreadable:
                raise
            except (Exception, SystemExit) as e:  # noqa: BLE001 - (not there, or nothing the converter could read)
                if isinstance(e, OSError) and not isinstance(e, FileNotFoundError):
                    raise
                ok = False
            if not ok:
                bad.append(what)
    except OSError as e:
        raise Unreadable(repr(e))
    return bad


def _sha(disc, name):
    h, size = hashlib.sha256(), disc.size(name)
    for at in range(0, size, 1 << 22):
        h.update(disc.read(name, at, min(1 << 22, size - at)))
    return h.hexdigest()[:32]


def stamp(disc, state):
    """were two players' rooms made from the same disc? (a file that isn't there, on another release: '-')"""
    own = serial(disc) or ''
    files = [(own if n in SERIALS else n, sha) for n, _, sha in FILES]
    return hashlib.sha256(' '.join('%s %s' % (n, sha if state == 'original' else _sha(disc, n) if disc.exists(n) else '-')
                                   for n, sha in files).encode()).hexdigest()[:16]


def is_ours(disc):
    """has every file read from the disc the size and the checksum of the disc this converter was made with?"""
    for name, size, want in FILES:
        if not disc.exists(name) or disc.size(name) != size:
            return False
        if _sha(disc, name) != want:
            return False
    return True


def looks_like(disc):
    """is it SYM? By its archives' own names, none of the other games has them all"""
    import hctp_unpack as U
    try:
        return ('GMMC', 'STG0') in U.dpac(disc.read('PAC/GM.PAC', 0, 0x4000)) and all(
            ('STG', '%04d' % s) in U.dpac(disc.read('PAC/BG.PAC', 0, 0x4000)) for s in (20, 27, 33, 38))
    except Exception:  # noqa: BLE001 - (no such file, or something else in it)
        return False


def check(disc):
    disc = Whole(disc)
    try:
        state = 'original' if serial(disc) in SERIALS else 'untried'
        if state == 'original' and not is_ours(disc):
            state = 'changed'
        return state, [] if state == 'original' else differs(disc)
    except Unreadable as e:
        return 'unreadable', [str(e)]


if __name__ == '__main__':
    import discfs
    with discfs.open(sys.argv[1]) as d:
        for k, get in checks(Whole(d)).items():
            print("    '%s': '%s'," % (k, _short(get())))
        print(serial(d), 'SYM' if looks_like(d) else 'another game', *check(d))
