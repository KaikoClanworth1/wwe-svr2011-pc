"""SYM's own motions for the weapons only SYM has, the foam hands and the snowball (docs/sym_modding/70_weapons.md 2.9), from the
player's SYM disc and 2011: the way of hctp/hctp_weapon_motions.py.

A set in a room's bank under the private x 0xC0 | 63 = 255: 2011's keys of the microphone's type 63 (these weapons are like=142),
then SYM's class 1 over them, act by act. In a room with that set the core asks it first for every weapon act of type 63.
The weapon's model has a quarter turn against SYM's (sym_weapons.MIC_TURN: so 2011's keys fit it too); the same turn goes into the
weapon's tracks here, an angle added to x, its innermost: exact in every frame.

    bank, rows = add(bank, unpacked, pac11)     (in every room, for I QUIT's microphone; rows: [(act, track, 'sym' | '2011', frames)])

The weapons SYM shares with HCTP, and the steel sheet, get the sets of their types under HCTP's numbers (70_weapons.md 2.10). Only the types HCTP's own
converter has switched on (HM.BUILT), so models and sets change together. Whose motions: as the models (sym_weapons.OWN_SEVEN). With SYM_HCTP_WEAPONS
HCTP's, copied from its room beside that folder (HCTP's bat and pipe lie about 1 unit otherwise in their own space than SYM's: under SYM's motions they
would sit that much off in the hand); without it SYM's own, from SYM's acts:

    bank = add_shared(bank, unpacked, pac11, rooms)"""
import collections
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
sys.path[:0] = [HERE, TOOLS, os.path.join(TOOLS, 'hctp'), os.path.join(TOOLS, 'hctp', 'mot')]
import hctp_weapon_motions as HM  # noqa: E402

TYPE, CLASS = 63, 1
LONE = (15000, 15010, 15160, 15170)     # (the weapon by itself: its track is track 0; otherwise it is the act's last)
SKIP = (15471,)                         # (its things have parts of their own, tracks 1 and 2: 2011's own of it stays, whole)
QUARTER = 0x4000
WALK = (15020, 15030, 15040, 15050, 15060, 15070)     # (hold, forwards, backwards, to his left, to his right, run: by the planted foot, 70_weapons.md 2.11)
# 2011 type -> (SYM's class, SYM's weapons that play it). Their models stay in SYM's own frame, so no turn
SHARED = {3: (3, (4, 8, 149)), 33: (0, (9,)), 2: (2, (7, 102, 148)), 37: (1, (13,))}
# (the one question sym_weapons.OWN_SEVEN and sym_weapon_cart.OWN_MOTIONS ask too)
OWN_SHARED = not os.environ.get('SYM_HCTP_WEAPONS')
# Each foam hand's own stand (SYM 0x18128c, 70_weapons.md 5.3): act 15020 class 1, track 200 on by twos in this order -> armed_walk.ymb's numbers. A core
# without them (before exe_m17) refuses the whole file; the release has it, so they are on for every player's run (29 Dec). SYM_HAND_STANDS=0: off, a trial
STANDS = {n: (200 + 2 * k, 20418 + k) for k, n in enumerate((66, 67, 68, 97, 98, 99, 161, 160, 159))}
HAND_STANDS = os.environ.get('SYM_HAND_STANDS') != '0'
TURN = {159: (182, 217)}      # (in its round's frames, where the core turns him: SYM turns his place at the end alone, the body does it before; ours)
HCTP_ROOMS = ('hctpworld', 'hctp34')        # (each holds every set of HM.BUILT; the first one there is taken)


def in_rooms(unpacked, rooms, mine=None):
    """has one of these rooms a weapon that plays this set (mine: SYM's numbers): lying there, or left or given by a thing of the room"""
    import sym_gimmicks
    import sym_tables as T
    import sym_weapons
    mine = set(mine or (n for n, w in sym_weapons.OWN.items() if w[3] == CLASS))
    for room in rooms:
        stage = os.path.join(unpacked, 'bg', 'stg_%04d' % room)
        if mine & ({o['id'] for o in T.objects(stage) if 'w' in o['flags']} | set(sym_gimmicks.weapons(stage))):
            return True
    return False


