"""HCTP's hold, walks and run with a weapon as 2011's "armed walk" motions (re_weapons.md 4.1o / 4.1p).

2011 does not ask a man who holds a weapon for 15020 or 15030-15070. Its act 20400 writes one motion id into the
walk's layers, by the weapon's type (20400-20408, m.pac MOT/BM03 item 7), and those layers play YMBs banks only
(the core's reading, sub_8239F860). So HCTP's clips go into a small YMBs bank of their own, one file for a set of
rooms, which the core loads with the room and asks for instead of 2011's id when the weapon is one of the rooms':

    id   20410 type 15 (TV, box), 20411 type 3, 20412 type 33, 20413 type 2, 20414 type 5, 20415 type 37,
         20416 type 16 - hctp_weapon_motions.SETS, the HCTP class of each
    x    exactly those 2011's 20401 has (10 standing, 11-17 walking by direction, 40 / 41 turning, 100 running), y 0
    clip HCTP steps four ways with a weapon and keeps facing (re_play_rules 13.1), and 2011's x is a direction
         against the way he faces too, so HCTP's four clips go to the same places, the body not turned:
         10, 40, 41 = 15020 (hold); 100 = 15070 (run); 11 = 15030 (forwards); 15 and the slanting 14, 16 = 15040
         (backwards: HCTP has no slanting step); 13 = the step to his right, 17 = to his left.
         Which clip is which is MEASURED on the clips, not taken from a table: the toes point to -z and the left
         hip is at +x; walking forwards the planted foot goes back against the toes (15030, as in the run and in
         2011's x 11), backwards with them (15040); in 15050 it slides to -x, so he steps to +x, his LEFT; in 15060
         he steps to his right. 2011's own key 13 is its forward walk turned to his right, 17 to his left.
         --turned makes 2011's form instead (13, 17, 14, 16 = the forward / backward walk with the body turned).
    form channel type, length (31 frames) and header of 2011's own key; the root stays on the spot as 2011's does
         (the stick moves the man, not the motion): HCTP's travel is taken out, its height and sway kept.

Nothing of either game is written anywhere but into the file this is asked to make (in the mod folder).

    py hctp_armed_walk.py build <disc image> <2011 game folder> <out file> [type ...] [--turned]
                                 no types: the sets a room build makes (hctp_weapon_motions.BUILT)
    py hctp_armed_walk.py check <2011 game folder> <file>        every key decoded again: its pose against 2011's
"""
import math
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, '..'), HERE, os.path.join(HERE, 'mot')]
import armed_pose as exact  # noqa: E402
import hctp_motion as hmot  # noqa: E402
import hctp_weapon_acts as acts  # noqa: E402
import hctp_weapon_motions as sets  # noqa: E402
import ymbs  # noqa: E402
import ymbs_retarget as rt  # noqa: E402
from w13_skeletons import REST11  # noqa: E402

FILE = 'armed_walk.ymb'
ID = {15: 20410, 3: 20411, 33: 20412, 2: 20413, 5: 20414, 37: 20415, 16: 20416, 63: 20417}   # (63: SYM's foam hands, snowball)
STOCK = 20401                    # (2011's own key of each x gives the form and the turn; type 15's own family)
HOLD, FORWARD, BACK, RUN, LEFT, RIGHT = 15020, 15030, 15040, 15070, 15050, 15060
CLIP = {10: HOLD, 40: HOLD, 41: HOLD, 100: RUN, 11: FORWARD, 14: BACK, 15: BACK, 16: BACK, 13: RIGHT, 17: LEFT}
CLIP_TURNED = {10: HOLD, 40: HOLD, 41: HOLD, 100: RUN, 14: BACK, 15: BACK, 16: BACK}   # (the others FORWARD)
WORST = 3.0                      # (model units a hand, foot, elbow, knee or the head may read back off HCTP's pose)
ROOT_UNIT = 0.01                 # (a YMKs root value in model units, hctp/mot/verify_convert.py)


