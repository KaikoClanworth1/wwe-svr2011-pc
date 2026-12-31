"""The acts whose steps are small ones (sound SE 1) on SYM's disc -> the hctp.txt line 'symstep <act> ..' (row S4; the game's steps are
SE 2 otherwise).

SYM's motions carry the sounds as keys; an act counts here when it has SE 1 and never SE 2 in any version. 2011 kept SYM's act
numbers only in part, so an act is named only when it is the same one there:
  below 100: the numbers of standing, turning, running and walking are the same in both games (2011's code: 50-53 and 59 run, 70-77 walk);
             it only has to be there;
  from 100:  of the tracks (version, actor) both games have under that number, at least half are as long in both. 34 acts pass (24 Dec);
             with the numbers shifted by 1 to 11 it is 0 to 6, about 2, so that many may be chance.
What is left out keeps SE 2.

    py sym_steps.py <2011 pac folder> <SYM's unpacked folder>"""
import collections
import functools
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.dirname(HERE), os.path.join(HERE, '../hctp'), os.path.join(HERE, '../hctp/mot')]
SAME = 100                          # (below: the games' common basic acts)


def small(app):
    """the acts of a SYM motion bank with SE 1 and no SE 2"""
    import sym_sound
    by = collections.defaultdict(set)
    for (act, _, _), keys in sym_sound.act_keys(app).items():
        by[act].update(se for _, se in keys)
    return {a for a, v in by.items() if 1 in v and 2 not in v}


@functools.lru_cache(None)
def acts(pac11, unpacked):
    """-> (the acts for the line, how many the disc has)"""
    import hmot
    import svr10_moves as M
    app = os.path.join(unpacked, 'm', 'APP.bin')
    want = small(app)
    sym = collections.defaultdict(set)
    for e in hmot.read_bank(open(app, 'rb').read())[1]:
        if e['data'] and e['id'] & 0x3FFF in want:
            sym[e['id'] & 0x3FFF, e['x'], e['y']].add(e['frames'])
    there = collections.defaultdict(set)
    for _, raw in M.walk_banks(M.read_epac(os.path.join(pac11, 'm.pac'))[1]):
        if raw[:4] == b'YMKs':
            for e in M.bank_entries(raw):
                if e['data'] and e['id'] in want:
                    there[e['id'], e['x'], e['y']].add(e.get('frames'))
    same = collections.defaultdict(list)
    for k, v in there.items():
        if k in sym or k[0] < SAME:
            same[k[0]].append(k[0] < SAME or bool(v & sym[k]))
    return sorted(a for a, v in same.items() if 2 * sum(v) >= len(v)), len(want)


def lines(pac11, unpacked):
    got = acts(pac11, unpacked)[0]
    return ['symstep ' + ' '.join(map(str, got))] if got else []


if __name__ == '__main__':
    got, n = acts(sys.argv[1], sys.argv[2])
    print('%d of %d acts with small steps are the same act in 2011, %d of them below %d' % (len(got), n, sum(a < SAME for a in got), SAME))
    print('\n'.join(lines(sys.argv[1], sys.argv[2])))