def _weapon(recs):
    """the weapon's track for the turned model"""
    import hmot
    import ymks
    out, turned = [], False
    for f, r in recs:
        ev, p = ymks.split_record(r)
        if len(p) > 1:
            d = hmot.decode_obj(p)
            for s in d['subs']:
                b = (s.get('bones') or {}).get(0)
                if b is not None:
                    b['x'] = (b.get('x', 0) + QUARTER + 0x8000) % 0x10000 - 0x8000
                    turned = True
            r = ymks.join_record(ev, hmot.encode_obj(d))
        out.append((f, r))
    if not turned:
        raise ValueError('a weapon track without a turn: the model would lie a quarter turn off')
    return out


def _jumps(recs, T, t11):
    """a jump to a weapon act names SYM's class: here the type. Op 49 names none (SYM's class 0), and 2011 takes that as type 0: a thrown weapon
    then never comes to rest (core, 26 Dec). So such a jump becomes op 50 with the type, as in hctp_weapon_motions._retype (cc549b48)"""
    import ymks
    out = []
    for f, r in recs:
        ev, pose = ymks.split_record(r)
        if ev:
            lst, ok = ymks.parse_events(ev, T)
            if not ok:
                raise ValueError('events of frame %d do not read: %s' % (f, bytes(ev).hex()))
            lst = [(50, b'\x32' + b[1:3] + bytes([t11])) if op == 49 and struct.unpack_from('<H', b, 1)[0] in HM.WEAPON_IDS else (op, b) for op, b in lst]
            ev = b''.join(b[:3] + bytes([t11]) + b[4:] if op in (50, 51) and len(b) >= 4
                          and struct.unpack_from('<H', b, 1)[0] in HM.WEAPON_IDS else b for op, b in lst)
            r = ymks.join_record(bytes(ev), pose)
        out.append((f, r))
    return out


def shared_types(unpacked, rooms):
    """the switched-on types whose set these rooms need"""
    return [t for t, (_, mine) in sorted(SHARED.items()) if t in HM.BUILT and in_rooms(unpacked, rooms, mine)]


def types_from_2011():
    """the types whose 2011 motions the conversion itself reads (sym_2011.py): the shared ones not with HCTP's sets, which bring 2011's keys with them"""
    return sorted({TYPE} | ({t for t in SHARED if t in HM.BUILT} if OWN_SHARED else set()))


def _hctp_room(name):
    """the file of this name in HCTP's room beside its weapons"""
    at = os.path.dirname(os.path.abspath(os.environ['SYM_HCTP_WEAPONS']))
    held = [os.path.join(at, r) for r in HCTP_ROOMS]
    room = next((r for r in held if os.path.isfile(os.path.join(r, 'gimmick.pac'))), None)
    if not room or not os.path.isfile(os.path.join(room, name)):
        raise SystemExit("HCTP's set has no %s with %s beside its weapons: %s" % (' or '.join(HCTP_ROOMS), name, at))
    return os.path.join(room, name)


def _targets(entry, T, ops=(49, 50, 51)):
    """the acts an entry's motion jumps to"""
    import ymks
    for _, r in ymks.parse_stream(entry['data']).records():
        ev = ymks.split_record(r)[0]
        if ev:
            lst, ok = ymks.parse_events(ev, T)
            if not ok:
                raise ValueError('events of act %d do not read' % entry['id'])
            for op, b in lst:
                if op in ops and len(b) >= 3:
                    yield struct.unpack_from('<H', b, 1)[0]