def stock_bank(pac11):
    """2011's bank with the armed walks (m.pac MOT/BM03 item 7), from the player's game"""
    return ymbs.Bank(acts.raw11(pac11, b'BM03')[7])


def stock_parts(pac11):
    """what build() reads of the player's 2011 game, as (name, bytes): for own_2011.py - the bank's head (version,
    channel table), the word before the key headers, and 20401's keys (place, header, data: the form and the turn)"""
    B = stock_bank(pac11)
    yield '/head', B.d[:0x110]
    yield '/word', B.d[B.base:B.base + 4]
    ends = sorted(e[3] for e in B.dir) + [len(B.d) - B.base]
    for k, (y, x, mid, off, frames, r) in enumerate(B.dir):
        if mid == STOCK and y == 0:
            yield '/%d/%d' % (mid, x), (struct.pack('<II', frames, r) + B.d[B.base + 4 + 20 * k:B.base + 24 + 20 * k] +
                                       B.d[B.base + off:B.base + ends[ends.index(off) + 1]])


def _bodies():
    """the 2011 body twice: as YMKs poses it (the motion bind - HCTP's rest - on the 21 motion bones), and as the
    game poses YMBs (the node table's own turns)"""
    ns = rt.nodes11()
    return (exact.Body([dict(name=n['name'], t=tuple(n['t']), r=tuple(REST11.get(n['name'], n['r'])), parent=n['parent'])
                        for n in ns]), exact.Solver(ns), ns)


def _yaw(seg, ref):
    """the turn about y of a decoded stock key against the forward one, to the eighth: from the hands' IK vectors
    (the arms hold the weapon the same way in every direction; they sway, so the turn is some degrees off - 2011's
    15 came out as 15 degrees). (z + ix) turns by e^(i yaw). Whole numbers in, an eighth out: the same on every PC."""
    re = im = 0
    for (_, _, a), (_, _, b) in zip(seg['ik'][:2], ref['ik'][:2]):
        az, ax, bz, bx = sum(a[2]), sum(a[0]), sum(b[2]), sum(b[0])
        re += az * bz + ax * bx
        im += ax * bz - az * bx
    return round(exact.atan2(float(im), float(re)) / (exact.PI / 4)) * (exact.PI / 4)


def _cycle(e, on_spot):
    """an HCTP man track -> ([root in model units], [angles]) a frame, as a loop; on_spot: the travel taken out
    (the straight line that fits x and z best)"""
    fr = hmot.sample(e['data'], e['frames'] or None, wide=e.get('wide', False), loop=True)   # (wide: SYM's 16-bit turns)
    root = [[float(v) * ROOT_UNIT for v in r] for r, _ in fr]
    ang = [[[float(v) for v in b] for b in a] for _, a in fr]
    n = len(fr)
    for ax in (0, 2):
        if on_spot and n > 2:
            mt = (n - 1) / 2.0
            mv_ = sum(r[ax] for r in root) / n
            k = sum((t - mt) * (root[t][ax] - mv_) for t in range(n)) / sum((t - mt) * (t - mt) for t in range(n))
            for t in range(n):
                root[t][ax] -= mv_ + k * (t - mt)
        else:
            first = root[0][ax]
            for t in range(n):
                root[t][ax] -= first
    return root, ang


def _sampler(body, root, ang, frames, yaw):
    """-> sample(key, rate) -> {2011 node name: (R, p) world}: the loop stretched to `frames` YMBs frames; key
    counts 1 / rate of a frame (the rotations are keyed once a frame, the translations twice)"""
    n = len(root)

    def sample(key, rate):
        p = key * n / float(rate * frames)
        fl = math.floor(p)
        i = int(fl) % n
        j = (i + 1) % n
        w = p - fl
        a = [[ang[i][b][c] + ((ang[j][b][c] - ang[i][b][c] + 32768.0) % 65536.0 - 32768.0) * w for c in range(3)]
             for b in range(21)]
        r = [root[i][c] + (root[j][c] - root[i][c]) * w for c in range(3)]
        return exact.turned(body.pose(r, a), yaw)
    return sample


