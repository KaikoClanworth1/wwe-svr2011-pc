"""The men's own stances as clips the backstage stand can play (re_play_rules.md 17.30, rows ALL-82 / ALL-83).

Backstage a man stands in 2011's act 20500, which shows a YMBs clip (m.pac MOT/BM03 item 7: 20500 x 10 and its
family by build). His own stance - slot 0 of his move table - and the worn-out stance 1705 are YMKs motions
(m.pac MOT/BM03 item 1), which those layers cannot play. So they are made into YMBs clips here, as
hctp_armed_walk.py makes the armed stand, into one small bank for a set of rooms:

    id    the stance's act number (1700, 1705, 1775 ..), x 10, y 0; sorted, closed as armed_walk.ymb is
    from  2011's own motion, the player's game - not HCTP's disc. Track x 0, y 0 of the act.
    form  channel type and header of 2011's own 20500 x 10. The root stays where the motion starts (x, z from
          its first frame); its height and sway are kept.
    loop  a stance's last update has op 1 with the update it goes back to (1700: 7, 1705: 12, 1775: 21, 1777: 0).
          What is before that is the way in: 1705 and 1775 both start from one and the same key, arms out at
          shoulder height, and reach their first own key at 13 and 21. The game blends over it from where he
          stood; a clip that goes round would show it every time. So the clip is the loop alone: the updates
          after the one op 1 names, to the last. An act without op 1 at its end (1794) is no stance.
    time  a YMKs motion counts updates (60 a second), a YMBs clip counts frames of two updates: rotations once a
          frame, the root and the limbs' ends twice (ymbs_retarget.build_motion). So a loop of n updates is a
          clip of (n + 1) // 2 frames - its own length, not 20500's 121 (1700: 24, 1705: 22, 1775: 179). [the rates: read from the tools, not
          measured in a game]

Made on the maker's PC from their own game; the file is 2011's motion in another form, so it never goes into
the repo or a release zip, only into the .svrmod (Main, 26 Dec). HCTP's rooms only. It counts in the rooms' online
value (match_file.py, "stance"), so it comes with the single remaking of all rooms, not before.
Nothing of the game is written anywhere but into the file this is asked to make (in the mod folder).

    py hctp_stances.py list  <2011 game folder>                    the roster's slot 0, and what item 1 has of them
    py hctp_stances.py build <2011 game folder> <out file> [act ...]   no acts: ACTS
    py hctp_stances.py check <2011 game folder> <file>              every key decoded again, against 20500 x 10
"""
import collections
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, '..'), HERE, os.path.join(HERE, 'mot')]
import hctp_armed_walk as walk  # noqa: E402
import hctp_weapon_acts as acts  # noqa: E402
import s11mot  # noqa: E402
import ymbs  # noqa: E402
import ymbs_retarget as rt  # noqa: E402
import ymks  # noqa: E402

FILE = 'stances.ymb'
STAND = (20500, 10)              # (2011's own key that gives the form)
ITEM = 1                         # (MOT/BM03 item 1: the stances' YMKs bank; MVMT/STAT item 1 is the same bytes)
# (what the 329 records of the player's game name in slot 0 - `list`: 1700 (240), 1775 (31, the women), 1788 (1: the
#  referee, whose motion is in his own banks MOT/RUNR / RUTN, not here) - and 1705, the worn-out stance. 1777 and
#  1794 are in the bank beside them, named by no record. The menus' move list has no stance: none more for created men.)
ACTS = (1700, 1705, 1775)
WORST = walk.WORST


def slot0(pac11):
    """{stance: how many records name it} from the player's pac/ch/chEtc.pac CHAR/PRO (u16 at +0)"""
    import moves_port as MP
    import svrfmt
    g = MP.read_pac(open(os.path.join(pac11, 'ch', 'chEtc.pac'), 'rb').read())
    raw = next(b for t, es in g for n, b in es if t.strip() == b'CHAR' and n.strip() == b'PRO')
    c = collections.Counter()
    for _, d in svrfmt.pach_read(MP.unz(raw)):
        r = MP.unz(d)
        if len(r) == 1056:       # (a superstar's record; the others are tables of another kind)
            c[struct.unpack_from('<H', r, 0)[0]] += 1
    return c


def loop_start(e, T):
    """the update a stance's end goes back to (op 1 in its last record), or None"""
    recs = ymks.parse_stream(e['data']).records()
    if not recs:
        return None
    ev = ymks.split_record(recs[-1][1])[0]
    for op, b in (ymks.parse_events(ev, T)[0] if ev else ()):
        if op == 1 and len(b) >= 2:
            return b[1]
    return None


def stock_parts(pac11, stances=None):
    """what build() reads of the player's 2011 game, as (name, bytes): for own_2011.py - the YMBs bank's head
    (version, channel table), the word before the key headers and 20500 x 10's header; the stance bank's event
    sizes and each stance's track"""
    raw = acts.raw11(pac11, b'BM03')
    B = ymbs.Bank(raw[7])
    yield '/head', B.d[:0x110]
    yield '/word', B.d[B.base:B.base + 4]
    k = B.find(STAND[0], STAND[1], 0)
    yield '/%d/%d' % STAND, B.d[B.base + 4 + 20 * k:B.base + 24 + 20 * k]
    bank = ymks.read_bank(raw[ITEM])
    yield '/sizes', bytes(bank.T)
    for act in sorted(stances or ACTS):
        for e in bank.entries:
            if e['id'] == act and e['x'] == 0 and e['y'] == 0 and e['data']:
                yield '/%d' % act, struct.pack('<I', e['frames']) + e['data']


