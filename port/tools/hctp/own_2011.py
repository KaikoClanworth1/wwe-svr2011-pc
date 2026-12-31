"""What the rooms take from the player's own SvR 2011 files: is it as in the copy the converter was tried with? (docs/hctp_modding/95_svrmod_package.md 10.3)

    py own_2011.py <2011 game folder or its pac folder>       prints the hash of each part, for TRIED

Only the entries the conversion reads, unpacked: a changed m.pac or gm.pac with these parts untouched is no difference. pac/menu/MatchHD.pac is read too, for
the frame of the menu's pictures; it decides nothing.
"""
import hashlib
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.dirname(HERE), os.path.join(HERE, 'mot')]
import match_file  # noqa: E402
import svrfmt  # noqa: E402

# {part: hash} of the one copy tried so far, 24 Dec 2026 (motions: 26 Dec, with the armed walk's form and all seven weapon types; stances: 26 Dec)
TRIED = {'stage': '96f8b8507bb18b6159f06bfdfa433465', 'objects': '7bc834306412d1df9eb8cf62ded4879b', 'motions': '929530fc819cac3ce7938e82716667f5',
         'stances': '92976422dabc44e5d97b95cf81503852', 'weapons': '572fac09a8e841c62a7e9859d4e0e71f'}


class Missing(Exception):
    """a part isn't there or can't be read: its name in WORDS"""


def _stage(pac):
    with open(os.path.join(pac, 'bg', 'bg78.pac'), 'rb') as f:
        return match_file.leaves(f.read(), lambda p: match_file.stage_part(p) is None)


def _objects(pac):
    import svr08_gimmick as G
    gm = os.path.join(pac, 'gm.pac')
    for name in (b'78PK', b'78HW'):
        pk = svrfmt.unbpe(G.find(gm, b'GMGB', name)[2])
        at = 'GMGB/' + name.decode()
        for p, d in match_file.leaves(pk, lambda p: match_file.gimmick_part(at + p) is None):
            if name == b'78PK' or p == '/1/25/0':       # (78HW: the form of one effect's texture block)
                yield at + p, d


def _motions(pac):
    import hctp_armed_walk
    import hctp_weapon_acts
    import hctp_weapon_motions
    for t, raw in hctp_weapon_acts.raw11(pac).items():
        if t in hctp_weapon_motions.BUILT:
            yield '/%d' % t, raw
    # (what a backstage match loads anyway is left out of a set, so it decides too; type 15 has nothing there)
    for t, raw in hctp_weapon_acts.raw11(pac, hctp_weapon_motions.LOADED).items():
        if t in hctp_weapon_motions.BUILT:
            yield '/%s/%d' % (hctp_weapon_motions.LOADED.decode(), t), raw
    for p, d in hctp_armed_walk.stock_parts(pac):       # (the form of the armed walk's keys)
        yield '/BM03' + p, d


def _stances(pac):
    import hctp_stances
    return hctp_stances.stock_parts(pac)


def _weapons(pac):
    import hctp_weapons
    packs = hctp_weapons.stock_packs(pac)
    for like in sorted({w[2] for w in hctp_weapons.WEAPONS.values()}):
        for p, d in match_file.leaves(packs[like], lambda p: match_file.weapon_part(p) is None):
            yield '/%d%s' % (like, p), d


PARTS = {'stage': (_stage, 'the backstage area (bg78.pac)'), 'objects': (_objects, 'the backstage objects (gm.pac)'),
         'motions': (_motions, 'the weapon moves (m.pac)'), 'stances': (_stances, "the men's stances (m.pac)"),
         'weapons': (_weapons, 'the weapons (bgEtc.pac)')}


def read(pac):
    """{part: hash}; Missing names every part that can't be read"""
    got, bad = {}, []
    for part, (entries, words) in PARTS.items():
        try:
            e = list(entries(pac))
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
    return [PARTS[p][1] for p in PARTS if got.get(p) != TRIED[p]]


def stamp(got):
    """one short value of all parts, for match.txt: were two players' rooms made from the same 2011 files?"""
    return hashlib.sha256(' '.join('%s=%s' % i for i in sorted(got.items())).encode()).hexdigest()[:16]


if __name__ == '__main__':
    p = sys.argv[1]
    print(read(os.path.join(p, 'pac') if os.path.isdir(os.path.join(p, 'pac')) else p))