def _solve(solver, sample, frames):
    """ymbs_retarget.solve(): rotation values a frame (frames + 1), translation / IK values twice a frame"""
    return ([solver.solve_frame(sample(k, 1)) for k in range(frames + 1)],
            [solver.solve_frame(sample(k, 2), rot=False) for k in range(2 * frames + 1)])


def _off(solver, stock, data, frames, typ, sample):
    """the motion decoded again and posed as the game poses it: the worst distance of a hand, foot, elbow, knee,
    the head or the root from HCTP's pose (model units) over a few keys"""
    one = (stock.d[:0x110] + rt.struct_pack_dir(0x7ffe, frames, len(data)) + b'\0' * 4 +
           bytes([typ, 0, 0, 0]) + bytes(16) + bytes([0, 0, 0, 0]) + bytes(16) + data)
    seg = ymbs.Bank(one).decode(0)[0]
    worst = 0.0
    for f in range(0, frames + 1, max(1, frames // 6)):
        v = rt.frame_values(seg, f)
        vals = {'root_t': [float(x) for x in v['root_t']], 'ik': [[float(x) for x in k] for k in v['ik']],
                'twist': [float(x) for x in v['twist']], 'rot': [[float(x) for x in r] for r in v['rot']],
                'rot_has': list(v['rot_has'])}
        W = solver.pose(vals)
        tg = sample(f, 1)
        for nm in ('root', 'l_te', 'r_te', 'l_ashi', 'r_ashi', 'atama', 'l_kote', 'r_kote', 'l_sune', 'r_sune'):
            worst = max(worst, exact.norm(exact.sub(W[solver.idx[nm]][1], tg[nm][1])))
    return worst


def write_bank(stock, motions):
    """motions: [(id, x, y, frames, header 20 bytes, data)] -> a YMBs bank's bytes with the stock bank's head
    (version, channel table) and its two closing entries' form"""
    motions = sorted(motions, key=lambda m: (m[0], m[1], m[2]))
    n = len(motions) + 1
    base_len = 4 + 20 * n
    out_dir, hdrs, data = [], [], bytearray()
    for mid, x, y, frames, hdr, d in motions:
        out_dir.append(struct.pack('<BBHIII', y, x, mid, base_len + len(data), frames, 0))
        hdrs.append(hdr)
        data += d
    out_dir.append(struct.pack('<BBHIII', 0, 0, 0x7fff, base_len + len(data), 0, 0))
    hdrs.append(bytes(20))
    word = stock.d[stock.base:stock.base + 4]
    return stock.d[:0x110] + struct.pack('<I', n) + b''.join(out_dir) + word + b''.join(hdrs) + bytes(data)


def build(disc_path, pac11, types=None, log=print, h_acts=None, classes=sets.SETS, turned=False):
    """-> the file's bytes. h_acts, classes: another game's acts in class_acts()'s shape and its class of each 2011
    type (SYM's converter: sym_weapon_motions.walk_acts()); none: HCTP's, from the disc"""
    stock = stock_bank(pac11)
    if h_acts is None:
        raw, disc = acts.open_disc(disc_path)
        with raw:
            game4 = acts.game_bank_raw(disc)
        _, ents = hmot.read_bank(game4)
        h_acts = acts.class_acts(ents)
    body, solver, ns = _bodies()
    xs = sorted(e[1] for e in stock.dir if e[2] == STOCK and e[0] == 0)
    ref = stock.decode(stock.find(STOCK, 11, 0))[0]
    motions = []
    # (no types given: those whose other motions the rooms' banks have - hctp_weapon_motions.BUILT. A type in the
    # file stands and walks HCTP's way, so one without its set would walk as HCTP and swing as 2011: the core's rule)
    for t11 in types or sorted(sets.BUILT, key=ID.get):
        cls = classes[t11]
        clips = {}
        for act in (HOLD, BACK, FORWARD, RUN) + (() if turned else (LEFT, RIGHT)):
            e = h_acts[cls].get(act, {}).get(0)
            if e is None:
                raise ValueError('HCTP class %d has no act %d' % (cls, act))
            clips[act] = _cycle(e, act != HOLD)
        for x in xs:
            k = stock.find(STOCK, x, 0)
            typ, nseg = stock.hdr[k][0], stock.hdr[k][1]
            frames = stock.dir[k][4]
            if nseg:
                raise ValueError("2011's %d x %d is in segments: not handled" % (STOCK, x))
            yaw = _yaw(stock.decode(k)[0], ref) if turned and x not in (10, 40, 41, 100) else 0.0
            act = CLIP_TURNED.get(x, FORWARD) if turned else CLIP[x]
            root, ang = clips[act]
            sample = _sampler(body, root, ang, frames, yaw)
            data, _ = rt.build_motion(stock, ns, None, frames, typ, solved=_solve(solver, sample, frames))
            hdr = stock.d[stock.base + 4 + 20 * k:stock.base + 24 + 20 * k]
            off = _off(solver, stock, data, frames, typ, sample)
            if off > WORST:
                raise ValueError('armed walk: type %d x %d reads back %.2f units from HCTP\'s pose' % (t11, x, off))
            motions.append((ID[t11], x, 0, frames, hdr, data))
            if log:
                log('armed walk: type %d id %d x %d = HCTP class %d act %d (%d frames), turned %.0f degrees, %d bytes, '
                    'read back %.2f units from HCTP\'s pose at worst'
                    % (t11, ID[t11], x, cls, act, len(root), math.degrees(yaw), len(data), off))
    return write_bank(stock, motions)


def _joints(ns, seg, f):
    W = rt.pose(ns, rt.frame_values(seg, f))
    return {n['name']: W[i][:3, 3] for i, n in enumerate(ns)}


def check(pac11, path, log=print):
    """reads the file back with the decoder and poses every key: against the HCTP targets it cannot (no disc here),
    so against 2011's own key of the same x - where the hands and feet are, about the root"""
    stock = stock_bank(pac11)
    B = ymbs.Bank(open(path, 'rb').read())
    ns = rt.nodes11()
    bad = 0
    for k, (y, x, mid, off, frames, _) in enumerate(B.dir):
        if mid == 0x7fff:
            continue
        seg = B.decode(k)[0]
        end = B.base + (B.dir[k + 1][3])
        if seg['end'] != end:
            bad += 1
            log('  %d x %d: the channels end at %d, the next key starts at %d' % (mid, x, seg['end'], end))
        ks = stock.find(STOCK, x, 0)
        sg = stock.decode(ks)[0]
        rows = []
        for f in (0, frames // 2):
            a, b = _joints(ns, seg, f), _joints(ns, sg, f)
            rows.append(' '.join('%s (%.1f %.1f %.1f)/(%.1f %.1f %.1f)' % ((nm,) + tuple(a[nm] - a['root']) + tuple(b[nm] - b['root']))
                                 for nm in ('l_te', 'r_te', 'l_ashi', 'r_ashi')))
        log('  %d x %3d, %d frames, root height %.2f / %.2f: ours/2011 about the root, key 0: %s'
            % (mid, x, frames, _joints(ns, seg, 0)['root'][1], _joints(ns, sg, 0)['root'][1], rows[0]))
    return bad


def main():
    a = sys.argv[1:]
    if len(a) >= 4 and a[0] == 'build':
        b = build(a[1], a[2], [int(t) for t in a[4:] if t != '--turned'] or None, turned='--turned' in a)
        os.makedirs(os.path.dirname(os.path.abspath(a[3])), exist_ok=True)
        open(a[3], 'wb').write(b)
        print('%s: %d KB' % (a[3], len(b) // 1024))
    elif len(a) == 3 and a[0] == 'check':
        sys.exit(1 if check(a[1], a[2]) else 0)
    else:
        sys.exit(__doc__)


if __name__ == '__main__':
    main()
