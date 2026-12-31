"""SYM (SmackDown! Shut Your Mouth, PS2) disc -> the extract layout the room tools read (as hctp/hctp_unpack.py's):

    bg/stg_01NN/<id>.<ext>   BG.PAC group STG, entry 00NN (NN = SYM's stage 20-38; the port's room is NN + 100)
    gm/<entry>/<id>.bin      GM.PAC group GMMC, entries STG0 and ST00 (object data)
    sobj/<nnn>/<id>.<ext>    BG.PAC group SOBJ, weapons 044 101 103 (Plaza B's vehicles; textures 00010.bin)
    m/<entry>.bin            M.PAC group MOT, entries APP TAG WIN PTS STG ADV: each one motion bank (HCTP: a PAC of banks).
                             STG holds the stages' motions, light tracks among them; APP the wrestlers'
    m/WPON_PROP.txt          M.PAC group WPON, entry PROP: the weapons' balls (the furniture is solid by them), text as on the disc
    SLES_512.83              the program, under this name whatever the disc calls it
    program/<table>.bin      its four tables (start places, gates), found by what they hold: sym_find.py

    py sym_unpack.py <disc image or folder> <out folder> [room ...]     (rooms 120-138, default all)

Read directly from the image; HCTP_DISC_CACHE=<folder> keeps the parts read (hctp/disc_cache.py). Disc data: never in git.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path[:0] = [HERE, TOOLS, os.path.join(TOOLS, 'hctp')]
import discfs  # noqa: E402
import disc_cache  # noqa: E402
import hctp_unpack as U  # noqa: E402

ROOMS = range(120, 139)
BANKS = ('APP', 'TAG', 'WIN', 'PTS', 'STG', 'ADV')
ELF = 'SLES_512.83'
VEHICLES = (44, 101, 103)   # BG.PAC group SOBJ: weapons with their own textures (Plaza B's bike and cars)


def stage_dir(out, room):
    return os.path.join(out, 'bg', 'stg_%04d' % room)


def shared(disc, out):
    for name in ('STG0', 'ST00'):
        p = os.path.join(out, 'gm', name)
        if not os.path.isdir(p):
            U.write_pac(U.entry(disc, 'PAC/GM.PAC', 'GMMC', name), p)
    for n in VEHICLES:
        p = os.path.join(out, 'sobj', '%03d' % n)
        if not os.path.isdir(p):
            U.write_pac(U.entry(disc, 'PAC/BG.PAC', 'SOBJ', '%04d' % n), p)
    os.makedirs(os.path.join(out, 'm'), exist_ok=True)
    for name in BANKS:
        p = os.path.join(out, 'm', name + '.bin')
        if not os.path.exists(p):   # (four-letter names: 'STG ' with its space)
            open(p, 'wb').write(U.entry(disc, 'PAC/M.PAC', 'MOT', name.ljust(4)))
    p = os.path.join(out, 'm', 'WPON_PROP.txt')
    if not os.path.exists(p):
        open(p, 'wb').write(U.unbpe(U.pac(U.entry(disc, 'PAC/M.PAC', 'WPON', 'PROP'))[0][1]))
    p = os.path.join(out, ELF)
    if not os.path.exists(p):
        open(p, 'wb').write(disc.read(boot(disc)))


def boot(disc):
    """the program's name on this disc"""
    m = re.search(rb'cdrom0:\\?([A-Z]{4}_\d{3}\.\d\d)', disc.read('SYSTEM.CNF')) if disc.exists('SYSTEM.CNF') else None
    return m[1].decode() if m else ELF


class Unpacked:
    """the unpacked program as a disc, for readers that ask a disc for it (hctp_blows.py)"""

    def __init__(self, out):
        self.out = out

    def read(self, name):
        if name == 'SYSTEM.CNF':
            return ('BOOT2 = cdrom0:\\%s;1' % ELF).encode()
        with open(os.path.join(self.out, name), 'rb') as f:
            return f.read()


def program(out):
    """the program's tables; those of a disc we do not know are held against its rooms first (all of them must be unpacked)"""
    import sym_find as F
    d = os.path.join(out, 'program')
    if all(os.path.exists(os.path.join(d, n + '.bin')) for n in F.SIZE):
        return
    e = open(os.path.join(out, ELF), 'rb').read()
    t = {n: F.by_content(e, n) for n in F.SIZE}
    if None in t.values():
        floors, doors = F.rooms_of(out)
        if set(F.ROOMS) - set(floors):
            raise SystemExit('an unknown program: unpack all rooms, its tables are checked against them')
        t, _ = F.find(e, floors, doors)
        bad = F.check(t, floors, doors)
        if bad:
            raise SystemExit('the tables of the program: ' + '; '.join(bad))
    os.makedirs(d, exist_ok=True)
    for n, b in t.items():
        open(os.path.join(d, n + '.bin'), 'wb').write(b)


def unpack(disc, out, rooms=ROOMS):
    """only what is not there yet"""
    shared(disc, out)
    for r in rooms:
        p = stage_dir(out, r)
        if not os.path.isdir(p):
            U.write_pac(U.entry(disc, 'PAC/BG.PAC', 'STG', '%04d' % (r - 100)), p)
    program(out)


if __name__ == '__main__':
    a = sys.argv[1:]
    with discfs.open(a[0]) as d:
        d = disc_cache.wrap(d)
        unpack(d, a[1], [int(x) for x in a[2:]] or ROOMS)
