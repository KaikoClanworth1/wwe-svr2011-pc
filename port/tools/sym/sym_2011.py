"""What SYM's rooms take from the player's own SvR 2011 files: is it as in the copy the converter was tried with? (docs/sym_modding/20_rooms.md 8.2)

    py sym_2011.py <2011 pac folder>       prints the hash of each part, for TRIED

As hctp/own_2011.py does it for HCTP's rooms, with SYM's own list. Only the entries the conversion reads count, unpacked: a changed m.pac or
gm.pac with these untouched is no difference. Also read, but they decide nothing in a match: the frame of the menu's pictures (MatchHD.pac),
the head of an effect's texture (gm.pac 78HW), the lengths of 2011's motions for the step sounds (m.pac, sym_steps.py).
"""
import hashlib
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path[:0] = [p for p in (HERE, TOOLS, os.path.join(TOOLS, 'hctp'), os.path.join(TOOLS, 'hctp', 'mot')) if p not in sys.path]

# {part: hash} of the one copy tried so far, 25 Dec 2026; motions: {the shared types whose 2011 motions are read: hash}
TRIED = {'stage': '96f8b8507bb18b6159f06bfdfa433465', 'objects': '4d715aef989a54fe1f8d75323418c2bd', 'motions': {(): 'c47a20c5c47bc5b5d20a49228b22851e', (37,): '760d1c1b231e3e50bc1d6044775728c1',
                     (2, 3, 33, 37): 'ce582ade249f4f0bea3c513cdc23c4f6'},
         'weapons': '3be48813b2316220aa9ca7bc08aef2a3'}


class Missing(Exception):
    """parts that aren't there or can't be read, in a player's words"""


def _stage(pac):
    import match_file
    with open(os.path.join(pac, 'bg', 'bg78.pac'), 'rb') as f:
        return list(match_file.leaves(f.read(), lambda p: match_file.stage_part(p) is None))


def _objects(pac):
    import match_file
    import svr08_gimmick as G
    pk = G.find(os.path.join(pac, 'gm.pac'), b'GMGB', b'78PK')[2]
    return [('GMGB/78PK' + p, d) for p, d in match_file.leaves(pk, lambda p: match_file.gimmick_part('GMGB/78PK' + p) is None)]


def _motions(pac):
    import hctp_weapon_acts
    import sym_weapon_motions as W
    raw = hctp_weapon_acts.raw11(pac)
    return [('/%d' % t, raw[t]) for t in W.types_from_2011()]       # (BUILT grown: TRIED needs a new hash)


def _weapons(pac):
    import hctp_weapons
    import match_file
    import sym_weapons
    packs = hctp_weapons.stock_packs(pac)
    likes = {w[2] for w in sym_weapons.OWN.values()} | {hctp_weapons.WEAPONS[n][2] for n in sym_weapons.HCTP_ROOM}
    return [('/%d%s' % (n, p), d) for n in sorted(likes) for p, d in match_file.leaves(packs[n], lambda p: match_file.weapon_part(p) is None)]


PARTS = {'stage': (_stage, 'the backstage area (bg78.pac)'), 'objects': (_objects, 'the backstage objects (gm.pac)'),
         'motions': (_motions, 'the weapon moves (m.pac)'), 'weapons': (_weapons, 'the weapons (bgEtc.pac)')}


def read(pac):
    """{part: hash}; Missing names every part that can't be read"""
    import match_file
    got, bad = {}, []
    for part, (entries, words) in PARTS.items():
        try:
            e = entries(pac)
            if not e:
                raise ValueError('nothing of it')
            got[part] = match_file.hashed(e)
        except (Exception, SystemExit) as x:  # noqa: BLE001 - (whatever a changed file does to the readers)
            print('2011 %s: %r' % (part, x), file=sys.stderr)
            bad.append(words)
    if bad:
        raise Missing(', '.join(bad))
    return got


def differs(got):
    """what is not as in the copy we tried, in a player's words"""
    import sym_weapon_motions as W
    on = tuple(t for t in W.types_from_2011() if t != W.TYPE)       # (none with HCTP's set, which brings 2011's keys with it)
    return [words for p, (_, words) in PARTS.items() if got[p] != (TRIED[p].get(on) if p == 'motions' else TRIED[p])]


def stamp(got):
    """one short value of all parts, for match.txt: were two players' rooms made from the same 2011 files?"""
    return hashlib.sha256(' '.join('%s=%s' % i for i in sorted(got.items())).encode()).hexdigest()[:16]


if __name__ == '__main__':
    print(read(sys.argv[1]))