def _from_hctp(bank, types, log=None):
    """HCTP's sets of these types, key for key from the bank of its room"""
    import svr08_gimmick as G
    import svrfmt as f
    import ymks
    path = _hctp_room('gimmick.pac')
    man = dict(l.strip().split('=', 1) for l in open(_hctp_room('manifest.txt'), encoding='utf-8') if '=' in l)
    pk = G.find(path, b'GMGB', man['gimmick'].encode())[2]
    theirs = ymks.read_bank({i: G.unpack(b) for i, b in f.pach_read(dict(f.pach_read(pk))[0])}[5])
    ours = ymks.read_bank(bank)
    if theirs.T != ours.T:
        raise SystemExit("HCTP's bank and SYM's have other event sizes: " + path)
    T, count, loose = HM._five(ours.T), collections.Counter(), set()
    for e in theirs.entries:
        t = e['x'] - HM.PRIVATE
        if t in types and e['id'] in HM.WEAPON_IDS:
            # (12000 to 13999: motions HCTP's room has of its own, and SYM's rooms have others there)
            far = [a for a in _targets(e, T) if 12000 <= a < 14000]
            if far:
                raise SystemExit("HCTP's act %d of type %d goes on to %s, a motion of its own room" % (e['id'], t, far))
            if any(a in HM.WEAPON_IDS for a in _targets(e, T, (49,))):
                loose.add((t, e['id']))
            ymks.insert_motion(ours, e['id'], e['x'], e['y'], bytes(e['data']), e['frames'], e['rt'])
            count[t] += 1
    if set(count) != set(types):
        raise SystemExit("HCTP's room has no weapon motions of type %s (made with another version?): %s" % (sorted(set(types) - set(count)), path))
    if loose:       # (mods_b51, before cc549b48; a trial of the looks may use it, a set to play not)
        (log or print)("WARNING: HCTP's set is one with the throw's fault, a thrown weapon never comes to rest (type, act): %s" % sorted(loose))
    if log:
        log("weapon motions: HCTP's, keys by type %s" % dict(sorted(count.items())))
    return ymks.write_bank(ours)


def add_shared(bank, unpacked, pac11, rooms, log=None):
    """the shared types' sets into a bank that has type 63's already (when the rooms need it), then the look at all its sets"""
    types = shared_types(unpacked, rooms)
    if types and not OWN_SHARED:
        bank = _from_hctp(bank, types, log)
    else:
        for t in types:
            bank, _ = add(bank, unpacked, pac11, log, t, SHARED[t][0], turn=False)
    check(bank, pac11, () if OWN_SHARED else types, log)
    return bank


def check(bank, pac11, copied=(), log=None):
    """HCTP's look at a finished bank (hctp_weapon_motions.check_jumps, f7a38002), with type 63: does every jump to a weapon act name a type that has it,
    and does a throw keep its type? A fault in SYM's own sets stops the build, one in the copied types is HCTP's: a warning"""
    import hctp_weapon_acts
    import ymks
    B = ymks.read_bank(bank)
    if not hasattr(HM, 'check_jumps') or not any(e['x'] & HM.PRIVATE == HM.PRIVATE and e['id'] in HM.WEAPON_IDS for e in B.entries):
        return
    had = dict(HM.SETS)
    HM.SETS[TYPE] = CLASS
    try:
        types, bad = HM.check_jumps(B, hctp_weapon_acts.mot11(pac11), hctp_weapon_acts.mot11(pac11, HM.LOADED))
    finally:
        HM.SETS.clear()
        HM.SETS.update(had)
    theirs = [b for b in bad if b.startswith(tuple('type %d:' % t for t in copied))]
    if len(theirs) < len(bad):
        raise SystemExit('weapon motions: jumps 2011 would not follow: %s' % [b for b in bad if b not in theirs][:8])
    if theirs:
        (log or print)("WARNING: faults in HCTP's weapon motions, not for a set to play: %s" % theirs[:8])
    elif log:
        log('weapon motions: every jump and throw of types %s checked' % types)


def walk_acts(unpacked, classes):
    """SYM's hold, walks and run as hctp_armed_walk.build takes them, as hctp_weapon_acts.class_acts gives HCTP's: {class: {act: {0: entry}}}.
    'wide': SYM's turns are 16 bits each, so hctp_motion.sample(data, frames, wide=True)"""
    import sym_entrance as E
    import sym_motion
    _, ents = sym_motion.entries(open(os.path.join(unpacked, 'm', 'TAG.bin'), 'rb').read())
    out = {c: {} for c in classes}
    for e in ents:
        if e['x'] in out and e['y'] == 0 and e['id'] in WALK:
            kind, recs = sym_motion.records(e)
            if kind != 'char':
                raise ValueError('act %d class %d is no man' % (e['id'], e['x']))
            out[e['x']][e['id']] = {0: dict(e, data=E.frame_hctp(recs, e['frames']), wide=True)}
    return out


def _between(way, at):
    for (f0, *a), (f1, *b) in zip(way, way[1:]):
        if at <= f1:
            return [u + (v - u) * (at - f0) / float(f1 - f0) for u, v in zip(a, b)]
    return list(way[-1][1:])