def _cycle(e, T):
    """a 2011 man track -> ([root in model units], [angles]) an update of its loop; x and z from where it starts"""
    at = loop_start(e, T)
    if at is None:
        raise ValueError('act %d does not go round (no op 1 at its end): not a stance' % e['id'])
    fr = s11mot.sample(e['data'], e['frames'] or None)[at + 1:]
    root = [[float(v) * walk.ROOT_UNIT for v in r] for r, _ in fr]
    ang = [[[float(v) for v in b] for b in a] for _, a in fr]
    for ax in (0, 2):
        first = root[0][ax]
        for r in root:
            r[ax] -= first
    return root, ang


def build(pac11, stances=None, log=print):
    """-> the file's bytes"""
    raw = acts.raw11(pac11, b'BM03')
    stock = ymbs.Bank(raw[7])
    bank = ymks.read_bank(raw[ITEM])
    k = stock.find(STAND[0], STAND[1], 0)
    typ, nseg = stock.hdr[k][0], stock.hdr[k][1]
    if nseg:
        raise ValueError("2011's %d x %d is in segments: not handled" % STAND)
    hdr = stock.d[stock.base + 4 + 20 * k:stock.base + 24 + 20 * k]
    body, solver, ns = walk._bodies()
    motions = []
    for act in sorted(stances or ACTS):
        e = next((e for e in bank.entries if e['id'] == act and e['x'] == 0 and e['y'] == 0 and e['data']), None)
        if e is None:
            raise ValueError("2011's stance bank has no act %d" % act)
        root, ang = _cycle(e, bank.T)
        frames = (len(root) + 1) // 2
        sample = walk._sampler(body, root, ang, frames, 0.0)
        data, _ = rt.build_motion(stock, ns, None, frames, typ, solved=walk._solve(solver, sample, frames))
        off = walk._off(solver, stock, data, frames, typ, sample)
        if off > WORST:
            raise ValueError('stance %d reads back %.2f units from its own pose' % (act, off))
        motions.append((act, STAND[1], 0, frames, hdr, data))
        if log:
            log('stance %d: a loop of %d updates -> %d frames, %d bytes, read back %.2f units from its own pose at worst'
                % (act, len(root), frames, len(data), off))
    return walk.write_bank(stock, motions)


def check(pac11, path, log=print):
    """reads the file back and poses every key as the game does, beside 2011's own 20500 x 10: the root's height
    and the feet's (y is down: the floor is 0, above it negative)"""
    stock = walk.stock_bank(pac11)
    B = ymbs.Bank(open(path, 'rb').read())
    ns = rt.nodes11()
    bad = 0

    def line(name, bank, k, frames):
        seg = bank.decode(k)[0]
        rows = []
        for f in (0, frames // 2):
            j = walk._joints(ns, seg, f)
            rows.append('root %.2f, feet %.2f %.2f, toes %.2f %.2f, hands %.2f %.2f'
                        % (j['root'][1], j['l_ashi'][1], j['r_ashi'][1], j['l_tsumasaki'][1], j['r_tsumasaki'][1],
                           j['l_te'][1], j['r_te'][1]))
        log('  %s, %d frames: key 0: %s | middle: %s' % (name, frames, rows[0], rows[1]))
        return seg

    ks = stock.find(STAND[0], STAND[1], 0)
    line("2011's %d x %d" % STAND, stock, ks, stock.dir[ks][4])
    for k, (y, x, mid, off, frames, _) in enumerate(B.dir):
        if mid == 0x7fff:
            continue
        seg = line('%d x %d' % (mid, x), B, k, frames)
        end = B.base + B.dir[k + 1][3]
        if seg['end'] != end:
            bad += 1
            log('  %d x %d: the channels end at %d, the next key starts at %d' % (mid, x, seg['end'], end))
    return bad


def main():
    a = sys.argv[1:]
    if len(a) == 2 and a[0] == 'list':
        c = slot0(a[1])
        bank = ymks.read_bank(acts.raw11(a[1], b'BM03')[ITEM])
        have = {e['id']: e['frames'] for e in bank.entries if e['x'] == 0 and e['y'] == 0}
        for s, n in sorted(c.items()):
            print('slot 0 = %d: %d records, %s' % (s, n, '%d updates' % have[s] if s in have else 'no motion in item 1'))
        print('1700-1799 in item 1, x 0 y 0: %s' % sorted((i, f) for i, f in have.items() if 1700 <= i < 1800))
    elif len(a) >= 3 and a[0] == 'build':
        b = build(a[1], [int(t) for t in a[3:]] or None)
        os.makedirs(os.path.dirname(os.path.abspath(a[2])), exist_ok=True)
        open(a[2], 'wb').write(b)
        print('%s: %d KB' % (a[2], len(b) // 1024))
    elif len(a) == 3 and a[0] == 'check':
        sys.exit(1 if check(a[1], a[2]) else 0)
    else:
        sys.exit(__doc__)


if __name__ == '__main__':
    main()
