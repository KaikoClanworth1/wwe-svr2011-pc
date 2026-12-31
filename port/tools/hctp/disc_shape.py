"""Does an HCTP disc we have never tried number its things as the one our tables were made for (PAL, SLES_520.36)?

From the disc's program the converter reads only what a blow takes (hctp_blows.py, which finds the table itself). What it
has typed in are numbers of things in the disc's data: models, objects, move points, acts, sounds, weapons, files in
archives. So each kind is read here from the disc's own archives, by its name there, and compared: the numbers themselves,
not where they lie or how big they are.

    py disc_shape.py <disc image>        prints the value of each check (they are PAL's below)
"""
import hashlib
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, '..'), HERE, os.path.join(HERE, 'mot')]
ROOMS = range(30, 37)
PAL = {   # (as printed for SLES_520.36)
    'room 30': 'a33eec44bca4', 'places 30': '39e2e90e08fc', 'sounds 30': '863cd03f7b19', 'room 31': '35c2e4dee803',
    'places 31': '648c9eb1e212', 'sounds 31': 'c4e31cf116a2', 'room 32': '75e2a2487442', 'places 32': '8d59c776b3a2',
    'sounds 32': '6836593d5e53', 'room 33': '42c2f9b0c8e2', 'places 33': 'e3278a379cf3', 'sounds 33': '419f1a8f8ff6',
    'room 34': 'ea6544a03bb5', 'places 34': '792b6e389d9b', 'sounds 34': '0799174b1cd0', 'room 35': 'e8d477a51e1d',
    'places 35': '818f5ffb5d76', 'sounds 35': '30edaee9202a', 'room 36': 'fde2ec91db6c', 'places 36': 'cf2d8ed5a9dd',
    'sounds 36': 'aaa49eb593f0', 'objects': 'b81a79459c80', 'acts 0': '1dcdc9b5d9b9', 'acts 1': '3f3891662fd5',
    'acts 2': '05ca78ec2e38', 'acts 3': 'c7cd6173c39a', 'acts 4': 'c1da41c90f52', 'acts 6': '0c58bff0a4ac',
    'acts 7': 'ee77e0484867', 'weapons': '118267cc943a', 'fountain sound': '88b33e4e12f7', 'mark': '796b7e771635',
    'echo': '56fc732014fc', 'songs': '88b33e4e12f7', 'room beds': '88b33e4e12f7', 'computer': '88b33e4e12f7',
}


def _ids(b, U, S, depth=0):
    """the numbers in a PAC, those of the PACs in it too, and what each part is"""
    out = []
    for i, d in U.pac(b):
        d = U.unbpe(d)
        kind = U.ext(d, i)
        out.append((i, kind, _ids(d, U, S, depth + 1) if kind == 'pac' and depth < 4 else ()))
    return tuple(out)


def _points(text):
    """the numbers of a room's move points and the like (50000.txt): each line's own words, no places"""
    return tuple(l.split(b'}')[0].split(b',')[0].strip(b' {\t') for l in text.splitlines() if l.strip().startswith(b'{'))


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
        except FileNotFoundError:
            raise
        except OSError as e:
            raise Unreadable('%s: %r' % (path, e))
        if len(d) != (n if length is None else min(n, length)):
            raise Unreadable('%s ends too early' % path)
        return d


def checks(disc):
    """{what: a function that reads it from the disc}"""
    import hctp_comreverse
    import hctp_echo
    import hctp_se
    import hctp_unpack as U
    import hctp_weapon_acts
    import hmot
    import svrfmt as S
    kept = {}

    def pac(*at):
        if at not in kept:
            kept[at] = U.entry(disc, *at)
        return kept[at]

    def room(r):
        return pac('PAC/BG.PAC', 'STG', '%04d' % r)

    def places(r):
        parts = dict(U.pac(room(r)))
        return _points(U.unbpe(parts[50000])) if 50000 in parts else ()

    def acts(n):
        bank = dict(U.pac(pac('PAC/M.PAC', 'MOT', 'GAME')))[n]
        return tuple((e['id'], e['x'], e['y'], e['frames']) for e in hmot.read_bank(U.unbpe(bank))[1])

    def sounds(r):
        s = hctp_se.Sounds(disc, r)
        return tuple(sorted((k, v) for k, v in s.rows.items())), tuple(sorted(s.banks))
    out = {}
    for r in ROOMS:
        out['room %d' % r] = lambda r=r: _ids(room(r), U, S)
        out['places %d' % r] = lambda r=r: places(r)
        out['sounds %d' % r] = lambda r=r: sounds(r)
    out['objects'] = lambda: tuple((i, hashlib.sha1(U.unbpe(b)).hexdigest()) for i, b in U.pac(pac('PAC/GM.PAC', 'GMMC', 'GOBJ')))
    for n in (0, 1, 2, 3, 4, 6, 7):
        out['acts %d' % n] = lambda n=n: acts(n)
    out['weapons'] = lambda: tuple(w[:4] for w in hctp_weapon_acts.prop(disc))
    out['fountain sound'] = lambda: 'B8B5' in hctp_se._entries(disc)
    out['mark'] = lambda: _ids(pac('PAC/GAME2D.PAC', 'GA2D', 'DALL'), U, S)
    out['echo'] = lambda: tuple(hctp_echo._regs(disc, k) for k in sorted({k for k, _ in hctp_echo.ROOMS.values()} | {hctp_echo.DEFAULT[0]}))
    out['computer'] = lambda: len(hctp_comreverse.lines(disc)) == 16   # (its values may be others: they are the disc's own)
    out['songs'] = lambda: streams(disc, 'MUSIC_AFS')
    out['room beds'] = lambda: streams(disc, 'ENV_AFS')
    return out


def streams(disc, which):
    """can the songs (the rooms' beds) be played? Which songs they are does not matter: a disc with others gives the rooms those, and one song that
    looks playable is enough (hctp_music.py puts another in the place of one that isn't). The beds have no stand-in: all of them"""
    import hctp_music as M
    a = M._afs(disc, getattr(M, which))
    want = range(M.TRACKS) if which == 'MUSIC_AFS' else sorted({M.env_entry(r) for r in ROOMS} | {M.WINNER_ENTRY})
    return (any if which == 'MUSIC_AFS' else all)(i < len(a.ents) and disc.read(a.rel, a.ents[i][0], 2) == b'\x80\0' for i in want)


def _short(v):
    return hashlib.sha1(repr(v).encode()).hexdigest()[:12]


def differs(disc):
    """-> the checks a disc that is not our original does not pass ([] = every number our tables use is where they expect it).
    Raises Unreadable when a part of the image cannot be read"""
    disc, bad = Whole(disc), []
    try:
        for what, get in checks(disc).items():
            try:
                ok = _short(get()) == PAL[what]
            except FileNotFoundError:   # (an OSError too, but the image is fine: the file is not on this disc)
                ok = False
            except (Unreadable, OSError):
                raise
            except (Exception, SystemExit):  # noqa: BLE001 - (not there, or nothing the converter could read)
                ok = False
            if not ok:
                bad.append(what)
    except OSError as e:
        raise Unreadable(repr(e))
    return bad


if __name__ == '__main__':
    import discfs
    with discfs.open(sys.argv[1]) as d:
        for k, get in checks(d).items():
            print("    '%s': '%s'," % (k, _short(get())))