def stand_round(e, hand):
    """a foam hand's stand (sym_motion entry) -> (its round as [(root, angles)], the last frame the first again; the way he makes or None, as the core's
    stand_way: [(frame, x, z, degrees)]). SYM's end mark (op 1) goes back to a frame of its own, not to 0: what is before is the way in, once. A key starts
    from the picture there is, so the round's first stretch runs out of the end pose. Op 0x52 (SetFront) puts his place under his hips and turns it"""
    import hctp_motion as hmot
    import hctp_armed_walk as W
    import sym_entrance as E
    import sym_motion
    kind, recs = sym_motion.records(e)
    ev = E.Y.split_record(recs[-1][1])[0]
    if kind != 'char' or len(ev) < 2 or ev[-2] != 1:
        raise ValueError('the stand of hand %d does not go round' % hand)
    back, moves = ev[-1], len(ev) == 5 and ev[0] == 0x52
    if len(ev) != (5 if moves else 2):
        raise ValueError('the stand of hand %d ends in %s: not known' % (hand, ev.hex()))
    turn = struct.unpack_from('<h', ev, 1)[0] * 360.0 / 65536 if moves else 0.0
    fr = [([v * W.ROOT_UNIT for v in r], [[float(v) for v in b] for b in a])
          for r, a in hmot.sample(E.frame_hctp(recs, e['frames']), e['frames'], wide=True)]
    (er, ea), (br, ba) = fr[-1], fr[back]
    first = next(f for f, _ in recs if f > back)
    second = next(f for f, _ in recs if f > first)
    out = []
    for f in range(back, len(fr)):
        r, a = fr[f]
        w = 1 - min(1.0, max(0.0, (f - first) / float(second - first))) if f < len(fr) - 1 else 0.0
        r = [r[c] + ((0.0 if moves and c != 1 else er[c]) - br[c]) * w for c in range(3)]
        if w and not turn:      # (a turn's end pose is the start's, turned: nothing to run out of)
            a = [[a[b][c] + ((ea[b][c] - ba[b][c] + 32768.0) % 65536.0 - 32768.0) * w for c in range(3)] for b in range(21)]
        out.append((r if moves else [r[0] - er[0], r[1], r[2] - er[2]], a))
    if not moves:
        return out, None
    n, (t0, t1) = len(out) - 1, TURN.get(hand, (0, 1))
    pts = [(f, r[0], r[2], turn * min(1.0, max(0.0, (f - t0) / float(t1 - t0)))) for f, (r, _) in enumerate(out)]
    pts[0], pts[-1] = (0, 0.0, 0.0, 0.0), (n, er[0], er[2], turn)
    tol, keep = (2.5, 2.5, 8.0) if turn else (1.5, 1.5, 8.0), [0, n]
    while len(keep) < 20:
        far = max((max(abs(a - b) / t for a, b, t in zip(_between([pts[i] for i in keep], q[0]), q[1:], tol)), i) for i, q in enumerate(pts))
        if far[0] <= 1:
            break
        keep = sorted(keep + [far[1]])
    return out, [(f, round(x, 2) + 0.0, round(z, 2) + 0.0, round(d, 2) + 0.0) for f, x, z, d in (pts[i] for i in keep)]


def _stands(unpacked, hands):
    import sym_motion
    want = {STANDS[n][0]: n for n in hands}
    ents = {want[e['y']]: e for e in sym_motion.entries(open(os.path.join(unpacked, 'm', 'TAG.bin'), 'rb').read())[1]
            if (e['id'], e['x']) == (WALK[0], CLASS) and e['y'] in want}
    if len(ents) != len(want):
        raise SystemExit("SYM's TAG.bin has no stand for hands %s" % sorted(set(hands) - set(ents)))
    return [(n, ents[n]) for n in sorted(ents, key=lambda n: STANDS[n][1])]


def stand_way_lines(unpacked, names):
    """hctp.txt's 'stand_way <folder> <frame> <x> <z> <degrees> ...' lines for the hands among these weapon folders, for every room (as weapon_spheres: he may
    carry one through a gate); none while HAND_STANDS is off"""
    import sym_weapons
    out = []
    for n, e in _stands(unpacked, [n for n in STANDS if sym_weapons.FOLDER[n] in names]) if HAND_STANDS else ():
        way = stand_round(e, n)[1]
        if way:
            out.append('stand_way %s %s' % (sym_weapons.FOLDER[n], ' '.join('%d %g %g %g' % q for q in way)))
    return out


