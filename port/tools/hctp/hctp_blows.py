"""What a blow takes: HCTP's (or SYM's) own four amounts (head, body, arms, legs) of an act, read from the maker's disc.

Both games keep them in their program, not in its archives (tblDefAtk; re/re_play_rules.md 'What Da deals'): 12 bytes an act,
sorted by act, the end marked by act 65535. The act is the 16 bits at +0; the 32 bits at +4 hold head, body, arms and
legs, 6 bits each from bit 6 on. The table is looked for by its first acts, not by its address, which is another one in
another region's program. No amount is written here. Which act stands for which blow of 2011: blow_kinds.py.

One blow isn't in that table: a man grabbed in the air (NageKuuYarare, act 660) has a record of his own beside it, of the same
12 bytes (alone()).

    py hctp_blows.py <disc image> <act> ...        prints the acts' amounts
"""
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import blow_kinds

FIRST = {'hctp': (34, 40, 50, 51, 165, 541), 'sym': (40, 50, 51, 541, 542, 602)}   # (the first acts of each game's table)
END = 0xFFFF
SIZE = 12
ALONE = (660,)   # (the acts with a record of their own that get a line, in both games)


def program(disc):
    """the disc's program: the file its SYSTEM.CNF starts"""
    name = re.search(rb'BOOT2\s*=\s*cdrom0:\\?([^;\s]+)', disc.read('SYSTEM.CNF'))
    if not name:
        raise SystemExit('blows: SYSTEM.CNF names no program')
    return disc.read(name.group(1).decode('ascii'))


def table(disc, game='hctp'):
    """{act: (head, body, arms, legs)}"""
    d, first = program(disc), FIRST[game]
    at = [m.start() for m in re.finditer(re.escape(struct.pack('<H', first[0])), d)
          if m.start() % 4 == 0 and m.start() + SIZE * len(first) <= len(d)
          and all(struct.unpack_from('<H', d, m.start() + SIZE * i)[0] == a for i, a in enumerate(first))]
    if len(at) != 1:
        raise SystemExit('blows: the table of amounts is in this disc\'s program %d times' % len(at))
    out, o, last = {}, at[0], -1
    while True:
        if o + SIZE > len(d):
            raise SystemExit('blows: the table of amounts has no end')
        act, _, w = struct.unpack_from('<HHI', d, o)
        if act == END:
            return out
        if act <= last:
            raise SystemExit('blows: the table of amounts isn\'t sorted at act %d' % act)
        out[act] = tuple(w >> b & 63 for b in (6, 12, 18, 24))
        last, o = act, o + SIZE


def usable(v):
    """what the game reads as amounts: 0 to 31 each, not all 0 (room_data.cpp)"""
    return any(v) and all(n <= 31 for n in v)


def alone(disc, act):
    """(head, body, arms, legs) of an act with a record of its own: the act as a whole word, the amounts as in the table, a word of 0"""
    d, got = program(disc), []
    for m in re.finditer(re.escape(struct.pack('<I', act)), d):
        if m.start() % 4 == 0 and m.start() + SIZE <= len(d):
            w, last = struct.unpack_from('<II', d, m.start() + 4)
            v = tuple(w >> b & 63 for b in (6, 12, 18, 24))
            if last == 0 and w >> 30 == 0 and usable(v):
                got.append(v)
    if len(got) != 1:
        raise SystemExit('blows: act %d\'s own record is in this disc\'s program %d times' % (act, len(got)))
    return got[0]


def lines(disc, game='hctp'):
    """hctp.txt's 'blow' lines, for above its first room line"""
    own = ['blow %d %d %d %d %d' % ((act,) + alone(disc, act)) for act in ALONE]
    return own + blow_kinds.lines(table(disc, game), game)


if __name__ == '__main__':
    import convert
    disc = convert.open_disc(sys.argv[1])
    got = table(disc)
    print(len(got), 'acts')
    for a in sys.argv[2:]:
        print(a, got.get(int(a)))
