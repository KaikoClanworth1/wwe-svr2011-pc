"""How likely the computer man reverses in HCTP: the base values of his chance, read from the maker's disc, as hctp.txt's 'comreverse' lines.

    comreverse <state 0-3> <difficulty 0-3> <blow> <grapple> <armed> <special>

States: 0 on his feet, 1 in a grapple, 2 groggy or in a hit reaction, 3 down. Difficulty: 0 Easy to 3 SmackDown!. What the game adds to a
value (health, ability, hits in a row): re/re_play_rules.md 17.33. They lie in PAC/HALO.PAC, COM/CR00: 16 bytes of head, then state x 48 +
difficulty x 12, five signed 16-bit numbers and a 0; HCTP doesn't use the fourth. No value is written here.
16 lines or none: what doesn't look like this table stops the making.

    py hctp_comreverse.py <disc image>        prints the lines
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hctp_unpack

WRITTEN = True   # the rooms get the lines (False: none; hctp.txt is then as before them)
PLACE = ('PAC/HALO.PAC', 'COM', 'CR00')
HEAD, STATES, LEVELS = 16, 4, 4
LIMIT = 100   # (what the game takes: -100 to 100)


def table(b):
    """[(state, difficulty, blow, grapple, armed, special)] of the file's bytes"""
    out = []
    for state in range(STATES):
        for level in range(LEVELS):
            at = HEAD + state * 48 + level * 12
            if at + 12 > len(b):
                raise SystemExit('comreverse: the table ends too early (%d bytes)' % len(b))
            blow, grapple, armed, _, special, zero = struct.unpack_from('<6h', b, at)
            v = (blow, grapple, armed, special)
            if zero or not all(-LIMIT <= n <= LIMIT for n in v):
                raise SystemExit('comreverse: state %d, difficulty %d is not a row of this table' % (state, level))
            out.append((state, level) + v)
    if not any(any(r[2:]) for r in out):
        raise SystemExit('comreverse: the table is empty')
    return out


def lines(disc):
    """the 16 lines, for above hctp.txt's first room line"""
    try:
        b = hctp_unpack.entry(disc, *PLACE)
    except (KeyError, ValueError) as e:
        raise SystemExit('comreverse: %s %s/%s is not on this disc (%r)' % (PLACE + (e,)))
    return ['comreverse %d %d %d %d %d %d' % r for r in table(b)]


if __name__ == '__main__':
    import convert
    with convert.open_disc(sys.argv[1]) as disc:
        print('\n'.join(lines(disc)))