def hand_stands(unpacked, pac11, rooms, log=print):
    """hctp_armed_walk.write_bank's motions: the own stand of each foam hand these rooms have, x 10 alone (the core takes it for the turns on the spot too,
    and 20417's for the walks). A frame is two updates in both games; 2011 shows a clip's first frame for its last, so the file has one more than the round.
    His way is taken out: the core moves the man along it"""
    import hctp_armed_walk as W
    import math
    hands = [n for n in STANDS if in_rooms(unpacked, rooms, (n,))]
    if not hands:
        return []
    stock = W.stock_bank(pac11)
    k = stock.find(W.STOCK, 10, 0)
    typ, header = stock.hdr[k][0], stock.d[stock.base + 4 + 20 * k:stock.base + 24 + 20 * k]
    body, solver, ns = W._bodies()
    out = []
    for n, e in _stands(unpacked, hands):
        fr, way = stand_round(e, n)
        rnd, mid = len(fr) - 1, STANDS[n][1]

        def sample(key, rate):
            at = (key / float(rate)) % rnd
            i = int(at)
            (r0, a0), (r1, a1), w = fr[i], fr[i + 1], at - i
            pose = body.pose([r0[c] + (r1[c] - r0[c]) * w for c in range(3)],
                             [[a0[b][c] + ((a1[b][c] - a0[b][c] + 32768.0) % 65536.0 - 32768.0) * w for c in range(3)] for b in range(21)])
            if not way:
                return pose
            x, z, deg = _between(way, at)
            return W.exact.turned({j: (R, [p[0] - x, p[1], p[2] - z]) for j, (R, p) in pose.items()}, -math.radians(deg))
        data, _ = W.rt.build_motion(stock, ns, None, rnd + 1, typ, solved=W._solve(solver, sample, rnd + 1))
        off = W._off(solver, stock, data, rnd + 1, typ, sample)
        if off > W.WORST:
            raise ValueError("the stand of hand %d reads back %.2f units from SYM's pose" % (n, off))
        out.append((mid, 10, 0, rnd + 1, header, data))
        if log:
            log("armed walk: hand %d's own stand, number %d, %d frames, %d bytes, read back %.2f units from SYM's pose at worst" % (n, mid, rnd + 1, len(data), off))
    return out


def armed_walk(unpacked, pac11, rooms, log=print):
    """the bytes of armed_walk.ymb for a world with these rooms: how a man stands, walks and runs with a weapon, for
    the types whose own set is in the world's bank (2011's walk asks no act of a weapon, hctp/re/re_weapons.md 4.1o)"""
    import hctp_armed_walk as W
    shared = shared_types(unpacked, rooms)
    classes = {t: SHARED[t][0] for t in shared} if OWN_SHARED else {}
    classes[TYPE] = CLASS      # (in every room: I QUIT's microphone)
    made = W.build(None, pac11, sorted(classes), log, h_acts=walk_acts(unpacked, set(classes.values())), classes=classes)
    stands = hand_stands(unpacked, pac11, rooms, log) if HAND_STANDS else []
    if OWN_SHARED or not shared:
        return W.write_bank(W.stock_bank(pac11), _walk_keys(made) + stands) if stands else made
    # (the shared types' walk goes with their motions: HCTP's, from the same room, key for key)
    motions, want = _walk_keys(open(_hctp_room(W.FILE), 'rb').read()), {W.ID[t] for t in shared}
    motions = [m for m in motions if m[0] in want]
    if {m[0] for m in motions} != want:
        raise SystemExit("HCTP's %s has no walk of number %s" % (W.FILE, sorted(want - {m[0] for m in motions})))
    if log:
        log("armed walk: %d motions of HCTP's, numbers %s" % (len(motions), sorted(want)))
    return W.write_bank(W.stock_bank(pac11), motions + (_walk_keys(made) if made else []) + stands)


def write_walk(mod, unpacked, pac11, rooms, log=print):
    """armed_walk.ymb into a room's or world's folder; none when it needs none (and an older one goes)"""
    import hctp_armed_walk as W
    path, data = os.path.join(mod, W.FILE), armed_walk(unpacked, pac11, rooms, log)
    if data:
        with open(path, 'wb') as f:
            f.write(data)
    elif os.path.isfile(path):
        os.remove(path)


