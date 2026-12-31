"""The motion numbers 2011 has itself, and whether a room mod takes one of them.

    py game_motions.py --pac <the game's pac folder> [--pac <a DLC's folder with .pac files> ..] <room mod folder> ..

A line for each mod; ends with 1 if one takes a number. The numbers are read from the game's files at each run (30 to 45 seconds, once for all mods named)
and kept nowhere. From a script: game_motions.stop(<mod folder>, (<pac folder>, ..)).

A room's motions of its own have the numbers 12500 to 13999 (backstage_access.cpp). 2011 has some there too, in MOT/BM03 and MOTP/GAME, which are loaded in
every match: an object with such a number plays the game's motion. 13100 has a fade of the whole screen in it: SYM's eleven rooms were one colour (30 Dec 2026).
Outside 12500 to 13999 a room's bank has 2011's own common motions, and some it replaces on purpose: no fault. An object may never name one of the game's.
"""
import argparse
import functools
import glob
import mmap
import os
import re
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import svrfmt  # noqa: E402

ROOMS = range(12500, 14000)
SKIP = re.compile(r'(ch\d|ch_|bg\d|menu)', re.I)      # (people, arenas and menus: no motion bank for a match in them)


def runs(numbers):
    out = []
    for k in sorted(numbers):
        if out and k == out[-1][1] + 1:
            out[-1][1] = k
        else:
            out.append([k, k])
    return ['%d-%d' % (a, b) if a != b else '%d' % a for a, b in out]


def bank_numbers(b):
    """the numbers of a motion bank (YMKs counts at 0x110, YMBs at 0x100 or there)"""
    for at in ((0x110,) if b[:4] == b'YMKs' else (0x100, 0x110)):
        if len(b) < at + 4:
            continue
        n = struct.unpack_from('<I', b, at)[0]
        if 0 < n < 20000 and at + 4 + 16 * n <= len(b):
            return {struct.unpack_from('<H', b, at + 6 + 16 * i)[0] for i in range(n)}
    return set()


def unpack(b):
    return svrfmt.unbpe(b) if b[:4] == b'BPE ' else b


def walk(b, out, depth=0):
    b = unpack(b)
    if b[:4] == b'PACH' and depth < 4:
        for _, c in svrfmt.pach_read(b):
            walk(c, out, depth + 1)
    elif b[:4] in (b'YMKs', b'YMBs'):
        out |= bank_numbers(b)


def pac_numbers(path):
    out, bad = set(), 0
    with open(path, 'rb') as f:
        if f.read(4) != b'EPAC':
            return out, bad
        m = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
        at = 0x800
        while at < 0x4000 and m[at:at + 4] != b'\0' * 4:
            count = (struct.unpack_from('<I', m, at + 4)[0] & 0xFFFF) // 3
            at += 12
            for _ in range(count):
                sector, size = struct.unpack_from('<II', m, at + 4)
                at += 12
                start = 0x4000 + sector * 0x800
                if m[start:start + 4] in (b'PACH', b'YMKs', b'YMBs', b'BPE '):
                    try:
                        walk(m[start:start + size * 0x100], out)
                    except Exception:      # (an entry that isn't one after all)
                        bad += 1
        m.close()
    return out, bad


@functools.lru_cache(maxsize=None)
def game(folders):
    """every motion number in the .pac files of these folders (a tuple)"""
    every = set()
    for folder in folders:
        paths = sorted(p for p in glob.glob(os.path.join(glob.escape(folder), '*')) if p.lower().endswith('.pac') and not SKIP.match(os.path.basename(p)))
        if not paths:
            raise SystemExit('no .pac file in ' + folder)
        for p in paths:
            n, bad = pac_numbers(p)
            if bad:
                raise SystemExit('%s: %d entries can\'t be read, the check would not be whole' % (p, bad))
            every |= n
    if not every & set(ROOMS):      # (2011 has some there in m.pac: these aren't the game's files)
        raise SystemExit('no motion 12500 to 13999 in %s: is it the game\'s pac folder?' % ', '.join(folders))
    return frozenset(every)


def of_mod(folder):
    """(numbers the lines of hctp.txt name for the room, the bank's own numbers, the objects' resting motions)"""
    text = open(os.path.join(folder, 'hctp.txt'), encoding='utf-8', errors='replace').read()
    lines = {int(k) for k in re.findall(r'^(?:[gt]key \d+|key|actse) (\d+)', text, re.M)}
    group = svrfmt.epac_read(open(os.path.join(folder, 'gimmick.pac'), 'rb').read())[1][0]
    parts = dict(svrfmt.pach_read(unpack(dict(svrfmt.pach_read(unpack(group[1][0][1])))[0])))
    table, words = unpack(parts[0]), unpack(parts[2])
    rest = set()
    for i in range(len(table) // 8):      # (kind 23: a mod's object; its sixth word the motion it rests in)
        _, kind, count, first = struct.unpack_from('<4H', table, 8 * i)
        if kind == 23 and count >= 6:
            if k := int(struct.unpack_from('<f', words, 4 * (first + 5))[0]):
                rest.add(k)
    bank = bank_numbers(unpack(parts[5]))
    # (nothing read is not nothing taken)
    if not bank:
        raise SystemExit(folder + ": gimmick.pac's motion bank can't be read, its numbers aren't checked")
    if not lines:
        raise SystemExit(folder + ': hctp.txt names no motion, its numbers aren\'t checked')
    return lines, bank, rest


def check(folder, pacs):
    """what is wrong with this room mod's motion numbers, in words; None: nothing"""
    g, (lines, bank, rest) = game(tuple(pacs)), of_mod(folder)
    bad = [(what, sorted(n)) for what, n in (('lines of hctp.txt', lines & g & set(ROOMS)), ('motion bank', bank & g & set(ROOMS)),
                                             ('objects at rest', rest & g)) if n]
    return '; '.join('%s: %s' % (w, ' '.join(runs(n))) for w, n in bad) or None


def stop(folder, pacs):
    if bad := check(folder, pacs):
        raise SystemExit("%s: motion numbers the game has itself, it would play its own (%s). Free for a room: 12500 to 13099 and 13140 to 13999" % (folder, bad))


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--pac', action='append', required=True, help="the game's pac folder; again for a DLC's")
    ap.add_argument('mods', nargs='+', help='finished room mods (hctp.txt, gimmick.pac)')
    a = ap.parse_args()
    print('%d numbers of the game\'s, in 12500 to 13999: %s' % (len(game(tuple(a.pac))), ' '.join(runs(game(tuple(a.pac)) & set(ROOMS)))))
    found = [(p, check(p, a.pac)) for p in a.mods]
    for p, bad in found:
        print('%s: %s' % (p, bad or 'none of the game\'s numbers'))
    sys.exit(any(bad for _, bad in found))