def _walk_keys(raw):
    """a walk file -> hctp_armed_walk.write_bank's motions"""
    import ymbs
    B = ymbs.Bank(raw)
    ends = [e[3] for e in B.dir[1:]] + [len(raw) - B.base]
    return [(mid, x, y, frames, raw[B.base + 4 + 20 * k:B.base + 24 + 20 * k], raw[B.base + off:B.base + ends[k]])
            for k, (y, x, mid, off, frames, _) in enumerate(B.dir) if mid != 0x7fff]


def add(bank, unpacked, pac11, log=None, t11=TYPE, cls=CLASS, turn=True):
    import hctp2ymks
    import hctp_weapon_acts
    import sym_acts
    import sym_entrance as E
    import sym_motion
    import ymks
    T, ents = sym_motion.entries(open(os.path.join(unpacked, 'm', 'TAG.bin'), 'rb').read())
    B, x, rep, rows = ymks.read_bank(bank), HM.PRIVATE | t11, collections.Counter(), {}
    T, T11 = HM._five(T), HM._five(B.T)
    base = hctp_weapon_acts.mot11(pac11)[t11]
    if any(base.T[op] != B.T[op] for op in range(256) if base.T[op]):
        raise ValueError("2011's motions of type %d and the room's bank differ in event sizes" % t11)
    for e in base.entries:
        if e['x'] == t11 and e['data']:
            ymks.insert_motion(B, e['id'], x, e['y'], e['data'], e['frames'], e['rt'])
            rows[e['id'], e['y']] = '2011', e['frames']
    acts = collections.defaultdict(dict)
    for e in ents:
        if e['x'] == cls and e['id'] in HM.WEAPON_IDS and e['id'] not in SKIP and e['y'] <= 2:      # (track 10, 200 up: no tracks of 2011's; its 10 stays)
            acts[e['id']][e['y']] = e
    jumps = {**sym_acts.ENDS, **{a: a for a in HM.WEAPON_IDS}}
    types, narrow = E.H.H_TYPES, list(E.H.H_TYPES)          # (a man's pose: SYM's wide turns, as sym_motion.add)
    types[:] = E.H.H_TYPES_WIDE
    # (jumps to these acts lose their class byte. The list is the converter's own state: the conversions before this one leave 15020 in it, and up to
    #  26 Dec every jump to the hold went to type 0 that way in a built room, not in a test of this function alone)
    outside = set(hctp2ymks.OUTSIDE)
    hctp2ymks.OUTSIDE.clear()
    hctp2ymks.OUTSIDE.update(set(sym_acts.ENDS) - set(HM.WEAPON_IDS))
    try:
        for act, tracks in sorted(acts.items()):
            if any(a == act and y <= 2 and y not in tracks for a, y in rows):      # (man and weapon of two games never: 2011's whole)
                rep["act %d: 2011 has a track SYM hasn't, 2011's kept" % act] += 1
                continue
            for y, e in sorted(tracks.items()):
                thing = act in LONE or (y == max(tracks) and y > 0)
                kind, recs = sym_motion.records(e, objects=thing)
                recs = _jumps(_weapon(recs) if thing and turn else recs, T, t11)
                data = hctp2ymks.conv_track(E.frame_hctp(recs, e['frames']), 'obj' if thing else 'char', T, T11, 'keep', jumps, rep)
                ymks.insert_motion(B, act, x, y, data, e['frames'])
                rows[act, y] = 'sym', e['frames']
    finally:
        types[:] = narrow
        hctp2ymks.OUTSIDE.clear()
        hctp2ymks.OUTSIDE.update(outside)
    rows = [(*k, *v) for k, v in sorted(rows.items())]
    n, bad = HM.read_back(B, t11, [(a, y, 'own' if src == 'sym' else 'base', fr) for a, y, src, fr in rows])
    if bad:
        raise ValueError("weapon motions 2011 can't read: %s" % bad[:6])
    if log:
        for k, c in sorted(rep.items()):
            log('  %s x%d' % (k, c))
        log("weapon motions: class %d as type %d, %d keys of SYM's, %d of 2011's under x %d" % (cls, t11, n, len(rows) - n, x))
    return ymks.write_bank(B), rows
